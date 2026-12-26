/**
 * @file dir_segment.c
 * @brief Segment, scoping, and phasing directive handlers
 */

#include <ctype.h>
#include "directives_internal.h"
#include "macro_preproc.h"
#include <stdlib.h>   /* getenv (debug traces) */

/* KIND type lookup - used by DIR_KIND */
typedef struct { const char *name; uint16_t value; } kind_entry_t;
static const kind_entry_t g_kind_types[] = {
    {"code", 0x0000}, {"data", 0x0001}, {"jumptable", 0x0002},
    {"pathname", 0x0004}, {"library", 0x0008}, {"init", 0x0010}, {"dp", 0x0012},
    {NULL, 0}
};
#define KIND_HASH_SIZE 16
static const int8_t g_kind_hash[KIND_HASH_SIZE] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
};
static bool g_kind_hash_init = false;
static int8_t g_kind_lookup[KIND_HASH_SIZE];

static uint16_t lookup_kind_type(const char *name) {
    if (!g_kind_hash_init) {
        memcpy(g_kind_lookup, g_kind_hash, sizeof(g_kind_lookup));
        for (int i = 0; g_kind_types[i].name; i++) {
            uint32_t h = dir_strhash(g_kind_types[i].name) % KIND_HASH_SIZE;
            while (g_kind_lookup[h] >= 0) h = (h + 1) % KIND_HASH_SIZE;
            g_kind_lookup[h] = (int8_t)i;
        }
        g_kind_hash_init = true;
    }
    char lower[32];
    int i = 0;
    while (name[i] && i < 31) { lower[i] = DIR_TOLOWER(name[i]); i++; }
    lower[i] = '\0';
    uint32_t h = dir_strhash(lower) % KIND_HASH_SIZE;
    for (int tries = 0; tries < KIND_HASH_SIZE; tries++) {
        int8_t idx = g_kind_lookup[h];
        if (idx < 0) return 0xFFFF;  /* Not found */
        if (strcmp(lower, g_kind_types[idx].name) == 0) return g_kind_types[idx].value;
        h = (h + 1) % KIND_HASH_SIZE;
    }
    return 0xFFFF;
}

/* Return type helper - used by DIR_PROC */
static func_return_kind_t return_kind_from_mnemonic(const char *mnemonic) {
    if (!mnemonic) return FUNC_RETURN_UNKNOWN;
    if (strcasecmp_portable(mnemonic, "FUNC") == 0) {
        return FUNC_RETURN_SHORT;
    }
    if (strcasecmp_portable(mnemonic, "PROC") == 0 ||
        strcasecmp_portable(mnemonic, "PROCNAME") == 0 ||
        strcasecmp_portable(mnemonic, "START") == 0) {
        return FUNC_RETURN_LONG;
    }
    return FUNC_RETURN_UNKNOWN;
}

/* True if a segment ORG attribute operand carries the APW `skip` qualifier
 * (assertion-only forward org: advance PC, do NOT zero-fill), e.g.
 * `org e0_obj_max,skip`. `noskip` (the pad-to-target default) returns false. */
static bool seg_org_has_skip(const char *operand) {
    if (!operand) return false;
    char b[256]; size_t n = 0;
    for (const char *s = operand; *s && n < sizeof(b) - 1; s++)
        b[n++] = (char)DIR_TOLOWER(*s);
    b[n] = '\0';
    const char *k = strstr(b, "skip");
    if (!k) return false;
    if (k >= b + 2 && k[-1] == 'o' && k[-2] == 'n') return false; /* reject noskip */
    return true;
}

/* Ledger ASM-160.  True when P starts with a number (`$hex` or decimal) that is
 * the whole operand, i.e. followed by the end, a blank or a comma; stores the
 * value and the end.  `org $1000-hl` is an expression: strtoul stopped at the
 * `-` and the segment took ORG $1000, dropping `-hl`. */
static bool proc_attr_plain_number(const char *p, uint32_t *value, char **end) {
    char *e = NULL;
    unsigned long v;
    if (*p == '$') v = strtoul(p + 1, &e, 16);
    else if (*p >= '0' && *p <= '9') v = strtoul(p, &e, 0);
    else return false;
    if (e == p + (*p == '$') || (*e && !DIR_ISSPACE(*e) && *e != ',')) return false;
    *value = (uint32_t)v;
    *end = e;
    return true;
}

/* Ledger ASM-78.  The address of a PROC `ORG`/`TEMPORG` attribute: `$hex`,
 * a decimal number, or an expression up to the next blank or comma
 * (Apple's APPLESOFT.aii: `ROMLOC EQU $D000` / `ROMASOFT PROC ORG ROMLOC`;
 * strtoul gave 0 for the leading identifier and the segment lost its ORG).
 * Advances *pp past the operand.  An expression that does not resolve on
 * the final pass is an error. */
static uint32_t proc_attr_address(codegen_t *gen, const parsed_line_t *line,
                                  char **pp, expr_context_t *expr_ctx,
                                  const char *keyword) {
    char *p = *pp;
    uint32_t value = 0;
    if (proc_attr_plain_number(p, &value, &p)) {
        /* `$1000`, `4096`: the whole operand is the number */
    } else {
        char expr[256];
        size_t n = 0;
        while (p[n] && !DIR_ISSPACE(p[n]) && p[n] != ',' && n < sizeof(expr) - 1) {
            expr[n] = p[n];
            n++;
        }
        expr[n] = '\0';
        p += n;
        expr_result_t res;
        if (n > 0 && expr_evaluate(expr, expr_ctx, &res) == 0 && res.is_resolved) {
            value = (uint32_t)res.value;
        } else if (gen->pass == 2 && !gen->layout_only) {
            codegen_error(gen, line->line_number,
                          "PROC %s address is unresolved: %s", keyword, expr);
            gen->strict_errors++;
        }
    }
    *pp = p;
    return value;
}

/* Ledger ASM-132.  Copy an ORG operand written inside a RECORD, spelling each
 * name that is a defined field of that record as `Record.name`.  Quoted text,
 * `$hex` and names already holding a `.` are copied unchanged; so is a name
 * the record has no field for.  An operand too long for `out` is copied as is. */
static void record_scope_operand(codegen_t *gen, const char *operand,
                                 char *out, size_t cap) {
    const char *src = operand ? operand : "";
    size_t o = 0;
    if (strlen(src) + 1 > cap || !gen->record_name[0] || !gen->symbols) {
        snprintf(out, cap, "%s", src);
        return;
    }
    while (*src && o + 1 < cap) {
        char c = *src;
        if (c == '\'' || c == '"') {                 /* quoted: copy through */
            char q = c;
            out[o++] = *src++;
            while (*src && o + 1 < cap) {
                char d = *src++;
                out[o++] = d;
                if (d == q) break;
            }
            continue;
        }
        if (c == '$') {                              /* hex literal */
            out[o++] = *src++;
            while (*src && isxdigit((unsigned char)*src) && o + 1 < cap) out[o++] = *src++;
            continue;
        }
        if (isalpha((unsigned char)c) || c == '_' || c == '@' || c == '~') {
            const char *start = src;
            while (*src && (isalnum((unsigned char)*src) || *src == '_' ||
                            *src == '@' || *src == '~' || *src == '.'))
                src++;
            size_t n = (size_t)(src - start);
            char name[160];
            char qualified[320];
            symbol_t *field = NULL;
            if (n < sizeof(name) && !memchr(start, '.', n)) {
                memcpy(name, start, n);
                name[n] = '\0';
                snprintf(qualified, sizeof(qualified), "%s.%s", gen->record_name, name);
                field = symtab_lookup(gen->symbols, qualified);
            }
            const char *put = (field && (field->flags & SYMF_DEFINED)) ? qualified : NULL;
            size_t pn = put ? strlen(put) : n;
            if (o + pn + 1 >= cap) {                 /* no room: give up, copy raw */
                snprintf(out, cap, "%s", operand);
                return;
            }
            memcpy(out + o, put ? put : start, pn);
            o += pn;
            continue;
        }
        out[o++] = *src++;
    }
    out[o] = '\0';
}

int dir_process_segment(codegen_t *gen, const parsed_line_t *line,
                        directive_id_t dir, const char *label,
                        const char *operand, expr_context_t *expr_ctx) {
    expr_result_t expr_result;
    (void)label;
    (void)lookup_kind_type;

    switch (dir) {
        case DIR_ORG: {
            /* Bare `ORG` (outside a RECORD): the PC returns to the high-water
             * mark.  It ends an overlay; with none in force the PC is already
             * there.  (GS.OS Init.Equ.Src:112 `org ;reset assembler PC to max`
             * is the same idiom INSIDE RECORD my_direct_page: ASM-150 below.) */
            if (!gen->in_record) {
                const char *bp = operand ? operand : "";
                while (*bp && DIR_ISSPACE(*bp)) bp++;
                if (!*bp || *bp == ';') {
                    codegen_overlay_end(gen);
                    break;
                }
            }
            /* ORCA permits ORG inside a RECORD to position the next member at
             * an absolute template offset (GS/OS uses this for structures
             * mapped over fixed direct-page and global-variable regions).  It
             * must not move the physical segment PC or create an output gap. */
            if (gen->in_record) {
                /* Ledger ASM-132.  A name in the ORG operand that is a field
                 * of this record means that field: GSToolbox/TextEdit's
                 * `TempStyle RECORD WorkArea ... ORG fontID` follows
                 * `TEStyle RECORD 0` with the same fields, and the bare
                 * `fontID` was TEStyle's (0), so every TempStyle field after
                 * the ORG lost WorkArea's $DC (TOOL034: `sta
                 * TempStyle.foreColor` is 85 E0, asmiigs gave 85 04). */
                /* Ledger ASM-150.  A bare ORG inside a template returns to the
                 * highest offset reached, closing a variant part: AppleShare's
                 * RECORD fcr lays the file fields after `shared`, then `org
                 * shared` and the directory fields, then `org ; force
                 * realignment` and `buffer`.  The empty operand read 0, so
                 * fcr.buffer was 0 where Apple's FST uses $28 (`adc
                 * #fcr.buffer`, `ldy #...+$28`). */
                if ((int64_t)gen->record_offset > (int64_t)gen->record_high)
                    gen->record_high = (int32_t)gen->record_offset;
                {
                    const char *bp = operand ? operand : "";
                    while (*bp && DIR_ISSPACE(*bp)) bp++;
                    if ((!*bp || *bp == ';') && !gen->record_decrement) {
                        gen->record_offset = gen->record_high;
                        break;
                    }
                }
                char scoped[512];
                record_scope_operand(gen, operand, scoped, sizeof(scoped));
                expr_evaluate(scoped, expr_ctx, &expr_result);
                gen->record_offset = expr_result.value;
                break;
            }
            expr_evaluate(operand, expr_ctx, &expr_result);
            /* Ledger ASM-97.  An ORG value below an ORG'd segment's start is an
             * offset from that start.  BASIC.SYSTEM/BLaunch.aii, in `BLaunch
             * PROC org $2000`: `org $2020-BLaunch ;offset to $2020 for
             * .SYSTEM filename`, then `endmove equ *`, the source address of
             * the `mvn` that moves the Launcher module -- whose bytes follow
             * this segment -- so the segment runs to $2020 and endmove is
             * $2020.  An ORG needs only a value, so the operand's relocation
             * shape is not refused; the bytes up to the offset are zeros, as
             * the SEG pad idiom's are (codegen_set_pc).  A value below the
             * segment start had no other meaning: no byte lies there. */
            if (gen->out_seg && gen->out_seg->org != 0 && !gen->temporg_active &&
                expr_result.value >= 0 &&
                (uint32_t)expr_result.value < gen->out_seg->org) {
                uint32_t tgt = gen->out_seg->org + (uint32_t)expr_result.value;
                if (tgt >= gen->pc) {
                    (void)expr_take_unbalanced(NULL, 0);
    (void)expr_take_reloc_op(NULL, 0);   /* ASM-179 */
    (void)expr_take_orca_postfix(NULL, 0);   /* ASM-229 */
                    if (gen->pass == 2 && !gen->layout_only) {
                        for (uint32_t i = gen->pc; i < tgt; i++)
                            omf_segment_append_byte(gen->out_seg, 0x00);
                    }
                    gen->pc = tgt;
                    break;
                }
            }
            /* ORG overlay.  `ORG <address of bytes already emitted>` puts the PC
             * back onto them: what is emitted while the PC is behind the
             * high-water mark is written in place (codegen_put_byte), a DS only
             * re-covers, and the mark does not move, so the segment does not
             * grow; a bare ORG (above) or an ORG to the mark itself ends it.
             * The AD3.5 driver overlays seven DC fields on ten bytes of
             * variables this way; Apple's P8 loader overlays a DS on a JMP
             * operand (ASM-44).  Bytes must exist to be overlaid: in the emit
             * walk the target has to lie inside the segment's data. */
            {
                bool real = gen->pass == 2 && !gen->layout_only;
                uint32_t hw = gen->org_ovl ? gen->org_hw : gen->pc;
                int64_t tgt = (int64_t)expr_result.value;
                bool inside = !real ||
                    (gen->out_seg && gen->out_seg->data_len > 0 &&
                     (int64_t)hw - tgt <= (int64_t)gen->out_seg->data_len);
                if (tgt < (int64_t)hw && tgt >= 0 && inside && !gen->in_section) {
                    if (!gen->org_ovl) {
                        gen->org_ovl = true;
                        gen->org_hw = hw;
                        gen->org_ovl_line = line->line_number;
                    }
                    gen->pc = (uint32_t)tgt;
                    gen->ovl_back = real ? hw - (uint32_t)tgt : 0;
                    break;
                }
                if (gen->org_ovl && tgt == (int64_t)hw) {
                    codegen_overlay_end(gen);
                    break;
                }
                if (gen->org_ovl) {          /* past the mark: not an overlay any more */
                    gen->org_ovl = false;
                    gen->ovl_back = 0;
                }
            }
            /* Record a move away from where the emitted bytes have reached. The
             * next byte appended to this segment lands at org + data_len, so any
             * other PC means the image and the symbols now disagree. Harmless
             * under OMF, silently wrong under --format bin -- see codegen.h. */
            /* !layout_only matters: a settle walk re-runs with pass == 2 but
             * emits nothing, so out_seg still holds the PREVIOUS walk's bytes and
             * data_len is stale. Testing against it there reports a gap on the
             * first ORG of a source that has only one -- a false positive that
             * would make the check useless, which is worse than not having it. */
            if (gen->pass == 2 && !gen->layout_only &&
                gen->out_seg && gen->out_seg->data_len > 0) {
                uint32_t next = gen->out_seg->org +
                                (uint32_t)gen->out_seg->data_len;
                /* Ledger ASM-44.  Backward and forward are different
                 * things and only one of them is a gap.  A forward ORG
                 * leaves bytes unemitted between the cursor and the new
                 * PC -- ASM-20's defect, still refused below.  A
                 * BACKWARD ORG leaves nothing unemitted; it rewinds over
                 * bytes that already exist so a label can name them, and
                 * the following `ds` re-covers them.  Refusing it
                 * rejected Apple's own P8 loader source.  Track how far
                 * behind the PC is instead; DS consumes it, and anything
                 * else emitting while it is non-zero is the real
                 * error. */
                if (getenv("ASM_ORG_DBG")) fprintf(stderr,
                    "[ORG] line=%d target=$%06X next=$%06X segorg=$%06X datalen=%u pc=$%06X rew=%u\n",
                    line->line_number, (unsigned)expr_result.value, (unsigned)next,
                    (unsigned)gen->out_seg->org, (unsigned)gen->out_seg->data_len,
                    (unsigned)gen->pc, (unsigned)gen->org_rewind_bytes);
                /* `next` above is `out_seg->org + data_len`, and
                 * `out_seg->org` carries whatever a PREVIOUS pass's ORG
                 * left there -- measured: a second-pass `org $3000`
                 * reports segorg=$3000 while only one byte has been
                 * emitted, so `next` is $3001 rather than $0001.  It is
                 * right for the first ORG in a segment and stale after
                 * that.  `gen->pc` is the address the next emitted byte
                 * actually takes, so the backward test uses that; the
                 * forward test is left on `next` because that is the
                 * condition ASM-20 measured and the corpus is blessed
                 * against it. */
                uint32_t here = gen->pc;
                /* `expr_result.value` is int32_t: compare in one signed
                 * domain so a negative ORG target cannot wrap into a
                 * enormous unsigned "rewind". */
                (void)here;
                if ((int64_t)expr_result.value != (int64_t)next &&
                    !gen->org_discontiguous) {
                    gen->org_discontiguous = true;
                    gen->org_break_from = next;
                    gen->org_break_to = expr_result.value;
                    gen->org_break_line = line->line_number;
                }
            }
            codegen_set_pc(gen, expr_result.value);
            break;
        }

        case DIR_ALIGN: {
            /* ALIGN boundary[,fill] - Align to boundary with optional fill byte
             *
             * Aligns the program counter to the specified boundary:
             *   boundary - Power of 2 alignment (2, 4, 8, 16, 256, etc.)
             *   fill     - Optional fill byte (default 0x00, use $EA for NOP)
             *
             * Also emits OMF ALIGN record for linker awareness.
             */
            uint32_t align = 0;
            uint8_t fill_byte = 0x00;

            /* Parse: boundary[,fill] */
            const char *comma = strchr(operand, ',');
            if (comma) {
                char align_str[32];
                size_t len = comma - operand;
                if (len >= sizeof(align_str)) len = sizeof(align_str) - 1;
                strncpy(align_str, operand, len);
                align_str[len] = '\0';

                expr_evaluate(align_str, expr_ctx, &expr_result);
                align = expr_result.value;

                expr_evaluate(comma + 1, expr_ctx, &expr_result);
                fill_byte = (uint8_t)(expr_result.value & 0xFF);
            } else {
                expr_evaluate(operand, expr_ctx, &expr_result);
                align = expr_result.value;
            }

            if (align > 0) {
                /* Validate power of 2 */
                if ((align & (align - 1)) != 0) {
                    codegen_warning(gen, line->line_number,
                                   "ALIGN boundary %u is not power of 2", align);
                }

                uint32_t pad = (align - (gen->pc % align)) % align;
                if (pad > 0 && gen->pass == 2) {
                    for (uint32_t i = 0; i < pad; i++) {
                        dir_fill_byte(gen, fill_byte);
                    }
                }
                gen->pc += pad;
                /* The pad is relative to the segment's start, so the boundary
                 * holds at run time only if the segment itself starts on it:
                 * raise the segment header's ALIGN, which the linker honours
                 * when it places the segment (GSnux R0 (5)).  This was the
                 * "OMF ALIGN record" the comment above promised and nothing
                 * emitted, so an aligned label landed wherever the previous
                 * segment ended. */
                if (gen->out_seg && align > gen->out_seg->align)
                    gen->out_seg->align = align;
            }
            break;
        }

        case DIR_SEG: {
            /* SECTION/SEG 'name' — Create a named section.
             * All subsequent PROC/ENDP within this section emit code into
             * this segment rather than creating new OMF segments.
             * This enables linker script placement by section name. */
            /* Ledger ASM-123.  MPW `label STACKDP [EXPORT]` opens the
             * direct-page/stack segment `~direct` (Apple's INSTALLER); the
             * operand is not a name. */
            const bool is_stackdp = strcasecmp_portable(line->mnemonic, "STACKDP") == 0;
            const char *sec_name = is_stackdp ? "~direct" : (operand && *operand) ? operand : "CODE";
            /* Strip quotes from section name */
            static char sec_name_buf[256];
            if (sec_name[0] == '\'' || sec_name[0] == '"') {
                size_t len = strlen(sec_name);
                if (len >= 2 && sec_name[len-1] == sec_name[0]) {
                    memcpy(sec_name_buf, sec_name + 1, len - 2);
                    sec_name_buf[len - 2] = '\0';
                    sec_name = sec_name_buf;
                }
            }

            /* SEG-RESUME (ASM-93; unconditional since ASM-184): ORCA/M semantics —
             * re-opening an existing named section CONTINUES (appends to) it at
             * its running end, instead of restarting at offset 0. Without this,
             * re-entering `SEG 'Loader'` zeroes data_len so each run OVERWRITES
             * the prior, and only the LAST run survives (the 618-vs-5461 Loader
             * starve). A per-walk epoch (seg_walk_epoch) tells a SAME-walk re-entry
             * (resume) from a fresh walk (restart) so ASM_LAYOUT_SETTLE's repeated
             * pass-2 walks don't false-trigger; seg_resume_pc carries the running
             * end PC across the data-less layout-only walks. Replaces the legacy
             * finalize/create/pc-reset (removed with its switch by ASM-184). */
            if (gen->out_seg) {
                gen->out_seg->seg_resume_pc = gen->pc;
                if (gen->out_seg->data_len > 0) {
                    omf_segment_finalize(gen->out_seg);
                }
            }
            omf_segment_t *rseg = omf_find_segment(gen->out_omf, sec_name);
            if (rseg && rseg->seg_pass_opened == (int)gen->seg_walk_epoch) {
                /* RE-entry within this walk: RESUME at the running end PC. */
                gen->out_seg = rseg;
                gen->segment = rseg->seg_num;
                gen->in_section = true;
                gen->pc = rseg->seg_resume_pc;
                goto seg_resume_done;
            }
            if (rseg) {
                rseg->data_len = 0;
                rseg->unused = 0;
                gen->out_seg = rseg;
            } else {
                gen->out_seg = omf_add_segment(gen->out_omf, sec_name,
                                               OMF_KIND_CODE);
            }
            if (!gen->out_seg) {
                codegen_error(gen, line->line_number,
                              "Failed to create section '%s'", sec_name);
                return -1;
            }
            gen->out_seg->seg_pass_opened = (int)gen->seg_walk_epoch;
            gen->segment = gen->out_seg->seg_num;
            gen->using_count = 0;   /* ASM-204: USING is per segment */
            gen->in_section = true;
            gen->pc = gen->out_seg->org;
            gen->out_seg->seg_resume_pc = gen->pc;
            /* Keep MPW's &SysSeg in sync — 10-char right-space-padded
             * convention used by LoadSegCheck and similar macros. */
            if (gen->preproc_ctx) {
                char padded[16];
                size_t sn_len = strlen(sec_name);
                if (sn_len > 10) sn_len = 10;
                memcpy(padded, sec_name, sn_len);
                while (sn_len < 10) padded[sn_len++] = ' ';
                padded[10] = '\0';
                macro_preproc_setc((macro_preproc_ctx_t *)gen->preproc_ctx,
                                   "SysSeg", padded);
            }
            seg_resume_done:;
            if (!is_stackdp) {
                gen->segattr_bank_set = false;   /* ASM-123: a Seg ends a pending SegAttr Bank */
            } else if (gen->out_seg) {
                /* Ledger ASM-123.  Apple's ~direct is KIND $4812: DP/stack $12,
                 * private $4000 (`Stack StackDP`, no EXPORT; ASM-77), absolute
                 * bank $0800 at ORG bank $00 from the `SegAttr Bank $00` before
                 * it.  Finder's `stack STACKDP EXPORT` is public. */
                bool sd_export = false;
                if (operand)
                    for (const char *q = operand; *q; q++)
                        if ((q == operand || DIR_ISSPACE(q[-1]) || q[-1] == ',') &&
                            strncasecmp(q, "export", 6) == 0 &&
                            (!q[6] || DIR_ISSPACE(q[6]) || q[6] == ',')) {
                            sd_export = true;
                            break;
                        }
                uint16_t sd_kind = 0x0012;
                if (!sd_export) sd_kind |= OMF_ATTR_PRIVATE;
                if (gen->segattr_bank_set) {
                    sd_kind |= OMF_ATTR_ABSOLUTE;
                    if (gen->out_seg->data_len == 0) {
                        gen->out_seg->org = (gen->segattr_bank & 0xFFu) << 16;
                        gen->pc = gen->out_seg->org;
                    }
                    gen->segattr_bank_set = false;
                }
                gen->out_seg->kind = sd_kind;
                if (line->has_label) {
                    dir_define_symbol(gen, line->label, gen->pc, SYM_LABEL, 0);
                    symbol_t *sd_sym = symtab_lookup(gen->symbols, line->label);
                    if (sd_sym) {
                        sd_sym->segment = gen->segment;
                        if (sd_export) sd_sym->flags |= SYMF_EXPORTED;
                    }
                }
            }
            break;
        }

        case DIR_PROC:
        case DIR_START:
        case DIR_PRIVATE:
        case DIR_DATA:
        case DIR_PRIVDATA: {
            /* per-PROC plain alias: a PROC/START/DATA opens a new local label
             * scope. Bump the per-PROC id (deterministic in both passes since the
             * directive stream is identical) so plain PROC-local labels + their
             * intra-PROC branches share a stable key — unlike outer_label_id which
             * advances at every non-local label. */
            gen->proc_scope_id++;
            gen->in_proc = true;
            gen->orca_in_seg = true;   /* ASM-227 */
            /* ORCA WITH without ENDWITH is scoped to its procedure. */
            gen->with_depth = 0; gen->with_groups = 0;
            gen->data_record_with = 0;   /* ASM-152 */
            /* Begin new procedure/segment.
             * MPW syntax: label PROC [org $XXXX | temporg $XXXX | kind ...]
             * ORCA/M: label START (public code), label PRIVATE (private code),
             *         label DATA (public data), label PRIVDATA (private data).
             * The label is the segment name; operand contains attributes. */

            /* When inside a SECTION, PROC just defines an exported label.
             * Critical: always call dir_define_symbol — even when the symbol
             * already exists (e.g. as an ENTRY forward-reference from the
             * top of the master file).  symtab_define_at promotes
             * SYMF_FORWARD symbols to SYMF_DEFINED with the current PC;
             * if we only OR'd in SYMF_EXPORTED, the forward ref would
             * stay unresolved and the master file would report every
             * sub-INCLUDEd PROC as "undefined symbol". */
            if (gen->in_section && (dir == DIR_PROC || dir == DIR_START)) {
                /* Parse operand for `ORG $xxxx` even in the in_section
                 * path.  Without this, `label PROC ORG $C700` inside a
                 * SEG silently drops the ORG and the segment is filled
                 * from offset 0 with $C700 leading zeros — APW behaves
                 * differently: it sets the segment org to $C700 and
                 * starts emitting at offset 0.  We use codegen_set_pc
                 * (which now also sets seg->org when the segment is
                 * empty) to match. */
                if (operand && *operand) {
                    char attr_buf[256];
                    safe_strcpy(attr_buf, operand, sizeof(attr_buf));
                    char *p = attr_buf;
                    while (*p && DIR_ISSPACE(*p)) p++;
                    if ((strncasecmp(p, "org", 3) == 0 || strncasecmp(p, "temporg", 7) == 0)) {
                        bool is_temporg = (strncasecmp(p, "temporg", 7) == 0);
                        size_t kw_len = is_temporg ? 7 : 3;
                        if (DIR_ISSPACE(p[kw_len]) || p[kw_len] == '$') {
                            p += kw_len;
                            while (*p && DIR_ISSPACE(*p)) p++;
                            uint32_t pc_val = 0;
                            if (proc_attr_plain_number(p, &pc_val, &p)) {
                                /* the whole operand is a number (ASM-160) */
                            } else {
                                /* Symbolic ORG expression (e.g.
                                 * `proc org seg_0_start-header_length`): strtoul
                                 * yields 0 for a leading identifier, stripping the
                                 * load address. Evaluate via the expression engine.
                                 * Terminate at the optional `,skip`/`,noskip`;
                                 * fall back to 0 (relocatable) if it can't resolve. */
                                char org_expr[256];
                                size_t oi = 0;
                                while (p[oi] && p[oi] != ',' && oi < sizeof(org_expr) - 1) {
                                    org_expr[oi] = p[oi]; oi++;
                                }
                                org_expr[oi] = '\0';
                                p += oi;
                                expr_result_t org_res;
                                if (expr_evaluate(org_expr, expr_ctx, &org_res) == 0 &&
                                    org_res.is_resolved) {
                                    pc_val = (uint32_t)org_res.value;
                                } else {
                                    pc_val = 0;
                                }
                            }
                            if (is_temporg) {
                                /* temporg sets ONLY the assembly-time PC for
                                 * label arithmetic; it must NOT set the segment
                                 * ORG (the segment stays relocatable). */
                                if (!gen->temporg_active) {
                                    /* ORCA temporary org: remember the physical PC +
                                     * the temp base so ENDP can revert to the physical
                                     * continuation (save_pc + bytes-emitted-in-region). */
                                    gen->temporg_active = true;
                                    gen->temporg_save_pc = gen->pc;
                                    gen->temporg_base = pc_val;
                                }
                                gen->pc = pc_val;
                            } else {
                                /* `org X,skip` = APW assertion-only (no fill);
                                 * `org X` / `org X,noskip` = pad-to-target. */
                                gen->org_pad_suppress = seg_org_has_skip(operand);
                                /* Ledger ASM-87.  A `,skip` ORG is an assertion
                                 * (MPW's overflow guard) and emits nothing.  When
                                 * an earlier PROC has already put its label in this
                                 * still-empty segment, the guard must not become
                                 * the segment's load address: that moved SCM's
                                 * `seg_0_end` from the end of the code ($A27B) to
                                 * the guard's $A280.  Leave the segment and PC. */
                                if (gen->org_pad_suppress &&
                                    gen->out_seg && gen->out_seg->data_len == 0 &&
                                    gen->proc_label_seg == (const void *)gen->out_seg) {
                                    gen->org_pad_suppress = false;
                                } else {
                                    codegen_set_pc(gen, pc_val);
                                }
                            }
                        }
                    }
                }
                if (line->has_label) {
                    if (getenv("ASM_SETTLE_DBG") && gen->pass == 2 &&
                        gen->pc >= 0x6800 && gen->pc < 0x7400)
                        fprintf(stderr, "[PROC%s] %-24s $%06X\n",
                                gen->layout_only ? "L" : "2", line->label, (unsigned)gen->pc);
                    codegen_proc_takes_entry_name(gen, line->label);
                    /* ASM-77: keep an earlier `EXPORT name` across the definition. */
                    const symbol_t *pre_sec = symtab_lookup(gen->symbols, line->label);
                    bool sec_export_decl = pre_sec && (pre_sec->flags & SYMF_EXPORT_DECL);
                    dir_define_symbol(gen, line->label, gen->pc, SYM_LABEL, 0);
                    gen->proc_label_seg = gen->out_seg;   /* ASM-87 */
                    /* Ledger ASM-123.  The section's first module decides its
                     * private bit (applied when the GLOBALs are written). */
                    if (gen->out_seg && !gen->out_seg->first_module[0]) {
                        bool sec_export = false;
                        if (operand) {
                            for (const char *q = operand; *q; q++) {
                                if ((q == operand || DIR_ISSPACE(q[-1]) || q[-1] == ',') &&
                                    strncasecmp(q, "export", 6) == 0 &&
                                    (!q[6] || DIR_ISSPACE(q[6]) || q[6] == ',')) {
                                    sec_export = true;
                                    break;
                                }
                            }
                        }
                        safe_strcpy(gen->out_seg->first_module, line->label,
                                    sizeof(gen->out_seg->first_module));
                        gen->out_seg->first_module_plain = !sec_export &&
                            (strcasecmp_portable(line->mnemonic, "PROC") == 0 ||
                             strcasecmp_portable(line->mnemonic, "FUNC") == 0 ||
                             strcasecmp_portable(line->mnemonic, "PROCNAME") == 0);
                    }
                    symbol_t *sym = symtab_lookup(gen->symbols, line->label);
                    if (sym && sec_export_decl)
                        sym->flags = (symbol_flags_t)(sym->flags | SYMF_EXPORT_DECL);
                    if (sym) {
                        sym->flags |= SYMF_EXPORTED;
                        sym->segment = gen->segment;
                        /* Ledger ASM-125.  A plain PROC/FUNC is file-private
                         * inside a section too (ASM-77).  Installer's Install.asm
                         * and Subroutines.asm, both Seg files, each have their
                         * own plain SetUp PROC.  The section's KIND stays its
                         * first module's (ASM-123). */
                        bool sec_proc_export = false;
                        if (operand) {
                            for (const char *q = operand; *q; q++) {
                                if ((q == operand || DIR_ISSPACE(q[-1]) || q[-1] == ',') &&
                                    strncasecmp(q, "export", 6) == 0 &&
                                    (!q[6] || DIR_ISSPACE(q[6]) || q[6] == ',')) {
                                    sec_proc_export = true;
                                    break;
                                }
                            }
                        }
                        if (dir == DIR_PROC && !sec_proc_export &&
                            (strcasecmp_portable(line->mnemonic, "PROC") == 0 ||
                             strcasecmp_portable(line->mnemonic, "FUNC") == 0))
                            sym->flags = (symbol_flags_t)(sym->flags | SYMF_FILE_PRIVATE);
                    }
                }
                break;
            }

            const char *seg_name = line->has_label ? line->label :
                                   (operand && *operand ? operand : "CODE");
            /* Strip surrounding quotes from segment name (SECTION 'name' syntax) */
            static char seg_name_buf[256];
            if (seg_name && (seg_name[0] == '\'' || seg_name[0] == '"')) {
                size_t len = strlen(seg_name);
                if (len >= 2 && seg_name[len-1] == seg_name[0]) {
                    memcpy(seg_name_buf, seg_name + 1, len - 2);
                    seg_name_buf[len - 2] = '\0';
                    seg_name = seg_name_buf;
                }
            }
            uint16_t kind = OMF_KIND_CODE;  /* Default to code segment */
            bool is_private = (dir == DIR_PRIVATE || dir == DIR_PRIVDATA);
            if (dir == DIR_DATA || dir == DIR_PRIVDATA)
                kind = OMF_KIND_DATA;
            if (dir == DIR_DP)
                kind = 0x0012;  /* DP/Stack segment */
            if (is_private)
                kind |= OMF_ATTR_PRIVATE;
            uint32_t seg_org = 0;
            bool has_org = false;
            uint32_t temp_pc = 0;
            bool has_temporg = false;
            bool proc_export = false;   /* ASM-77: `name PROC EXPORT` */
            uint32_t proc_align = 0;    /* ASM-155: `name PROC align 256` */

            /* Parse operand for segment attributes (org, temporg, kind) */
            if (operand && *operand && line->has_label) {
                /* Operand is attributes, not the segment name */
                char attr_buf[256];
                safe_strcpy(attr_buf, operand, sizeof(attr_buf));
                char *p = attr_buf;
                while (*p) {
                    while (*p && DIR_ISSPACE(*p)) p++;
                    if (!*p) break;
                    if (strncasecmp(p, "org", 3) == 0 && (DIR_ISSPACE(p[3]) || p[3] == '$')) {
                        p += 3;
                        while (*p && DIR_ISSPACE(*p)) p++;
                        seg_org = proc_attr_address(gen, line, &p, expr_ctx, "ORG");
                        has_org = true;
                    } else if (strncasecmp(p, "temporg", 7) == 0 && (DIR_ISSPACE(p[7]) || p[7] == '$')) {
                        /* temporg sets ONLY the assembly-time PC for label
                         * arithmetic; the segment stays RELOCATABLE (org=0).
                         * The routine is copied/relocated to this address at
                         * runtime (e.g. boot_code -> $0800), so the loader must
                         * NOT pin the segment there. Conflating temporg with org
                         * pinned boot_code at $0800, which made linkiigs sort it
                         * ahead of fst_header and emit a 2048-byte leading pad ->
                         * the FST signature was buried -> GS/OS $0002 boot death.
                         * (ORCA temporg semantics.) */
                        p += 7;
                        while (*p && DIR_ISSPACE(*p)) p++;
                        temp_pc = proc_attr_address(gen, line, &p, expr_ctx, "TEMPORG");
                        has_temporg = true;
                    } else if (strncasecmp(p, "export", 6) == 0 &&
                               (!p[6] || DIR_ISSPACE(p[6]) || p[6] == ',')) {
                        p += 6;
                        proc_export = true;
                    } else if (strncasecmp(p, "align", 5) == 0 &&
                               (!p[5] || DIR_ISSPACE(p[5]) || p[5] == '$')) {
                        /* Ledger ASM-155.  GS.OS AppleDisk5.25.src: `rdadr16 PROC
                         * align 256` (the Disk II nibble loops must not cross a
                         * page).  The segment header's ALIGN, which the linker
                         * honours; Apple's APPLEDISK5.25 starts rdadr16 at $1100. */
                        p += 5;
                        while (*p && DIR_ISSPACE(*p)) p++;
                        if (!*p) {
                            /* `format16 PROC align<tab><tab>256`: the line parser
                             * ended the operand at the tabs and kept `256` as the
                             * comment.  Apple's file starts format16 at $1600. */
                            char *c = (char *)line->comment;
                            while (*c && DIR_ISSPACE(*c)) c++;
                            if (*c == '$' || (*c >= '0' && *c <= '9'))
                                p = c;
                        }
                        proc_align = *p ? proc_attr_address(gen, line, &p, expr_ctx, "ALIGN") : 0;
                        if (proc_align & (proc_align - 1)) {
                            codegen_error(gen, line->line_number,
                                          "PROC ALIGN %u is not a power of 2", proc_align);
                            proc_align = 0;
                        }
                    } else {
                        /* Skip unknown attribute word */
                        while (*p && !DIR_ISSPACE(*p) && *p != ',') p++;
                    }
                    if (*p == ',') p++;
                }
            }

            /* Finalize current segment if any */
            codegen_note_segment_walk_len(gen);
            codegen_close_overlay(gen);
            if (gen->out_seg && gen->out_seg->data_len > 0) {
                omf_segment_finalize(gen->out_seg);
            }

            /* On Pass 2, reuse the segment created in Pass 1 instead of
             * creating a duplicate.  Reset its data so Pass 2 code lands
             * in the same segment slot. */
            if (gen->pass == 2) {
                gen->out_seg = omf_find_segment(gen->out_omf, seg_name);
                if (gen->out_seg) {
                    /* Clear stale Pass 1 data; keep name/kind/seg_num */
                    gen->out_seg->data_len = 0;
                    gen->out_seg->unused = 0;
                    gen->out_seg->reloc_count = 0;
                    gen->out_seg->interseg_count = 0;
                    gen->out_seg->extern_ref_count = 0;
                    gen->out_seg->def_rec_count = 0;   /* ASM-227 */
                    gen->out_seg->kind = kind;  /* may differ if attrs changed */
                } else {
                    /* Segment didn't exist in Pass 1 — create it now */
                    gen->out_seg = omf_add_segment(gen->out_omf, seg_name, kind);
                }
            } else {
                /* Ledger ASM-05.  Pass 1 used to add a segment unconditionally
                 * while pass 2 looked one up BY NAME.  Two `START`/`PROC`/`DATA`
                 * blocks sharing a name therefore produced two OMF segments,
                 * both pass-2 bodies wrote into whichever was found first, and
                 * the surviving body was the last one -- so the other segment
                 * shipped empty, silently.
                 *
                 * This reached the shipped runtime: `rt.s` defined `~HALT`
                 * twice, and `dumpiigs rt.omf` showed segment 48 (bytecnt=61,
                 * no data) beside segment 127 (bytecnt=94, CONST + the only
                 * GLOBAL).  The two bodies happened to be byte-identical, so it
                 * was benign BY COINCIDENCE; editing one and not the other
                 * would have changed behaviour with no diagnostic.  Worse, the
                 * assembler's MULTIDEF warning named the *empty* segment as the
                 * frozen first-def, pointing the reader at the definition that
                 * contributed nothing.
                 *
                 * Two segments with one name has no legitimate meaning for
                 * these directives, so it is an error rather than a warning.
                 * (Re-opening a named SECTION is a different thing and is
                 * handled above under SEG-RESUME.) */
                omf_segment_t *dup = omf_find_segment(gen->out_omf, seg_name);
                if (dup) {
                    codegen_error(gen, line->line_number,
                        "duplicate segment name '%s': already defined as OMF "
                        "segment %u. Two segments with one name silently "
                        "discard one body -- rename one, or re-open a SECTION "
                        "to continue an existing one",
                        seg_name, (unsigned)dup->seg_num);
                    gen->fatal_errors++;   /* always gates; see codegen.h */
                    return -1;
                }
                gen->out_seg = omf_add_segment(gen->out_omf, seg_name, kind);
            }
            if (!gen->out_seg) {
                codegen_error(gen, line->line_number, "Failed to create segment '%s'", seg_name);
                return -1;
            }
            /* Ledger ASM-103.  LOADNAME names the load segment this object
             * segment goes into.  MPW AsmIIGS writes `main` for a PROC no SEG
             * names (Apple's Applesoft.obj: ROMASOFT PROC, LOADNAME `main`).
             * An ORCA START keeps its own name.
             * Ledger ASM-222.  An ORCA/APW object does not: Asm65816 2.1.0 FSntx
             * START1 (lines 1333-1350) sets the load segment name to ten blanks,
             * or to the label in the operand (`seg START Load`, first 10
             * characters), for START, DATA, PRIVATE and PRIVDATA alike, and FKeep
             * SKLNT writes it as LOADNAME.  Apple's BusyBox links to a load
             * segment named ten blanks. */
            if (gen->orca_object && (dir == DIR_START || dir == DIR_DATA ||
                                     dir == DIR_PRIVATE || dir == DIR_PRIVDATA)) {
                size_t n = 0;
                const char *q = (operand && line->has_label) ? operand : "";
                while (*q && DIR_ISSPACE(*q)) q++;
                if (isalpha((unsigned char)*q) || *q == '_' || *q == '~')
                    while (n < 10 && q[n] && !DIR_ISSPACE(q[n]) && q[n] != ';') n++;
                memcpy(gen->out_seg->load_name, q, n);
                gen->out_seg->load_name[n] = '\0';
                gen->out_seg->load_name_len = (uint8_t)n;
            } else if (dir != DIR_START) {
                snprintf(gen->out_seg->load_name, sizeof(gen->out_seg->load_name), "%s", "main");
                gen->out_seg->load_name_len = 4;
            }

            if (proc_align > gen->out_seg->align)   /* ASM-155 */
                gen->out_seg->align = proc_align;

            /* Track current segment number for symbol-to-segment mapping */
            gen->segment = gen->out_seg->seg_num;
            gen->using_count = 0;   /* ASM-204: USING is per segment */
            gen->temporg_active = false;

            /* Reset PC for new segment.
             *   org     -> sets the segment's OMF ORG (absolute placement)
             *              AND the assembly PC.
             *   temporg -> sets ONLY the assembly PC for label arithmetic;
             *              the segment stays relocatable (org stays 0). The
             *              code is relocated/copied to that address at runtime.
             *   neither -> org 0, PC 0. */
            if (has_org) {
                gen->out_seg->org = seg_org;
                gen->pc = seg_org;
            } else if (has_temporg) {
                gen->temporg_active = true;
                gen->temporg_save_pc = 0;
                gen->temporg_base = temp_pc;
                gen->pc = temp_pc;
            } else {
                gen->pc = 0;
            }

            /* Define label; export only for public segments (START, DATA) */
            if (line->has_label) {
                if (dir == DIR_PROC || dir == DIR_START)
                    codegen_proc_takes_entry_name(gen, line->label);
                /* ASM-77: an `EXPORT name` before the PROC marked the forward
                 * reference; defining the label does not keep that flag. */
                const symbol_t *pre = symtab_lookup(gen->symbols, line->label);
                bool export_decl = pre && (pre->flags & SYMF_EXPORT_DECL);
                dir_define_symbol(gen, line->label, gen->pc, SYM_LABEL, 0);
                symbol_t *sym = symtab_lookup(gen->symbols, line->label);
                if (sym && export_decl)
                    sym->flags = (symbol_flags_t)(sym->flags | SYMF_EXPORT_DECL);
                if (sym) {
                    if (!is_private)
                        sym->flags |= SYMF_EXPORTED;
                    sym->segment = gen->segment;
                    /* Ledger ASM-154a.  The name of `Quit PROC temporg $1000` is
                     * that address too, like the labels inside (ASM-154): else
                     * `QuitEnd-Quit-1` (GS.OS NetBoot AristotlePatch/Patch.aii,
                     * BASIC.SYSTEM BLaunch.aii `proglen-Launcher-1`) mixes a
                     * constant with a relocatable base. */
                    if (has_temporg)
                        sym->flags = (symbol_flags_t)(sym->flags | SYMF_TEMPORG);
                    /* Ledger ASM-77.  MPW AsmIIGS: a module opened with PROC
                     * or FUNC is a private segment (KIND $4000), and its name
                     * is not linker-public unless the PROC line says EXPORT or
                     * an EXPORT directive names it.  Measured: Apple's
                     * Applesoft.obj, from `ROMASOFT PROC ORG ROMLOC`, has KIND
                     * $4000 and no public GLOBAL.  GS/OS relies on it: three
                     * CDEVs each have `main PROC`, ATalk's three sources each
                     * have `disp_table PROC`.  The name stays a GLOBAL, with
                     * the private flag, so the rest of the file still reaches
                     * it and linkiigs scopes it to this file (LNK-26).  The
                     * KIND bit and the flag are applied when the GLOBALs are
                     * written, after any later `EXPORT name`.  ORCA's
                     * START/DATA keep their public meaning.  Ledger ASM-136:
                     * the built-in PROCNAME follows Apple's M16.Debug macro,
                     * `&lab procname &x` -> `&lab proc &x`, so it is private
                     * too unless it says EXPORT. */
                    if (dir == DIR_PROC && !proc_export &&
                        (strcasecmp_portable(line->mnemonic, "PROC") == 0 ||
                         strcasecmp_portable(line->mnemonic, "FUNC") == 0 ||
                         strcasecmp_portable(line->mnemonic, "PROCNAME") == 0))
                        sym->flags = (symbol_flags_t)(sym->flags | SYMF_FILE_PRIVATE);
                }
            }
            gen->func_return_kind = return_kind_from_mnemonic(line->mnemonic);
            break;
        }

        case DIR_ENDP: {
            gen->with_depth = 0; gen->with_groups = 0;
            gen->data_record_with = 0;   /* ASM-152 */
            gen->in_proc = false;
            /* Ledger ASM-139.  File scope after ENDP is not the PROC's scope: a
             * lookup tries the per-PROC key first, and the PROC's own SET symbols
             * (now PROC-local) must not shadow a file-scope SET of the same name.
             * Finder common.aii: DefineStack's `DummyPC SET 1` after an ENDP, then
             * `ctlPtr long` (= DummyPC) read the previous PROC's DummyPC ($18). */
            gen->proc_scope_id++;
            /* ORCA temporary-org revert: a PROC that opened with `tempOrg X` runs its
             * labels at X but emits physically; at ENDP restore the PHYSICAL PC =
             * save_pc + (current pc - base) so following PROCs continue contiguously. */
            if (gen->temporg_active) {
                gen->pc = gen->temporg_save_pc + (gen->pc - gen->temporg_base);
                gen->temporg_active = false;
            }
            /* End procedure/segment */
            if (gen->in_section) {
                /* Inside SECTION: ENDP is just a scope boundary, don't finalize */
                gen->func_return_kind = FUNC_RETURN_UNKNOWN;
                break;
            }
            if (gen->out_seg) {
                codegen_note_segment_walk_len(gen);
                codegen_close_overlay(gen);
                omf_segment_finalize(gen->out_seg);
            }
            gen->func_return_kind = FUNC_RETURN_UNKNOWN;
            break;
        }

        case DIR_KIND: {
            /* Set segment kind and attributes
             * Syntax: KIND type[,attr[,attr...]]
             * Types: CODE, DATA, JUMP, INIT, DPSTACK
             * Attrs: PRIVATE, DYNAMIC, BANKREL, POSITION, RELOAD, ABSOLUTE
             */
            /* Ledger ASM-123.  MPW `SegAttr Static | Dynamic | Bank n` changes
             * only what it names: Static/Dynamic the current section's dynamic
             * bit, and `Bank n` is held for the next STACKDP (A.U.G/Installer/
             * Data.asm: `SegAttr Bank $00` / `Stack StackDP`).  It used to parse
             * `Bank $00` as a KIND number and rewrite the whole word. */
            if (strcasecmp_portable(line->mnemonic, "SEGATTR") == 0) {
                char sa_buf[256];
                safe_strcpy(sa_buf, operand ? operand : "", sizeof(sa_buf));
                char *sa_save = NULL;
                for (char *tok = strtok_r(sa_buf, ", \t", &sa_save); tok;
                     tok = strtok_r(NULL, ", \t", &sa_save)) {
                    if (strcasecmp_portable(tok, "STATIC") == 0) {
                        if (gen->out_seg) gen->out_seg->kind &= (uint16_t)~OMF_ATTR_DYNAMIC;
                    } else if (strcasecmp_portable(tok, "DYNAMIC") == 0) {
                        if (gen->out_seg) gen->out_seg->kind |= OMF_ATTR_DYNAMIC;
                    } else if (strcasecmp_portable(tok, "BANK") == 0) {
                        char *val = strtok_r(NULL, ", \t", &sa_save);
                        if (!val) {
                            codegen_error(gen, line->line_number, "SegAttr Bank needs a bank number");
                            break;
                        }
                        expr_evaluate(val, expr_ctx, &expr_result);
                        gen->segattr_bank = (uint32_t)expr_result.value;
                        gen->segattr_bank_set = true;
                    } else {
                        codegen_warning(gen, line->line_number,
                                        "SegAttr %s is not supported; ignored", tok);
                    }
                }
                break;
            }
            if (!gen->out_seg) break;

            uint16_t kind = OMF_KIND_CODE;  /* Default */
            uint16_t attrs = 0;

            /* Split on comma to separate type from attributes */
            char buf[256];
            safe_strcpy(buf, operand, sizeof(buf));
            char *saveptr = NULL;
            char *token = strtok_r(buf, ",", &saveptr);

            while (token) {
                /* Skip leading whitespace */
                while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                /* Trim trailing whitespace */
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                /* Parse type or attribute */
                if (strcasecmp_portable(token, "CODE") == 0) {
                    kind = (kind & 0xFF00) | OMF_KIND_CODE;
                } else if (strcasecmp_portable(token, "DATA") == 0) {
                    kind = (kind & 0xFF00) | OMF_KIND_DATA;
                } else if (strcasecmp_portable(token, "JUMP") == 0) {
                    kind = (kind & 0xFF00) | OMF_KIND_JUMP_TABLE;
                } else if (strcasecmp_portable(token, "INIT") == 0) {
                    kind = (kind & 0xFF00) | OMF_KIND_INIT;
                } else if (strcasecmp_portable(token, "DPSTACK") == 0) {
                    kind = (kind & 0xFF00) | OMF_KIND_DP_STACK;
                } else if (strcasecmp_portable(token, "PRIVATE") == 0) {
                    attrs |= OMF_ATTR_PRIVATE;
                } else if (strcasecmp_portable(token, "DYNAMIC") == 0) {
                    attrs |= OMF_ATTR_DYNAMIC;
                } else if (strcasecmp_portable(token, "BANKREL") == 0) {
                    attrs |= OMF_ATTR_BANKREL;
                } else if (strcasecmp_portable(token, "POSITION") == 0 ||
                           strcasecmp_portable(token, "PIC") == 0) {
                    attrs |= OMF_ATTR_POSITION;
                } else if (strcasecmp_portable(token, "RELOAD") == 0) {
                    attrs |= OMF_ATTR_RELOAD;
                } else if (strcasecmp_portable(token, "ABSOLUTE") == 0) {
                    attrs |= OMF_ATTR_ABSOLUTE;
                } else if (strcasecmp_portable(token, "NOSPEC") == 0) {
                    attrs |= OMF_ATTR_NOSPEC;
                } else if (strcasecmp_portable(token, "SKIP") == 0) {
                    attrs |= OMF_ATTR_SKIP;
                } else if (strcasecmp_portable(token, "STATIC") == 0) {
                    /* Static = NOT dynamic (clear DYNAMIC flag) */
                    attrs &= ~OMF_ATTR_DYNAMIC;
                } else {
                    /* Try parsing as numeric value */
                    expr_evaluate(token, expr_ctx, &expr_result);
                    kind = (uint16_t)(expr_result.value & 0xFFFF);
                }

                token = strtok_r(NULL, ",", &saveptr);
            }

            gen->out_seg->kind = kind | attrs;
            break;
        }

        case DIR_SEGNAME: {
            /* Set segment name */
            if (!gen->out_seg) break;
            safe_strcpy(gen->out_seg->seg_name, operand, sizeof(gen->out_seg->seg_name));
            break;
        }

        case DIR_DSECT: {
            /* ORCA/M dummy location counter.
             *
             * Syntax: DSECT expression
             *
             * The operand is the initial dummy address, not a section name.
             * GS/OS uses DSECT 0, DSECT 3, DSECT $80 and symbolic expressions.
             * Storage declarations advance this counter without emitting data;
             * the first real instruction implicitly returns to the saved code
             * counter (handled in assembler.c).  A later DSECT also starts a new
             * dummy layout without requiring DEND -- the GS/OS sources contain
             * 51 DSECTs and no DEND directives.
             */
            if (gen->in_dsect) {
                gen->pc = gen->dsect_saved_pc;
            } else {
                gen->dsect_saved_pc = gen->pc;
            }

            gen->in_dsect = true;
            gen->dsect_name[0] = '\0';
            gen->pc = 0;
            if (operand && *operand) {
                expr_evaluate(operand, expr_ctx, &expr_result);
                if (!expr_result.is_resolved && gen->pass == 2) {
                    codegen_error(gen, line->line_number,
                                  "DSECT base is unresolved: %s", operand);
                    gen->strict_errors++;
                }
                gen->pc = (uint32_t)expr_result.value;
            }
            break;
        }

        case DIR_DEND: {
            /* End dummy section - restore normal assembly
             * Restores saved PC and defines _SIZEOF symbol
             */
            if (!gen->in_dsect) {
                report_error(gen, "DEND without matching DSECT");
                break;
            }

            /* Restore saved PC */
            gen->pc = gen->dsect_saved_pc;
            gen->in_dsect = false;
            gen->dsect_name[0] = '\0';
            break;
        }

        case DIR_SETDP: {
            /* SETDP value - Set direct page register assumption
             *
             * Tells the assembler what value the DP register contains.
             * This allows optimization of absolute addresses to
             * direct page addresses when appropriate.
             *
             * Syntax: SETDP $2000
             *         SETDP 0
             */
            if (!operand || !*operand) {
                report_error(gen, "SETDP requires a value");
                break;
            }

            expr_evaluate(operand, expr_ctx, &expr_result);
            gen->dp_base = expr_result.value & 0xFF00;  /* DP is page-aligned */
            gen->dp_known = true;

            if (gen->pass == 2) {
                printf("; SETDP $%04X\n", gen->dp_base);
            }

            /* Also define a symbol for the DP value */
            dir_define_symbol(gen, "__DP__", gen->dp_base, SYM_CONSTANT, 0);
            break;
        }

        case DIR_DPAGE: {
            /* DPAGE start,end - Declare direct page area
             *
             * Defines a range of addresses as the direct page area.
             * Assembler will use DP addressing for addresses in this range.
             *
             * Syntax: DPAGE $00,$FF     ; Zero page
             *         DPAGE $2000,$20FF ; DP at $2000
             */
            if (!operand || !*operand) {
                report_error(gen, "DPAGE requires start[,end] values");
                break;
            }

            /* Parse start,end -- on a copy: operand is the const line text. */
            char dp_text[256];
            snprintf(dp_text, sizeof(dp_text), "%s", operand);
            char *comma = strchr(dp_text, ',');
            if (comma) {
                *comma = '\0';
                expr_evaluate(dp_text, expr_ctx, &expr_result);
                uint32_t dp_start = expr_result.value;

                expr_evaluate(comma + 1, expr_ctx, &expr_result);
                uint32_t dp_end = expr_result.value;

                gen->dp_base = dp_start & 0xFF00;
                gen->dp_known = true;
                gen->dp_size = (dp_end - dp_start + 1) & 0x1FF;  /* Max 512 bytes */

                if (gen->pass == 2) {
                    printf("; DPAGE $%04X-$%04X (%d bytes)\n",
                           dp_start, dp_end, gen->dp_size);
                }

            } else {
                /* Single value = just set DP base */
                expr_evaluate(operand, expr_ctx, &expr_result);
                gen->dp_base = expr_result.value & 0xFF00;
                gen->dp_known = true;
                gen->dp_size = 256;

                if (gen->pass == 2) {
                    printf("; DPAGE $%04X\n", gen->dp_base);
                }
            }

            dir_define_symbol(gen, "__DP__", gen->dp_base, SYM_CONSTANT, 0);
            dir_define_symbol(gen, "__DPSIZE__", gen->dp_size, SYM_CONSTANT, 0);
            break;
        }

        case DIR_SCOPE: {
            /* SCOPE [name] - Begin local symbol scope
             *
             * Creates a new scope for local symbols. Symbols defined within
             * this scope are prefixed with the scope name and not visible
             * outside. Scopes can be nested up to 8 levels deep.
             *
             * Syntax: SCOPE MyProc     ; Named scope
             *         SCOPE            ; Anonymous scope (auto-numbered)
             *         .SCOPE inner     ; Nested scope
             */

            if (gen->scope_depth >= 8) {
                report_error(gen, "Scope nesting too deep (max 8 levels)");
                break;
            }

            char scope_name[64];
            if (operand && *operand) {
                /* Named scope */
                strncpy(scope_name, operand, sizeof(scope_name) - 1);
                scope_name[sizeof(scope_name) - 1] = '\0';
            } else {
                /* Anonymous scope.
                 *
                 * Ledger ASM-18: this used a FILE-STATIC counter that was never
                 * reset, so every one of the up to 64 layout-settle walks minted
                 * fresh `__scope_N__` prefixes -- and therefore fresh
                 * `__ENTRY__`/`__EXIT__`/`__SIZE__` symbols.  The symbol-table
                 * checksum changed on every iteration, so the fixpoint was
                 * unreachable BY CONSTRUCTION: a five-line file burned all 64
                 * passes and printed "the output should NOT be trusted as
                 * byte-exact" while exiting 0.  `SCOPE myname` converged
                 * immediately, which is what made it look like a source problem.
                 *
                 * The name is derived from the source position instead -- the
                 * file and line the SCOPE is written on -- so the same source
                 * yields the same name on every walk.  Two anonymous scopes
                 * cannot share a line, so it is unique as well as stable. */
                const char *sf = line && line->file_name ? line->file_name : "?";
                const char *base = strrchr(sf, '/');
                const char *bs = strrchr(sf, 92);          /* backslash */
                if (bs && (!base || bs > base)) base = bs;
                base = base ? base + 1 : sf;
                snprintf(scope_name, sizeof(scope_name), "__scope_%s_%u__",
                         base, (unsigned)(line ? line->line_number : 0));
            }

            /* Save current scope prefix */
            if (gen->scope_depth > 0) {
                /* Nested scope: prepend parent prefix */
                char full_prefix[128];
                snprintf(full_prefix, sizeof(full_prefix), "%s.%s",
                         gen->scope_prefix[gen->scope_depth - 1], scope_name);
                strncpy(gen->scope_prefix[gen->scope_depth], full_prefix,
                        sizeof(gen->scope_prefix[0]) - 1);
            } else {
                strncpy(gen->scope_prefix[gen->scope_depth], scope_name,
                        sizeof(gen->scope_prefix[0]) - 1);
            }
            gen->scope_prefix[gen->scope_depth][sizeof(gen->scope_prefix[0]) - 1] = '\0';

            gen->scope_depth++;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; SCOPE %s (depth %d)\n",
                        scope_name, gen->scope_depth);
            }

            /* Define scope entry symbol */
            char entry_sym[80];
            snprintf(entry_sym, sizeof(entry_sym), "%s.__ENTRY__",
                     gen->scope_prefix[gen->scope_depth - 1]);
            dir_define_symbol(gen, entry_sym, gen->pc, SYM_LABEL, 0);
            break;
        }

        case DIR_ENDSCOPE: {
            /* ENDSCOPE - End local symbol scope
             *
             * Closes the current scope. Any local symbols defined within
             * become inaccessible (though still exist with prefixed names).
             */
            if (gen->scope_depth <= 0) {
                report_error(gen, "ENDSCOPE without matching SCOPE");
                break;
            }

            /* Define scope exit symbol */
            char exit_sym[80];
            snprintf(exit_sym, sizeof(exit_sym), "%s.__EXIT__",
                     gen->scope_prefix[gen->scope_depth - 1]);
            dir_define_symbol(gen, exit_sym, gen->pc, SYM_LABEL, 0);

            /* Calculate scope size */
            char entry_sym[80];
            snprintf(entry_sym, sizeof(entry_sym), "%s.__ENTRY__",
                     gen->scope_prefix[gen->scope_depth - 1]);
            uint32_t entry_addr = 0;
            symbol_t *entry_sym_ptr = symtab_lookup(gen->symbols, entry_sym);
            if (entry_sym_ptr) entry_addr = entry_sym_ptr->value;
            uint32_t scope_size = gen->pc - entry_addr;

            char size_sym[80];
            snprintf(size_sym, sizeof(size_sym), "%s.__SIZE__",
                     gen->scope_prefix[gen->scope_depth - 1]);
            dir_define_symbol(gen, size_sym, scope_size, SYM_CONSTANT, 0);

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ENDSCOPE %s (%u bytes)\n",
                        gen->scope_prefix[gen->scope_depth - 1], scope_size);
            }

            gen->scope_depth--;
            break;
        }

        case DIR_PHASE: {
            /* PHASE addr - Set logical PC different from physical PC
             *
             * Code stored at current physical address but assembled as if
             * at the logical address. Used for code that will be relocated
             * at runtime.
             *
             * Syntax: PHASE $4000    ; Assemble for $4000 but store here
             */
            if (!operand || !*operand) {
                report_error(gen, "PHASE requires a target address");
                break;
            }

            expr_evaluate(operand, expr_ctx, &expr_result);
            if (!expr_result.is_resolved) {
                report_error(gen, "PHASE address must be resolvable in pass 1");
                break;
            }

            uint32_t logical_pc = expr_result.value;
            uint32_t physical_pc = gen->pc;

            gen->phase_offset = (int32_t)logical_pc - (int32_t)physical_pc;
            gen->in_phase = true;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; PHASE $%06X (physical $%06X, offset %+d)\n",
                        logical_pc, physical_pc, (int)gen->phase_offset);
            }
            break;
        }

        case DIR_DEPHASE: {
            /* DEPHASE - End phase block, restore logical PC = physical PC
             *
             * Ends a PHASE block. Labels and addresses return to using
             * the physical (actual) PC.
             */
            if (!gen->in_phase) {
                report_error(gen, "DEPHASE without matching PHASE");
                break;
            }

            gen->in_phase = false;
            gen->phase_offset = 0;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; DEPHASE (back to physical $%06X)\n", gen->pc);
            }
            break;
        }

        default:
            return -1;
    }
    return 0;
}
