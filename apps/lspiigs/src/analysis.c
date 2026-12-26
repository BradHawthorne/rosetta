#include "analysis.h"
#include "parser.h"
#include "lib65816_opcodes.h"
#include "platform_compat.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>

#ifdef _MSC_VER
#define strcasecmp _stricmp
#endif

/* Parser config */
static const parser_config_t g_parser_config = {
    .case_sensitive = false,
    .allow_c_style = true,
    .local_labels = true,
    .local_prefix = '@' /* Use @ for locals in LSP context */
};

/* Add a diagnostic, growing the array if needed */
static lsp_diagnostic_t *add_diagnostic(lsp_analysis_t *an, int line, int column,
                                         int severity, const char *message) {
    if (an->diag_count >= an->diag_capacity) {
        an->diag_capacity *= 2;
        lsp_diagnostic_t *new_diags = realloc(
            an->diagnostics,
            an->diag_capacity * sizeof(lsp_diagnostic_t)
        );
        if (!new_diags) {
            an->diag_capacity /= 2;
            return NULL;
        }
        an->diagnostics = new_diags;
    }
    lsp_diagnostic_t *d = &an->diagnostics[an->diag_count++];
    d->line = line;
    d->column = column;
    d->severity = severity;
    d->message = strdup(message);
    if (!d->message) {
        an->diag_count--;
        return NULL;
    }
    return d;
}

/* Check if a string looks like a numeric literal (hex, binary, decimal) */
static bool is_numeric_literal(const char *s) {
    if (!s || !*s) return false;
    /* $hex or 0xhex */
    if (s[0] == '$') return true;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) return true;
    /* %binary or 0bbinary */
    if (s[0] == '%') return true;
    if (s[0] == '0' && (s[1] == 'b' || s[1] == 'B')) return true;
    /* Decimal */
    if (s[0] >= '0' && s[0] <= '9') return true;
    /* Character literal */
    if (s[0] == '\'') return true;
    return false;
}

/* Extract label identifiers from an operand expression and check against symbol table.
 * Emits "hint" diagnostics (severity 4) for undefined references. */
static void check_operand_references(lsp_analysis_t *an, const char *expr_text,
                                      int line_num) {
    if (!expr_text || !expr_text[0]) return;

    const char *p = expr_text;
    while (*p) {
        /* Consume whole numeric / character literals as a single unit so
         * their hex digits or quoted characters are never mistaken for an
         * identifier ($C000, $FF, %1010, 'A' would otherwise leave a bare
         * "C000"/"FF"/"B" token that reads as an undefined symbol). */
        if (*p == '$') {
            p++;
            while (isxdigit((unsigned char)*p)) p++;
            continue;
        }
        if (*p == '%') {
            p++;
            while (*p == '0' || *p == '1') p++;
            continue;
        }
        if (*p == '\'') {
            p++;
            if (*p) p++;              /* the quoted character */
            if (*p == '\'') p++;      /* optional closing quote */
            continue;
        }
        /* A digit-led token is always a numeric literal (identifiers cannot
         * begin with a digit). Consume the WHOLE literal — including C-style
         * 0x.. / 0b.. — as one unit; otherwise the leading '0' is skipped as
         * punctuation and the remainder ("xC000"/"b1010") is mis-read as an
         * undefined identifier. */
        if (isdigit((unsigned char)*p)) {
            if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
                p += 2;
                while (isxdigit((unsigned char)*p)) p++;
            } else if (p[0] == '0' && (p[1] == 'b' || p[1] == 'B')) {
                p += 2;
                while (*p == '0' || *p == '1') p++;
            } else {
                while (isdigit((unsigned char)*p)) p++;
            }
            continue;
        }

        /* Ledger LSP-05.  `isalpha`/`isalnum` are ASCII-only, so a UTF-8 lead or
         * continuation byte ended the identifier and the ASCII prefix was
         * reported on its own: ` LDA CAFE<U+0301>` produced a diagnostic reading
         * `Undefined symbol 'CAF'` on a line that is perfectly valid.  That is
         * worse than missing the symbol -- it is a confident wrong answer shown
         * in the editor's problem list.
         *
         * Bytes >= 0x80 belong to whatever identifier they sit in.  This mirrors
         * `is_asm_identifier_char` in text_utils.c; the two scanners are separate
         * and both had the same hole. */
        /* Skip non-identifier characters (operators, punctuation, whitespace) */
        if ((unsigned char)*p < 0x80 &&
            !isalpha((unsigned char)*p) && *p != '_' && *p != '@' && *p != '~') {
            p++;
            continue;
        }

        /* Extract identifier */
        char ident[64];
        size_t len = 0;
        while (*p && ((unsigned char)*p >= 0x80 || isalnum((unsigned char)*p) ||
                      *p == '_' || *p == '@' || *p == '~' || *p == '.') &&
               len + 1 < sizeof(ident)) {
            ident[len++] = *p++;
        }
        ident[len] = '\0';

        if (len == 0) continue;

        /* Skip numeric-looking tokens */
        if (is_numeric_literal(ident)) continue;

        /* Skip expression function names like &DEFINED, &STRLEN */
        if (ident[0] == '&') continue;

        /* Skip if it's a mnemonic or register name */
        if (lib65816_parse_mnemonic(ident) != I_INVALID) continue;
        if (strcasecmp(ident, "A") == 0 || strcasecmp(ident, "X") == 0 ||
            strcasecmp(ident, "Y") == 0 || strcasecmp(ident, "S") == 0) continue;

        /* Skip if it's a directive */
        if (is_directive(ident)) continue;

        /* Look up in symbol table */
        if (!symtab_lookup(an->symbols, ident)) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Undefined symbol '%s'", ident);
            add_diagnostic(an, line_num, 0, 4, msg); /* severity 4 = hint */
        }
    }
}

/*===========================================================================
 * Include following.  Ledger LSP-05.
 *
 * Every file that pulls in `stdlib/include/<name>.equ` was blanketed with
 * `Undefined symbol` hints, because the analyser only ever saw the buffer the
 * editor had open.  A hint on every hardware equate is worse than no hints: it
 * trains the reader to ignore the problem list, which is where the real
 * diagnostics also live.
 *
 * Scope, deliberately narrow: resolve the operand of INCLUDE/COPY/PUT/USE
 * against the including file's own directory, then against a `stdlib/include`
 * directory found by walking up from it.  That is the shipped layout and the
 * case the row names.  There is no workspace-root plumbing in the analyser, and
 * inventing one here would be a feature rather than this repair.
 *===========================================================================*/

#define LSP_INCLUDE_MAX_DEPTH 8

/* file:///C:/x/y.s -> C:/x/y.s ; a plain path is returned as-is. */
static bool lsp_uri_to_path(const char *uri, char *out, size_t outlen) {
    if (!uri || !out || outlen == 0) return false;
    const char *p = uri;
    if (strncmp(p, "file://", 7) == 0) {
        p += 7;
        /* file:///C:/... -- drop the slash before a drive letter. */
        if (p[0] == '/' && isalpha((unsigned char)p[1]) && p[2] == ':') p++;
    }
    size_t o = 0;
    for (; *p && o + 1 < outlen; p++) {
        if (p[0] == '%' && isxdigit((unsigned char)p[1]) &&
            isxdigit((unsigned char)p[2])) {
            char hex[3];
            hex[0] = p[1]; hex[1] = p[2]; hex[2] = 0;
            out[o++] = (char)strtol(hex, NULL, 16);
            p += 2;
        } else {
            out[o++] = *p;
        }
    }
    out[o] = 0;
    return o > 0;
}

static void lsp_dirname(const char *path, char *out, size_t outlen) {
    snprintf(out, outlen, "%s", path);
    char *slash = strrchr(out, '/');
    char *bslash = strrchr(out, '\\');
    if (bslash && (!slash || bslash > slash)) slash = bslash;
    if (slash) *slash = 0; else out[0] = 0;
}

/* ORCA writes INCLUDE 'name'; MPW and Merlin write it bare. */
static void lsp_unquote(const char *in, char *out, size_t outlen) {
    while (*in && isspace((unsigned char)*in)) in++;
    size_t o = 0;
    char quote = 0;
    if (*in == '\'' || *in == '"') quote = *in++;
    while (*in && o + 1 < outlen) {
        if (quote && *in == quote) break;
        if (!quote && (isspace((unsigned char)*in) || *in == ';')) break;
        out[o++] = *in++;
    }
    while (o > 0 && isspace((unsigned char)out[o - 1])) o--;
    out[o] = 0;
}

static char *lsp_read_file(const char *path, size_t cap) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    char *buf = (char *)malloc(cap + 1);
    if (!buf) { fclose(fp); return NULL; }
    size_t n = fread(buf, 1, cap, fp);
    fclose(fp);
    buf[n] = 0;
    return buf;
}

/* Try dir/name, then <ancestor>/stdlib/include/name for a few ancestors. */
static char *lsp_resolve_include(const char *dir, const char *name,
                                 char *out, size_t outlen) {
    char cand[1024];
    snprintf(cand, sizeof(cand), "%s/%s", dir[0] ? dir : ".", name);
    char *text = lsp_read_file(cand, 1u << 20);
    if (text) { snprintf(out, outlen, "%s", cand); return text; }

    char up[1024];
    snprintf(up, sizeof(up), "%s", dir);
    for (int i = 0; i < 6 && up[0]; i++) {
        int cn = snprintf(cand, sizeof(cand), "%s/stdlib/include/%s", up, name);
        if (cn < 0 || (size_t)cn >= sizeof(cand))
            break;   /* EXT-07: never read a cut path */
        text = lsp_read_file(cand, 1u << 20);
        if (text) { snprintf(out, outlen, "%s", cand); return text; }
        char parent[1024];
        lsp_dirname(up, parent, sizeof(parent));
        if (strcmp(parent, up) == 0 || !parent[0]) break;
        snprintf(up, sizeof(up), "%s", parent);
    }
    return NULL;
}

static bool lsp_is_include_directive(const char *m) {
    return m && (strcasecmp(m, "INCLUDE") == 0 ||
                 strcasecmp(m, "COPY") == 0 ||
                 strcasecmp(m, "PUT") == 0 ||
                 strcasecmp(m, "USE") == 0 ||
                 strcasecmp(m, "APPEND") == 0);
}

/* Add every label an included file defines.  Recurses, depth-capped, and marks
 * the symbols SYMF_FORWARD so hover does not report a value this server never
 * computed -- the point is only that the name EXISTS. */
static void lsp_scan_includes(symbol_table_t *symbols, const char *dir,
                              const char *text, int depth) {
    if (!symbols || !text || depth >= LSP_INCLUDE_MAX_DEPTH) return;

    const char *p = text;
    while (*p) {
        const char *eol = strpbrk(p, "\r\n");
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        char raw[512];
        if (len >= sizeof(raw)) len = sizeof(raw) - 1;
        memcpy(raw, p, len);
        raw[len] = 0;

        parsed_line_t line;
        memset(&line, 0, sizeof(line));
        parse_line(raw, &g_parser_config, &line);

        if (line.has_label && line.label[0]) {
            symbol_type_t type = SYM_LABEL;
            if (line.type == LINE_DIRECTIVE && line.mnemonic[0]) {
                if (strcasecmp(line.mnemonic, "EQU") == 0 ||
                    strcasecmp(line.mnemonic, "GEQU") == 0)
                    type = SYM_EQUATE;
                else if (strcasecmp(line.mnemonic, "MACRO") == 0)
                    type = SYM_MACRO;
            }
            if (!symtab_lookup(symbols, line.label)) {
                symtab_define_at(symbols, line.label, 0, type,
                                 SYMF_FORWARD, NULL, 0);
            }
        }
        if (line.type == LINE_DIRECTIVE &&
            lsp_is_include_directive(line.mnemonic) &&
            line.operand.expr_text[0]) {
            char name[256], path[1024];
            lsp_unquote(line.operand.expr_text, name, sizeof(name));
            if (name[0]) {
                char *nested = lsp_resolve_include(dir, name, path,
                                                   sizeof(path));
                if (nested) {
                    char ndir[1024];
                    lsp_dirname(path, ndir, sizeof(ndir));
                    lsp_scan_includes(symbols, ndir, nested, depth + 1);
                    free(nested);
                }
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
}

/* Directives that define data/space and shouldn't have operand label checks */
static bool is_data_directive(const char *mnemonic) {
    return strcasecmp(mnemonic, "ASC") == 0 || strcasecmp(mnemonic, "STR") == 0 ||
           strcasecmp(mnemonic, "HEX") == 0 || strcasecmp(mnemonic, "TITLE") == 0 ||
           strcasecmp(mnemonic, "PUT") == 0 || strcasecmp(mnemonic, "USE") == 0 ||
           strcasecmp(mnemonic, "INCLUDE") == 0 || strcasecmp(mnemonic, "COPY") == 0 ||
           strcasecmp(mnemonic, "PROC") == 0 || strcasecmp(mnemonic, "ENDP") == 0 ||
           strcasecmp(mnemonic, "START") == 0 || strcasecmp(mnemonic, "END") == 0 ||
           strcasecmp(mnemonic, "IMPORT") == 0 || strcasecmp(mnemonic, "EXPORT") == 0 ||
           strcasecmp(mnemonic, "ENTRY") == 0 || strcasecmp(mnemonic, "EXTRN") == 0 ||
           strcasecmp(mnemonic, "MACHINE") == 0 || strcasecmp(mnemonic, "CPU") == 0;
}

/* Return true if the URI's file extension is one of the non-assembly
 * languages lspiigs handles via dedicated front-ends (or — for now —
 * doesn't analyze at all rather than feed Pascal/C through the
 * assembler line parser and emit cascades of bogus "Unknown
 * instruction" diagnostics).  Match the last `.ext` (case-insensitive)
 * before any `?` query string. */
static bool uri_is_nonasm_language(const char *uri) {
    if (!uri) return false;
    size_t len = strlen(uri);
    /* Strip optional `?query` or `#fragment` */
    for (size_t i = 0; i < len; i++) {
        if (uri[i] == '?' || uri[i] == '#') { len = i; break; }
    }
    /* Find last '.' after the last '/' */
    size_t dot = (size_t)-1;
    for (size_t i = 0; i < len; i++) {
        char c = uri[i];
        if (c == '/' || c == '\\') dot = (size_t)-1;
        else if (c == '.') dot = i;
    }
    if (dot == (size_t)-1) return false;
    const char *ext = uri + dot;  /* includes the '.' */
    static const char *const nonasm[] = {
        ".p", ".P", ".pas", ".PAS", ".pii", ".PII",
        ".c", ".C", ".h", ".H", ".cc", ".cpp", ".cxx", ".hpp",
        ".r", ".R", ".rez", ".REZ",
        NULL
    };
    for (int i = 0; nonasm[i]; i++) {
        size_t n = strlen(nonasm[i]);
        if (len - dot == n && strncasecmp(ext, nonasm[i], n) == 0) return true;
    }
    return false;
}

/* Ledger LSP-05.  `symtab_define_at(..., 0, ...)` stored a hard-coded ZERO for
 * every symbol, and `hover.c` then printed `Value: $0000 (0)` for every equate
 * as a statement of fact.  Not "unknown", not omitted -- a number, in the
 * position a reader takes to be the answer.  `wInContent equ $0013` hovered as
 * `Value: $0000 (0)`.
 *
 * The language server cannot run the full expression evaluator: it links the
 * assembler's PARSER but not `expressions.c`, whose evaluator needs the
 * assembler's symbol table, segment state and pass model.  What it can do is
 * the case that covers most equates -- a literal -- and, where it cannot, say
 * so instead of inventing a number.  `SYMF_FORWARD` carries that distinction:
 * "defined, value not yet resolved" is exactly what this is, so no new flag is
 * needed and `hover` can simply not claim a value it does not have. */
static bool lsp_parse_literal(const char *text, uint32_t *out) {
    if (!text || !out) return false;
    const char *p = text;
    while (*p == ' ' || *p == '\t') p++;

    bool negate = false;
    if (*p == '-') { negate = true; p++; }
    else if (*p == '+') { p++; }

    uint64_t v = 0;
    int digits = 0;

    if (*p == '$' || (p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))) {
        p += (*p == '$') ? 1 : 2;
        while (isxdigit((unsigned char)*p) || *p == '_') {
            if (*p == '_') { p++; continue; }
            char c = (char)toupper((unsigned char)*p);
            v = v * 16 + (uint64_t)((c <= '9') ? (c - '0') : (c - 'A' + 10));
            digits++; p++;
        }
    } else if (*p == '%') {
        p++;
        while (*p == '0' || *p == '1' || *p == '_') {
            if (*p == '_') { p++; continue; }
            v = v * 2 + (uint64_t)(*p - '0');
            digits++; p++;
        }
    } else if (*p == '\'' && p[1] && p[2] == '\'') {
        v = (uint64_t)(unsigned char)p[1];
        digits = 1;
        p += 3;
    } else {
        while (isdigit((unsigned char)*p) || *p == '_') {
            if (*p == '_') { p++; continue; }
            v = v * 10 + (uint64_t)(*p - '0');
            digits++; p++;
        }
    }
    if (digits == 0) return false;

    /* Anything after the literal makes it an EXPRESSION, and an expression this
     * function cannot evaluate must not be reported as if it could. */
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '\0' && *p != ';') return false;

    *out = negate ? (uint32_t)(-(int64_t)v) : (uint32_t)v;
    return true;
}

lsp_analysis_t* lsp_analyze(lsp_document_t *doc) {
    if (!doc) return NULL;

    lsp_analysis_t *an = calloc(1, sizeof(lsp_analysis_t));
    if (!an) return NULL;

    an->diag_capacity = 32;
    an->diagnostics = calloc(an->diag_capacity, sizeof(lsp_diagnostic_t));
    if (!an->diagnostics) {
        free(an);
        return NULL;
    }

    an->symbols = symtab_create(1024, false);
    if (!an->symbols) {
        free(an->diagnostics);
        free(an);
        return NULL;
    }

    /* The current analyzer is hardcoded to use the asmiigs line parser.
     * For Pascal / C / Rez documents this would produce cascades of bogus
     * "Unknown instruction or macro '<keyword>'" diagnostics on every
     * line.  Until per-language front-ends land, return an empty analysis
     * for non-assembly URIs — empty diagnostics is more useful than
     * actively wrong ones, and editors will then fall back to their own
     * lexers for syntax highlighting. */
    if (uri_is_nonasm_language(doc->uri)) {
        return an;
    }

    /* === Pass 1: Parse lines, collect symbols, report syntax errors === */
    parsed_line_t line;
    for (size_t i = 0; i < doc->line_count; i++) {
        const char *text = lsp_doc_get_line(doc, i);
        if (!text) continue;

        memset(&line, 0, sizeof(line));

        /* Parse line */
        int result = parse_line(text, &g_parser_config, &line);

        /* LSP leniency: allow mnemonic in column 1 without label */
        if (result < 0 && strstr(line.error, "Expected mnemonic") != NULL) {
            if (text[0] && !isspace((unsigned char)text[0])) {
                char token[64];
                size_t tok_len = 0;
                while (text[tok_len] &&
                       !isspace((unsigned char)text[tok_len]) &&
                       text[tok_len] != ':' &&
                       tok_len + 1 < sizeof(token)) {
                    token[tok_len] = text[tok_len];
                    tok_len++;
                }
                token[tok_len] = '\0';

                if (tok_len > 0 && text[tok_len] != ':') {
                    if (lib65816_parse_mnemonic(token) != I_INVALID || is_directive(token)) {
                        size_t len = strlen(text);
                        char *prefixed = malloc(len + 2);
                        if (prefixed) {
                            prefixed[0] = ' ';
                            memcpy(prefixed + 1, text, len + 1);

                            parsed_line_t line2;
                            memset(&line2, 0, sizeof(line2));
                            int result2 = parse_line(prefixed, &g_parser_config, &line2);
                            if (result2 == 0) {
                                line = line2;
                                result = 0;
                            }
                            free(prefixed);
                        }
                    }
                }
            }
        }

        if (result == 0) {
            /* Additional validation */
            if (line.type == LINE_INSTRUCTION) {
                /* Check if opcode exists for this mode */
                const opcode_info_t *info = lib65816_find_opcode(line.instr, line.operand.mode);

                /* Retry with promoted modes if not found */
                if (!info) {
                    if (line.operand.mode == AM_IMMEDIATE) {
                        /* Try M or X dependent immediate */
                        info = lib65816_find_opcode(line.instr, AM_IMMEDIATE_M);
                        if (!info) info = lib65816_find_opcode(line.instr, AM_IMMEDIATE_X);
                    } else if (line.operand.mode == AM_ABSOLUTE ||
                               line.operand.mode == AM_DIRECT_PAGE) {
                        /* Ledger LSP-02.  A label operand parses as ABSOLUTE (or
                         * DIRECT_PAGE for a small value), and the ladder tried
                         * only DIRECT_PAGE -- so every RELATIVE instruction fell
                         * through to "Invalid addressing mode".  All ten of
                         * `BNE BEQ BCC BCS BMI BPL BVC BVS BRA BRL` were flagged
                         * severity-1 on source asmiigs assembles cleanly, which
                         * put a red error on nearly every line of ordinary
                         * assembly. */
                        if (line.operand.mode == AM_ABSOLUTE)
                            info = lib65816_find_opcode(line.instr, AM_DIRECT_PAGE);
                        if (!info)
                            info = lib65816_find_opcode(line.instr, AM_RELATIVE);
                        if (!info)
                            info = lib65816_find_opcode(line.instr, AM_RELATIVE_LONG);
                        if (!info && line.operand.mode == AM_DIRECT_PAGE)
                            info = lib65816_find_opcode(line.instr, AM_ABSOLUTE);
                    } else if (line.operand.mode == AM_RELATIVE) {
                        /* Try BRL */
                        info = lib65816_find_opcode(line.instr, AM_RELATIVE_LONG);
                    }
                }

                if (!info) {
                    snprintf(line.error, sizeof(line.error),
                             "Invalid addressing mode for instruction '%s'", line.mnemonic);
                    result = -1;
                }
            } else if (line.type == LINE_ERROR) {
                result = -1;
            } else if (line.type == LINE_MACRO_CALL) {
                snprintf(line.error, sizeof(line.error),
                         "Unknown instruction or macro '%s'", line.mnemonic);
                result = -1;
            }
        }

        if (result < 0) {
            bool suppress = false;
            if (line.type == LINE_MACRO_DEF || line.type == LINE_MACRO_END) {
                suppress = true;
            } else if (line.error[0] && strstr(line.error, "Unknown instruction or macro") != NULL) {
                if (text[0] == '.' || strncasecmp(text, "macro", 5) == 0 ||
                    strncasecmp(text, "endm", 4) == 0 || strncasecmp(text, "endmacro", 8) == 0) {
                    suppress = true;
                }
            }

            if (suppress) {
                continue;
            }

            int col = line.error_column > 0 ? line.error_column - 1 : 0;
            const char *msg = line.error[0] ? line.error : "Syntax error";
            int severity = 1; /* Error */
            if (line.type == LINE_MACRO_CALL ||
                (line.error[0] && strstr(line.error, "Unknown instruction or macro") != NULL)) {
                severity = 2; /* Warning */
            }
            add_diagnostic(an, (int)i, col, severity, msg);
        } else {
            /* Symbol collection */
            if (line.has_label) {
                symbol_type_t type = SYM_LABEL;
                if (line.type == LINE_DIRECTIVE) {
                    if (strcasecmp(line.mnemonic, "EQU") == 0 ||
                        strcasecmp(line.mnemonic, "GEQU") == 0) {
                        type = SYM_EQUATE;
                    } else if (strcasecmp(line.mnemonic, "SET") == 0) {
                        type = SYM_SET;
                    } else if (strcasecmp(line.mnemonic, "MACRO") == 0) {
                        /* Ledger LSP-05: a macro definition was typed as a
                         * plain label, so hover called it "Label" and
                         * completion offered it with the wrong kind. */
                        type = SYM_MACRO;
                    }
                }
                uint32_t sym_val = 0;
                symbol_flags_t sym_flags = SYMF_NONE;
                if ((type == SYM_EQUATE || type == SYM_SET) &&
                    line.operand.expr_text[0]) {
                    if (!lsp_parse_literal(line.operand.expr_text, &sym_val)) {
                        /* An expression this server cannot evaluate.  Mark it
                         * unresolved so hover declines to state a value rather
                         * than reporting the placeholder zero as fact. */
                        sym_flags = SYMF_FORWARD;
                    }
                } else if (type != SYM_EQUATE && type != SYM_SET) {
                    /* A plain label's value is its address, which needs a pass
                     * this server does not run. */
                    sym_flags = SYMF_FORWARD;
                }
                symbol_t *sym = symtab_define_at(an->symbols, line.label, sym_val,
                                                  type, sym_flags,
                                                  doc->uri, (uint32_t)i);
                /* Duplicate symbol detection */
                if (sym && (sym->flags & SYMF_MULTIDEF) && sym->line != (uint32_t)i) {
                    char msg[192];
                    snprintf(msg, sizeof(msg), "Duplicate symbol '%s' (first defined on line %u)",
                             line.label, sym->line + 1);
                    add_diagnostic(an, (int)i, 0, 2, msg); /* severity 2 = warning */
                }
            }
        }
    }

    /* === Pass 1b: follow INCLUDE/COPY/PUT/USE.  Ledger LSP-05. ===
     *
     * Runs between the two passes on purpose: after the document's own labels
     * (so a local definition wins and keeps its real type and position) and
     * before the reference check (which is what was producing the hints).
     * A file the server cannot find changes nothing -- the hints come back for
     * that include and no diagnostic is invented about the path, because a
     * missing include is a build-configuration fact this server does not have. */
    {
        char selfpath[1024], dir[1024];
        if (lsp_uri_to_path(doc->uri, selfpath, sizeof(selfpath))) {
            lsp_dirname(selfpath, dir, sizeof(dir));
            for (size_t i = 0; i < doc->line_count; i++) {
                const char *text = lsp_doc_get_line(doc, i);
                if (!text) continue;
                memset(&line, 0, sizeof(line));
                parse_line(text, &g_parser_config, &line);
                if (line.type != LINE_DIRECTIVE ||
                    !lsp_is_include_directive(line.mnemonic) ||
                    !line.operand.expr_text[0]) continue;
                char name[256], path[1024];
                lsp_unquote(line.operand.expr_text, name, sizeof(name));
                if (!name[0]) continue;
                char *inc = lsp_resolve_include(dir, name, path, sizeof(path));
                if (!inc) continue;
                char idir[1024];
                lsp_dirname(path, idir, sizeof(idir));
                lsp_scan_includes(an->symbols, idir, inc, 1);
                free(inc);
            }
        }
    }

    /* === Pass 2: Check operand label references against symbol table === */
    for (size_t i = 0; i < doc->line_count; i++) {
        const char *text = lsp_doc_get_line(doc, i);
        if (!text) continue;

        memset(&line, 0, sizeof(line));
        int result = parse_line(text, &g_parser_config, &line);

        /* Re-apply LSP leniency for column-1 mnemonics */
        if (result < 0 && strstr(line.error, "Expected mnemonic") != NULL) {
            if (text[0] && !isspace((unsigned char)text[0])) {
                char token[64];
                size_t tok_len = 0;
                while (text[tok_len] && !isspace((unsigned char)text[tok_len]) &&
                       text[tok_len] != ':' && tok_len + 1 < sizeof(token)) {
                    token[tok_len] = text[tok_len];
                    tok_len++;
                }
                token[tok_len] = '\0';
                if (tok_len > 0 && text[tok_len] != ':') {
                    if (lib65816_parse_mnemonic(token) != I_INVALID || is_directive(token)) {
                        size_t len = strlen(text);
                        char *prefixed = malloc(len + 2);
                        if (prefixed) {
                            prefixed[0] = ' ';
                            memcpy(prefixed + 1, text, len + 1);
                            parsed_line_t line2;
                            memset(&line2, 0, sizeof(line2));
                            if (parse_line(prefixed, &g_parser_config, &line2) == 0) {
                                line = line2;
                                result = 0;
                            }
                            free(prefixed);
                        }
                    }
                }
            }
        }

        if (result != 0) continue;

        /* Check instruction operand references */
        if (line.type == LINE_INSTRUCTION && line.operand.expr_text[0]) {
            check_operand_references(an, line.operand.expr_text, (int)i);
        }
        /* Check directive operand references (EQU values, DS sizes, etc.) */
        else if (line.type == LINE_DIRECTIVE && line.operand.expr_text[0]) {
            if (!is_data_directive(line.mnemonic)) {
                check_operand_references(an, line.operand.expr_text, (int)i);
            }
        }
    }

    return an;
}

void lsp_analysis_free(lsp_analysis_t *analysis) {
    if (!analysis) return;
    
    for (size_t i = 0; i < analysis->diag_count; i++) {
        free(analysis->diagnostics[i].message);
    }
    free(analysis->diagnostics);
    
    symtab_free(analysis->symbols);
    free(analysis);
}
