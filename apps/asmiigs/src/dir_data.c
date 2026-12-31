/**
 * @file dir_data.c
 * @brief Data-definition directive handlers (DC, DB, DW, DS, HEX, STR, etc.)
 */

#include "directives_internal.h"
#include "asm_charclass.h"
#include "symscope.h"

/* RECORD templates are legal inside ORCA procedures, and short template names
 * such as `pb` are routinely reused by later procedures.  Preserve a first
 * bare spelling for file-scope compatibility, but make the per-PROC key the
 * authoritative definition consumed by the normal expression resolver. */
/* Ledger ASM-09: see record_member_flags() in dir_structure.c. A template
 * member is an assembly-time offset, not a linkable global. */
static symbol_t *define_record_member(codegen_t *gen,
                                      const parsed_line_t *line,
                                      const char *name, uint32_t value) {
    symbol_flags_t flags = asmdir_record_member_flags();
    if (gen->in_proc && gen->segment > 0 && gen->symscope) {
        char key[224];
        const char *scoped = symscope_make_key(
            (symscope_t *)gen->symscope, name, SYMSCOPE_OUTER,
            (uint16_t)gen->segment, gen->proc_scope_id, key, sizeof(key));
        symtab_define_at(gen->symbols, scoped, value, SYM_EQUATE, flags,
                         line ? line->file_name : NULL,
                         line ? (uint32_t)line->line_number : 0);

        symbol_t *bare = symtab_lookup(gen->symbols, name);
        bool same_site = bare && line && bare->file && line->file_name &&
            strcmp(bare->file, line->file_name) == 0 &&
            bare->line == (uint32_t)line->line_number;
        if (bare && !(bare->flags & SYMF_FORWARD) && !same_site)
            return bare;
    }
    return symtab_define_at(gen->symbols, name, value, SYM_EQUATE, flags,
                            line ? line->file_name : NULL,
                            line ? (uint32_t)line->line_number : 0);
}

static void define_record_bare_member(codegen_t *gen,
                                      const parsed_line_t *line,
                                      const char *name, uint32_t value) {
    if (!gen || !line || !name || !*name) return;
    symbol_flags_t flags = SYMF_ABSOLUTE | SYMF_WEAK;
    /* Ledger ASM-141.  A bare field name is a convenience, never a real
     * definition: when the name already has one (Finder icons2.aii's
     * FinderInfo.windView vs windowBlk.equ `windView equ windID+2`), the
     * per-PROC key must not shadow it -- Apple's FINDER reads the equate. */
    symbol_t *real = symtab_lookup(gen->symbols, name);
    bool real_def = real && !(real->flags & (SYMF_FORWARD | SYMF_WEAK)) &&
        !(real->file && line->file_name && strcmp(real->file, line->file_name) == 0 &&
          real->line == (uint32_t)line->line_number);
    if (real_def) return;
    if (gen->in_proc && gen->segment > 0 && gen->symscope) {
        char key[160];
        const char *scoped = symscope_make_key(
            (symscope_t *)gen->symscope, name, SYMSCOPE_OUTER,
            (uint16_t)gen->segment, gen->proc_scope_id, key, sizeof(key));
        symtab_define_at(gen->symbols, scoped, value, SYM_EQUATE, flags,
                         line->file_name, (uint32_t)line->line_number);
    }
    symbol_t *bare = symtab_lookup(gen->symbols, name);
    bool same_site = bare && bare->file && line->file_name &&
        strcmp(bare->file, line->file_name) == 0 &&
        bare->line == (uint32_t)line->line_number;
    if (!bare || (bare->flags & SYMF_FORWARD) || same_site)
        symtab_define_at(gen->symbols, name, value, SYM_EQUATE, flags,
                         line->file_name, (uint32_t)line->line_number);
}
#include <stdlib.h>   /* getenv */

/* Ledger ASM-68.  In a data item a leading `<` or `>` applies to the whole
 * expression, as ORCA/M's DC does (FSntx.asm SDCI4, LBSH 0/8): `>E` is E>>8
 * and `<E` is E.  The evaluator reads them as byte selects -- `dc.w >L` was
 * the middle byte of L's offset, `dc.w <L+2` its low byte, neither with a
 * record.  Only a relocatable or imported result is re-read; a constant
 * keeps the byte select it has always had. */
/* True when txt uses an explicit bit/window selector (ORCA pipe shift,
 * leading '<'/'>', or '>>') rather than an accidental out-of-range integer. */
static bool dd_is_shifted_select(const char *txt) {
    if (!txt) return false;
    while (*txt == ' ' || *txt == '\t') txt++;
    if ((txt[0] == '<' || txt[0] == '>') && txt[1] != txt[0] && txt[1] != '=') return true;
    bool in_quote = false;
    char q = 0;
    for (const char *p = txt; *p; p++) {
        if (in_quote) { if (*p == q) in_quote = false; continue; }
        if (*p == '\'' || *p == '"') { in_quote = true; q = *p; continue; }
        if (*p == '>' && p[1] == '>') return true;
        if (*p == '|' && p[1] != '|' && p != txt && (p[-1] != '|' && p[-1] != '(' && p[-1] != ' ' && p[-1] != '\t'))
            return true;
    }
    return false;
}

static void dd_data_select(const char *txt, expr_context_t *ctx, expr_result_t *r) {
    if (!txt || !ctx || !r) return;
    while (*txt == ' ' || *txt == '\t') txt++;
    char c = txt[0];
    if ((c != '<' && c != '>') || txt[1] == '<' || txt[1] == '>' || txt[1] == '=')
        return;
    char buf[300];
    if (c == '>') snprintf(buf, sizeof(buf), "(%s)>>8", txt + 1);
    else snprintf(buf, sizeof(buf), "%s", txt + 1);
    expr_result_t alt;
    memset(&alt, 0, sizeof(alt));
    expr_evaluate(buf, ctx, &alt);
    if (alt.is_relocatable || alt.is_external || alt.ext_in_expr)
        *r = alt;
}

/* Patch site of the byte about to be emitted. `pc - segment ORG` wraps
 * when a tempOrg region's logical PC is below an ORG'd segment's origin
 * (GSOS61-40, `DC.W` inside `PROC tempOrg $1010`). */
static uint32_t dd_reloc_off(const codegen_t *gen) {
    return codegen_reloc_site(gen);
}

/* ==== R3 ROSETTA_TRACE_SYM (default-OFF, READ-ONLY): reloc/EXPR chain tracer, DC-directive
 * emit side. Dumps the reloc record + final bytes for a watched symbol referenced by a DC/DA
 * operand; expressions.c dumps the EXPR-eval "why". Gated stderr observers (no bytes emitted)
 * -> byte_identity_floor unaffected. Duplicated per emit-TU by design (no new TU/header). */
static bool trace_sym_want(const char *name, uint32_t pc) {
    const char *v = getenv("ROSETTA_TRACE_SYM");
    if (!v || !v[0] || !name || !name[0]) return false;
    size_t nlen = strlen(name);
    for (const char *p = v; *p; ) {
        while (*p == ',' || *p == ' ' || *p == '\t') p++;
        if (!*p) break;
        const char *tok = p;
        while (*p && *p != ',') p++;
        const char *at = tok;
        while (at < p && *at != '@') at++;
        size_t mlen = (size_t)(at - tok);
        while (mlen && (tok[mlen-1] == ' ' || tok[mlen-1] == '\t')) mlen--;
        if (mlen != nlen || strncmp(tok, name, nlen) != 0) continue;
        if (at < p && *at == '@') {
            uint32_t want = (uint32_t)strtoul(at + 1, NULL, 16) & 0xFFFFFFu;
            uint32_t here = pc & 0xFFFFFFu;
            if (here == want || (here > want && here < want + 8u)) return true;
        } else {
            return true;
        }
    }
    return false;
}
static const char *trace_lead_sym(const char *expr, char *buf, size_t bufsz) {
    if (bufsz) buf[0] = '\0';
    if (!expr || !bufsz) return buf;
    const char *s = expr;
    while (*s == ' ' || *s == '\t') s++;
    while (*s=='^'||*s=='<'||*s=='>'||*s=='|'||*s=='!'||*s=='#') { s++; while (*s==' '||*s=='\t') s++; }
    size_t i = 0;
    while (*s && i + 1 < bufsz &&
           (asm_is_letter(*s)||(*s>='0'&&*s<='9')||
            *s=='_'||*s=='.'||*s=='@'||*s=='~'||*s==':')) {
        buf[i++] = *s++;
    }
    buf[i] = '\0';
    return buf;
}
static bool trace_seen_once(const char *key) {
    static const char *seen[1024]; static int nseen = 0;
    for (int i = 0; i < nseen; i++)
        if (seen[i] && strcmp(seen[i], key) == 0) return false;
    if (nseen < 1024) { const char *k = strdup(key ? key : "?"); if (k) seen[nseen++] = k; }
    return true;
}

/* Ledger ASM-52 -- ASM-51's sibling, in the DATA directives.
 *
 * codegen.c fixed this for instruction operands: an undefined name assembled to
 * zeros, the object carried no external reference, and the link succeeded, so a
 * wrong object shipped with every stage exiting 0.  The data path still did it.
 * `DW nowhere`, with `nowhere` in no symbol table anywhere, emitted CONST $0000,
 * no EXPR record, no diagnostic, exit 0.  (The ASM_EXPR_STRICT check that would
 * have caught it was off by default; ledger ASM-190 removed it.)
 *
 * ORCA's scoping rule reaches the same place from a second direction: a label
 * inside a PROC is not visible outside it unless ENTRY'd, so a `DW inner` into
 * another segment lands here too.  With `ENTRY inner` the assembler already emits
 * a correct cINTERSEG; without it, it emitted zeros.  Found round-tripping
 * `GSToolbox/ListMgr/listmgr.asm`, whose call table came back $0000.
 *
 * Default: warn, and record a lone identifier as a genuine import so the LINKER
 * reports it unresolved -- which is what the warning already claims happens.
 * --strict-symbols promotes it to an error, exactly as it does for instructions.
 * `record` is false for DB, where a one-byte import would be meaningless. */
#define DD_ISALPHA(c) (asm_is_letter((c)))
#define DD_ISALNUM(c) (DD_ISALPHA(c) || ((c) >= '0' && (c) <= '9'))
static void dd_unresolved_extern(codegen_t *gen, uint32_t line_number,
                                 expr_result_t *r, const char *txt, bool record) {
    if (gen->pass != 2 || gen->layout_only) return;
    if (r->is_resolved || r->is_external || r->ext_in_expr) return;
    /* A parse failure is ASM-30's error, not an import. */
    if (r->malformed) return;

    const char *ident = txt ? txt : "";
    while (*ident == '<' || *ident == '>' || *ident == '|' || *ident == '^' ||
           *ident == ' ' || *ident == 9) ident++;
    bool lone = (*ident == '_' || *ident == '~' || DD_ISALPHA(*ident));
    for (const char *q = ident; lone && *q; q++) {
        if (!(DD_ISALNUM(*q) || *q == '_' || *q == '~' || *q == '.')) lone = false;
    }
    /* The operand text can carry a trailing ORCA comment (`NotifyControls-1	$2D
     * (added oct 3 88)`), so report only up to the first space -- the comment is
     * not part of the name and makes the diagnostic unreadable.  Classification is
     * unaffected: `lone` already stops at the first character that cannot be in an
     * identifier. */
    int nshow = 0;
    while (ident[nshow] && ident[nshow] != ' ' && ident[nshow] != 9) nshow++;

    if (gen->strict_symbols) {
        codegen_error(gen, line_number,
                      "Unresolved symbol in data operand: %.*s (--strict-symbols)",
                      nshow ? nshow : 7, nshow ? ident : "<empty>");
        gen->strict_errors++;
        gen->fatal_errors++;
        return;
    }
    codegen_warning(gen, line_number,
                    "External reference: %.*s (treated as external)",
                    nshow ? nshow : 7, nshow ? ident : "<empty>");
    if (record && lone && *ident) {
        safe_strcpy(r->external_name, ident, sizeof(r->external_name));
        r->is_external = true;
        r->is_bare_symbol = true;
    }
}

/* Ledger ASM-14/15/17 helpers below compare against quote characters.
 * Named constants rather than character literals: the shell/heredoc
 * tooling used to edit this repo mangles embedded quotes, and a mangled
 * quote in a parser is a defect that reads as a typo. 34 is the double
 * quote, 39 the single quote. */
#define DIR_DQUOTE 34
#define DIR_SQUOTE 39

/* Local helper: parse_string_operand (same as in directives.c)
 *
 * Ledger ASM-17.  This returned 0 (success) in two cases where it had NOT
 * produced the requested string:
 *   - the literal is longer than `max_len`: `DB "<300 chars>"` emitted 256 and
 *     dropped 44, silently;
 *   - the literal has no closing delimiter: `DB "abc` emitted three bytes, rc=0.
 * `*end_out`, when given, receives the position just past the closing delimiter
 * so a caller can keep tokenising an operand list (ledger ASM-15).
 *
 * Return: 0 ok, -1 not a quoted string, -2 too long, -3 unterminated. */
static int parse_string_operand_ex(const char *operand, uint8_t *buf, size_t max_len,
                                   size_t *out_len, bool high_bit,
                                   const char **end_out) {
    if (!operand || !buf || !out_len) return -1;

    *out_len = 0;
    const char *p = operand;

    while (*p && DIR_ISSPACE(*p)) p++;

    char delim = *p;
    if (delim != DIR_DQUOTE && delim != DIR_SQUOTE) {
        return -1;
    }
    p++;

    /* GSOS61-31.  MPW/ORCA encode an apostrophe inside a quoted literal as
     * two of the delimiter: 'won''t use' is nine bytes, not the eight of
     * "wont use".  Stopping at the first delimiter made DC.B emit the short
     * string with exit 0, and the leftover 't use' meant the operand was no
     * longer one literal, so STRING PASCAL also dropped the length byte. */
    while (*p) {
        if (*p == delim) {
            if (p[1] != delim) break;
            if (*out_len >= max_len) return -2;
            uint8_t escaped = (uint8_t)delim;
            if (high_bit) escaped |= 0x80;
            buf[(*out_len)++] = escaped;
            p += 2;
            continue;
        }
        if (*out_len >= max_len) return -2;      /* too long -- do NOT truncate */
        uint8_t c = (uint8_t)*p;
        if (high_bit) c |= 0x80;
        buf[(*out_len)++] = c;
        p++;
    }
    if (*p != delim) return -3;                  /* unterminated literal */
    p++;
    if (end_out) *end_out = p;

    return 0;
}

static int parse_string_operand(const char *operand, uint8_t *buf, size_t max_len,
                                size_t *out_len, bool high_bit) {
    return parse_string_operand_ex(operand, buf, max_len, out_len, high_bit, NULL);
}

/* Local helper: parse_hex_operand
 *
 * Ledger ASM-14.  This broke at the first non-pair and always returned 0, so the
 * caller could not tell truncation from success:
 *     HEX 010203G4FF  ->  01 02 03      (silently dropped the rest)
 *     HEX ABC         ->  ab            (dropped the odd nibble)
 *     HEX 01,02,03    ->  01            (commas are standard Merlin syntax)
 *
 * Commas and whitespace are separators now; anything else is an error.
 * Return: 0 ok, -1 bad args, -2 buffer full, -3 odd digit count, -4 stray char. */
static int parse_hex_operand(const char *operand, uint8_t *buf, size_t max_len,
                             size_t *out_len) {
    if (!operand || !buf || !out_len) return -1;

    *out_len = 0;
    const char *p = operand;

    while (*p) {
        while (*p && (DIR_ISSPACE(*p) || *p == ',')) p++;
        if (!*p) break;

        if (!DIR_ISXDIGIT(p[0])) return -4;      /* stray character */
        if (!DIR_ISXDIGIT(p[1])) return -3;      /* trailing nibble */
        if (*out_len >= max_len) return -2;

        buf[(*out_len)++] = (uint8_t)((DIR_HEXVAL(p[0]) << 4) | DIR_HEXVAL(p[1]));
        p += 2;
    }

    return 0;
}

/* Ledger ASM-14 / ASM-17: turn the parse helpers' return codes into located
 * errors.  Every one of these used to be a silent truncation. */
/* Ledger ASM-16.  A count is only trustworthy once its expression RESOLVES.
 * `DCB.B $96-XB,0` in the GS/OS 6.0.1 AD3.5 driver (mainline.aii:144) pads to a
 * fixed address using a forward-referenced label: on pass 1 `XB` is unknown, the
 * subtraction goes negative, and the count arrives here as 0xFFFFFFF9.  Making
 * that fatal aborted a source the assembler had always handled -- caught by
 * running the real firmware corpus, not by the fixture.
 *
 * So: report only on the final emit pass, and only for a resolved expression.
 * An unresolved pass-1 value is a layout estimate, not an error. */
static bool dir_count_is_bad(codegen_t *gen, const expr_result_t *r, uint32_t count) {
    if (count <= 0x1000000) return false;
    if (gen->pass != 2 || gen->layout_only) return false;
    if (r && !r->is_resolved) return false;
    return true;
}

static void dir_report_parse_rc(codegen_t *gen, const parsed_line_t *line,
                                const char *what, int rc) {
    /* -3 means different things to the two helpers, so say which one ran rather
     * than print both possibilities and make the reader guess. */
    bool hex = (what && what[0] == 'H');
    const char *why =
        (rc == -2) ? "too long for the directive's buffer" :
        (rc == -3) ? (hex ? "odd number of hex digits"
                          : "unterminated string literal (no closing quote)") :
        (rc == -4) ? "unexpected character (hex digits, commas and spaces only)" :
                     "not a quoted string";
    codegen_error(gen, line->line_number, "%s: %s", what, why);
    gen->fatal_errors++;
}

/* Ledger ASM-244.  What may follow one item of an ORCA-form DC (`DC I1'5',C'x'`).
 * Asm65816 2.1.0 FSntx DC7-DC8: after an item, a comma starts the next item; a
 * blank, tab or end of line ends the operand (the rest is a comment); anything
 * else is error #7, Operand Syntax (ORCA/M 2.0 p. 476).  asmiigs skipped to the
 * next comma and dropped whatever stood there, so ORCA's M16.Util `str` macro,
 * expanded where macro parameters keep their quotes (MPW), assembled
 * `dc i1'7',C''hello''` as one byte and no text, with exit 0.  Returns true when
 * the operand ends at p; reports the error and returns false otherwise. */
static bool dc_item_end_ok(codegen_t *gen, const parsed_line_t *line, const char *p) {
    if (*p == '\0' || *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') return true;
    codegen_error(gen, line->line_number,
                  "DC: operand syntax -- `%.20s` follows a complete item; expected `,` "
                  "or the end of the operand (Asm65816 FSntx DC8, error #7)", p);
    gen->fatal_errors++;
    return false;
}

/* Ledger ASM-210.  ORCA/M DC repeat count: "The operand begins with an
 * optional repeat count, which must be in the range 1 to 255 decimal.  The
 * variable being defined will be placed in the object file as many times as
 * specified" (Assembler Reference p. 320: `dc 2i'2,3',i1'4'` gives
 * 02 00 03 00 02 00 03 00 04).  Returns a malloc'd operand with every counted
 * item written out that many times (NULL on error, *err set), or NULL with
 * *err == NULL when the operand has no repeat count. */
static char *dc_expand_repeats(const char *op, const char **err) {
    *err = NULL;
    bool any = false;
    size_t cap = strlen(op) + 1;
    /* first pass: is there a count, and how long is the result? */
    size_t need = 1;
    const char *p = op;
    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        const char *item = p;
        unsigned long n = 1;
        if (*p >= '0' && *p <= '9') {
            char *e;
            n = strtoul(p, &e, 10);
            if (!isalpha((unsigned char)*e)) break;   /* not `nT'...'`: leave as is */
            if (n < 1 || n > 255) { *err = "DC repeat count must be 1 to 255 (ORCA/M p. 320)"; return NULL; }
            any = true;
            p = e;
            item = e;
        }
        while (*p && *p != '\'' && *p != '"' && *p != ',') p++;
        if (*p == '\'' || *p == '"') {
            char q = *p++;
            while (*p) {
                if (*p == q) { if (p[1] == q) { p += 2; continue; } p++; break; }
                p++;
            }
        }
        while (*p && *p != ',') p++;
        need += (size_t)(p - item) * n + n;
        if (*p == ',') p++;
    }
    if (!any) return NULL;
    (void)cap;
    char *out = malloc(need + 1);
    if (!out) { *err = "DC: out of memory"; return NULL; }
    size_t o = 0;
    p = op;
    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        unsigned long n = 1;
        if (*p >= '0' && *p <= '9') {
            char *e;
            unsigned long v = strtoul(p, &e, 10);
            if (isalpha((unsigned char)*e)) { n = v; p = e; }
        }
        const char *item = p;
        while (*p && *p != '\'' && *p != '"' && *p != ',') p++;
        if (*p == '\'' || *p == '"') {
            char q = *p++;
            while (*p) {
                if (*p == q) { if (p[1] == q) { p += 2; continue; } p++; break; }
                p++;
            }
        }
        while (*p && *p != ',') p++;
        size_t len = (size_t)(p - item);
        for (unsigned long k = 0; k < n; k++) {
            if (o) out[o++] = ',';
            memcpy(out + o, item, len);
            o += len;
        }
        if (*p == ',') p++;
    }
    out[o] = '\0';
    return out;
}

/* Ledger ASM-224.  `dc i5'...'` .. `dc i8'...'`, as Asm65816 2.1.0 FSntx SDCI8 reads
 * them (SDCIX sends sizes 5-8 there): each value is decimal digits with an optional
 * leading sign -- no expression, no `$` -- and blanks between the characters are
 * skipped (SSKPL).  The magnitude is accumulated in eight bytes; it must fit the
 * field as a signed number (bytes past the field zero, the field's top bit clear),
 * else "Numeric Error in Operand"; a minus sign negates all eight bytes, and the
 * field's bytes are stored low first.  P points just past the opening quote and is
 * left on the closing quote.  Returns false after reporting an error. */
static bool dc_orca_int8(codegen_t *gen, const parsed_line_t *line, const char **pp,
                         char quote, int size) {
    const char *p = *pp;
    for (;;) {
        uint8_t fr[8] = {0};
        bool neg = false, ovf = false;
        while (*p == ' ') p++;
        if (*p == '+' || *p == '-') { neg = (*p == '-'); p++; }
        while (*p == ' ') p++;
        if (!(*p >= '0' && *p <= '9')) {
            codegen_error(gen, line->line_number,
                          "DC I%d: operand syntax -- a value is decimal digits with an "
                          "optional sign (Asm65816 SDCI8)", size);
            gen->fatal_errors++;
            return false;
        }
        for (;;) {
            while (*p == ' ') p++;
            if (!(*p >= '0' && *p <= '9')) break;
            unsigned carry = (unsigned)(*p - '0');
            for (int k = 0; k < 8; k++) {
                unsigned v = (unsigned)fr[k] * 10u + carry;
                fr[k] = (uint8_t)v;
                carry = v >> 8;
            }
            if (carry) ovf = true;
            p++;
        }
        for (int k = 7; k >= size; k--)
            if (fr[k]) ovf = true;
        if (fr[size - 1] & 0x80) ovf = true;
        if (ovf) {
            codegen_error(gen, line->line_number,
                          "DC I%d: Numeric Error in Operand -- the value does not fit %d "
                          "signed bytes (Asm65816 SDCI8)", size, size);
            gen->fatal_errors++;
            return false;
        }
        if (neg) {
            unsigned borrow = 1;
            for (int k = 0; k < 8; k++) {
                unsigned v = (unsigned)(uint8_t)~fr[k] + borrow;
                fr[k] = (uint8_t)v;
                borrow = v >> 8;
            }
        }
        codegen_emit(gen, fr, (size_t)size);
        if (*p == ',') { p++; continue; }
        if (*p != quote) {
            codegen_error(gen, line->line_number,
                          "DC I%d: operand syntax -- expected `,` or the closing quote "
                          "(Asm65816 SDCI8)", size);
            gen->fatal_errors++;
            return false;
        }
        *pp = p;
        return true;
    }
}

/* A macro can encode a long immediate as two PEA instructions using
 * typed data. Admit the low word only after the same expression's explicit
 * high word, with both the expression and the emitted bits verified. */
static bool dd_split_imm_low(codegen_t *gen, const char *expr, uint32_t value) {
    macro_word_pair_t *pair = gen->word_pair;
    size_t len = strlen(expr);
    const char suffix[] = ")|-16";
    if (len > sizeof(suffix) && expr[0] == '(' &&
        strcmp(expr + len - (sizeof(suffix) - 1), suffix) == 0) {
        size_t inner = len - sizeof(suffix);
        if (inner >= sizeof(pair->operand)) return false;
        memcpy(pair->operand, expr + 1, inner);
        pair->operand[inner] = '\0';
        pair->high = (uint16_t)value;
        pair->next_line = pair->line + 1;
        pair->next_pc = gen->pc + 3;
        pair->segment = gen->segment;
        return false;
    }
    return pair->line == pair->next_line && pair->next_pc == gen->pc &&
           gen->segment == pair->segment && (value >> 16) == pair->high &&
           strcmp(expr, pair->operand) == 0;
}

int dir_process_data(codegen_t *gen, const parsed_line_t *line,
                     directive_id_t dir, const char *label,
                     const char *operand, expr_context_t *expr_ctx) {
    expr_result_t expr_result;
    (void)expr_result;  /* suppress unused warning in some paths */
    (void)label;  /* suppress unused warning where not needed */

    /* DC/DB/DW/DL fields inside a RECORD are offset declarations. Define the
     * qualified member once at the current template offset; codegen_emit()
     * advances record_offset without producing physical bytes. */
    if (gen->in_record && label && *label && gen->record_name[0] &&
        (dir == DIR_DC || dir == DIR_ASCIZ || dir == DIR_DB ||
         dir == DIR_DW || dir == DIR_DA || dir == DIR_DL || dir == DIR_DL4)) {
        char field_sym[160];
        snprintf(field_sym, sizeof(field_sym), "%s.%s", gen->record_name, label);
        define_record_member(gen, line, field_sym, gen->record_offset);
        define_record_bare_member(gen, line, label, gen->record_offset);
        gen->record_field_count++;
    }

    switch (dir) {
        case DIR_ASCIZ:
        case DIR_DC: {
            /*
             * ORCA-style DC directive: DC type1'value1',type2'value2',...
             * Types: I1=byte, I2=word, I4=long, A1-A4=address, C=char string,
             *        H=hex, S=pstring
             * Example: DC I1'$F4',I2'$1234',A4'myLabel'
             */
            const uint32_t dc_start = gen->pc;
            bool pea_opcode = false;
            const char *rep_err = NULL;
            char *rep_expanded = dc_expand_repeats(operand, &rep_err);   /* ASM-210 */
            if (rep_err) {
                codegen_error(gen, line->line_number, "%s", rep_err);
                gen->fatal_errors++;
                return -1;
            }
            const char *p = rep_expanded ? rep_expanded : operand;
            /* Ledger ASM-225.  Asm65816 FSntx sets LLBT from the FIRST item of a DC
             * line; for a soft reference (`S1`..`S4`) FKeep SKEXP then writes every
             * label name in that line's expressions as a weak reference ($82). */
            size_t soft_ref0 = gen->out_seg ? gen->out_seg->extern_ref_count : 0;
            bool soft_line = false;
            {
                const char *q = p;
                while (*q == ' ' || *q == '\t') q++;
                soft_line = toupper((unsigned char)q[0]) == 'S' && q[1] >= '1' && q[1] <= '4';
            }
            while (*p) {
                /* Skip whitespace */
                while (*p && (*p == ' ' || *p == '\t')) p++;
                if (!*p) break;

                /* Parse type specifier */
                char type_char = (char)toupper((unsigned char)*p);
                int type_size = 0;
                bool is_string = false;
                bool is_hex = false;
                bool is_pstring = false;
                bool is_address = false;

                if (type_char == 'R') {
                    /* Ledger ASM-228.  ORCA/M `R'label[,label...]'` "generates a
                     * reference to an address in the object module without saving
                     * the address in the final program ... this directive does not
                     * take up space" (ORCA/M 2.0 p. 322).  Asm65816 2.1.0 FSntx
                     * SDCHD reads label names only and FKeep SKHRD writes each as a
                     * $E5 hard reference; no bytes.  R was read as I, so each name
                     * became a 2-byte address in the code stream. */
                    p++;
                    if (*p != '\'' && *p != '"') {
                        codegen_error(gen, line->line_number,
                                      "DC R: operand syntax -- R'label[,label...]' "
                                      "(Asm65816 SDCHD)");
                        gen->fatal_errors++;
                        free(rep_expanded);
                        return -1;
                    }
                    if (!gen->orca_object) {
                        codegen_error(gen, line->line_number,
                                      "DC R: a hard reference needs an ORCA/APW object "
                                      "(--dialect-orca); other object forms have no $E5 "
                                      "record (ledger ASM-228)");
                        gen->fatal_errors++;
                        free(rep_expanded);
                        return -1;
                    }
                    char rq = *p++;
                    for (;;) {
                        while (*p == ' ' || *p == '\t') p++;
                        const char *nm = p;
                        while (*p && *p != rq && *p != ',' && *p != ' ' && *p != '\t') p++;
                        size_t nlen = (size_t)(p - nm);
                        while (*p == ' ' || *p == '\t') p++;
                        bool rok = nlen > 0 && nlen <= 255 && !isdigit((unsigned char)nm[0]);
                        for (size_t k = 0; rok && k < nlen; k++)   /* SLABL: a label name */
                            rok = isalnum((unsigned char)nm[k]) || nm[k] == '_' || nm[k] == '~';
                        if (!rok || (*p != ',' && *p != rq)) {
                            codegen_error(gen, line->line_number,
                                          "DC R: operand syntax -- R'label[,label...]' "
                                          "(Asm65816 SDCHD)");
                            gen->fatal_errors++;
                            free(rep_expanded);
                            return -1;
                        }
                        if (gen->pass == 2 && !gen->layout_only && gen->out_seg) {
                            omf_def_record_t d;
                            memset(&d, 0, sizeof(d));
                            d.op = OMF_REC_STRONG;
                            memcpy(d.name, nm, nlen);
                            d.name_len = (uint8_t)nlen;
                            d.pos = (uint32_t)gen->out_seg->data_len;
                            omf_segment_add_def_record(gen->out_seg, &d);
                        }
                        if (*p == ',') { p++; continue; }
                        p++;   /* the closing quote */
                        break;
                    }
                    if (*p == ',') { p++; continue; }
                    if (dc_item_end_ok(gen, line, p)) break;
                    free(rep_expanded);
                    return -1;
                }
                if (type_char == 'I') {
                    p++;
                    if (*p >= '1' && *p <= '8') {
                        type_size = *p - '0';
                        p++;
                    } else {
                        type_size = 2;  /* Default to word */
                    }
                } else if (type_char == 'A') {
                    /* Ledger ASM-210.  `nA[x]'expression,...'`: "If x is omitted,
                     * the A DC defaults to two-byte values" (ORCA/M p. 322).  A
                     * bare A was taken as a character string, so FSntx's
                     * dispatch table `DC A'SDCAD'` stored the text SDCAD. */
                    if (p[1] >= '1' && p[1] <= '4') {
                        p++;
                        type_size = *p - '0';
                        p++;
                    } else {
                        type_size = 2;
                        p++;
                    }
                    is_address = true;
                } else if (type_char == 'C') {
                    is_string = true;
                    p++;
                } else if (type_char == 'H') {
                    is_hex = true;
                    p++;
                } else if (type_char == 'S' && p[1] >= '1' && p[1] <= '4') {
                    /* Ledger ASM-225.  ORCA/M `S1`..`S4` is a soft reference: an
                     * address constant (Asm65816 TYPES/ADDRS send S to SDCAD) whose
                     * label names are weak, so the linker does not load a library
                     * segment for them.  Only an ORCA/APW object has a weak reference;
                     * any other output would silently make it a strong one.  A bare
                     * `S'..'` stays the Pascal string Rosetta defines (owner-reserved:
                     * Asm65816 reads it as a 2-byte soft reference). */
                    if (!gen->orca_object) {
                        codegen_error(gen, line->line_number,
                                      "DC S%c: a soft reference needs an ORCA/APW object "
                                      "(--dialect-orca); other object forms have no weak "
                                      "reference (ledger ASM-225)", p[1]);
                        gen->fatal_errors++;
                        free(rep_expanded);
                        return -1;
                    }
                    p++;
                    type_size = *p - '0';
                    p++;
                    is_address = true;
                } else if (type_char == 'S') {
                    is_pstring = true;
                    p++;
                } else if (type_char == '"' || type_char == '\'') {
                    /* Bare quoted string with no type specifier — treat
                     * as a plain character string.  pciigs / cciigs emit
                     * Pascal-string constants as `DC I'05',"hello"`
                     * where the second value has no type prefix; without
                     * this branch the expression parser tries to evaluate
                     * "hello" as a numeric symbol (unresolved → 1 byte
                     * of zero, dropping the actual characters). */
                    is_string = true;
                    /* don't consume the quote — outer code does that */
                } else {
                    /* No type specifier - treat as expression */
                    type_size = 1;
                }

                /* Expect quote after type.  Ledger ASM-210: an item this
                 * assembler cannot read (B, D, E, F, K, L, an unknown type) was
                 * skipped to the next comma, silently dropping its bytes. */
                if (*p != '\'' && *p != '"') {
                    codegen_error(gen, line->line_number,
                                  "DC: unsupported or malformed item at `%.20s` "
                                  "(tool_gap, ledger ASM-210)", p);
                    gen->fatal_errors++;
                    free(rep_expanded);
                    return -1;
                }

                char quote = *p++;

                if (is_string || is_pstring) {
                    /* Raw character data has no one-byte length limit. Decoding
                     * doubled delimiters can only shrink the remaining source. */
                    uint8_t *str_buf = malloc(strlen(p) + 1);
                    if (!str_buf) {
                        codegen_error(gen, line->line_number, "DC string: out of memory");
                        gen->fatal_errors++;
                        free(rep_expanded);
                        return -1;
                    }
                    size_t str_len = 0;
                    bool closed = false;
                    while (*p) {
                        if (*p == quote) {
                            if (p[1] != quote) {
                                p++;
                                closed = true;
                                break;
                            }
                            p++; /* Two source delimiters represent one character. */
                        }
                        if (is_pstring && str_len >= 255) {
                            codegen_error(gen, line->line_number,
                                          "DC S string exceeds its 255-byte length limit");
                            gen->fatal_errors++;
                            free(str_buf);
                            free(rep_expanded);
                            return -1;
                        }
                        str_buf[str_len++] = *p++;
                    }
                    if (!closed) {
                        dir_report_parse_rc(gen, line, "DC string", -3);
                        free(str_buf);
                        free(rep_expanded);
                        return -1;
                    }

                    if (is_pstring) {
                        /* Pascal string: length byte + characters */
                        uint8_t len_byte = (uint8_t)str_len;
                        codegen_emit(gen, &len_byte, 1);
                    }
                    codegen_emit(gen, str_buf, str_len);
                    free(str_buf);
                } else if (is_hex) {
                    /* Parse hex string (Opus 5.6 audit v3.0.2: reject invalid hex digits
                     * and odd trailing nibbles instead of silently dropping them). */
                    while (*p && *p != quote) {
                        if (*p == ' ' || *p == '\t') {
                            p++;
                            continue;
                        }
                        if ((*p >= '0' && *p <= '9') ||
                            (*p >= 'A' && *p <= 'F') ||
                            (*p >= 'a' && *p <= 'f')) {
                            char hex[3] = {0};
                            hex[0] = *p++;
                            if (*p && *p != quote && *p != ' ' && *p != '\t') {
                                if ((*p >= '0' && *p <= '9') ||
                                    (*p >= 'A' && *p <= 'F') ||
                                    (*p >= 'a' && *p <= 'f')) {
                                    hex[1] = *p++;
                                } else {
                                    codegen_error(gen, line->line_number,
                                                  "DC H: invalid hex digit '%c'", *p);
                                    gen->fatal_errors++;
                                    free(rep_expanded);
                                    return -1;
                                }
                            } else {
                                codegen_error(gen, line->line_number,
                                              "DC H: odd number of hex digits near '%c'", hex[0]);
                                gen->fatal_errors++;
                                free(rep_expanded);
                                return -1;
                            }
                            uint8_t val = (uint8_t)strtoul(hex, NULL, 16);
                            codegen_emit(gen, &val, 1);
                        } else {
                            codegen_error(gen, line->line_number,
                                          "DC H: invalid hex digit '%c'", *p);
                            gen->fatal_errors++;
                            free(rep_expanded);
                            return -1;
                        }
                    }
                    if (*p == quote) p++;
                } else {
                    /* Parse one OR MORE comma-separated numeric expressions WITHIN
                       the quotes, e.g. dc i2'40,40,160,280' -> four words.
                       BUG (fixed): the inner scan used to stop only at the closing
                       quote, so the entire "40,40,160,280" was handed to
                       expr_evaluate() as a single expression and only its first value
                       (40) was emitted -- silently corrupting every multi-value
                       `dc iN'a,b,...'` / `dc aN's1,s2'` list (this is what made
                       m0app's QD ToolTable and rectangle malformed -> LoadTools asked
                       for a garbage tool). Paren nesting is still honored so a single
                       expression like dc i2'EndAddr-(const*N)' (note ~line 294) is
                       unaffected -- only TOP-LEVEL commas split the list. */
                    /* R12: an integer DC item wider than 4 bytes (I5..I8) cannot
                       be represented — previously emit_size was silently clamped
                       to 4, dropping the high bytes and shifting every following
                       field with no diagnostic. Reject it instead (mirror the R5
                       DS.W guard: codegen_error + strict_errors for a non-zero
                       exit on both passes). */
                    if (type_size > 4 && type_char == 'I') {   /* ASM-224 */
                        if (!dc_orca_int8(gen, line, &p, quote, type_size)) break;
                        p++;                                 /* the closing quote */
                        if (*p == ',') { p++; continue; }
                        if (dc_item_end_ok(gen, line, p)) break;
                        free(rep_expanded);
                        return -1;
                    }
                    if (type_size > 4) {
                        codegen_error(gen, line->line_number,
                                      "DC integer width too large: I%d (max I4)", type_size);
                        gen->strict_errors++;
                        break;
                    }
                    int emit_size = type_size > 4 ? 4 : type_size;
                    for (;;) {
                        char expr_buf[256];
                        size_t ei = 0;
                        int paren_depth = 0;
                        while (*p && (*p != quote || paren_depth > 0) &&
                               !(*p == ',' && paren_depth == 0) && ei < 255) {
                            if (*p == '(') paren_depth++;
                            else if (*p == ')') paren_depth--;
                            expr_buf[ei++] = *p++;
                        }
                        expr_buf[ei] = '\0';

                        /* Evaluate expression */
                        expr_evaluate(expr_buf, expr_ctx, &expr_result);
                        dd_data_select(expr_buf, expr_ctx, &expr_result);   /* ASM-68 */
                        /* Ledger ASM-10: a data value that divided by zero is not a value. */
                        if (expr_result.div_zero) {
                            codegen_error(gen, line->line_number,
                                          "division or modulus by zero in data operand");
                            gen->fatal_errors++;
                            break;
                        }
                        /* Ledger ASM-30: located and non-fatal. A 32-bit wrap is legal in
                         * hand-written mask arithmetic, so this warns; before, the wrapped
                         * constant went into the data with nothing on stderr. */
                        if (expr_result.arith_overflow) {
                            codegen_warning(gen, line->line_number,
                                            "signed 32-bit overflow in data operand; "
                                            "using the wrapped value $%08X",
                                            (unsigned)expr_result.value);
                        }
                        uint32_t value = (uint32_t)expr_result.value;

                        /* Reported from a product build 2026-08-30: a room
                         * table written `dc i2'Room1'` was NOT relocated, so
                         * every pointer in it stayed at its unbased offset
                         * while the instruction operands beside it moved.
                         *
                         * The gate was the TYPE LETTER: `A` relocated
                         * unconditionally and `I` never did.  Both are wrong,
                         * in opposite directions -- `dc a2'$1234'`, a literal,
                         * emitted a cRELOC -- and `dc.w` a few hundred lines
                         * below already has the right rule.  Apple's own GS/OS
                         * source settles which letter carries addresses:
                         * `dc iN'<symbol>'` appears 20 times (including
                         * `dc I4'Application_Entry'` in the Character FST, a
                         * pointer that must be fixed up) and `dc aN'<symbol>'`
                         * appears ZERO times.  So the letter cannot be the
                         * test; relocatability of the EXPRESSION is, exactly as
                         * it is for `dc.w`. */
                        dd_unresolved_extern(gen, line->line_number,
                                             &expr_result, expr_buf, true);
                        bool reloc_worthy = (!expr_result.is_symdiff &&
                            (expr_result.is_external || expr_result.is_relocatable)) ||
                            expr_result.orca_postfix_len;   /* ASM-229 */
                        (void)is_address;
                        if (reloc_worthy && gen->pass == 2) {
                            /* SEGMENT-DATA-RELATIVE reloc offset: subtract the
                             * segment ORG from the load-biased running PC so a
                             * nonzero-ORG PROC records the fixup at the correct
                             * in-segment byte (this DC value is emitted at gen->pc
                             * below, before any size advance).  == gen->pc for
                             * org 0, so byte-identical for the default corpus. */
                            uint32_t seg_rel_off = dd_reloc_off(gen);
                            if ((expr_result.is_external ||
                                 (expr_result.ext_in_expr && !expr_result.is_symdiff)) &&
                                expr_result.external_name[0]) {
                                /* External symbol: emit extern ref */
                                if (gen->out_seg &&
                                    !gen->layout_only) {  /* SIG-014/021 */
                                    codegen_add_extern_expr(gen, seg_rel_off,
                                        (uint8_t)emit_size,
                                        (uint8_t)expr_result.reloc_shift, &expr_result);
                                }
                            } else if (expr_result.segment != 0 &&
                                expr_result.segment != gen->segment) {
                                codegen_reloc_interseg(gen, seg_rel_off,
                                    (uint8_t)emit_size, expr_result.segment, value,
                                    expr_result.reloc_shift, &expr_result);
                            } else if (!gen->temporg_active) {
                                /* Same-segment, and this byte will be copied to
                                 * the temporary address. The field already holds
                                 * that address; a cRELOC would add the segment
                                 * base on top. Instructions skip the same way. */
                                codegen_reloc(gen, seg_rel_off, (uint8_t)emit_size, value,
                                    expr_result.reloc_shift, &expr_result);
                            }
                        }

                        /* R3 ROSETTA_TRACE_SYM: reloc record + final bytes for a watched DC value. */
                        if (getenv("ROSETTA_TRACE_SYM") && gen->pass == 2 && !gen->layout_only) {
                            char lead[128];
                            trace_lead_sym(expr_buf, lead, sizeof(lead));
                            const char *who = NULL;
                            if (lead[0] && trace_sym_want(lead, gen->pc)) who = lead;
                            else if (expr_result.external_name[0] &&
                                     trace_sym_want(expr_result.external_name, gen->pc))
                                who = expr_result.external_name;
                            if (who) {
                                const char *file = gen->current_file ? gen->current_file : "?";
                                char key[320];
                                snprintf(key, sizeof(key), "D|%s|%s:%d", who, file, line->line_number);
                                if (trace_seen_once(key)) {
                                    bool is_ext = reloc_worthy && expr_result.is_external && expr_result.external_name[0];
                                    const char *rtype = is_ext ? "extern-ref"
                                        : (reloc_worthy && expr_result.segment != 0 &&
                                           expr_result.segment != gen->segment) ? "INTERSEG"
                                        : (reloc_worthy && expr_result.segment != 0) ? "cRELOC" : "none(abs)";
                                    char hex[80]; int hl = 0;
                                    for (int b = 0; b < emit_size && hl < (int)sizeof(hex) - 4; b++)
                                        hl += snprintf(hex + hl, sizeof(hex) - hl, "%02X ",
                                                       (unsigned)((value >> (b*8)) & 0xFF));
                                    fprintf(stderr,
                                        "[TRACE_SYM] %s  RELOC(DC) %s segoff=$%06X size=%d shift=%d target=$%X tseg=%u"
                                        "  BYTES: %s @ %s:%d\n",
                                        who, rtype, (unsigned)gen->pc, emit_size,
                                        (int)expr_result.reloc_shift, (unsigned)value, expr_result.segment,
                                        hex, file, line->line_number);
                                }
                            }
                        }

                        bool absolute_int = gen->pass == 2 && type_char == 'I' &&
                            expr_result.is_resolved && !expr_result.is_relocatable &&
                            !expr_result.is_external && !expr_result.ext_in_expr;
                        bool split_low = false;
                        if (absolute_int && gen->word_pair && dir == DIR_DC) {
                            if (gen->pc == dc_start)
                                pea_opcode = emit_size == 1 && value == 0xF4;
                            else if (pea_opcode && gen->pc == dc_start + 1 &&
                                     emit_size == 2 && *p == quote &&
                                     (!p[1] || p[1] == ' ' || p[1] == '\t'))
                                split_low = dd_split_imm_low(gen, expr_buf, value);
                        }

                        /* Reject narrow resolved integer overflow except for
                         * explicit selections and a verified split immediate. */
                        if (absolute_int && emit_size < 4 && !split_low &&
                            !dd_is_shifted_select(expr_buf)) {
                            int64_t sval = (int64_t)expr_result.value;
                            int64_t min_v = -(1LL << (emit_size * 8 - 1));
                            int64_t max_v = (1LL << (emit_size * 8)) - 1;
                            if (sval < min_v || sval > max_v) {
                                codegen_error(gen, line->line_number,
                                              "DC I%d value %lld does not fit in %d byte(s) (%lld..%lld)",
                                              emit_size, (long long)sval, emit_size,
                                              (long long)min_v, (long long)max_v);
                                gen->fatal_errors++;
                                free(rep_expanded);
                                return -1;
                            }
                        }

                        /* Emit based on size */
                        uint8_t bytes[4];
                        for (int i = 0; i < emit_size; i++) {
                            bytes[i] = (value >> (i * 8)) & 0xFF;
                        }
                        codegen_emit(gen, bytes, emit_size);

                        if (*p == ',') { p++; continue; }  /* next value in the list */
                        break;
                    }
                    if (*p == quote) p++;
                }

                /* Ledger ASM-244.  The item ends here: a comma starts the next
                 * one, a blank or the end of the field ends the operand. */
                if (*p == ',') { p++; continue; }
                if (dc_item_end_ok(gen, line, p)) break;
                free(rep_expanded);
                return -1;
            }
            /* ASCIZ: append null terminator after DC-style data */
            if (dir == DIR_ASCIZ) {
                uint8_t nul = 0x00;
                codegen_emit(gen, &nul, 1);
            }
            if (soft_line && gen->orca_object && gen->pass == 2 && gen->out_seg &&
                !gen->layout_only) {                                   /* ASM-225 */
                for (size_t i = soft_ref0; i < gen->out_seg->extern_ref_count; i++)
                    gen->out_seg->extern_refs[i].weak = 1;
            }
            free(rep_expanded);
            break;
        }

        case DIR_DB: {
            /* Ledger ASM-15.  This branched on the FIRST character: a leading
             * quote sent the whole line to parse_string_operand(), which stops at
             * the closing delimiter -- so everything after it was never looked
             * at.  The mirror case sent a quoted item to expr_evaluate(), which
             * folds it to a single character.  Together,
             *     a DB "AB",$0D,$0A
             *     b DB $01,"CD"
             * emitted `41 42 01 43` where the source asked for
             * `41 42 0D 0A 01 43 44`.
             *
             * The operand is a LIST whose items may each be a string or an
             * expression, so it is tokenised at top-level commas and each item is
             * dispatched on its own.
             *
             * The STRING PASCAL/C/GS prefixing below applies to a lone string
             * operand only -- that is what ORCA's STRING directive governs, and a
             * length prefix per list element would be meaningless. */
            const char *p = operand;
            bool lone_string = false;
            {   /* is the whole operand a single quoted literal? */
                const char *q = operand;
                while (*q && DIR_ISSPACE(*q)) q++;
                if (*q == DIR_DQUOTE || *q == DIR_SQUOTE) {
                    uint8_t probe[512];
                    size_t plen;
                    const char *after = NULL;
                    if (parse_string_operand_ex(q, probe, sizeof(probe), &plen,
                                                false, &after) == 0 && after) {
                        while (*after && DIR_ISSPACE(*after)) after++;
                        lone_string = (*after == 0);
                    }
                }
            }

            while (*p) {
                while (*p && DIR_ISSPACE(*p)) p++;
                if (!*p) break;

                if (*p == DIR_DQUOTE || *p == DIR_SQUOTE) {
                    uint8_t str_buf[256];
                    size_t len;
                    const char *after = NULL;
                    /* ORCA/M `msb on` sets the high bit on DC.B character-string
                     * constants (the GS.OS restart-header LOADNAME/version text).
                     * It does NOT affect numeric DC.B values or DC.W/DC.L order. */
                    int src = parse_string_operand_ex(p, str_buf, sizeof(str_buf),
                                                      &len, gen->msb_on, &after);
                    if (src != 0) {
                        dir_report_parse_rc(gen, line, "DB string", src);
                        break;
                    }
                    if (lone_string) {
                        if (gen->string_format == 1) {
                            /* Ledger ASM-17: a Pascal string's length must FIT the
                             * one-byte field.  `(uint8_t)len` on a 300-character
                             * literal wrote a length of 0 followed by the text. */
                            if (len > 255) {
                                codegen_error(gen, line->line_number,
                                    "Pascal string is %zu bytes; the length field "
                                    "holds at most 255", len);
                                gen->fatal_errors++;
                                break;
                            }
                            uint8_t lb = (uint8_t)len;
                            codegen_emit(gen, &lb, 1);
                            codegen_emit(gen, str_buf, len);
                        } else if (gen->string_format == 3) {
                            uint8_t lb[2] = { (uint8_t)(len & 0xFF),
                                              (uint8_t)((len >> 8) & 0xFF) };
                            codegen_emit(gen, lb, 2);
                            codegen_emit(gen, str_buf, len);
                        } else if (gen->string_format == 2) {
                            codegen_emit(gen, str_buf, len);
                            uint8_t z = 0;
                            codegen_emit(gen, &z, 1);
                        } else {
                            codegen_emit(gen, str_buf, len);
                        }
                    } else {
                        codegen_emit(gen, str_buf, len);
                    }
                    p = after;
                } else {
                    /* Expression item: up to the next top-level comma. */
                    const char *e = strchr(p, ',');
                    char expr_buf[1024];
                    size_t n = e ? (size_t)(e - p) : strlen(p);
                    if (n >= sizeof(expr_buf)) n = sizeof(expr_buf) - 1;
                    memcpy(expr_buf, p, n);
                    expr_buf[n] = 0;
                    p = e ? e : p + strlen(p);

                    expr_evaluate(expr_buf, expr_ctx, &expr_result);
                    dd_data_select(expr_buf, expr_ctx, &expr_result);   /* ASM-68 */
                    /* Ledger ASM-10: a value that divided by zero is not a value. */
                    if (expr_result.div_zero) {
                        codegen_error(gen, line->line_number,
                                      "division or modulus by zero in data operand");
                        gen->fatal_errors++;
                        break;
                    }
                    /* Ledger ASM-30: located and non-fatal. A 32-bit wrap is legal in
                     * hand-written mask arithmetic, so this warns; before, the wrapped
                     * constant went into the data with nothing on stderr. */
                    if (expr_result.arith_overflow) {
                        codegen_warning(gen, line->line_number,
                                        "signed 32-bit overflow in data operand; "
                                        "using the wrapped value $%08X",
                                        (unsigned)expr_result.value);
                    }
                    /* Ledger ASM-66.  A byte of an address is relocated like
                     * any other field: `dc.b FirstHand>>16` (TextEdit
                     * debug.aii) is the bank of a label, and with no record
                     * the loader left it 0 wherever the segment loaded.  The
                     * same rule as the `dc iN` path above: the expression's
                     * relocatability decides, at one byte. */
                    dd_unresolved_extern(gen, line->line_number, &expr_result,
                                         expr_buf, true);
                    if (gen->pass == 2 && !expr_result.is_symdiff &&
                        (expr_result.is_external || expr_result.is_relocatable)) {
                        uint32_t seg_rel_off = dd_reloc_off(gen);
                        if ((expr_result.is_external || expr_result.ext_in_expr) &&
                            expr_result.external_name[0]) {
                            if (gen->out_seg &&
                                !gen->layout_only)
                                codegen_add_extern_expr(gen,
                                    seg_rel_off, 1, (uint8_t)expr_result.reloc_shift, &expr_result);
                        } else if (expr_result.segment != 0 &&
                                   expr_result.segment != gen->segment) {
                            codegen_reloc_interseg(gen, seg_rel_off, 1,
                                expr_result.segment, (uint32_t)expr_result.value,
                                expr_result.reloc_shift, &expr_result);
                        } else if (expr_result.segment != 0 &&
                                   !gen->temporg_active) {
                            codegen_reloc(gen, seg_rel_off, 1,
                                (uint32_t)expr_result.value,
                                expr_result.reloc_shift, &expr_result);
                        }
                    }
                    /* Opus 5.6 audit (v3.0.1): a constant that fits neither
                     * 0..255 nor -128..-1 was truncated silently. */
                    /* An absolute symbol used as DC.B is the low-byte idiom
                     * (Monitor CP.TABLES: DC.B USERCOLOR, where the symbol is a
                     * banked address).  Only a numeric literal is diagnosed. */
                    bool dcb_symbol = false;
                    for (const char *q = expr_buf; *q; q++) {
                        if ((*q >= 'A' && *q <= 'Z') || (*q >= 'a' && *q <= 'z') || *q == '_') {
                            bool hex = false;
                            const char *b = q;
                            while (b > expr_buf && ((b[-1] >= '0' && b[-1] <= '9') ||
                                   (b[-1] >= 'A' && b[-1] <= 'F') || (b[-1] >= 'a' && b[-1] <= 'f')))
                                b--;
                            if (b > expr_buf && b[-1] == '$') hex = true;
                            if (!hex) { dcb_symbol = true; break; }
                        }
                    }
                    if (!dcb_symbol && gen->pass == 2 && expr_result.is_resolved &&
                        !expr_result.is_relocatable && !expr_result.is_external &&
                        !expr_result.ext_in_expr &&
                        (expr_result.value > 255 || expr_result.value < -128)) {
                        codegen_error(gen, line->line_number,
                                      "DC.B value %d does not fit a byte (-128..255)",
                                      (int)expr_result.value);
                        gen->fatal_errors++;
                    }
                    uint8_t val = (uint8_t)(expr_result.value & 0xFF);
                    codegen_emit(gen, &val, 1);
                }

                while (*p && DIR_ISSPACE(*p)) p++;
                if (*p == ',') p++;
            }
            break;
        }

        case DIR_DW:
        case DIR_DA: {
            /* ROSETTA_DC_A_ADDR (SIG-018, byte-confirmed): DC.A / DA is ORCA/M's
             * 24-bit ADDRESS directive (3 bytes), NOT a 2-byte word. The directive
             * table grouped DC.A/DA onto DIR_DA -> this DIR_DW (2-byte) path, while
             * the sibling ADR maps to the 3-byte DIR_DL. So the GS/OS System Call
             * Manager's `exec` script macro (gsos.macros.src: DC.B $E0 ; DC.A
             * &handler) emitted a 4-byte entry instead of 5; the following
             * `end_script` DC.B $00 terminator then fell inside the $E0 entry's
             * 4-byte play_script advance (sc_size[$E]=4) and was consumed -> the
             * call's validation script had NO terminator -> check_call /
             * continue_script looped forever (get_boot_vol $28 + every script that
             * ends in `exec`, ~37 sites; = the SIG-013 "~40B descriptor deficit").
             * ON: DC.A/DA emit 3 bytes with a size-3 relocation -- the handler is a
             * relocatable scm_main label, so the linker/makebin must apply the
             * $D000 seg org (the no-reloc ADR/DIR_DL path drops it -> $00139A not
             * $00E39A). Only the `exec` macro uses DC.A in the kernel (0 other
             * DC.A/DA/ADR in SCM/GQuit/Init3), so the blast radius is exactly the
             * script entries.
             *
             * Ledger ASM-57: this is now the DEFAULT, and the env flag is a
             * no-op kept so existing scripts that set it keep working.
             *
             * Apple's own source settles the width, inline, in a SmartPort
             * parameter block (`GS.OS/P8/MliSrc.aii`, mirrored at
             * `docs/api/gsos/P8/MliSrc.aii`):
             *
             *     StatParms   dc.b  3   ; Parameter count
             *     sp_unitnum  dc.b  0   ; SmartPort unit number
             *     sp_bufptr   dc.w  0   ; Data buffer pointer
             *     sp_blknum   dc.a  0   ; Block number (3 bytes)
             *
             * 1 + 1 + 2 + 3 = seven bytes.  Emitting two made it six, truncated
             * the block number to 16 bits, and misaligned everything after it.
             *
             * It stayed default-OFF because turning it on moves corpus baseline
             * hashes.  That is the wrong test to weigh it against: those hashes
             * are Rosetta's own output (category (b)), so they recorded the
             * defect rather than contradicting it.  The two byte-diff references
             * that DO have an external oracle contain no `DC.A` at all -- checked
             * -- so nothing byte-verified against Apple moves either way.
             *
             * The reason the workaround existed instead of a fix -- that the
             * 3-byte ADR/DIR_DL path dropped its relocation -- was closed by
             * ASM-56. */
            const size_t dsize = (dir == DIR_DA) ? 3 : 2;
            const char *p = operand;
            bool dw_first_item = true;
            while (*p) {
                while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                if (!*p) break;

                /* Ledger ASM-126.  A string longer than a word in `dc.w` is its
                 * characters, in order.  A.U.G/Installer/Main.asm:
                 *     Pathname dc.w PathnameEnd-Pathname-1,'9:SCRIPTS:'
                 * is `0B 00 "9:SCRIPTS:"` in Apple's Installer.  It was evaluated as
                 * a packed constant and its low word kept (`3A 53`), and the
                 * operand split at a comma inside the quotes.  Measured: an
                 * even-length string, AsIs or beside another operand.  An odd
                 * length (padding) and a lone string under STRING PASCAL/C/GS
                 * (framing in a word field) are not measured and are refused.
                 * One or two characters keep their numeric meaning. */
                if (dir == DIR_DW && (*p == DIR_SQUOTE || *p == DIR_DQUOTE)) {
                    uint8_t sbuf[1024];
                    size_t slen = 0;
                    const char *after = NULL;
                    if (parse_string_operand_ex(p, sbuf, sizeof sbuf, &slen, false, &after) == 0) {
                        const char *q = after;
                        while (*q && DIR_ISSPACE(*q)) q++;
                        /* Ledger ASM-153: two characters fill the word in
                         * reading order too -- GS.OS Loader Data.a `boot_flag
                         * dc.w 'GB'` is `47 42` in Apple's SYSTEM/GS.OS.  Under
                         * STRING PASCAL/C/GS or MSB ON a two-character word is not
                         * measured and keeps the numeric path. */
                        if ((*q == ',' || !*q) &&
                            (slen > 2 || (slen == 2 && gen->string_format == 0 && !gen->msb_on))) {
                            bool lone = dw_first_item && !*q;
                            if (slen & 1) {
                                codegen_error(gen, line->line_number,
                                    "dc.w with a %zu-character string: the padding of an "
                                    "odd-length string in a word field is not measured", slen);
                                gen->fatal_errors++;
                                break;
                            }
                            if (lone && gen->string_format != 0) {
                                codegen_error(gen, line->line_number,
                                    "dc.w with a lone string under STRING PASCAL/C/GS: its "
                                    "framing in a word field is not measured");
                                gen->fatal_errors++;
                                break;
                            }
                            codegen_emit(gen, sbuf, slen);
                            p = (*q == ',') ? q + 1 : q;
                            dw_first_item = false;
                            continue;
                        }
                    }
                }
                dw_first_item = false;

                /* Ledger ASM-54.  An expression FUNCTION's argument list contains
                 * commas, and `strchr(p, ',')` cuts at the first one wherever it
                 * is: `DW &SEGREF(SEGB,$0004)` became `&SEGREF(SEGB` -- reported
                 * by ASM-52 as an unresolved external and assembled as
                 * `00 00 04 00`, two entries where the source wrote one.
                 *
                 * Scoped to operands that START with `&`, and deliberately so.
                 * Tracking paren depth over every operand moved
                 * `GSToolbox/ControlMgr/ControlMgr.asm`, whose data operands carry
                 * trailing comments like `(added oct 3 88)` -- parens in prose are
                 * not syntax, and counting them changes where the split lands.  A
                 * macro variable `&name` has no parens, so it still stops at the
                 * first comma exactly as before. */
                const char *end;
                /* DSM-80: `^&SEGREF(seg,off)`, the bank word of a foreign
                 * address, carries the same argument list behind a `^`. */
                if (*p == '&' || (*p == '^' && p[1] == '&')) {
                    end = NULL;
                    int pdepth = 0;
                    for (const char *q = p; *q; q++) {
                        if (*q == '(') pdepth++;
                        else if (*q == ')') { if (pdepth > 0) pdepth--; }
                        else if (*q == ',' && pdepth == 0) { end = q; break; }
                    }
                } else {
                    end = strchr(p, ',');
                }
                char expr_buf[1024];
                if (end) {
                    size_t len = end - p;
                    if (len >= sizeof(expr_buf)) len = sizeof(expr_buf) - 1;
                    strncpy(expr_buf, p, len);
                    expr_buf[len] = '\0';
                    p = end + 1;
                } else {
                    safe_strcpy(expr_buf, p, sizeof(expr_buf));
                    p += strlen(p);
                }

                expr_evaluate(expr_buf, expr_ctx, &expr_result);
                dd_data_select(expr_buf, expr_ctx, &expr_result);   /* ASM-68 */
                /* Ledger ASM-10: a data value that divided by zero is not a value. */
                if (expr_result.div_zero) {
                    codegen_error(gen, line->line_number,
                                  "division or modulus by zero in data operand");
                    gen->fatal_errors++;
                    break;
                }
                /* Ledger ASM-30: located and non-fatal. A 32-bit wrap is legal in
                 * hand-written mask arithmetic, so this warns; before, the wrapped
                 * constant went into the data with nothing on stderr. */
                if (expr_result.arith_overflow) {
                    codegen_warning(gen, line->line_number,
                                    "signed 32-bit overflow in data operand; "
                                    "using the wrapped value $%08X",
                                    (unsigned)expr_result.value);
                }
                dd_unresolved_extern(gen, line->line_number, &expr_result, expr_buf, true);
                uint32_t wvalue = (uint32_t)expr_result.value;
                /* Opus 5.6 audit (v3.0.1): 'DC.W 70000' was truncated to
                 * $1170 with exit 0.  A constant must fit -32768..65535. */
                if (gen->pass == 2 && dir == DIR_DW && expr_result.is_resolved &&
                    !expr_result.is_relocatable && !expr_result.is_external &&
                    !expr_result.ext_in_expr &&
                    (expr_result.value > 65535 || expr_result.value < -32768)) {
                    codegen_error(gen, line->line_number,
                                  "DC.W value %d does not fit a 16-bit word (-32768..65535)",
                                  (int)expr_result.value);
                    gen->fatal_errors++;
                }

                /* Relocate ONLY a lone relocatable/external symbol (size 2), so a
                 * 16-bit dispatch-table pointer — e.g. an FST's `cmd_tbl DC.W create`
                 * / `sys_tbl DC.W startup` reached by `jmp (tbl-2,x)` — is fixed up to
                 * the loaded routine's bank offset after a multi-segment merge.
                 * is_bare_symbol is FALSE for constants and for label-arithmetic, so
                 * the `dc.w EndAddr-(const*N)` form that an earlier BLANKET reloc
                 * attempt corrupted still emits raw bytes with no reloc. */
                /* Ledger ASM-60.  `label +/- constant` is a single relocatable base
                 * with a folded addend, and it must relocate exactly as the bare
                 * label does -- the addend rides in the field (intra-segment) or in
                 * `segoff` (inter-segment).  It did not: `is_bare_symbol` gated
                 * this block, and by default a `dc.w Proc-1` dispatch entry
                 * assembled to its segment offset with no record.  Instruction
                 * operands with the same expression always relocated.  The
                 * ROSETTA_DCW_LABEL_RELOC off switch was removed by ASM-184. */
                bool dcw_addend_reloc = !expr_result.is_bare_symbol &&
                    !expr_result.is_external && expr_result.is_relocatable;
                if (gen->pass == 2 &&
                    ((expr_result.is_bare_symbol &&
                      (expr_result.is_external || expr_result.is_relocatable)) ||
                     dcw_addend_reloc || expr_result.orca_postfix_len)) {   /* ASM-229 */
                    /* SEGMENT-DATA-RELATIVE reloc offset (subtract the segment
                     * ORG from the load-biased running PC; the value is emitted
                     * at gen->pc below, before its size advance).  == gen->pc for
                     * org 0, so byte-identical for the default corpus; mirrors the
                     * HDR_XSEG / SYMDIFF data-relative offsets a few lines below. */
                    uint32_t seg_rel_off = dd_reloc_off(gen);
                    if ((expr_result.is_external ||
                                 (expr_result.ext_in_expr && !expr_result.is_symdiff)) &&
                                expr_result.external_name[0]) {
                        if (gen->out_seg &&
                            !gen->layout_only) {  /* SIG-014/021 */
                            codegen_add_extern_expr(gen, seg_rel_off, dsize,
                                (uint8_t)expr_result.reloc_shift, &expr_result);
                        }
                    } else if (expr_result.segment != 0 &&
                        expr_result.segment != gen->segment) {
                        codegen_reloc_interseg(gen, seg_rel_off, dsize,
                            expr_result.segment, wvalue, expr_result.reloc_shift, &expr_result);
                    } else if (!gen->temporg_active) {
                        codegen_reloc(gen, seg_rel_off, dsize, wvalue,
                            expr_result.reloc_shift, &expr_result);
                    }
                }

                /* DCW_LABEL_RELOC: a DC.W
                 * whose operand is `localLabel +/- const` (is_bare_symbol FALSE, but a
                 * SINGLE relocatable base in the CURRENT segment survives — expr net
                 * reloc count +1) must STILL carry the segment load-org relocation,
                 * exactly like a bare `dc.w label`. The is_bare_symbol gate above skipped
                 * it, so the segment-relative value was emitted un-relocated — the high
                 * byte dropped the +$D000 load-org. The ExpressLoad `quick_jump` dispatch
                 * table (ExpressLoad.a:3325 `dc.w one_byte-1 / two_byte-1 / ...`) then
                 * held $0Axx not $DAxx, so patch_it's `lda >quick_jump-2,x / pha / rts`
                 * RTS-wild-jumped into $01/0Axx ($00) -> BRK -> the owned GS/OS boot
                 * crashed in ExpressLoad relocation-apply (POKE $0A->$DA boot-forward
                 * confirmed causal, +7.6x). Emit the SAME-segment reloc (mirror the bare
                 * path; wvalue = the segment-relative `label-const`, the loader adds the
                 * base). `label2-label1` folds to ABSOLUTE (is_relocatable FALSE) so is
                 * unaffected.  ASM-60: the same-segment and different-segment
                 * cases are both emitted by the block above (with the segment-
                 * relative offset, which this used not to subtract).  ASM-184
                 * removed the ROSETTA_HDR_XSEG DC.W interseg path here: with the
                 * block above unconditional its condition could not hold. */

                /* Ledger ASM-185.  A difference of two labels in this segment
                 * (`DC.W end-start`) is folded to a constant with no relocation
                 * record (is_symdiff above).  That is exact: both labels move with
                 * the segment, so the linked value cannot change.  The removed
                 * ROSETTA_SYMDIFF_RELOC also wrote a two-label EXPR for it, on the
                 * claim that AsmIIGS does; no Apple-built object available shows
                 * that, and the linked bytes were the same either way.  A
                 * difference the assembler cannot cancel (an import, or two
                 * segments) goes to the linker by ledger ASM-71. */

                /* R3 ROSETTA_TRACE_SYM: reloc record + final bytes for a watched DW/DA value. */
                if (getenv("ROSETTA_TRACE_SYM") && gen->pass == 2 && !gen->layout_only) {
                    char lead[128];
                    trace_lead_sym(expr_buf, lead, sizeof(lead));
                    const char *who = NULL;
                    if (lead[0] && trace_sym_want(lead, gen->pc)) who = lead;
                    else if (expr_result.external_name[0] &&
                             trace_sym_want(expr_result.external_name, gen->pc))
                        who = expr_result.external_name;
                    if (who) {
                        const char *file = gen->current_file ? gen->current_file : "?";
                        char key[320];
                        snprintf(key, sizeof(key), "W|%s|%s:%d", who, file, line->line_number);
                        if (trace_seen_once(key)) {
                            bool bare = expr_result.is_bare_symbol;
                            const char *rtype = (bare && expr_result.is_external && expr_result.external_name[0]) ? "extern-ref"
                                : (bare && expr_result.segment != 0 && expr_result.segment != gen->segment) ? "INTERSEG"
                                : (bare && expr_result.segment != 0) ? "cRELOC" : "none(abs)";
                            char hex[80]; int hl = 0;
                            for (size_t b = 0; b < dsize && hl < (int)sizeof(hex) - 4; b++)
                                hl += snprintf(hex + hl, sizeof(hex) - hl, "%02X ",
                                               (unsigned)((wvalue >> (b*8)) & 0xFF));
                            fprintf(stderr,
                                "[TRACE_SYM] %s  RELOC(DA) %s segoff=$%06X size=%u shift=%d target=$%X tseg=%u"
                                "  BYTES: %s @ %s:%d\n",
                                who, rtype, (unsigned)gen->pc, (unsigned)dsize,
                                (int)expr_result.reloc_shift, (unsigned)wvalue, expr_result.segment,
                                hex, file, line->line_number);
                        }
                    }
                }

                uint8_t bytes[3];
                write_u24_le(bytes, wvalue & 0xFFFFFF);   /* low `dsize` bytes emitted */
                codegen_emit(gen, bytes, dsize);
            }
            break;
        }

        case DIR_DL: {
            const char *p = operand;
            while (*p) {
                while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                if (!*p) break;

                /* Ledger ASM-54.  An expression FUNCTION's argument list contains
                 * commas, and `strchr(p, ',')` cuts at the first one wherever it
                 * is: `DW &SEGREF(SEGB,$0004)` became `&SEGREF(SEGB` -- reported
                 * by ASM-52 as an unresolved external and assembled as
                 * `00 00 04 00`, two entries where the source wrote one.
                 *
                 * Scoped to operands that START with `&`, and deliberately so.
                 * Tracking paren depth over every operand moved
                 * `GSToolbox/ControlMgr/ControlMgr.asm`, whose data operands carry
                 * trailing comments like `(added oct 3 88)` -- parens in prose are
                 * not syntax, and counting them changes where the split lands.  A
                 * macro variable `&name` has no parens, so it still stops at the
                 * first comma exactly as before. */
                const char *end;
                /* DSM-80: `^&SEGREF(seg,off)`, the bank word of a foreign
                 * address, carries the same argument list behind a `^`. */
                if (*p == '&' || (*p == '^' && p[1] == '&')) {
                    end = NULL;
                    int pdepth = 0;
                    for (const char *q = p; *q; q++) {
                        if (*q == '(') pdepth++;
                        else if (*q == ')') { if (pdepth > 0) pdepth--; }
                        else if (*q == ',' && pdepth == 0) { end = q; break; }
                    }
                } else {
                    end = strchr(p, ',');
                }
                char expr_buf[1024];
                if (end) {
                    size_t len = end - p;
                    if (len >= sizeof(expr_buf)) len = sizeof(expr_buf) - 1;
                    strncpy(expr_buf, p, len);
                    expr_buf[len] = '\0';
                    p = end + 1;
                } else {
                    safe_strcpy(expr_buf, p, sizeof(expr_buf));
                    p += strlen(p);
                }

                expr_evaluate(expr_buf, expr_ctx, &expr_result);
                dd_data_select(expr_buf, expr_ctx, &expr_result);   /* ASM-68 */
                /* Ledger ASM-10: a data value that divided by zero is not a value. */
                if (expr_result.div_zero) {
                    codegen_error(gen, line->line_number,
                                  "division or modulus by zero in data operand");
                    gen->fatal_errors++;
                    break;
                }
                /* Ledger ASM-30: located and non-fatal. A 32-bit wrap is legal in
                 * hand-written mask arithmetic, so this warns; before, the wrapped
                 * constant went into the data with nothing on stderr. */
                if (expr_result.arith_overflow) {
                    codegen_warning(gen, line->line_number,
                                    "signed 32-bit overflow in data operand; "
                                    "using the wrapped value $%08X",
                                    (unsigned)expr_result.value);
                }
                dd_unresolved_extern(gen, line->line_number, &expr_result, expr_buf, true);
                uint32_t value = (uint32_t)expr_result.value & 0xFFFFFFu;

                /* Ledger ASM-56.  `ADR` emitted its three bytes and NO relocation,
                 * so a 3-byte pointer field kept its segment-relative value and was
                 * never fixed up.  The sibling `ADRL`/`DC.L` path (DIR_DL4, just
                 * below) has always relocated, and `DC.W` does too, so ADR was the
                 * one address directive that silently did not -- with exit 0 and a
                 * field that reads as a plausible low address.
                 *
                 * This was already KNOWN and worked around rather than fixed: the
                 * DIR_DW/DIR_DA comment above records `the no-reloc ADR/DIR_DL path
                 * drops it -> $00139A not $00E39A`, and `ROSETTA_DC_A_ADDR` exists
                 * to route DC.A somewhere else because of it.
                 *
                 * Blast radius measured before changing it: the GS/OS source tree
                 * contains **zero** `ADR` uses (131 `DC.A`, 3 `DA`, both of which
                 * route to DIR_DW), so no corpus hash and no byte-diff reference
                 * moves.  That is also why nothing caught it.
                 *
                 * Branch order and call signatures mirror DIR_DL4 exactly, with the
                 * size hardwired to 3. */
                bool adr_expr_reloc = !expr_result.is_bare_symbol &&
                    !expr_result.is_external && expr_result.is_relocatable;   /* ASM-60 */
                if (gen->pass == 2 &&
                    ((expr_result.is_bare_symbol &&
                      (expr_result.is_external || expr_result.is_relocatable)) ||
                     adr_expr_reloc)) {
                    uint32_t seg_rel_off = dd_reloc_off(gen);
                    if ((expr_result.is_external ||
                                 (expr_result.ext_in_expr && !expr_result.is_symdiff)) &&
                                expr_result.external_name[0]) {
                        if (gen->out_seg &&
                            !gen->layout_only) {
                            codegen_add_extern_expr(gen, seg_rel_off, 3,
                                (uint8_t)expr_result.reloc_shift, &expr_result);
                        }
                    } else if (expr_result.segment != 0 &&
                        expr_result.segment != gen->segment) {
                        codegen_reloc_interseg(gen, seg_rel_off, 3,
                            expr_result.segment, value, expr_result.reloc_shift, &expr_result);
                    } else if (!gen->temporg_active) {
                        codegen_reloc(gen, seg_rel_off, 3, value,
                            expr_result.reloc_shift, &expr_result);
                    }
                }

                uint8_t bytes[3];
                write_u24_le(bytes, value);
                codegen_emit(gen, bytes, 3);
            }
            break;
        }

        case DIR_DL4: {
            /* 4-byte long: DC.L / DL / LONG / ADRL.  Unlike DIR_DL (3-byte ADR),
             * a LONE relocatable/external symbol operand emits a relocation, so
             * pointer fields — e.g. an FST dispatch header's `DC.L appl_call` —
             * are fixed up to the loaded address.  Constants ($01000000, 0) and
             * label-arithmetic (EndAddr-Start) carry is_bare_symbol=false and
             * stay un-relocated, preserving the DIR_DW behaviour (see ~line 315). */
            const char *p = operand;
            while (*p) {
                while (*p && DIR_ISSPACE(*p)) p++;
                if (!*p) break;

                /* Ledger ASM-153.  A four-character literal in `dc.l` is its
                 * characters in reading order: AppleShare Data.aii's FileTypes
                 * (`dc.l 'MIDI'`, via its ftype macro) is `4D 49 44 49` in
                 * Apple's APPLESHARE.FST; the packed constant stored it
                 * reversed (`IDIM`).  Other lengths are not measured and keep
                 * the numeric path, as does MSB ON (not measured). */
                if (*p == DIR_SQUOTE || *p == DIR_DQUOTE) {
                    uint8_t sbuf[16];
                    size_t slen = 0;
                    const char *after = NULL;
                    if (parse_string_operand_ex(p, sbuf, sizeof sbuf, &slen, false, &after) == 0 &&
                        slen == 4 && !gen->msb_on) {
                        const char *q = after;
                        while (*q && DIR_ISSPACE(*q)) q++;
                        if (*q == ',' || !*q || *q == ';') {
                            codegen_emit(gen, sbuf, 4);
                            p = (*q == ',') ? q + 1 : q + strlen(q);
                            continue;
                        }
                    }
                }

                /* Ledger ASM-54.  An expression FUNCTION's argument list contains
                 * commas, and `strchr(p, ',')` cuts at the first one wherever it
                 * is: `DW &SEGREF(SEGB,$0004)` became `&SEGREF(SEGB` -- reported
                 * by ASM-52 as an unresolved external and assembled as
                 * `00 00 04 00`, two entries where the source wrote one.
                 *
                 * Scoped to operands that START with `&`, and deliberately so.
                 * Tracking paren depth over every operand moved
                 * `GSToolbox/ControlMgr/ControlMgr.asm`, whose data operands carry
                 * trailing comments like `(added oct 3 88)` -- parens in prose are
                 * not syntax, and counting them changes where the split lands.  A
                 * macro variable `&name` has no parens, so it still stops at the
                 * first comma exactly as before. */
                const char *end;
                /* DSM-80: `^&SEGREF(seg,off)`, the bank word of a foreign
                 * address, carries the same argument list behind a `^`. */
                if (*p == '&' || (*p == '^' && p[1] == '&')) {
                    end = NULL;
                    int pdepth = 0;
                    for (const char *q = p; *q; q++) {
                        if (*q == '(') pdepth++;
                        else if (*q == ')') { if (pdepth > 0) pdepth--; }
                        else if (*q == ',' && pdepth == 0) { end = q; break; }
                    }
                } else {
                    end = strchr(p, ',');
                }
                char expr_buf[1024];
                if (end) {
                    size_t len = end - p;
                    if (len >= sizeof(expr_buf)) len = sizeof(expr_buf) - 1;
                    strncpy(expr_buf, p, len);
                    expr_buf[len] = '\0';
                    p = end + 1;
                } else {
                    safe_strcpy(expr_buf, p, sizeof(expr_buf));
                    p += strlen(p);
                }

                expr_evaluate(expr_buf, expr_ctx, &expr_result);
                dd_data_select(expr_buf, expr_ctx, &expr_result);   /* ASM-68 */
                /* Ledger ASM-10: a data value that divided by zero is not a value. */
                if (expr_result.div_zero) {
                    codegen_error(gen, line->line_number,
                                  "division or modulus by zero in data operand");
                    gen->fatal_errors++;
                    break;
                }
                /* Ledger ASM-30: located and non-fatal. A 32-bit wrap is legal in
                 * hand-written mask arithmetic, so this warns; before, the wrapped
                 * constant went into the data with nothing on stderr. */
                if (expr_result.arith_overflow) {
                    codegen_warning(gen, line->line_number,
                                    "signed 32-bit overflow in data operand; "
                                    "using the wrapped value $%08X",
                                    (unsigned)expr_result.value);
                }
                dd_unresolved_extern(gen, line->line_number, &expr_result, expr_buf, true);
                uint32_t value = (uint32_t)expr_result.value;

                /* Relocate ONLY a lone relocatable/external symbol.  gen->pc is the
                 * field offset, captured BEFORE codegen_emit advances it.  Branch
                 * order (external -> interseg -> intra) and the call signatures are
                 * the proven DC A4 path (above), with size hardwired to 4.
                 *
                 * ASM-60: a 4-byte POINTER field whose
                 * operand is `relocatable_label +/- constant` — e.g. the System
                 * Loader's `CallTable: DC.L LoaderInit-1` (the -1 is the RTL-adds-1
                 * dispatch convention).  is_bare_symbol is FALSE for such
                 * label-arithmetic, so the base gate above drops the reloc and the
                 * raw segment OFFSET ($B9) survives into the moveblock'd restart
                 * segment -> the toolbox dispatch jumps to $00BA (zeroed ZP) -> BRK.
                 * A `labelA-labelB` DIFFERENCE stays is_relocatable=FALSE (the two
                 * bases cancel, expressions.c net==0/reloc_terms>=2), so ONLY a
                 * single surviving relocatable base (net==1) reaches here.  Emit the
                 * same intra/interseg reloc the bare path would, with the folded
                 * value (label_off +/- const) as the segment-relative reloc value. */
                /* Ledger ASM-60: default ON.  `TTCallTable: dc.L TextBootInit-1`
                 * in Apple's `Patch/Patch2/text.tools` assembled to `04 00 00 00`
                 * with no record -- the whole tool-set call table pointed at small
                 * integers -- and the corpus baseline had blessed it.  The
                 * ROSETTA_DL_RELOC_EXPR off switch was removed by ASM-184. */
                bool dl_expr_reloc = !expr_result.is_bare_symbol &&
                    !expr_result.is_external && expr_result.is_relocatable;
                if (gen->pass == 2 &&
                    ((expr_result.is_bare_symbol &&
                      (expr_result.is_external || expr_result.is_relocatable)) ||
                     dl_expr_reloc)) {
                    /* SEGMENT-DATA-RELATIVE reloc offset (subtract the segment ORG
                     * from the load-biased running PC; the field is emitted at
                     * gen->pc below, before its size advance).  == gen->pc for org 0,
                     * so byte-identical for the default corpus; mirrors the fixed
                     * DC.W bare path above.  DC.L pointer fields (FST dispatch
                     * `DC.L appl_call`, System Loader `CallTable: DC.L LoaderInit-1`)
                     * in a NONZERO-ORG GS/OS segment previously recorded org-biased
                     * reloc offsets — the OMF fixups landed off the field. */
                    uint32_t seg_rel_off = dd_reloc_off(gen);
                    if ((expr_result.is_external ||
                                 (expr_result.ext_in_expr && !expr_result.is_symdiff)) &&
                                expr_result.external_name[0]) {
                        if (gen->out_seg &&
                            !gen->layout_only) {  /* SIG-014/021 */
                            codegen_add_extern_expr(gen, seg_rel_off, 4,
                                (uint8_t)expr_result.reloc_shift, &expr_result);
                        }
                    } else if (expr_result.segment != 0 &&
                        expr_result.segment != gen->segment) {
                        codegen_reloc_interseg(gen, seg_rel_off, 4,
                            expr_result.segment, value, expr_result.reloc_shift, &expr_result);
                    } else if (!gen->temporg_active) {
                        codegen_reloc(gen, seg_rel_off, 4, value,
                            expr_result.reloc_shift, &expr_result);
                    }
                }

                uint8_t bytes[4];
                for (int i = 0; i < 4; i++) bytes[i] = (value >> (i * 8)) & 0xFF;
                codegen_emit(gen, bytes, 4);
            }
            break;
        }

        case DIR_DS: {
            /* Merlin / common 6502 assemblers: DS count[,fill]
             *
             * The fill was previously SILENTLY IGNORED: expr_evaluate stopped at
             * the comma (count only) and pass 2 always emitted zeros. That made
             * `DS 4,$AA` assemble as four $00 with exit 0 -- the same silent-wrong
             * class as a zeroed operand. Honour the fill when present; bare
             * `DS n` still zeros (Merlin default). */
            uint8_t ds_fill = 0;
            const char *count_operand = operand;
            char ds_count_buf[256];
            if (operand && *operand) {
                const char *c = operand;
                int paren = 0;
                for (; *c; c++) {
                    if (*c == '(') paren++;
                    else if (*c == ')') { if (paren > 0) paren--; }
                    else if (*c == ',' && paren == 0) {
                        size_t n = (size_t)(c - operand);
                        if (n >= sizeof(ds_count_buf)) n = sizeof(ds_count_buf) - 1;
                        memcpy(ds_count_buf, operand, n);
                        ds_count_buf[n] = '\0';
                        count_operand = ds_count_buf;
                        const char *f = c + 1;
                        while (*f && DIR_ISSPACE(*f)) f++;
                        if (*f) {
                            expr_result_t fill_res;
                            memset(&fill_res, 0, sizeof(fill_res));
                            expr_evaluate(f, expr_ctx, &fill_res);
                            /* Ledger ASM-10: a data value that divided by zero is not a value. */
                            if (fill_res.div_zero) {
                                codegen_error(gen, line->line_number,
                                              "division or modulus by zero in data operand");
                                gen->fatal_errors++;
                                break;
                            }
                            /* Ledger ASM-30: located and non-fatal. A 32-bit wrap is legal in
                             * hand-written mask arithmetic, so this warns; before, the wrapped
                             * constant went into the data with nothing on stderr. */
                            if (fill_res.arith_overflow) {
                                codegen_warning(gen, line->line_number,
                                                "signed 32-bit overflow in data operand; "
                                                "using the wrapped value $%08X",
                                                (unsigned)fill_res.value);
                            }
                            if (!fill_res.is_resolved && gen->pass == 2) {
                                codegen_error(gen, line->line_number,
                                    "DS fill value unresolved: %s", f);
                                gen->strict_errors++;
                            } else {
                                ds_fill = (uint8_t)(fill_res.value & 0xFF);
                            }
                        }
                        break;
                    }
                }
            }

            expr_evaluate(count_operand, expr_ctx, &expr_result);
            /* Ledger ASM-10: a data value that divided by zero is not a value. */
            if (expr_result.div_zero) {
                codegen_error(gen, line->line_number,
                              "division or modulus by zero in data operand");
                gen->fatal_errors++;
                break;
            }
            /* Ledger ASM-30: located and non-fatal. A 32-bit wrap is legal in
             * hand-written mask arithmetic, so this warns; before, the wrapped
             * constant went into the data with nothing on stderr. */
            if (expr_result.arith_overflow) {
                codegen_warning(gen, line->line_number,
                                "signed 32-bit overflow in data operand; "
                                "using the wrapped value $%08X",
                                (unsigned)expr_result.value);
            }
            uint32_t count = expr_result.value;

            /* "DS recordname" reserves the field span, not the record's origin.
             * An origin-0 name evaluates to 0 and <name>.sizeof is that span.
             * `WindowRecord RECORD -4` evaluates to $FFFFFFFC, which is the
             * origin (GSOS61-41). The bytes occupied are end - origin, the
             * same 6 that `RECORD 0` with the same fields already reserved.
             * The name itself stays the origin. */
            bool ds_from_record = false;
            if (count_operand) {
                const char *p = count_operand;
                while (*p && DIR_ISSPACE(*p)) p++;
                char tok[64]; size_t tl = 0;
                while (p[tl] && !DIR_ISSPACE(p[tl]) &&
                       p[tl] != '*' && p[tl] != '+' && p[tl] != '-' && p[tl] != '/' &&
                       tl < sizeof(tok) - 1) { tok[tl] = p[tl]; tl++; }
                tok[tl] = '\0';
                const char *rest = p + tl;
                while (*rest && DIR_ISSPACE(*rest)) rest++;
                if (tl > 0 && DIR_ISALPHA(tok[0]) && *rest == '\0') {
                    char szp[80];
                    snprintf(szp, sizeof(szp), "%s.sizeof", tok);
                    symbol_t *szs = symtab_lookup(gen->symbols, szp);
                    if (szs) {
                        symbol_t *base_sym = symtab_lookup(gen->symbols, tok);
                        int32_t end = (int32_t)szs->value;
                        int32_t base = base_sym ? (int32_t)base_sym->value : 0;
                        int32_t span = end - base;
                        if (span < 0)
                            span = -span;
                        count = (uint32_t)span;
                        ds_from_record = true;
                    }
                }
            }

            /* Ledger ASM-112.  MPW AsmIIGS, like the MPW 68K assembler, takes a
             * DS with no size suffix as DS.W: NetPrinterCDEV's `udfa ds
             * namelen+5` (namelen 32) is 74 bytes in Apple's rCDEVCode.  A record
             * type operand (`ds Rect`) still reserves one record.  Rosetta's own
             * dialect, which deasmiigs writes, counts bytes, so the MPW rule is
             * opt-in; mpwmake passes --ds-words.  DS.B, RES and BLOCK are bytes. */
            if (gen->ds_words && !ds_from_record &&
                strcasecmp_portable(line->mnemonic, "DS") == 0) {
                count = (count > 0x7FFFFFFFu) ? 0xFFFFFFFFu : count * 2u;
            }

            /* R9: a DS whose SIZE expression is forward-referenced reserves 0
             * bytes on pass 1; if the size symbol becomes DEFINED by pass 2 it
             * reserves N bytes -> every later label drifts between passes,
             * corrupting the OMF with NO diagnostic.  Detect the genuine skew
             * (no false positive on the MPW idiom where the symbol never
             * resolves in either pass): pass 1 RECORDS each unresolved
             * forward-symbol size site; pass 2 fails loud only if the SAME site
             * has since RESOLVED.  The bare-record-name sizeof path is exempt
             * (it resolves through .sizeof, not the scalar expr).  Golden-neutral. */
            if (!ds_from_record && count_operand && *count_operand &&
                !expr_result.is_resolved) {
                /* A genuine forward-referenced SYMBOL: a plain identifier /
                 * arithmetic form with an alphabetic symbol and no MPW function
                 * sigil ('&') or string-literal quote. */
                bool ds_fwd_sym = false;
                {
                    const char *q = count_operand;
                    while (*q == ' ' || *q == '\t') q++;
                    bool has_alpha = false, bad = false;
                    for (const char *r = q; *r; r++) {
                        if (*r == '&' || *r == '\'' || *r == '"') { bad = true; break; }
                        if (DIR_ISALPHA(*r) || *r == '_') has_alpha = true;
                    }
                    ds_fwd_sym = (!bad && has_alpha);
                }
                if (ds_fwd_sym && gen->pass == 1) {
                    codegen_skew_mark(gen, gen->cur_stmt_idx);
                }
            } else if (!ds_from_record && count_operand && *count_operand &&
                       expr_result.is_resolved && gen->pass == 2 &&
                       codegen_skew_seen(gen, gen->cur_stmt_idx)) {
                codegen_error(gen, line->line_number,
                    "DS size must be defined before use "
                    "(forward-referenced size '%s' resolves in pass 2 and "
                    "diverges between passes)", count_operand);
                gen->strict_errors++;
                break;
            }

            /* Ledger ASM-16: this used `set_error` plus `break`, which neither
             * calls codegen_error nor counts -- so `DS -1` (which arrives here as
             * 0xFFFFFFFF) reserved NOTHING and assembly continued with rc=0, and
             * every label after it was at the wrong address. The R5 fix was
             * applied to the .W/.L forms and never back-ported to the byte form. */
            if (dir_count_is_bad(gen, &expr_result, count)) {
                codegen_error(gen, line->line_number,
                              "DS count too large or negative: %u (0x%X)",
                              count, count);
                gen->strict_errors++;
                gen->fatal_errors++;
                break;
            }

            if (gen->in_record) {
                if (gen->record_decrement)
                    gen->record_offset -= count;
                /* Inside RECORD: create recordname.fieldname symbol */
                if (label && *label && gen->record_name[0]) {
                    char field_sym[160];
                    snprintf(field_sym, sizeof(field_sym), "%s.%s",
                            gen->record_name, label);
                    define_record_member(gen, line, field_sym,
                                         gen->record_offset);
                    define_record_bare_member(gen, line, label,
                                              gen->record_offset);
                    gen->record_field_count++;

                    /* Check if operand is a record type (has nested fields).
                     * If so, create nested field symbols for each field of the type.
                     * e.g., if operand is "Point" and we have Point.v, Point.h,
                     * create CursorInfo.location.v, CursorInfo.location.h
                     */
                    char type_prefix[128];
                    /* Trim whitespace from operand to get type name */
                    const char *type_name = operand;
                    while (*type_name && DIR_ISSPACE(*type_name)) type_name++;
                    char type_clean[64];
                    size_t tc_len = 0;
                    while (type_name[tc_len] && !DIR_ISSPACE(type_name[tc_len]) &&
                           tc_len < sizeof(type_clean) - 1) {
                        type_clean[tc_len] = type_name[tc_len];
                        tc_len++;
                    }
                    type_clean[tc_len] = '\0';

                    snprintf(type_prefix, sizeof(type_prefix), "%s.", type_clean);
                    size_t prefix_len = strlen(type_prefix);

                    /* Skip walk unless typename is a known record (same
                     * fast-path as outside-RECORD case above). */
                    char sizeof_probe[80];
                    snprintf(sizeof_probe, sizeof(sizeof_probe), "%s.sizeof",
                            type_clean);
                    bool is_record = (symtab_lookup(gen->symbols,
                                                    sizeof_probe) != NULL);
                    if (is_record) {
                        /* Iterate through symbol table looking for nested fields */
                        for (size_t bi = 0; bi < gen->symbols->bucket_count; bi++) {
                            symbol_t *sym = gen->symbols->buckets[bi];
                            while (sym) {
                                if (strncasecmp(sym->name, type_prefix, prefix_len) == 0) {
                                    /* Found a nested field - create record.field.nestedfield */
                                    char nested_sym[192];
                                    snprintf(nested_sym, sizeof(nested_sym), "%s.%s.%s",
                                            gen->record_name, label, sym->name + prefix_len);
                                    /* Nested field value = field offset + nested offset */
                                    define_record_member(
                                        gen, line, nested_sym,
                                        gen->record_offset + sym->value);

                                    /* Also create field.nestedfield alias for shorthand access
                                     * e.g., ctlRect.top in addition to CustCtlRecord.ctlRect.top
                                     * This allows code to use the shorter form when accessing
                                     * nested record fields via pointers/indirection.
                                     */
                                    char alias_sym[192];
                                    snprintf(alias_sym, sizeof(alias_sym), "%s.%s",
                                            label, sym->name + prefix_len);
                                    /* This is only a convenience shorthand;
                                     * two outer records may legally contain a
                                     * same-named nested field at different
                                     * offsets (MS-DOS VCR vs FCR).  Preserve
                                     * the first unqualified fallback while the
                                     * fully-qualified nested_sym above remains
                                     * authoritative and collision-free. */
                                    if (!symtab_lookup(gen->symbols, alias_sym))
                                        define_record_member(
                                            gen, line, alias_sym,
                                            gen->record_offset + sym->value);
                                }
                                sym = sym->next;
                            }
                        }
                    }
                }
                if (!gen->record_decrement)
                    gen->record_offset += count;
            } else {
                /* Outside RECORD: reserve space and check if operand is a record type.
                 * If "label DS typename" where typename is a record, create
                 * label.fieldname symbols at PC + field_offset.
                 * e.g., "ctlRect DS rect" creates ctlRect.top, ctlRect.left, etc.
                 *
                 * Ledger ASM-69.  These are addresses in this segment, exactly
                 * as `label` is: a private label at the label's address plus
                 * the field offset, refreshed on every pass.  They were one
                 * pass-1 exported equate each -- no relocation, the pass-1
                 * address frozen past any instruction that shrank in pass 2
                 * (the GS.OS Loader's `POpen.fileType` landed $74 bytes
                 * past its storage), and a GEQU nobody asked for.
                 * `ROSETTA_DOTTED_RELOC_ORG` had the relocation without the
                 * refresh; it no longer changes this path.
                 */
                if (label && *label && operand) {
                    /* Extract type name from operand (could be "typename" or a size) */
                    char type_clean[64];
                    const char *type_name = operand;
                    while (*type_name && DIR_ISSPACE(*type_name)) type_name++;
                    size_t tc_len = 0;
                    while (type_name[tc_len] && !DIR_ISSPACE(type_name[tc_len]) &&
                           type_name[tc_len] != '*' && type_name[tc_len] != '+' &&
                           type_name[tc_len] != '-' && type_name[tc_len] != '/' &&
                           tc_len < sizeof(type_clean) - 1) {
                        type_clean[tc_len] = type_name[tc_len];
                        tc_len++;
                    }
                    type_clean[tc_len] = '\0';

                    /* Check if this looks like a type name (starts with letter).
                     *
                     * Fast-path: skip the O(N) symbol-table walk unless typename
                     * is actually a RECORD. ENDR defines typename.sizeof for every
                     * record, so an O(1) lookup for that marker tells us whether
                     * any typename.field symbols exist. Without this check, files
                     * with many "label DS type" lines become O(M*N) against the
                     * whole symbol table (huge once all.macros is loaded).
                     */
                    if (tc_len > 0 && DIR_ISALPHA(type_clean[0])) {
                        char sizeof_probe[80];
                        snprintf(sizeof_probe, sizeof(sizeof_probe), "%s.sizeof",
                                type_clean);
                        bool is_record = (symtab_lookup(gen->symbols,
                                                        sizeof_probe) != NULL);
                        if (is_record) {
                            char type_prefix[128];
                            snprintf(type_prefix, sizeof(type_prefix), "%s.",
                                    type_clean);
                            size_t prefix_len = strlen(type_prefix);

                            /* Walk the symbol table for typename.field entries */
                            for (size_t bi = 0; bi < gen->symbols->bucket_count; bi++) {
                                symbol_t *sym = gen->symbols->buckets[bi];
                                while (sym) {
                                    if (strncasecmp(sym->name, type_prefix, prefix_len) == 0) {
                                        /* Found a field - create label.fieldname */
                                        char field_sym[192];
                                        snprintf(field_sym, sizeof(field_sym), "%s.%s",
                                                label, sym->name + prefix_len);
                                        uint32_t foff = sym->value;
                                        bool is_size = strcasecmp(sym->name + prefix_len,
                                                                  "sizeof") == 0;
                                        symbol_t *fs = symtab_lookup(gen->symbols, field_sym);
                                        if (is_size) {
                                            /* label.sizeof is the template's size. */
                                            if (!fs)
                                                symbol_table_add(gen->symbols, field_sym, foff,
                                                    SYM_EQU | ((int)asmdir_record_member_flags() << 8));
                                        } else {
                                            uint32_t fval = codegen_logical_pc(gen) + foff;
                                            if (!fs)
                                                fs = symbol_table_add(gen->symbols, field_sym, fval,
                                                                      SYM_LABEL);
                                            /* A typed `IMPORT label:Type` left a
                                             * weak offset placeholder; this
                                             * storage-backed definition replaces it. */
                                            if (fs && fs->type == SYM_EQUATE &&
                                                (fs->flags & SYMF_WEAK)) {
                                                fs->type = SYM_LABEL;
                                                expr_symbol_clear_ext_base(fs);   /* ASM-70 */
                                            }
                                            if (fs && fs->type == SYM_LABEL) {
                                                /* Relocatable and private, as a
                                                 * plain label is: not a template
                                                 * member's absolute offset. */
                                                fs->value = fval;
                                                fs->segment = gen->segment;
                                                fs->flags = (symbol_flags_t)(fs->flags &
                                                    ~(SYMF_ABSOLUTE | SYMF_EXPORTED | SYMF_WEAK));
                                            }
                                        }
                                    }
                                    sym = sym->next;
                                }
                            }
                        }
                    }
                }

                if (gen->pass == 2) {
                    /* Ledger ASM-44.  After a backward `org *-N` the PC
                     * sits behind bytes that are already in the segment,
                     * and this DS exists to re-cover them, not to add
                     * more.  Emitting here would both duplicate those
                     * bytes and push every later symbol out of phase.
                     * Consume the rewind first; only the remainder is
                     * new space. */
                    uint32_t emit_count = count;
                    if (gen->ovl_back > 0) {
                        uint32_t covered = gen->ovl_back < count
                                           ? gen->ovl_back : count;
                        gen->ovl_back -= covered;
                        emit_count -= covered;
                    }
                    /* zeros unless DS count,fill was given (Merlin-compatible) */
                    dir_fill_run(gen, emit_count, ds_fill);
                }
                gen->pc += count;
            }
            break;
        }

        case DIR_HEX: {
            uint8_t hex_buf[256];
            size_t len;
            int hrc = parse_hex_operand(operand, hex_buf, sizeof(hex_buf), &len);
            if (hrc == 0) {
                codegen_emit(gen, hex_buf, len);
            } else {
                dir_report_parse_rc(gen, line, "HEX", hrc);
            }
            break;
        }

        case DIR_ASC:
        case DIR_STR: {
            uint8_t str_buf[256];
            size_t len;
            bool high_bit = (dir == DIR_ASC);  /* ASC sets high bit */
            int psrc_1 = parse_string_operand(operand, str_buf, sizeof(str_buf), &len, high_bit);
            if (psrc_1 != 0) {
                /* Ledger ASM-17: a truncated or unterminated literal is an error,
                 * not a shorter string. */
                dir_report_parse_rc(gen, line, "string operand", psrc_1);
                break;
            }
            {
                if (dir == DIR_STR) {
                    /* STR: length-prefixed string */
                    uint8_t len_byte = (uint8_t)len;
                    codegen_emit(gen, &len_byte, 1);
                }
                codegen_emit(gen, str_buf, len);
            }
            break;
        }

        case DIR_DCB: {
            /* Define constant block: DCB count,value */
            uint32_t count = 1;
            uint8_t value = 0;

            /* Parse "count,value"
             *
             * Ledger ASM-41 (2026-08-29):
             * the count slice buffer was 32 bytes, SILENTLY truncating any count
             * expression >= 32 chars mid-SYMBOL -> unresolvable -> a nonsense
             * count. GS/OS GSHeader.a's restart-header pad
             * `dcb.b header_length-(*-zloader_lc_header),0` is 35 chars, so it
             * cut to `header_length-(*-zloader_lc_hea`; that truncated name is
             * undefined, reads 0, and the count became `$30 - (* - 0)` =
             * -118725. The Loader_LC header then emitted 0x25 bytes instead of
             * 0x30 -> relocate_segs (which copies from buffer+$30) loads the
             * whole segment shifted -0xB with a skewed reloc stream -> BRK deep
             * in the loader ($01237A). The Loader segment's own pad expression
             * is 32 chars, so truncation only dropped its closing paren and it
             * still evaluated correctly -- which is why exactly one of the two
             * identical headers broke, and why this looked like a segment bug.
             *
             * The ROSETTA_DCB_LONGEXPR switch that restored the 31-character
             * truncation was removed by ASM-184. */
            const char *comma = strchr(operand, ',');
            if (comma) {
                char count_str[256];
                size_t len = comma - operand;
                if (len > sizeof(count_str) - 1) len = sizeof(count_str) - 1;
                strncpy(count_str, operand, len);
                count_str[len] = '\0';

                expr_evaluate(count_str, expr_ctx, &expr_result);
                count = expr_result.value;

                expr_evaluate(comma + 1, expr_ctx, &expr_result);
                value = (uint8_t)(expr_result.value & 0xFF);
                /* Ledger ASM-114.  MSB ON sets the high bit on a character fill as
                 * on a DC.B string: ATResponder's `msb on / dcb.b 58,'L'` is 58
                 * bytes of $CC in Apple's file.  A numeric fill is left alone. */
                if (gen->msb_on) {
                    const char *f = comma + 1;
                    while (*f && DIR_ISSPACE(*f)) f++;
                    if ((f[0] == '\'' || f[0] == '"') && f[1] && f[2] == f[0]) {
                        const char *e = f + 3;
                        while (*e && DIR_ISSPACE(*e)) e++;
                        if (*e == '\0' || *e == ';')
                            value |= 0x80;
                    }
                }
            } else {
                expr_evaluate(operand, expr_ctx, &expr_result);
                count = expr_result.value;
            }

            /* Ledger ASM-16: this used `set_error` plus `break`, which neither
             * calls codegen_error nor counts -- so `DCB -1` (which arrives here as
             * 0xFFFFFFFF) reserved NOTHING and assembly continued with rc=0, and
             * every label after it was at the wrong address. The R5 fix was
             * applied to the .W/.L forms and never back-ported to the byte form. */
            if (dir_count_is_bad(gen, &expr_result, count)) {
                codegen_error(gen, line->line_number,
                              "DCB count too large or negative: %u (0x%X)",
                              count, count);
                gen->strict_errors++;
                gen->fatal_errors++;
                break;
            }

            /* Ledger ASM-167.  A quoted fill is a string constant, and under
             * STRING PASCAL / C / GSOS each copy is that string in the current
             * format, as DC.B gives a lone string.  SCSIM.Header's `string
             * pascal` / `pad dcb.b 20,' '` is twenty `01 20` pairs, forty bytes,
             * in Apple's listing and SCSI.MANAGER.  ASIS, and a numeric fill,
             * stay `count` copies of one byte. */
            if (comma && gen->string_format != 0) {
                const char *f = comma + 1;
                uint8_t sbuf[256];
                size_t slen = 0;
                const char *after = NULL;
                while (*f && DIR_ISSPACE(*f)) f++;
                if ((*f == DIR_SQUOTE || *f == DIR_DQUOTE) &&
                    parse_string_operand_ex(f, sbuf, sizeof(sbuf), &slen,
                                            gen->msb_on, &after) == 0 && after) {
                    while (*after && DIR_ISSPACE(*after)) after++;
                    if (*after == '\0' || *after == ';') {
                        uint8_t one[260];
                        size_t n = 0;
                        if (gen->string_format == 1 && slen <= 255) {
                            one[n++] = (uint8_t)slen;
                            memcpy(one + n, sbuf, slen); n += slen;
                        } else if (gen->string_format == 3) {
                            one[n++] = (uint8_t)(slen & 0xFF);
                            one[n++] = (uint8_t)((slen >> 8) & 0xFF);
                            memcpy(one + n, sbuf, slen); n += slen;
                        } else if (gen->string_format == 2) {
                            memcpy(one + n, sbuf, slen); n += slen;
                            one[n++] = 0;
                        }
                        if (n > 0 && count <= DIR_FILL_RUN_MAX) {
                            /* codegen_emit gates bytes by pass, DSECT and
                             * RECORD, and moves the location counter itself. */
                            for (uint32_t k = 0; k < count; k++)
                                codegen_emit(gen, one, n);
                            break;
                        }
                    }
                }
            }

            if (gen->pass == 2) {
                dir_fill_run(gen, count, value);
            }
            gen->pc += count;
            break;
        }

        case DIR_DSW: {
            /* Reserve words: DS.W count */
            expr_evaluate(operand, expr_ctx, &expr_result);
            uint32_t count = expr_result.value;
            /* R5: guard count (mirror plain DS) and compute bytes in 64-bit so
             * count*2 cannot wrap a uint32 into a tiny/zero reservation. */
            if (dir_count_is_bad(gen, &expr_result, count)) {
                codegen_error(gen, line->line_number,
                              "DS.W count too large: %u (0x%X)", count, count);
                gen->strict_errors++;  /* R5: force non-zero exit via reconcile */
                break;
            }
            uint32_t bytes = count * 2;

            if (gen->in_record) {
                if (gen->record_decrement)
                    gen->record_offset -= bytes;
                /* Inside RECORD: create recordname.fieldname symbol */
                if (label && *label && gen->record_name[0]) {
                    char field_sym[160];
                    snprintf(field_sym, sizeof(field_sym), "%s.%s",
                            gen->record_name, label);
                    define_record_member(gen, line, field_sym,
                                         gen->record_offset);
                    define_record_bare_member(gen, line, label,
                                              gen->record_offset);
                    gen->record_field_count++;
                }
                if (!gen->record_decrement)
                    gen->record_offset += bytes;
            } else {
                if (gen->pass == 2) {
                    dir_fill_run(gen, bytes, 0);
                }
                gen->pc += bytes;
            }
            break;
        }

        case DIR_DSL: {
            /* Reserve longs: DS.L count */
            expr_evaluate(operand, expr_ctx, &expr_result);
            uint32_t count = expr_result.value;
            /* R5: guard count + 64-bit multiply (count*4 can wrap uint32). */
            if (dir_count_is_bad(gen, &expr_result, count)) {
                codegen_error(gen, line->line_number,
                              "DS.L count too large: %u (0x%X)", count, count);
                gen->strict_errors++;  /* R5: force non-zero exit via reconcile */
                break;
            }
            uint32_t bytes = count * 4;

            if (gen->in_record) {
                if (gen->record_decrement)
                    gen->record_offset -= bytes;
                /* Inside RECORD: create recordname.fieldname symbol */
                if (label && *label && gen->record_name[0]) {
                    char field_sym[160];
                    snprintf(field_sym, sizeof(field_sym), "%s.%s",
                            gen->record_name, label);
                    define_record_member(gen, line, field_sym,
                                         gen->record_offset);
                    define_record_bare_member(gen, line, label,
                                              gen->record_offset);
                    gen->record_field_count++;
                }
                if (!gen->record_decrement)
                    gen->record_offset += bytes;
            } else {
                if (gen->pass == 2) {
                    dir_fill_run(gen, bytes, 0);
                }
                gen->pc += bytes;
            }
            break;
        }

        case DIR_DCBW: {
            /* Define constant block words: DCB.W count,value */
            uint32_t count = 1;
            uint16_t value = 0;

            const char *comma = strchr(operand, ',');
            if (comma) {
                char count_str[256];   /* ASM-41: see DIR_DCB */
                size_t len = comma - operand;
                if (len > sizeof(count_str) - 1) len = sizeof(count_str) - 1;
                strncpy(count_str, operand, len);
                count_str[len] = '\0';

                expr_evaluate(count_str, expr_ctx, &expr_result);
                count = expr_result.value;

                expr_evaluate(comma + 1, expr_ctx, &expr_result);
                value = (uint16_t)(expr_result.value & 0xFFFF);
            } else {
                expr_evaluate(operand, expr_ctx, &expr_result);
                count = expr_result.value;
            }

            /* R5: guard count (mirror plain DCB) before the emit/pc math. */
            if (dir_count_is_bad(gen, &expr_result, count)) {
                codegen_error(gen, line->line_number,
                              "DCB.W count too large: %u (0x%X)", count, count);
                gen->strict_errors++;  /* R5: force non-zero exit via reconcile */
                break;
            }

            if (gen->pass == 2 && count <= DIR_FILL_RUN_MAX) {  /* see dir_fill_run */
                for (uint32_t i = 0; i < count; i++) {
                    dir_fill_byte(gen, value & 0xFF);
                    dir_fill_byte(gen, (value >> 8) & 0xFF);
                }
            }
            gen->pc += count * 2;
            break;
        }

        case DIR_DCBL: {
            /* Define constant block longs: DCB.L count,value */
            uint32_t count = 1;
            uint32_t value = 0;

            const char *comma = strchr(operand, ',');
            if (comma) {
                char count_str[256];   /* ASM-41: see DIR_DCB */
                size_t len = comma - operand;
                if (len > sizeof(count_str) - 1) len = sizeof(count_str) - 1;
                strncpy(count_str, operand, len);
                count_str[len] = '\0';

                expr_evaluate(count_str, expr_ctx, &expr_result);
                count = expr_result.value;

                expr_evaluate(comma + 1, expr_ctx, &expr_result);
                value = expr_result.value;
            } else {
                expr_evaluate(operand, expr_ctx, &expr_result);
                count = expr_result.value;
            }

            /* R5: guard count (mirror plain DCB) before the emit/pc math. */
            if (dir_count_is_bad(gen, &expr_result, count)) {
                codegen_error(gen, line->line_number,
                              "DCB.L count too large: %u (0x%X)", count, count);
                gen->strict_errors++;  /* R5: force non-zero exit via reconcile */
                break;
            }

            if (gen->pass == 2 && count <= DIR_FILL_RUN_MAX) {  /* see dir_fill_run */
                for (uint32_t i = 0; i < count; i++) {
                    dir_fill_byte(gen, value & 0xFF);
                    dir_fill_byte(gen, (value >> 8) & 0xFF);
                    dir_fill_byte(gen, (value >> 16) & 0xFF);
                    dir_fill_byte(gen, (value >> 24) & 0xFF);
                }
            }
            gen->pc += count * 4;
            break;
        }

        case DIR_STRING: {
            /* String format: PASCAL, ASIS, C, GS
             * Controls how STR/ASC strings are encoded
             * 0 = ASIS (raw bytes, no prefix/suffix)
             * 1 = PASCAL (length byte prefix)
             * 2 = C (null-terminated)
             * 3 = GS (2-byte length prefix)
             */
            if (operand) {
                if (strcasecmp_portable(operand, "ASIS") == 0) {
                    gen->string_format = 0;
                } else if (strcasecmp_portable(operand, "PASCAL") == 0) {
                    gen->string_format = 1;
                } else if (strcasecmp_portable(operand, "C") == 0) {
                    gen->string_format = 2;
                } else if (strcasecmp_portable(operand, "GS") == 0 ||
                           strcasecmp_portable(operand, "GSOS") == 0) {
                    gen->string_format = 3;
                }
            }
            break;
        }

        case DIR_MSB: {
            /* Byte ordering (ON = big-endian, OFF = little-endian)
             * When ON, multi-byte values are stored high byte first.
             * Default is OFF (little-endian, standard 65816 format).
             */
            if (operand) {
                if (strcasecmp_portable(operand, "ON") == 0) {
                    gen->msb_on = true;
                } else if (strcasecmp_portable(operand, "OFF") == 0) {
                    gen->msb_on = false;
                }
            }
            break;
        }

        case DIR_BLANKS: {
            /* Blank handling in strings
             * ON = preserve blanks (spaces) in string operands
             * OFF = strip leading/trailing blanks from strings
             */
            if (operand) {
                if (strcasecmp_portable(operand, "ON") == 0) {
                    gen->blanks_on = true;
                    gen->blanks_off = false;
                } else if (strcasecmp_portable(operand, "OFF") == 0) {
                    gen->blanks_on = false;
                    gen->blanks_off = true;   /* ASM-120: the parser ends operands at a blank */
                }
            }
            break;
        }

        case DIR_ALIGNFILL: {
            /* ALIGNFILL boundary,fill - Align with explicit fill byte
             *
             * Same as ALIGN but fill is required:
             *   boundary - Power of 2 alignment
             *   fill     - Fill byte value
             */
            if (operand && *operand) {
                char buf[64];
                safe_strcpy(buf, operand, sizeof(buf));

                char *align_str = buf;
                char *fill_str = strchr(buf, ',');

                uint32_t align = 0;
                uint8_t fill_byte = 0x00;

                if (fill_str) {
                    *fill_str++ = '\0';
                    expr_evaluate(align_str, expr_ctx, &expr_result);
                    align = expr_result.value;

                    expr_evaluate(fill_str, expr_ctx, &expr_result);
                    fill_byte = (uint8_t)(expr_result.value & 0xFF);
                } else {
                    expr_evaluate(align_str, expr_ctx, &expr_result);
                    align = expr_result.value;
                }

                if (align > 0) {
                    uint32_t pad = (align - (gen->pc % align)) % align;
                    if (pad > 0 && gen->pass == 2) {
                        for (uint32_t i = 0; i < pad; i++) {
                            dir_fill_byte(gen, fill_byte);
                        }
                    }
                    gen->pc += pad;
                    /* As ALIGN: the segment must start on the boundary too. */
                    if (gen->out_seg && align > gen->out_seg->align)
                        gen->out_seg->align = align;
                }
            }
            break;
        }

        case DIR_BANKBYTES: {
            /* BANKBYTES expr[,expr...] - Emit bank byte of each expression
             *
             * Extracts the bank byte (bits 16-23) from each 24-bit address
             * and emits it as a single byte. Useful for:
             *   - Building bank tables for segment switching
             *   - Initializing far pointers
             *   - Creating bank maps for multi-bank programs
             *
             * Syntax: BANKBYTES label1,label2,label3
             * Output: One byte per expression (bank byte only)
             */
            if (operand && *operand) {
                char buf[512];
                safe_strcpy(buf, operand, sizeof(buf));

                char *token = strtok(buf, ",");
                while (token) {
                    /* Skip leading whitespace */
                    while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */

                    if (*token) {
                        expr_evaluate(token, expr_ctx, &expr_result);
                        uint8_t bank_byte = (uint8_t)((expr_result.value >> 16) & 0xFF);

                        if (gen->pass == 2) {
                            dir_fill_byte(gen, bank_byte);
                        }
                        gen->pc += 1;
                    }
                    token = strtok(NULL, ",");
                }
            }
            break;
        }

        case DIR_HIBYTES: {
            /* HIBYTES expr[,expr...] - Emit high byte of each expression
             *
             * Extracts the high byte (bits 8-15) from each 16-bit value
             * and emits it as a single byte.
             *
             * Syntax: HIBYTES label1,label2,label3
             * Output: One byte per expression (high byte only)
             */
            if (operand && *operand) {
                char buf[512];
                safe_strcpy(buf, operand, sizeof(buf));

                char *token = strtok(buf, ",");
                while (token) {
                    while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */

                    if (*token) {
                        expr_evaluate(token, expr_ctx, &expr_result);
                        uint8_t hi_byte = (uint8_t)((expr_result.value >> 8) & 0xFF);

                        if (gen->pass == 2) {
                            dir_fill_byte(gen, hi_byte);
                        }
                        gen->pc += 1;
                    }
                    token = strtok(NULL, ",");
                }
            }
            break;
        }

        case DIR_LOBYTES: {
            /* LOBYTES expr[,expr...] - Emit low byte of each expression
             *
             * Extracts the low byte (bits 0-7) from each value
             * and emits it as a single byte.
             *
             * Syntax: LOBYTES label1,label2,label3
             * Output: One byte per expression (low byte only)
             */
            if (operand && *operand) {
                char buf[512];
                safe_strcpy(buf, operand, sizeof(buf));

                char *token = strtok(buf, ",");
                while (token) {
                    while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */

                    if (*token) {
                        expr_evaluate(token, expr_ctx, &expr_result);
                        uint8_t lo_byte = (uint8_t)(expr_result.value & 0xFF);

                        if (gen->pass == 2) {
                            dir_fill_byte(gen, lo_byte);
                        }
                        gen->pc += 1;
                    }
                    token = strtok(NULL, ",");
                }
            }
            break;
        }

        case DIR_GSTR:  /* GS/OS Pascal string - same as PSTR */
        case DIR_EVEN:
        case DIR_ODD: {
            /* EVEN / ODD -- pad with one zero byte when the PC's parity is wrong.
             *
             * Ledger ASM-13: both were in the parser whitelist with no directive
             * table entry, so they parsed and matched nothing -- emitting zero
             * bytes with rc=0.  `DB $01 / EVEN / lbl DB $02` left `lbl` at an
             * ODD address, and every pointer to it was off by one. */
            uint32_t want_odd = (dir == DIR_ODD) ? 1u : 0u;
            if ((gen->pc & 1u) != want_odd) {
                uint8_t pad = 0;
                codegen_emit(gen, &pad, 1);
            }
            break;
        }

        case DIR_ADDR: {
            /* ADDR expr[,expr...] -- a 4-byte address, little-endian.  Same
             * width as DC.A / DL; the spelling exists for MPW sources. */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "ADDR requires an operand");
                break;
            }
            const char *ap = operand;
            while (*ap) {
                char buf[256];
                size_t n = 0;
                while (*ap && *ap != ',' && n + 1 < sizeof(buf)) buf[n++] = *ap++;
                buf[n] = 0;
                if (*ap == ',') ap++;
                expr_result_t ar;
                expr_evaluate(buf, expr_ctx, &ar);
                if (ar.div_zero) {
                    codegen_error(gen, line->line_number,
                                  "division or modulus by zero in ADDR operand");
                    gen->fatal_errors++;
                    break;
                }
                /* Ledger ASM-30: located and non-fatal. A 32-bit wrap is legal in
                 * hand-written mask arithmetic, so this warns; before, the wrapped
                 * constant went into the data with nothing on stderr. */
                if (ar.arith_overflow) {
                    codegen_warning(gen, line->line_number,
                                    "signed 32-bit overflow in data operand; "
                                    "using the wrapped value $%08X",
                                    (unsigned)ar.value);
                }
                uint32_t v = (uint32_t)ar.value;
                uint8_t b[4] = { (uint8_t)(v & 0xFF), (uint8_t)((v >> 8) & 0xFF),
                                 (uint8_t)((v >> 16) & 0xFF), (uint8_t)((v >> 24) & 0xFF) };
                codegen_emit(gen, b, 4);
            }
            break;
        }

        case DIR_DBYTE: {
            /* DBYTE expr[,expr...] -- a 16-bit value stored BIG-endian, the
             * classic 6502-assembler "double byte".  It is deliberately not DW:
             * the whole point of the spelling is the byte order. */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "DBYTE requires an operand");
                break;
            }
            const char *dp2 = operand;
            while (*dp2) {
                char buf[256];
                size_t n = 0;
                while (*dp2 && *dp2 != ',' && n + 1 < sizeof(buf)) buf[n++] = *dp2++;
                buf[n] = 0;
                if (*dp2 == ',') dp2++;
                expr_result_t dr;
                expr_evaluate(buf, expr_ctx, &dr);
                if (dr.div_zero) {
                    codegen_error(gen, line->line_number,
                                  "division or modulus by zero in DBYTE operand");
                    gen->fatal_errors++;
                    break;
                }
                /* Ledger ASM-30: located and non-fatal. A 32-bit wrap is legal in
                 * hand-written mask arithmetic, so this warns; before, the wrapped
                 * constant went into the data with nothing on stderr. */
                if (dr.arith_overflow) {
                    codegen_warning(gen, line->line_number,
                                    "signed 32-bit overflow in data operand; "
                                    "using the wrapped value $%08X",
                                    (unsigned)dr.value);
                }
                uint32_t v = (uint32_t)dr.value;
                uint8_t b[2] = { (uint8_t)((v >> 8) & 0xFF), (uint8_t)(v & 0xFF) };
                codegen_emit(gen, b, 2);
            }
            break;
        }

        case DIR_CSTR: {
            /* CSTR / ASCIIZ / .CSTR -- C-style NUL-terminated string.
             *
             * Ledger ASM-13: `CSTR` and `ASCIIZ` were in the directive NAME
             * TABLE and in the parser whitelist, but had no dispatch case -- so
             * they fell to `default:` and returned 0, emitting NOTHING with rc=0.
             * `c CSTR "Hi"` then left `c` at the address of whatever followed,
             * and `DW c` pointed at the wrong data. */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number,
                              "CSTR requires a string operand");
                break;
            }
            uint8_t cstr_buf[257];
            size_t clen;
            int psrc_2 = parse_string_operand(operand, cstr_buf, sizeof(cstr_buf) - 1,
                                     &clen, false);
            if (psrc_2 != 0) {
                /* Ledger ASM-17: a truncated or unterminated literal is an error,
                 * not a shorter string. */
                dir_report_parse_rc(gen, line, "string operand", psrc_2);
                break;
            }
            {
                cstr_buf[clen] = 0;                 /* NUL terminator */
                codegen_emit(gen, cstr_buf, clen + 1);
            }
            break;
        }

        case DIR_STRL: {
            /* STRL / LSTRING / .STRL -- string with a 4-byte length prefix.
             *
             * Ledger ASM-13: same shape as CSTR above -- named, whitelisted, and
             * dispatched nowhere. */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number,
                              "STRL requires a string operand");
                break;
            }
            uint8_t strl_buf[4 + 256];
            size_t slen;
            int psrc_3 = parse_string_operand(operand, strl_buf + 4, sizeof(strl_buf) - 4,
                                     &slen, false);
            if (psrc_3 != 0) {
                /* Ledger ASM-17: a truncated or unterminated literal is an error,
                 * not a shorter string. */
                dir_report_parse_rc(gen, line, "string operand", psrc_3);
                break;
            }
            {
                strl_buf[0] = (uint8_t)(slen & 0xFF);
                strl_buf[1] = (uint8_t)((slen >> 8) & 0xFF);
                strl_buf[2] = (uint8_t)((slen >> 16) & 0xFF);
                strl_buf[3] = (uint8_t)((slen >> 24) & 0xFF);
                codegen_emit(gen, strl_buf, slen + 4);
            }
            break;
        }

        case DIR_PSTR: {
            /* PSTR/GSTR - Pascal-style length-prefixed string
             * Outputs length byte followed by string content.
             * Maximum string length is 255 bytes.
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "PSTR/GSTR requires a string operand");
                break;
            }

            uint8_t str_buf[256];
            size_t len;
            int psrc_4 = parse_string_operand(operand, str_buf + 1, sizeof(str_buf) - 1, &len, false);
            if (psrc_4 != 0) {
                /* Ledger ASM-17: a truncated or unterminated literal is an error,
                 * not a shorter string. */
                dir_report_parse_rc(gen, line, "string operand", psrc_4);
                break;
            }
            {
                if (len > 255) {
                    codegen_error(gen, line->line_number, "PSTR string too long (max 255 bytes)");
                    break;
                }
                str_buf[0] = (uint8_t)len;  /* Length prefix */
                codegen_emit(gen, str_buf, len + 1);
            }
            break;
        }

        case DIR_PSTR2: {
            /* PSTR2/DC.P2 - Pascal-style string with 2-byte length prefix (Rosetta v2.1.0)
             * Outputs 2-byte length (little-endian) followed by string content.
             * Maximum string length is 65535 bytes.
             *
             * Syntax: PSTR2 "Hello"   ; Outputs: 05 00 48 65 6C 6C 6F
             *         DC.P2 "text"
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "PSTR2/DC.P2 requires a string operand");
                break;
            }

            uint8_t str_buf[65538];  /* 2 bytes length + max 65535 bytes content */
            size_t len;
            int psrc_5 = parse_string_operand(operand, str_buf + 2, sizeof(str_buf) - 2, &len, false);
            if (psrc_5 != 0) {
                /* Ledger ASM-17: a truncated or unterminated literal is an error,
                 * not a shorter string. */
                dir_report_parse_rc(gen, line, "string operand", psrc_5);
                break;
            }
            {
                if (len > 65535) {
                    codegen_error(gen, line->line_number, "PSTR2 string too long (max 65535 bytes)");
                    break;
                }
                /* 2-byte length prefix, little-endian */
                str_buf[0] = (uint8_t)(len & 0xFF);
                str_buf[1] = (uint8_t)((len >> 8) & 0xFF);
                codegen_emit(gen, str_buf, len + 2);
            }
            break;
        }

        case DIR_FILL: {
            /* FILL count[,value] - Fill memory with repeated value
             *
             * Emits 'count' bytes of 'value' (default $00).
             *
             * Syntax: FILL 256        ; Fill 256 bytes with $00
             *         FILL 256,$EA    ; Fill 256 bytes with $EA
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "FILL requires count[,value]");
                break;
            }

            char buf[128];
            safe_strcpy(buf, operand, sizeof(buf));

            char *count_str = buf;
            char *value_str = strchr(buf, ',');

            uint32_t count = 0;
            uint8_t fill_byte = 0x00;

            if (value_str) {
                *value_str++ = '\0';
                while (*value_str && DIR_ISSPACE(*value_str)) value_str++;
                expr_evaluate(value_str, expr_ctx, &expr_result);
                fill_byte = (uint8_t)(expr_result.value & 0xFF);
            }

            expr_evaluate(count_str, expr_ctx, &expr_result);
            count = expr_result.value;

            if (count > 0x10000) {
                codegen_error(gen, line->line_number, "FILL: count exceeds 64KB");
                break;
            }

            if (gen->pass == 2) {
                dir_fill_run(gen, count, fill_byte);
            }
            gen->pc += count;
            break;
        }

        case DIR_FILLTO: {
            /* FILLTO address[,value] - Fill to specific address
             *
             * Fills with 'value' (default $00) until PC reaches 'address'.
             *
             * Syntax: FILLTO $2000       ; Pad to address $2000 with $00
             *         FILLTO $2000,$EA   ; Pad to address $2000 with $EA
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "FILLTO requires address[,value]");
                break;
            }

            char buf[128];
            safe_strcpy(buf, operand, sizeof(buf));

            char *addr_str = buf;
            char *value_str = strchr(buf, ',');

            uint32_t target_addr = 0;
            uint8_t fill_byte = 0x00;

            if (value_str) {
                *value_str++ = '\0';
                while (*value_str && DIR_ISSPACE(*value_str)) value_str++;
                expr_evaluate(value_str, expr_ctx, &expr_result);
                fill_byte = (uint8_t)(expr_result.value & 0xFF);
            }

            /* Trim trailing whitespace from address string */
            char *e = addr_str + strlen(addr_str) - 1;
            while (e >= addr_str && DIR_ISSPACE(*e)) *e-- = '\0';

            expr_evaluate(addr_str, expr_ctx, &expr_result);
            target_addr = expr_result.value;

            /* If target is a 16-bit address and PC is in a higher bank,
             * assume target is in the same bank as PC (bank-relative addressing).
             * This matches Apple's MPW/APW behavior for directives like:
             *   ORG $FF0000
             *   FillTo $1000   ; Means $FF1000, not $001000
             */
            if (target_addr < 0x10000 && gen->pc >= 0x10000) {
                uint32_t pc_bank = gen->pc & 0xFF0000;
                target_addr |= pc_bank;
            }

            if (target_addr < gen->pc) {
                codegen_error(gen, line->line_number,
                              "FILLTO: target address $%X already passed (current $%X)",
                              target_addr, gen->pc);
                break;
            }

            uint32_t fill_count = target_addr - gen->pc;

            if (fill_count > 0x10000) {
                codegen_error(gen, line->line_number, "FILLTO: would fill more than 64KB");
                break;
            }

            if (gen->pass == 2) {
                dir_fill_run(gen, fill_count, fill_byte);
            }
            gen->pc = target_addr;
            break;
        }

        case DIR_INCBIN: {
            /* INCBIN 'filename'[,offset[,length]]
             * Include binary file contents as raw data.
             * Searches relative to current source file directory.
             * Rosetta extension, the same in every dialect. Offset equal to
             * the file size is valid and yields no bytes; an omitted length
             * means everything from the offset to the end of the file.
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "INCBIN requires a filename");
                break;
            }

            /* Parse filename (quoted or unquoted) */
            const char *p = operand;
            while (*p == ' ' || *p == '\t') p++;
            char filename[512];
            size_t fn_len = 0;
            char quote = 0;
            if (*p == '\'' || *p == '"') {
                quote = *p++;
                while (*p && *p != quote && fn_len < sizeof(filename) - 1)
                    filename[fn_len++] = *p++;
                if (*p == quote) p++;
            } else {
                while (*p && *p != ',' && *p != ' ' && *p != '\t' && fn_len < sizeof(filename) - 1)
                    filename[fn_len++] = *p++;
            }
            filename[fn_len] = '\0';

            /* Parse optional offset and length */
            long file_offset = 0;
            long file_length = -1; /* -1 = read all */
            while (*p == ' ' || *p == '\t') p++;
            if (*p == ',') {
                p++;
                /* Find the next TOP-LEVEL comma that separates offset from
                 * length. A naive scan mis-splits when the offset expression
                 * itself contains a comma (e.g. &MIN(a,b)); track paren/bracket
                 * depth so nested commas are skipped. */
                const char *off_start = p;
                int paren_depth = 0;
                while (*p && *p != ';' && !(*p == ',' && paren_depth == 0)) {
                    if (*p == '(' || *p == '[') paren_depth++;
                    else if ((*p == ')' || *p == ']') && paren_depth > 0) paren_depth--;
                    p++;
                }
                const char *off_end = p;
                while (off_start < off_end && (*off_start == ' ' || *off_start == '\t')) off_start++;
                while (off_end > off_start && (off_end[-1] == ' ' || off_end[-1] == '\t' ||
                                               off_end[-1] == '\r' || off_end[-1] == '\n')) off_end--;
                if (off_start == off_end) {
                    codegen_error(gen, line->line_number,
                                  "INCBIN: '%s': missing offset after comma", filename);
                    break;
                }
                size_t off_len = (size_t)(p - off_start);
                char *off_expr = (char *)malloc(off_len + 1);
                if (!off_expr) {
                    codegen_error(gen, line->line_number, "INCBIN: out of memory");
                    break;
                }
                memcpy(off_expr, off_start, off_len);
                off_expr[off_len] = '\0';
                expr_evaluate(off_expr, expr_ctx, &expr_result);
                free(off_expr);
                if (!expr_result.is_resolved) {
                    codegen_error(gen, line->line_number,
                                  "INCBIN: offset must be a resolved constant");
                    break;
                }
                if (expr_result.arith_overflow) {
                    codegen_error(gen, line->line_number,
                                  "INCBIN: '%s': offset expression overflows 32 bits", filename);
                    break;
                }
                file_offset = (long)expr_result.value;
                if (file_offset < 0) {
                    codegen_error(gen, line->line_number,
                                  "INCBIN: '%s': negative offset %ld", filename, file_offset);
                    break;
                }
                if (*p == ',') {
                    p++;
                    const char *len_start = p;
                    while (*len_start == ' ' || *len_start == '\t') len_start++;
                    if (!*len_start || *len_start == ';' || *len_start == ',' ||
                        *len_start == '\r' || *len_start == '\n') {
                        codegen_error(gen, line->line_number,
                                      "INCBIN: '%s': missing length after comma "
                                      "(omit the comma to include to end of file)", filename);
                        break;
                    }
                    paren_depth = 0;
                    bool extra_arg = false;
                    char arg_quote = 0;
                    for (const char *q = len_start; *q; q++) {
                        if (arg_quote) {
                            if (*q == arg_quote) arg_quote = 0;
                            continue;
                        }
                        if (*q == '\'' || *q == '"') arg_quote = *q;
                        else if (*q == ';') break;
                        else if (*q == '(' || *q == '[') paren_depth++;
                        else if ((*q == ')' || *q == ']') && paren_depth > 0) paren_depth--;
                        else if (*q == ',' && paren_depth == 0) { extra_arg = true; break; }
                    }
                    if (extra_arg) {
                        codegen_error(gen, line->line_number,
                                      "INCBIN: '%s': too many arguments; expected "
                                      "INCBIN 'file'[,offset[,length]]", filename);
                        break;
                    }
                    expr_evaluate(p, expr_ctx, &expr_result);
                    if (!expr_result.is_resolved) {
                        codegen_error(gen, line->line_number,
                                      "INCBIN: length must be a resolved constant");
                        break;
                    }
                    if (expr_result.arith_overflow) {
                        codegen_error(gen, line->line_number,
                                      "INCBIN: '%s': length expression overflows 32 bits", filename);
                        break;
                    }
                    file_length = (long)expr_result.value;
                    if (file_length < 0) {
                        codegen_error(gen, line->line_number,
                                      "INCBIN: '%s': negative length %ld", filename, file_length);
                        break;
                    }
                }
            }

            /* Build path relative to current source file */
            char full_path[1024];
            if (filename[0] == '/' || filename[0] == '\\' ||
                (fn_len >= 2 && filename[1] == ':')) {
                /* Absolute path */
                strncpy(full_path, filename, sizeof(full_path) - 1);
                full_path[sizeof(full_path) - 1] = '\0';
            } else if (gen->current_file) {
                /* Relative to source file directory */
                strncpy(full_path, gen->current_file, sizeof(full_path) - 1);
                full_path[sizeof(full_path) - 1] = '\0';
                /* Find last separator */
                char *sep = strrchr(full_path, '/');
                char *sep2 = strrchr(full_path, '\\');
                if (sep2 && (!sep || sep2 > sep)) sep = sep2;
                if (sep) {
                    sep[1] = '\0';
                    strncat(full_path, filename, sizeof(full_path) - strlen(full_path) - 1);
                } else {
                    strncpy(full_path, filename, sizeof(full_path) - 1);
                }
            } else {
                strncpy(full_path, filename, sizeof(full_path) - 1);
                full_path[sizeof(full_path) - 1] = '\0';
            }

            /* Pass 1: just advance PC by file size */
            FILE *fp = fopen(full_path, "rb");
            if (!fp) {
                codegen_error(gen, line->line_number, "INCBIN: cannot open '%s'", full_path);
                break;
            }

            long total_size = -1;
            if (fseek(fp, 0, SEEK_END) == 0)
                total_size = ftell(fp);
            if (total_size < 0) {
                fclose(fp);
                codegen_error(gen, line->line_number,
                              "INCBIN: '%s': cannot determine file size", full_path);
                break;
            }

            if (file_offset > total_size) {
                fclose(fp);
                if (file_length >= 0)
                    codegen_error(gen, line->line_number,
                                  "INCBIN: '%s': offset %ld beyond file size %ld (length %ld)",
                                  full_path, file_offset, total_size, file_length);
                else
                    codegen_error(gen, line->line_number,
                                  "INCBIN: '%s': offset %ld beyond file size %ld (length to end of file)",
                                  full_path, file_offset, total_size);
                break;
            }

            /* An omitted length reads to end of file. An explicit length must
             * fit exactly; never emit a silently shortened range. Compare by
             * subtraction so offset + length cannot overflow. */
            long bytes_to_read = (file_length >= 0) ? file_length : (total_size - file_offset);
            if (bytes_to_read > total_size - file_offset) {
                fclose(fp);
                codegen_error(gen, line->line_number,
                              "INCBIN: '%s': requested range exceeds file size %ld "
                              "(offset %ld, length %ld)",
                              full_path, total_size, file_offset, file_length);
                break;
            }

            if (gen->pass == 2 && bytes_to_read > 0) {
                if (fseek(fp, file_offset, SEEK_SET) != 0) {
                    fclose(fp);
                    codegen_error(gen, line->line_number,
                                  "INCBIN: '%s': cannot seek to offset %ld (file size %ld, length %ld)",
                                  full_path, file_offset, total_size, bytes_to_read);
                    break;
                }
                uint8_t buf[4096];
                long remaining = bytes_to_read;
                while (remaining > 0) {
                    size_t chunk = (remaining > (long)sizeof(buf)) ? sizeof(buf) : (size_t)remaining;
                    size_t got = fread(buf, 1, chunk, fp);
                    if (got == 0) {
                        codegen_error(gen, line->line_number,
                                      "INCBIN: '%s': short read (file size %ld, offset %ld, length %ld)",
                                      full_path, total_size, file_offset, bytes_to_read);
                        break;
                    }
                    codegen_emit(gen, buf, got);
                    remaining -= (long)got;
                }
            }
            fclose(fp);

            /* Ledger ASM-06.  On pass 2 the loop above emits through
             * codegen_emit(), which advances gen->pc itself, so adding
             * bytes_to_read here advanced it a SECOND time -- the two passes
             * then disagreed about every address after the INCBIN.
             *
             * Nastier than it looks: the emitted BYTES are correct, so the
             * image is right and only the pointers into it are wrong.  Nothing
             * downstream can detect that.  Measured on a 4-byte blob, a label
             * physically at $2005 was reported as $2009.
             *
             * Advance by hand only on the walks that never call codegen_emit()
             * at all -- that is, pass 1.
             *
             * NOT `pass != 2 || layout_only`, which is the obvious-looking
             * condition and is wrong: the emit loop above runs on EVERY pass-2
             * walk including ASM_LAYOUT_SETTLE's repeated ones, and
             * codegen_emit() advances gen->pc at its very end, OUTSIDE the
             * `!layout_only` gate that suppresses the bytes.  A settle walk
             * therefore emits nothing but still advances -- so adding
             * layout_only here reintroduced the double-count on exactly the
             * walks the settle uses.  Caught because the fix appeared to do
             * nothing until ASM_LAYOUT_SETTLE=0 was tried. */
            if (gen->pass != 2) {
                gen->pc += (uint32_t)bytes_to_read;
            }
            break;
        }

        default:
            return -1;  /* Not handled by this category */
    }
    return 0;
}
