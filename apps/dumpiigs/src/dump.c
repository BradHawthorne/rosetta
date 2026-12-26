/**
 * @file dump.c
 * @brief I-DUMPOBJ core — raw OMF record-stream walker + decoder.
 *
 * See dumpiigs.h. Read-only; emits no object bytes.
 *
 * The body stride logic mirrors the liblink reader (liblink.c parse_segment body
 * loop + ll_super) VERBATIM, and the record NAME is sourced from the S-CODEC
 * unified table (omf_record_name) — single-decoder discipline: dump and link
 * decode through the SAME opcode table, so they cannot diverge.
 */

#include "dumpiigs.h"

#include "liblink.h"            /* liblink_read_u{16,24,32}_le, OMF offsets via omf_format.h */
#include "omf_format.h"
#include "lib65816_omf_records.h"  /* omf_record_name — the S-CODEC single-name source */

#include <string.h>
#include <stdlib.h>

/*===========================================================================
 * EXPR ($EB/$EC/$ED/$EE/$F3) operand+operator code table.
 *
 * The EXPR body is a postfix (RPN) stack machine per Apple OMF v2.1: a stream of
 * one-byte codes, each optionally followed by inline operand bytes. Operators
 * (< 0x80) pop their operands off the eval stack; operand pushes (>= 0x80) carry
 * inline data. 0x00 terminates the expression. This table feeds the opcode-tree
 * pretty-print; it is decode-only (the dumper never emits EXPR).
 *===========================================================================*/

typedef enum {
    EXPR_OPK_NONE = 0,   /* operator, no inline operand */
    EXPR_OPK_I4,         /* + 4-byte little-endian literal */
    EXPR_OPK_I1,         /* + 1-byte literal */
    EXPR_OPK_LABEL,      /* + Pascal label (len byte + name) */
    EXPR_OPK_END         /* 0x00 terminator */
} expr_opkind_t;

typedef struct {
    uint8_t code;
    const char *name;
    expr_opkind_t kind;
    int arity;           /* operand count popped (operators); 0 for pushes */
} expr_op_t;

static const expr_op_t kExprOps[] = {
    { 0x00, "End",            EXPR_OPK_END,   0 },
    { 0x01, "Add",            EXPR_OPK_NONE,  2 },
    { 0x02, "Sub",            EXPR_OPK_NONE,  2 },
    { 0x03, "Mul",            EXPR_OPK_NONE,  2 },
    { 0x04, "Div",            EXPR_OPK_NONE,  2 },
    { 0x05, "Mod",            EXPR_OPK_NONE,  2 },
    { 0x06, "Negate",         EXPR_OPK_NONE,  1 },
    { 0x07, "Shift",          EXPR_OPK_NONE,  2 },
    { 0x08, "And",            EXPR_OPK_NONE,  2 },
    { 0x09, "Or",             EXPR_OPK_NONE,  2 },
    { 0x0A, "Eor",            EXPR_OPK_NONE,  2 },
    { 0x0B, "Not",            EXPR_OPK_NONE,  1 },
    { 0x0C, "LE",             EXPR_OPK_NONE,  2 },
    { 0x0D, "GE",             EXPR_OPK_NONE,  2 },
    { 0x0E, "NE",             EXPR_OPK_NONE,  2 },
    { 0x0F, "LT",             EXPR_OPK_NONE,  2 },
    { 0x10, "GT",             EXPR_OPK_NONE,  2 },
    { 0x11, "EQ",             EXPR_OPK_NONE,  2 },
    { 0x12, "BoolAnd",        EXPR_OPK_NONE,  2 },
    { 0x13, "BoolOr",         EXPR_OPK_NONE,  2 },
    { 0x14, "BoolEor",        EXPR_OPK_NONE,  2 },
    { 0x15, "BoolNot",        EXPR_OPK_NONE,  1 },
    /* Ledger DMP-01 / L65-02.  Four of these disagreed with lib65816's
     * `omf_expr_eval` (libs/lib65816/src/omf.c:924-956), which is the evaluator
     * that actually computes these expressions -- so the dumper's account of a
     * record and the linker's behaviour on the same bytes could differ, and the
     * dumper is the tool a reader reaches for when they disagree.
     *
     *   $80 was "PushAbs" WITH a 4-byte operand; it is PCounter and takes NONE.
     *       Reading four bytes that are not there desynchronised the whole walk.
     *   $81 was "PushRel"; it is the 4-byte absolute Value.  (Size was right,
     *       so this one only mislabelled -- which is how it survived.)
     *   $87 was "PushDispStart" with NO operand; SegDisp takes a 4-byte
     *       displacement.  The mirror image of the $80 error.
     *   $88 does not exist: `omf_expr_eval` returns OMF_EXPR_ERR_INVALID for it.
     *       Accepting it let a malformed tree decode "cleanly".
     *
     * The measured consequence of $80/$81: the house-framed body
     * `80 81 10 00 00 00 01 00` printed `PushAbs value=$00001081 / End` -- it ate
     * the $81, dropped the Add, and reported rc=0.  Silently losing an operation
     * is worse than aborting, because the output still looks like an answer. */
    { 0x80, "PCounter",       EXPR_OPK_NONE,  0 },  /* relocatable program counter */
    { 0x81, "Value",          EXPR_OPK_I4,    0 },  /* 4-byte absolute constant */
    { 0x82, "PushWeak",       EXPR_OPK_LABEL, 0 },  /* weak label reference */
    { 0x83, "PushLabel",      EXPR_OPK_LABEL, 0 },  /* strong label reference */
    { 0x84, "PushLen",        EXPR_OPK_LABEL, 0 },  /* length-of-label attr */
    { 0x85, "PushType",       EXPR_OPK_LABEL, 0 },  /* type-of-label attr */
    { 0x86, "PushCount",      EXPR_OPK_LABEL, 0 },  /* count-of-label attr */
    { 0x87, "SegDisp",        EXPR_OPK_I4,    0 },  /* seg-start + 4-byte disp */
};

static const expr_op_t *expr_op_lookup(uint8_t code) {
    for (size_t i = 0; i < sizeof(kExprOps) / sizeof(kExprOps[0]); i++)
        if (kExprOps[i].code == code) return &kExprOps[i];
    return NULL;
}

/*===========================================================================
 * tiny JSON string escaper (control chars + quote + backslash)
 *===========================================================================*/

static void json_str(FILE *out, const char *s, size_t n) {
    fputc('"', out);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
            case '"':  fputs("\\\"", out); break;
            case '\\': fputs("\\\\", out); break;
            case '\n': fputs("\\n", out);  break;
            case '\r': fputs("\\r", out);  break;
            case '\t': fputs("\\t", out);  break;
            default:
                if (c < 0x20) fprintf(out, "\\u%04x", c);
                else          fputc(c, out);
        }
    }
    fputc('"', out);
}

/*===========================================================================
 * EXPR postfix tree walk (decode-only). Emits the operator/operand sequence;
 * for text mode an indented tree, for JSON an array of nodes. Mirrors the
 * stride the linker uses (op byte + inline operand). Returns bytes consumed of
 * the expr body (op_size byte EXCLUDED — caller passes the body after it), or 0
 * on a malformed stride (FINDING).
 *===========================================================================*/

/* Ledger DMP-01.  asmiigs writes extern references in a HOUSE FRAMING that is not
 * a generic postfix expression, documented at libs/lib65816/src/omf.c:2480-2496 and
 * recognised there by exactly this test (omf.c:1391-1393):
 *
 *     op_size == 0, body = 83 <shift> <offset:4> <size> <name_len> <name...>
 *                   [ , 83 <name2_len> <name2...> , 02 ]     (symbol difference)
 *
 * Walked as a generic tree, the `$83` is taken for a label push and the SHIFT byte
 * that follows is read as a name length -- so the walk consumes `shift` bytes of
 * offset as though they were characters and desynchronises immediately.
 *
 * MEASURED before this: `dumpiigs build/stdlib/crt0.omf` reported `aborted=true`,
 * rc=1, and across `build/` and `apps/asmiigs/tests/integration/` **104 of 1375
 * objects aborted, 100% of them on $EB**.  The dumper could not read the output of
 * the assembler it ships with -- and it is the tool a reader reaches for precisely
 * when something else has gone wrong.
 *
 * Returns 1 if the body was consumed as a house extern ref. */
static int expr_walk_house_extern(const uint8_t *p, size_t len, FILE *out,
                                  dumpiigs_mode_t mode, int *aborted) {
    /* 83 shift offset(4) size name_len -> 8 bytes before the name itself. */
    if (len < 8 || p[0] != 0x83) return 0;
    uint8_t  shift  = p[1];
    uint32_t offset = liblink_read_u32_le(p + 2);
    uint8_t  size   = p[6];
    uint8_t  nl     = p[7];
    if ((size_t)8 + nl > len) return 0;
    const char *nm = (const char *)(p + 8);
    size_t q = 8 + (size_t)nl;

    /* Optional second term: 83 <len> <name> 02 (Sub) -- a symbol difference. */
    const char *nm2 = NULL; uint8_t nl2 = 0; int is_diff = 0;
    if (q + 2 <= len && p[q] == 0x83) {
        uint8_t l2 = p[q + 1];
        if (q + 2 + (size_t)l2 + 1 <= len && p[q + 2 + l2] == 0x02) {
            nm2 = (const char *)(p + q + 2);
            nl2 = l2;
            q += 2 + (size_t)l2 + 1;
            is_diff = 1;
        }
    }
    /* Anything left over means this is not the house form after all; fall back
     * to the generic walk rather than reporting a partial decode as complete. */
    if (q != len) return 0;

    if (mode == DUMP_MODE_JSON) {
        fputs("[{\"form\":\"extern_ref\",\"op\":\"PushLabel\",\"name\":", out);
        json_str(out, nm, nl);
        fprintf(out, ",\"shift\":%d,\"offset\":%u,\"size\":%u",
                (int)(int8_t)shift, offset, size);
        if (is_diff) { fputs(",\"minus\":", out); json_str(out, nm2, nl2); }
        fputs("}]", out);
    } else if (mode == DUMP_MODE_TEXT) {
        fputs("        . ExternRef    (house form)  ref=", out);
        fwrite(nm, 1, nl, out);
        if (is_diff) { fputs(" - ", out); fwrite(nm2, 1, nl2, out); }
        fprintf(out, "  shift=%d offset=$%08X size=%u\n",
                (int)(int8_t)shift, offset, size);
    }
    (void)aborted;
    return 1;
}

static size_t expr_walk(const uint8_t *p, size_t len, FILE *out,
                        dumpiigs_mode_t mode, int *aborted) {
    size_t q = 0;
    int first = 1;
    if (mode == DUMP_MODE_JSON) fputs("[", out);
    while (q < len) {
        uint8_t code = p[q++];
        const expr_op_t *op = expr_op_lookup(code);
        const char *nm = op ? op->name : "Unknown";

        if (mode == DUMP_MODE_JSON) {
            if (!first) fputs(",", out);
            first = 0;
            fprintf(out, "{\"code\":%u,\"op\":", code);
            json_str(out, nm, strlen(nm));
        } else if (mode == DUMP_MODE_TEXT) {
            fprintf(out, "        . %-12s ($%02X)", nm, code);
        }

        if (!op) { /* unknown operator stride: stop, finding */
            if (mode == DUMP_MODE_JSON) fputs("}", out);
            else if (mode == DUMP_MODE_TEXT) fputs("  <unknown EXPR op — stride aborted>\n", out);
            if (aborted) *aborted = 1;
            break;
        }

        if (op->kind == EXPR_OPK_END) {
            if (mode == DUMP_MODE_JSON) fputs("}", out);
            else if (mode == DUMP_MODE_TEXT) fputc('\n', out);
            break;
        } else if (op->kind == EXPR_OPK_I4) {
            if (q + 4 > len) { if (aborted) *aborted = 1; if (mode == DUMP_MODE_JSON) fputs("}", out); break; }
            uint32_t v = liblink_read_u32_le(p + q); q += 4;
            if (mode == DUMP_MODE_JSON) fprintf(out, ",\"value\":%u}", v);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  value=$%08X\n", v);
        } else if (op->kind == EXPR_OPK_I1) {
            if (q + 1 > len) { if (aborted) *aborted = 1; if (mode == DUMP_MODE_JSON) fputs("}", out); break; }
            uint8_t v = p[q++];
            if (mode == DUMP_MODE_JSON) fprintf(out, ",\"value\":%u}", v);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  value=$%02X\n", v);
        } else if (op->kind == EXPR_OPK_LABEL) {
            if (q >= len) { if (aborted) *aborted = 1; if (mode == DUMP_MODE_JSON) fputs("}", out); break; }
            uint8_t nl = p[q++];
            if (q + nl > len) { if (aborted) *aborted = 1; if (mode == DUMP_MODE_JSON) fputs("}", out); break; }
            if (mode == DUMP_MODE_JSON) {
                fputs(",\"label\":", out);
                json_str(out, (const char *)(p + q), nl);
                fputs("}", out);
            } else if (mode == DUMP_MODE_TEXT) {
                fputs("  label=", out);
                fwrite(p + q, 1, nl, out);
                fputc('\n', out);
            }
            q += nl;
        } else { /* EXPR_OPK_NONE operator */
            if (mode == DUMP_MODE_JSON) fprintf(out, ",\"arity\":%d}", op->arity);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  arity=%d\n", op->arity);
        }
    }
    if (mode == DUMP_MODE_JSON) fputs("]", out);
    return q;
}

/*===========================================================================
 * SUPER ($F7) page-list walk — mirrors liblink.c ll_super decode (480-516) but
 * read-only: it enumerates the (super_type, page, offset[]) patch list rather
 * than materializing reloc/interseg records.
 *===========================================================================*/

static void super_walk(const uint8_t *body, size_t super_len, FILE *out,
                       dumpiigs_mode_t mode) {
    /* body points just past the 4-byte length; super_len includes the type byte. */
    if (super_len < 1) return;
    uint8_t super_type = body[0];
    size_t pos = 1;
    size_t end = super_len;
    uint32_t page = 0;
    int firstpatch = 1;

    if (mode == DUMP_MODE_JSON) {
        fprintf(out, ",\"super_type\":%u,\"patches\":[", super_type);
    } else if (mode == DUMP_MODE_TEXT) {
        /* OMF 2.1 SUPER subtypes: 0 RELOC2, 1 RELOC3, 2..37 INTERSEG1..36
         * (INTERSEGn = subtype n+1).  ROS-3: the label used to read just
         * "RELOC"/"INTERSEG", hiding the patch size and the file/segment form. */
        if (super_type == 0x00)
            fprintf(out, "        super_type=$%02X (RELOC2)\n", super_type);
        else if (super_type == 0x01)
            fprintf(out, "        super_type=$%02X (RELOC3)\n", super_type);
        else if (super_type <= 0x25)
            fprintf(out, "        super_type=$%02X (INTERSEG%u)\n", super_type,
                    (unsigned)super_type - 1u);
        else
            fprintf(out, "        super_type=$%02X (?)\n", super_type);
    }

    while (pos < end) {
        uint8_t count = body[pos++];
        if (count & 0x80) {
            page += (count & 0x7F);
        } else {
            /* Apple Do_SUPER: count N => N+1 offsets. */
            for (int i = 0; i <= count && pos < end; i++) {
                uint8_t off = body[pos++];
                uint32_t abs_offset = (page * 256) + off;
                if (mode == DUMP_MODE_JSON) {
                    if (!firstpatch) fputs(",", out);
                    firstpatch = 0;
                    fprintf(out, "{\"page\":%u,\"off\":%u,\"abs\":%u}",
                            page, off, abs_offset);
                } else if (mode == DUMP_MODE_TEXT) {
                    fprintf(out, "          page=%u off=$%02X abs=$%06X\n",
                            page, off, abs_offset);
                }
            }
            page++;
        }
    }
    if (mode == DUMP_MODE_JSON) fputs("]", out);
}

/*===========================================================================
 * Per-segment body record walk. Mirrors parse_segment's body loop stride
 * VERBATIM. Names come from the S-CODEC table. count[256] accumulates the
 * per-opcode histogram for the stable baseline.
 *===========================================================================*/

static int walk_segment_body(const uint8_t *seg, size_t body, size_t segend,
                             uint32_t seg_index, dumpiigs_mode_t mode, FILE *out,
                             uint32_t count[256], int *first_rec_json) {
    size_t q = body;
    /* Ledger L65-04: symbol-record layout for THIS segment, decided by which
     * stride keeps the record stream landing on the segment end.  Per-record
     * guessing is not decidable -- see omf_probe_sym_tail. */
    omf_record_layout_t record_layout;
    /* L65-19: VERSION 1 has a fixed layout; version 2 is probed. */
    if (!omf_record_layout_for_version(seg + body, segend - body, 4, seg[13], seg[15],
                                       &record_layout)) {
        fprintf(stderr, "dumpiigs: %s\n", record_layout.entry_error);
        return 1;
    }
    if (record_layout.has_entry &&
        (seg[14] != 4 || seg[13] != 0 || seg[32] != 0 ||
         (record_layout.standard_entry && (liblink_read_u16_le(seg + 20) & 0x1F) != 8))) {
        fprintf(stderr, "dumpiigs: ENTRY ($F4) requires a library dictionary and NUMLEN=4, LABLEN=0, NUMSEX=0; use GLOBAL for object exports\n");
        return 1;
    }
    size_t sym_tail = record_layout.sym_tail;
    /* GLOBAL/LOCAL in the format layout carry no address field.  Their value
     * is the logical position in the segment, which includes reserved bytes
     * and expression results, and excludes record headers and relocations. */
    uint64_t code_offset = 0;
    int aborted = 0;

    while (q < segend) {
        size_t rec_off = q;
        uint8_t op = seg[q++];
        count[op]++;
        const char *name = omf_record_name(op);   /* S-CODEC single-name source */

        if (mode == DUMP_MODE_JSON) {
            if (!*first_rec_json) fputs(",", out);
            *first_rec_json = 0;
            fprintf(out, "{\"seg\":%u,\"off\":%zu,\"opcode\":%u,\"name\":",
                    seg_index, rec_off, op);
            json_str(out, name, strlen(name));
        } else if (mode == DUMP_MODE_TEXT) {
            fprintf(out, "    +%06zu  $%02X %-10s", rec_off, op, name);
        }

        if (op == 0x00) { /* END */
            if (mode == DUMP_MODE_JSON) fputs("}", out);
            else if (mode == DUMP_MODE_TEXT) fputc('\n', out);
            break;
        } else if (op >= 0x01 && op <= 0xDF) {     /* CONST: op = length, data follows */
            if (mode == DUMP_MODE_JSON) fprintf(out, ",\"len\":%u}", op);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  len=%u\n", op);
            q += op;
            code_offset += op;
        } else if (op == 0xF2) {                    /* LCONST: u32 len + data */
            if (q + 4 > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint32_t n = liblink_read_u32_le(seg + q); q += 4;
            if (mode == DUMP_MODE_JSON) fprintf(out, ",\"len\":%u}", n);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  len=%u\n", n);
            q += n;
            code_offset += n;
        } else if (op == 0xF1 || op == 0xE0 || op == 0xE1) { /* DS / ALIGN / ORG: u32 */
            if (q + 4 > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint32_t v = liblink_read_u32_le(seg + q); q += 4;
            if (mode == DUMP_MODE_JSON) fprintf(out, ",\"value\":%u}", v);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  value=$%08X\n", v);
            if (op == 0xF1) code_offset += v;
            else if (op == 0xE0 && v > 1)
                code_offset += (v - code_offset % v) % v;
            /* ORG is an origin marker, not stored segment data. */
        } else if (op == 0xF5) {                    /* cRELOC: size shift off(2) val(2) = 6 */
            if (q + 6 > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint8_t sz = seg[q], sh = seg[q+1];
            uint16_t o = liblink_read_u16_le(seg+q+2), val = liblink_read_u16_le(seg+q+4);
            q += 6;
            if (mode == DUMP_MODE_JSON)
                fprintf(out, ",\"size\":%u,\"shift\":%u,\"offset\":%u,\"value\":%u}", sz, sh, o, val);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  size=%u shift=%d off=$%04X val=$%04X\n", sz, (int8_t)sh, o, val);
        } else if (op == 0xF6) {                    /* cINTERSEG: size shift off(2) seg(1) segoff(2) = 7 */
            if (q + 7 > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            /* Field offsets per the record layout above (seg(1)@+4, segoff(2)@+5):
             * the AsmIIGS oracle caught this reading seg@+5/segoff@+6 (one byte
             * wide), which pulled the next record's opcode into segoff's high byte
             * (bogus seg=161/$E601). Diagnostic-only — the q+=7 stride was correct
             * so no desync/cascade; matches omf.c rd_cinterseg + omf_normalize.py. */
            uint8_t sz = seg[q], sh = seg[q+1], sn = seg[q+4];
            uint16_t o = liblink_read_u16_le(seg+q+2);
            uint16_t segoff = liblink_read_u16_le(seg+q+5);
            q += 7;
            if (mode == DUMP_MODE_JSON)
                fprintf(out, ",\"size\":%u,\"shift\":%u,\"offset\":%u,\"seg_num\":%u,\"seg_offset\":%u}",
                        sz, sh, o, sn, segoff);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  size=%u shift=%d off=$%04X seg=%u segoff=$%04X\n",
                         sz, (int8_t)sh, o, sn, segoff);
        } else if (op == 0xE2) {                    /* RELOC: size shift off(4) val(4) = 10 */
            if (q + 10 > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint8_t sz = seg[q], sh = seg[q+1];
            uint32_t o = liblink_read_u32_le(seg+q+2), val = liblink_read_u32_le(seg+q+6);
            q += 10;
            if (mode == DUMP_MODE_JSON)
                fprintf(out, ",\"size\":%u,\"shift\":%u,\"offset\":%u,\"value\":%u}", sz, sh, o, val);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  size=%u shift=%d off=$%08X val=$%08X\n", sz, (int8_t)sh, o, val);
        } else if (op == 0xE3) {                    /* INTERSEG: size shift off(4) file(2) seg(2) target(4) = 14 */
            if (q + 14 > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint8_t sz = seg[q], sh = seg[q+1];
            uint32_t o = liblink_read_u32_le(seg+q+2);
            uint16_t fn = liblink_read_u16_le(seg+q+6), sn = liblink_read_u16_le(seg+q+8);
            uint32_t to = liblink_read_u32_le(seg+q+10);
            q += 14;
            if (mode == DUMP_MODE_JSON)
                fprintf(out, ",\"size\":%u,\"shift\":%u,\"offset\":%u,\"file_num\":%u,\"seg_num\":%u,\"seg_offset\":%u}",
                        sz, sh, o, fn, sn, to);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  size=%u shift=%d off=$%08X file=%u seg=%u target=$%08X\n",
                         sz, (int8_t)sh, o, fn, sn, to);
        } else if (op == 0xF4) {
            omf_rec_t entry;
            size_t n = omf_entry_decode(seg + rec_off, segend - rec_off,
                                        record_layout.standard_entry, &entry);
            if (!n) { aborted = 1; if (mode == DUMP_MODE_JSON) fputs("}",out); break; }
            if (mode == DUMP_MODE_JSON) {
                fputs(",\"sym\":", out); json_str(out, entry.name, entry.name_len);
                fprintf(out, ",\"value\":%u,\"layout\":\"%s\"}", entry.value,
                        record_layout.standard_entry ? "standard" : "legacy");
            } else if (mode == DUMP_MODE_TEXT) {
                fputs("  sym=", out); fwrite(entry.name, 1, entry.name_len, out);
                fprintf(out, " val=$%08X layout=%s\n", entry.value,
                        record_layout.standard_entry ? "standard" : "legacy");
            }
            q = rec_off + n;
        } else if (op == 0xE6 || op == 0xEF) { /* GLOBAL/LOCAL */
            if (q >= segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint8_t nl = seg[q++];
            /* Ledger L65-03.  Two layouts follow the name, and which one is
             * present decides the stride:
             *
             *   spec  : length(2)  type(1)  private(1)          -- 4 bytes
             *   house : type(1)    private(1)  value(3)         -- 5 bytes
             *
             * This assumed the house layout for every record, so ORCA's own
             * objects strode ONE BYTE LONG and the walk resumed mid-record.
             * Measured in `ORCALib`: `mbrtoc16`'s GLOBAL for `mbrtoc32` is
             * followed by `00 00 4E 00` -- a zero length attribute, type 'N',
             * private 0 -- and reading five bytes there swallowed the next
             * record's opcode, which is why the walk then printed an
             * impossible `$E2 RELOC size=64 shift=59`.  14 of ORCALib's 260
             * segments died that way.
             *
             * The discriminator is the type field, which is an ASCII letter
             * ('N' for a plain symbol).  In the spec layout the two bytes
             * before it are a length attribute, so a letter in the FIRST
             * position means the house layout and a letter in the THIRD means
             * the spec one.  Rosetta writes the house form, so both must be
             * read. ENTRY is a separate numeric-first dictionary record and
             * is decoded by the shared helper in the preceding branch. */
            size_t record_tail = sym_tail;
            int spec_global = (record_tail == 4);
            int v1_global = (record_tail == 3);   /* L65-19: OMF v1 length(1) type(1) private(1) */
            if (q + nl + record_tail > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            const char *nm = (const char *)(seg + q);
            uint8_t typ  = v1_global ? seg[q + nl + 1] : spec_global ? seg[q + nl + 2] : seg[q + nl];
            uint8_t priv = v1_global ? seg[q + nl + 2] : spec_global ? seg[q + nl + 3] : seg[q + nl + 1];
            uint32_t val = (spec_global || v1_global) ? (uint32_t)code_offset
                                       : liblink_read_u24_le(seg + q + nl + 2);
            if (mode == DUMP_MODE_JSON) {
                fputs(",\"sym\":", out); json_str(out, nm, nl);
                fprintf(out, ",\"type\":%u,\"priv\":%u,\"value\":%u}", typ, priv, val);
            } else if (mode == DUMP_MODE_TEXT) {
                fputs("  sym=", out); fwrite(nm, 1, nl, out);
                fprintf(out, " type=$%02X priv=%u val=$%06X\n", typ, priv, val);
            }
            q += nl + record_tail;
        } else if (op == 0xE7 || op == 0xF0) {      /* GEQU/EQU */
            /* Ledger L65-02.  The canonical layout is the one this toolchain WRITES:
     * libs/lib65816/src/omf_records.c `enc_equ_at` emits
     *
     *     opcode  namelen(1)  name  lenattr(2)  type(1)  priv(1)  EXPRESSION
     *
     * and its sibling `dec_equ_at` reads exactly that back.  All three of the
     * other readers disagreed with it, each differently:
     *
     *   dump.c and liblink.c read `type(1) priv(1) value(4)` -- so they took the
     *     two LENGTH-attribute bytes for type and priv, read the real type/priv
     *     plus two expression bytes as a value, and strode FOUR BYTES SHORT.
     *     A short stride does not fail; it resumes mid-record and reinterprets
     *     the tail of one record as the head of the next.
     *   omf.c's rd_gequ got the 2-byte attribute right, then read TYPE as a
     *     value length and `length` bytes of value -- with type 0 that is zero
     *     bytes, leaving `priv $81 value(4) $00` to be re-parsed as records.
     *
     * The value lives in an EXPRESSION, not in a fixed field, so it is walked to
     * its $00 End rather than assumed to be four bytes. */
            if (q >= segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint8_t nl = seg[q++];
            if (q + (size_t)nl + 4 > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            const char *nm = (const char *)(seg + q);
            size_t   alen = (sym_tail == 3) ? 1 : 2;   /* L65-19: one byte in OMF v1 */
            uint16_t lenattr = alen == 1 ? seg[q + nl] : liblink_read_u16_le(seg + q + nl);
            uint8_t  typ  = seg[q + nl + alen];
            uint8_t  priv = seg[q + nl + alen + 1];
            size_t   ebeg = q + (size_t)nl + alen + 2;
            if (mode == DUMP_MODE_JSON) {
                fputs(",\"sym\":", out); json_str(out, nm, nl);
                fprintf(out, ",\"len_attr\":%u,\"type\":%u,\"priv\":%u,\"expr\":",
                        lenattr, typ, priv);
            } else if (mode == DUMP_MODE_TEXT) {
                /* Ledger L65-04: print the equate VALUE.  A GEQU carries it
                 * in the expression rather than a field, and leaving it out
                 * made the record uninspectable -- which mattered the moment
                 * symbols started arriving as GEQU instead of GLOBAL. */
                fputs("  sym=", out); fwrite(nm, 1, nl, out);
                if (segend - ebeg >= 6 && seg[ebeg] == 0x81 && seg[ebeg + 5] == 0x00) {
                    fprintf(out, " len_attr=%u type=$%02X priv=%u val=$%06X\n",
                            lenattr, typ, priv,
                            (unsigned)liblink_read_u32_le(seg + ebeg + 1));
                } else {
                    fprintf(out, " len_attr=%u type=$%02X priv=%u\n", lenattr, typ, priv);
                }
            }
            { int ab = 0;
              size_t used = expr_walk(seg + ebeg, segend - ebeg, out, mode, &ab);
              if (ab) aborted = 1;
              q = ebeg + used; }
            if (mode == DUMP_MODE_JSON) fputs("}", out);
        } else if (op == 0xE8) {                    /* MEM: 4-byte reservation */
            /* Ledger L65-02: this was grouped with USING/STRONG and read as a
             * length-prefixed NAME.  `omf_records.c` enc_mem writes `opcode +
             * u32`, and omf.c's rd_mem reads exactly that; dump.c was the only
             * one of the three treating it as a Pascal label. */
            if (q + 4 > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint32_t rsv = liblink_read_u32_le(seg + q); q += 4;
            if (mode == DUMP_MODE_JSON) fprintf(out, ",\"reserve\":%u}", rsv);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  reserve=$%08X\n", rsv);
            code_offset += rsv;
        } else if (op == 0xE4 || op == 0xE5) {      /* USING/STRONG: name */
            if (q >= segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint8_t nl = seg[q++];
            if (q + nl > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            const char *nm = (const char *)(seg + q);
            if (mode == DUMP_MODE_JSON) { fputs(",\"name_ref\":", out); json_str(out, nm, nl); fputs("}", out); }
            else if (mode == DUMP_MODE_TEXT) { fputs("  ref=", out); fwrite(nm, 1, nl, out); fputc('\n', out); }
            q += nl;
        } else if (op == 0xEB || op == 0xEC || op == 0xED || op == 0xEE) { /* EXPR family */
            if (q >= segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            /* Ledger L65-01.  Spec framing is `numbytes(1) <expr> $00`; the
             * house framing this used to assume for every record is only
             * Rosetta's own legacy extern reference.  Reading a foreign object
             * the house way is what desynchronised the dump -- DMP-01's aborts. */
            if (op != 0xEB || !omf_expr_is_legacy_extern(seg + q, (size_t)(segend - q))) {
                uint8_t numbytes = seg[q++];
                if (numbytes < 1 || numbytes > 4) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <invalid width>\n",out); break; }
                if (op == 0xEE) {
                    if (segend - q < 4) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <truncated origin>\n",out); break; }
                    uint32_t origin = liblink_read_u32_le(seg + q);
                    q += 4;
                    if (mode == DUMP_MODE_JSON) fprintf(out, ",\"origin\":%u", origin);
                    else if (mode == DUMP_MODE_TEXT) fprintf(out, "  origin=$%08X", origin);
                }
                size_t span = omf_expr_span(seg + q, (size_t)(segend - q), 4, 0);
                if (span == 0) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
                if (mode == DUMP_MODE_JSON)      fprintf(out, ",\"numbytes\":%u,\"expr\":", numbytes);
                else if (mode == DUMP_MODE_TEXT) fprintf(out, "  numbytes=%u\n", numbytes);
                { int ab = 0; expr_walk(seg + q, span, out, mode, &ab);
                  if (ab) aborted = 1; }
                if (mode == DUMP_MODE_JSON) fputs("}", out);
                q += span;
                code_offset += numbytes;
                if (q > segend || code_offset > UINT32_MAX) { aborted = 1; break; }
                continue;
            }
            uint8_t length = seg[q++];               /* total body len incl op_size byte */
            if (length < 1 || q + length > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint8_t op_size = seg[q];                 /* operand byte-width target */
            const uint8_t *expr_body = seg + q + 1;
            size_t expr_len = (size_t)(length - 1);
            /* Ledger TST-07.  The walk used to sit INSIDE the two mode branches,
             * so DUMP_MODE_HISTOGRAM never called it and never set `aborted` --
             * and the histogram is what the blessed baseline compares.  The
             * baseline was therefore structurally unable to see an EXPR
             * regression: `crt0.omf` reported aborted=true rc=1 in text and JSON
             * and aborted=false rc=0 under --histogram, on the same bytes.
             * `expr_walk` guards every write behind a mode test, so calling it
             * unconditionally walks silently in histogram mode and still reports. */
            if (mode == DUMP_MODE_JSON)      fprintf(out, ",\"op_size\":%u,\"expr\":", op_size);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  op_size=%u\n", op_size);
            /* Ledger DMP-02.  The house extern shape is tried HERE, in the
             * legacy op_size framing that is the only place asmiigs ever wrote
             * it -- not at the top of expr_walk, which every spec record also
             * reaches.  A spec push `83 05 'abcde' 00` is eight bytes and has
             * the house shape exactly (shift 5, offset 'abcd', size 'e', the
             * End read as an empty name), so every five-letter symbol a spec
             * EXPR/RELEXPR/LEXPR named, and every four-letter GEQU value, was
             * printed as a nameless house reference. */
            { int ab = 0;
              if (!expr_walk_house_extern(expr_body, expr_len, out, mode, &ab))
                  expr_walk(expr_body, expr_len, out, mode, &ab);
              if (ab) aborted = 1; }
            if (mode == DUMP_MODE_JSON) fputs("}", out);
            q += length;
            code_offset += op_size;
        } else if (op == 0xF3) {                    /* LEXPR: u32 length + op_size + expr */
            /* Ledger L65-01: LEXPR is framed like EXPR -- `numbytes(1)
             * <expr> $00` -- not with a u32 record length and an
             * op_size byte.  63 of PasLib's segments aborted here. */
            if (q >= segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint8_t op_size = seg[q];
            if (op_size < 1 || op_size > 4) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <invalid width>\n",out); break; }
            const uint8_t *expr_body = seg + q + 1;
            size_t expr_len = omf_expr_span(seg + q + 1, (size_t)(segend - q - 1), 4, 0);
            if (expr_len == 0) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint32_t length = (uint32_t)(expr_len + 1);
            /* Ledger TST-07: same fix as $EB above. */
            if (mode == DUMP_MODE_JSON)      fprintf(out, ",\"op_size\":%u,\"expr\":", op_size);
            else if (mode == DUMP_MODE_TEXT) fprintf(out, "  op_size=%u (LEXPR)\n", op_size);
            { int ab = 0; expr_walk(expr_body, expr_len, out, mode, &ab);
              if (ab) aborted = 1; }
            if (mode == DUMP_MODE_JSON) fputs("}", out);
            q += length;
            code_offset += op_size;
        } else if (op == 0xF7) {                    /* SUPER: u32 len + type + page-list */
            if (q + 4 > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            uint32_t slen = liblink_read_u32_le(seg + q); q += 4;
            if (slen < 1 || q + slen > segend) { aborted = 1; if (mode==DUMP_MODE_JSON) fputs("}",out); else if (mode==DUMP_MODE_TEXT) fputs("  <trunc>\n",out); break; }
            if (mode == DUMP_MODE_TEXT) fprintf(out, "  len=%u\n", slen);
            super_walk(seg + q, slen, out, mode);
            if (mode == DUMP_MODE_JSON) fputs("}", out);
            q += slen;
        } else {
            /* Unknown opcode: cannot determine stride -> stop this segment. */
            if (mode == DUMP_MODE_JSON) fputs(",\"unknown\":true}", out);
            else if (mode == DUMP_MODE_TEXT) fputs("  <unknown opcode — stride aborted>\n", out);
            aborted = 1;
            break;
        }
        /* Ledger L65-06.  This is the THIRD hand-maintained record walk, and
         * the reason a format correction has twice reached two readers and not
         * the third -- silently, because a wrong stride just resumes on a
         * plausible byte and the dump still prints.  omf.c and liblink.c check
         * their own advance against the canonical stride; without the same
         * check here, dumpiigs could only be caught by a test that happened to
         * run it, on inputs that test happened to carry.
         *
         * Warn rather than abort, as liblink does: the walk is still landing
         * where the record says, so the rest of the dump is worth printing.
         * A stride of 0 means the canonical table has no opinion (an unknown
         * opcode), which the `else` branch above already reports. */
        {
            size_t want = omf_record_stride_ex(seg + rec_off, segend - rec_off,
                                               4, &record_layout);
            if (want != 0 && q - rec_off != want) {
                fprintf(stderr,
                        "dumpiigs: warning: record $%02X at +%zu advanced %zu "
                        "bytes but the canonical stride is %zu -- the readers "
                        "disagree (ledger L65-06)\n",
                        op, rec_off, (size_t)(q - rec_off), want);
            }
        }
        if (q > segend || code_offset > UINT32_MAX) { aborted = 1; break; }
    }
    return aborted;
}

/*===========================================================================
 * Public: dump one in-memory OMF image.
 *===========================================================================*/

int dumpiigs_dump_mem(const char *label, const uint8_t *data, size_t size,
                      dumpiigs_mode_t mode, FILE *out) {
    uint32_t count[256];
    memset(count, 0, sizeof(count));
    int any_aborted = 0;
    uint32_t seg_index = 0;
    int first_rec_json = 1;

    if (mode == DUMP_MODE_JSON) {
        fputs("{\"file\":", out);
        json_str(out, label ? label : "?", label ? strlen(label) : 1);
        fputs(",\"records\":[", out);
    } else if (mode == DUMP_MODE_TEXT) {
        fprintf(out, "== dumpiigs: %s ==\n", label ? label : "?");
    }

    size_t p = 0;
    while (p + OMF_MIN_SEGMENT_SIZE <= size) {
        /* Ledger L65-19: OMF v1 counts 512-byte blocks (ORCA/M 2.0 p. 489). */
        uint32_t bytecnt;
        uint16_t geo_kind;
        const char *geo_err;
        if (!omf_segment_geometry(data + p, size - p, &bytecnt, &geo_kind, &geo_err)) {
            fprintf(stderr, "dumpiigs: %s (segment at offset $%06zX)\n", geo_err, p);
            any_aborted = 1;
            break;
        }
        if (bytecnt < OMF_MIN_SEGMENT_SIZE || p + bytecnt > size) break;
        uint16_t dispdata = liblink_read_u16_le(data + p + OMF_OFF_DISPDATA);
        const uint8_t *seg = data + p;
        size_t body = dispdata;
        size_t segend = bytecnt;

        if (mode == DUMP_MODE_TEXT) {
            /* segment name (best-effort, mirrors the reader name region) */
            uint16_t dispname = liblink_read_u16_le(data + p + OMF_OFF_DISPNAME);
            size_t segname_off = (size_t)dispname + OMF_LOADNAME_LEN;
            /* L65-20, L65-21: LABLEN 1..10 is a fixed-length, space-padded
             * name, in any version. */
            uint8_t name_lablen = seg[13];
            char nm[256];
            nm[0] = '\0';
            if (segname_off < bytecnt)
                (void)omf_read_label(seg + segname_off, bytecnt - segname_off, name_lablen,
                                     nm, sizeof(nm));
            fprintf(out, "  segment %u  bytecnt=%u  dispdata=%u  name=\"%s\"",
                    seg_index, bytecnt, dispdata, nm);
            if (seg[15] == 1)   /* L65-19 */
                fprintf(out, "  omf=v1 blocks=%u kind=$%04X",
                        (unsigned)liblink_read_u32_le(seg), (unsigned)geo_kind);
            if (name_lablen)
                fprintf(out, " lablen=%u", (unsigned)name_lablen);
            fputs("\n", out);
        }

        if (body < segend) {
            if (walk_segment_body(seg, body, segend, seg_index, mode, out,
                                  count, &first_rec_json))
                any_aborted = 1;
        }
        p += bytecnt;
        seg_index++;
    }

    /* Ledger HYG-05: the walk above stops silently at a header it cannot use
     * (BYTECNT smaller than a header, or past the end of the file), which used
     * to read as a clean, possibly empty, file.  Bytes left unwalked are a
     * finding unless they are all zero (block padding after the last segment). */
    if (p < size) {
        size_t z = p;
        while (z < size && data[z] == 0) z++;
        if (z < size) {
            any_aborted = 1;
            if (mode == DUMP_MODE_TEXT) {
                if (p + 4 <= size)
                    fprintf(out, "  <malformed segment header at offset $%06zX: bytecnt=%u, "
                            "file size %zu; %zu byte(s) not walked>\n",
                            p, (unsigned)liblink_read_u32_le(data + p), size, size - p);
                else
                    fprintf(out, "  <%zu trailing byte(s) at offset $%06zX not walked>\n",
                            size - p, p);
            }
        }
    }

    if (mode == DUMP_MODE_JSON) {
        fprintf(out, "],\"aborted\":%s,\"histogram\":{", any_aborted ? "true" : "false");
        int first = 1;
        for (int i = 0; i < 256; i++) {
            if (!count[i]) continue;
            if (!first) fputs(",", out);
            first = 0;
            fprintf(out, "\"%02X\":%u", i, count[i]);
        }
        fputs("}}\n", out);
    } else if (mode == DUMP_MODE_HISTOGRAM) {
        /* one stable JSON line per file: sorted opcode -> count + name */
        fputs("{\"file\":", out);
        json_str(out, label ? label : "?", label ? strlen(label) : 1);
        fprintf(out, ",\"segs\":%u,\"aborted\":%s,\"hist\":{",
                seg_index, any_aborted ? "true" : "false");
        int first = 1;
        for (int i = 0; i < 256; i++) {
            if (!count[i]) continue;
            if (!first) fputs(",", out);
            first = 0;
            fprintf(out, "\"%02X\":%u", i, count[i]);
        }
        fputs("}}\n", out);
    } else {
        fprintf(out, "  (%u segment(s), aborted=%s)\n",
                seg_index, any_aborted ? "true" : "false");
    }

    return any_aborted;
}

int dumpiigs_dump_file(const char *path, const char *label,
                       dumpiigs_mode_t mode, FILE *out) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return 2;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz < 0) { fclose(fp); return 2; }
    fseek(fp, 0, SEEK_SET);
    uint8_t *buf = malloc((size_t)sz ? (size_t)sz : 1);
    if (!buf) { fclose(fp); return 2; }
    size_t got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    int rc = dumpiigs_dump_mem(label ? label : path, buf, got, mode, out);
    free(buf);
    return rc;
}
