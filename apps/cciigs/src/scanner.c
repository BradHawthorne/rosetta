/**
 * @file scanner.c
 * @brief C89 Lexical Analyzer for cciigs
 *
 * Tokenizes C89 source code into a stream of tokens.
 * Handles: keywords, identifiers, number literals (decimal, hex, octal, float),
 * string/char literals with escape sequences, operators, punctuation, comments.
 */

#include "cc_internal.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>

/*===========================================================================
 * Character Classification
 *===========================================================================*/

static bool g_gnu_extensions;  /* defined with its setter below */

/* The Mac OS Roman letters ORCA/C takes in an identifier, bit (b - $80) of
 * this map: the 73 bytes its charKinds table (Table.asm) classes as `letter`
 * -- accented Latin letters, ligatures and Greek-looking symbols.  ORCA/C
 * has them in every mode, and its conformance test C24.0.3 uses them.  In GNU
 * mode a byte that is not UTF-8 is gcc's "stray" error, as before (CC-52). */
static const unsigned char orca_letters[16] = { 0xFF, 0xFF, 0xFF, 0xFF, 0x80, 0xC0, 0xF0, 0xFB, 0x50, 0xF8, 0x00, 0xC3, 0xE0, 0xFF, 0x3E, 0x00 };

static inline bool is_ident_start(char c) {
    unsigned char u = (unsigned char)c;
    if (u >= 0x80)
        return !g_gnu_extensions && (orca_letters[(u - 0x80) >> 3] >> ((u - 0x80) & 7) & 1);
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static inline bool is_ident_char(char c) {
    return is_ident_start(c) || (c >= '0' && c <= '9');
}

static inline bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

static inline bool is_hex_digit(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static inline bool is_oct_digit(char c) {
    return c >= '0' && c <= '7';
}

/*===========================================================================
 * Scanner Helpers
 *===========================================================================*/

static inline char peek_char(const cc_scanner_t *s) {
    return (s->pos < s->source_len) ? s->source[s->pos] : '\0';
}

static inline char peek_char2(const cc_scanner_t *s) {
    return (s->pos + 1 < s->source_len) ? s->source[s->pos + 1] : '\0';
}

static inline char peek_char3(const cc_scanner_t *s) {
    return (s->pos + 2 < s->source_len) ? s->source[s->pos + 2] : '\0';
}

void cc_scanner_sync_line(cc_scanner_t *s) {
    while (s->splice_next < s->splice_count && s->splices[s->splice_next] <= s->pos) {
        s->line++;
        s->col = 1;
        s->splice_next++;
    }
}

static char advance(cc_scanner_t *s) {
    if (s->pos >= s->source_len) return '\0';
    char c = s->source[s->pos++];
    if (c == '\n') {
        s->line++;
        s->col = 1;
    } else {
        s->col++;
    }
    cc_scanner_sync_line(s);
    return c;
}

static bool match(cc_scanner_t *s, char expected) {
    if (s->pos < s->source_len && s->source[s->pos] == expected) {
        advance(s);
        return true;
    }
    return false;
}

static cc_token_t make_token(cc_scanner_t *s, cc_token_type_t type,
                             const char *start, int length) {
    cc_token_t tok;
    memset(&tok, 0, sizeof(tok));
    tok.type = type;
    tok.file = s->file;
    tok.line = s->line;
    tok.col = s->col - length;
    tok.start = start;
    tok.length = length;
    return tok;
}

static bool g_scan_quiet;    /* defined with the escape diagnostics below */

static cc_token_t error_token(cc_scanner_t *s, const char *msg) {
    cc_token_t tok;
    memset(&tok, 0, sizeof(tok));
    tok.type = TOK_ERROR;
    tok.file = s->file;
    tok.line = s->line;
    tok.col = s->col;
    /* The token's text is its source spelling, which -E writes; it was the
     * message, so `"abc` came out as "unterminated string literal" (CC-27). */
    size_t from = s->tok_start <= s->pos ? s->tok_start : s->pos;
    tok.start = s->source + from;
    tok.length = (int)(s->pos - from);
    s->error_count++;
    snprintf(s->error_msg, sizeof(s->error_msg), "%s:%d:%d: error: %s",
             s->file ? s->file : "<input>", s->line, s->col, msg);
    /* The parser sees only TOK_ERROR and says "expected expression"; the cause is
     * named here, where it is known (nothing in an inactive #if group is). */
    if (!g_scan_quiet) fprintf(stderr, "%s\n", s->error_msg);
    return tok;
}

/*===========================================================================
 * Keyword Table
 *===========================================================================*/

typedef struct {
    const char *word;
    cc_token_type_t type;
} keyword_entry_t;

static const keyword_entry_t keywords[] = {
    {"auto",     TOK_AUTO},
    {"break",    TOK_BREAK},
    {"case",     TOK_CASE},
    {"char",     TOK_CHAR},
    {"const",    TOK_CONST},
    {"continue", TOK_CONTINUE},
    {"default",  TOK_DEFAULT},
    {"do",       TOK_DO},
    {"double",   TOK_DOUBLE},
    {"else",     TOK_ELSE},
    {"enum",     TOK_ENUM},
    {"extern",   TOK_EXTERN},
    {"float",    TOK_FLOAT},
    {"for",      TOK_FOR},
    {"goto",     TOK_GOTO},
    {"if",       TOK_IF},
    {"int",      TOK_INT},
    {"long",     TOK_LONG},
    {"register", TOK_REGISTER},
    {"return",   TOK_RETURN},
    {"short",    TOK_SHORT},
    {"signed",   TOK_SIGNED},
    {"sizeof",   TOK_SIZEOF},
    {"static",   TOK_STATIC},
    {"struct",   TOK_STRUCT},
    {"switch",   TOK_SWITCH},
    {"typedef",  TOK_TYPEDEF},
    {"union",    TOK_UNION},
    {"unsigned", TOK_UNSIGNED},
    {"void",     TOK_VOID},
    {"volatile", TOK_VOLATILE},
    {"while",    TOK_WHILE},
    /* C99 keywords (always recognized as reserved identifiers) */
    {"_Bool",    TOK_BOOL},
    {"inline",   TOK_INLINE},
    {"restrict", TOK_RESTRICT},
    /* C11 keywords */
    {"_Static_assert", TOK_STATIC_ASSERT},
    {"_Generic",       TOK_GENERIC},
    {"_Noreturn",      TOK_NORETURN},
    {"_Alignof",       TOK_ALIGNOF},
    {"_Alignas",       TOK_ALIGNAS},
    /* C23 keywords */
    {"typeof",         TOK_TYPEOF},
    {"typeof_unqual",  TOK_TYPEOF_UNQUAL},
    {"nullptr",        TOK_NULLPTR},
    /* ORCA/C compatibility keywords */
    {"pascal",         TOK_PASCAL},
    {"comp",           TOK_COMP},
    {"extended",       TOK_EXTENDED},
    /* Phase-6 far-data qualifier: forced-LONG (24-bit) addressing for a
     * marked global so it is bank-independent wherever the linker places it. */
    {"__far",          TOK_FAR},
    {"__pv_far",       TOK_FAR},
    /* __saveds function attribute: a toolbox/GS-OS callback (WDEF/CDEF/MDEF)
     * is JSL'd by the toolbox with ITS OWN DP/DBR.  On entry __saveds saves
     * the caller DP+DBR, establishes DBR=$00 (so the bank-0 globals the
     * cciigs DBR=$00 data model assumes are reachable) + its own DP, then on
     * exit restores the caller DP+DBR before returning. */
    {"__saveds",       TOK_SAVEDS},
    /* GNU attribute specifiers (GSnux R0 (5), (8)): parsed by the parser
     * rather than seen as an identifier, which turned
     * `struct {...} __attribute__((packed));` into a function declaration. */
    {"__attribute__",  TOK_ATTRIBUTE},
    {"__attribute",    TOK_ATTRIBUTE},
    {NULL, 0}
};

/* GNU mode only (cc_gnu_extensions()): the GNU alternate keyword spellings
 * (GSnux census group A, and R0 (5)'s __alignof__).  In the ISO/ORCA modes
 * these stay ordinary identifiers, as they always were, so no ORCA- or
 * MPW-era source that uses one as a name changes meaning.  __extension__ is
 * dropped by the scanner itself, also in GNU mode only. */
static bool g_gnu_extensions = false;  /* declared above, for is_ident_start */

void cc_set_gnu_extensions(bool on) { g_gnu_extensions = on; }
bool cc_gnu_extensions(void) { return g_gnu_extensions; }

/* ORCA/C reads six Mac Roman bytes as operators (Table.asm charKinds and
 * charSym), each a whole token: its scanner never looks at the next byte, so
 * `«=` is `<<` then `=` (CC-23).  The IIgs modes only: in GNU mode these are
 * UTF-8 bytes, and a stray `²` must not become `<=`. */
cc_token_type_t cc_orca_glyph_token(unsigned char c) {
    if (g_gnu_extensions) return TOK_EOF;
    switch (c) {
        case 0xAD: return TOK_BANG_EQ;   /* ≠ */
        case 0xB2: return TOK_LT_EQ;     /* ≤ */
        case 0xB3: return TOK_GT_EQ;     /* ≥ */
        case 0xC7: return TOK_LSHIFT;    /* « */
        case 0xC8: return TOK_RSHIFT;    /* » */
        case 0xD6: return TOK_SLASH;     /* ÷ */
        default:   return TOK_EOF;
    }
}

/* Backspace and Mac Roman's non-breaking space ($CA) are white space to
 * ORCA/C, in code and in directives alike.  The IIgs modes only. */
bool cc_orca_hspace(unsigned char c) {
    return !g_gnu_extensions && (c == 0x08 || c == 0xCA);
}

static const keyword_entry_t gnu_keywords[] = {
    {"__alignof__",    TOK_ALIGNOF},
    {"__alignof",      TOK_ALIGNOF},
    {"__typeof__",     TOK_TYPEOF},
    {"__typeof",       TOK_TYPEOF},
    {"__typeof_unqual__", TOK_TYPEOF_UNQUAL},
    {"__typeof_unqual",   TOK_TYPEOF_UNQUAL},
    {"__const",        TOK_CONST},
    {"__const__",      TOK_CONST},
    {"__signed",       TOK_SIGNED},
    {"__signed__",     TOK_SIGNED},
    {"__restrict",     TOK_RESTRICT},
    {"__restrict__",   TOK_RESTRICT},
    {"__volatile",     TOK_VOLATILE},
    {"__volatile__",   TOK_VOLATILE},
    {"__inline",       TOK_INLINE},
    {"__inline__",     TOK_INLINE},
    {NULL, 0}
};

static cc_token_type_t lookup_keyword(const char *start, int length) {
    for (const keyword_entry_t *k = keywords; k->word; k++) {
        if ((int)strlen(k->word) == length &&
            memcmp(k->word, start, length) == 0) {
            return k->type;
        }
    }
    if (g_gnu_extensions && length > 2 && start[0] == '_' && start[1] == '_') {
        for (const keyword_entry_t *k = gnu_keywords; k->word; k++) {
            if ((int)strlen(k->word) == length &&
                memcmp(k->word, start, length) == 0) {
                return k->type;
            }
        }
    }
    return TOK_IDENT;
}

/*===========================================================================
 * Skip Whitespace and Comments
 *===========================================================================*/

static void skip_whitespace(cc_scanner_t *s) {
    for (;;) {
        char c = peek_char(s);

        /* Whitespace: space, horizontal and vertical tab, form feed, newline
         * (C 6.4p3).  VT and FF arrive here only in GNU mode; in the IIgs
         * modes cc_normalize_line_terminators made them newlines (CC-20). */
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f' ||
            cc_orca_hspace((unsigned char)c)) {
            advance(s);
            continue;
        }

        /* Block comment */
        if (c == '/' && peek_char2(s) == '*') {
            advance(s);  /* / */
            advance(s);  /* * */
            while (s->pos < s->source_len) {
                if (peek_char(s) == '*' && peek_char2(s) == '/') {
                    advance(s);  /* * */
                    advance(s);  /* / */
                    break;
                }
                advance(s);
            }
            continue;
        }

        /* Line comment (common extension, accepted in C89 mode) */
        if (c == '/' && peek_char2(s) == '/') {
            while (s->pos < s->source_len && peek_char(s) != '\n') {
                advance(s);
            }
            continue;
        }

        break;
    }
}

/*===========================================================================
 * String Buffer Management
 *===========================================================================*/

static void strbuf_reset(cc_scanner_t *s) {
    s->str_buf_len = 0;
}

static void strbuf_push(cc_scanner_t *s, char c) {
    if (s->str_buf_len >= s->str_buf_cap) {
        int newcap = s->str_buf_cap ? (s->str_buf_cap <= INT_MAX / 2 ? s->str_buf_cap * 2 : INT_MAX) : 256;
        char *newbuf = realloc(s->str_buf, newcap);
        if (!newbuf) return;
        s->str_buf = newbuf;
        s->str_buf_cap = newcap;
    }
    s->str_buf[s->str_buf_len++] = c;
}

/*===========================================================================
 * Escape Sequence Parser
 *===========================================================================*/

/* The preprocessor scans the tokens of an inactive #if group too; nothing in
 * one is diagnosed (cc_scanner_set_quiet). */
void cc_scanner_set_quiet(bool quiet) { g_scan_quiet = quiet; }

static void scan_warn_escape(cc_scanner_t *s, char c, const char *note) {
    if (g_scan_quiet) return;
    if (c == '\n' || c == '\0') return;     /* a line splice or the end: not an escape */
    fprintf(stderr, "%s:%d:%d: warning: unknown escape sequence '\\%c'%s\n",
            s->file ? s->file : "<input>", s->line, s->col, c, note);
}

/* `\p` is ORCA/C's Pascal-string marker in the IIgs (ISO/ORCA/MPW-IIgs) modes.
 * scan_escape returns its character 'p' and sets *pascal; the string scanner decides
 * whether it is the marker (the first character of a string) or just 'p' (anywhere
 * else).  In GNU mode it is an unknown escape like any other. */
static void scan_warn_pascal_here(cc_scanner_t *s) {
    if (g_scan_quiet) return;
    fprintf(stderr, "%s:%d:%d: warning: '\\p' is the character 'p' here: it marks a Pascal "
            "string only as the first character of a string literal\n",
            s->file ? s->file : "<input>", s->line, s->col);
}

/* Errors the scanner reports without a TOK_ERROR: the literal around them
 * is still one token, and the driver adds these to its count. */
static int g_scan_diag_errors;
int cc_scanner_diag_errors(void) { return g_scan_diag_errors; }

/* An octal or hex escape whose value does not fit a char (C 6.4.4.4p9, a
 * constraint).  ORCA/C reports error 162 and goes on with the low byte
 * (EscapeCh); GCC warns, and in GNU mode so does cciigs.  The literal is
 * scanned to its end either way, so one bad escape is one diagnostic.  It
 * was truncated in silence (IF-09). */
static int scan_escape_range(cc_scanner_t *s, const char *kind, int val) {
    if (!g_scan_quiet) {
        fprintf(stderr, "%s:%d:%d: %s: %s escape sequence out of range\n",
                s->file ? s->file : "<input>", s->line, s->col,
                g_gnu_extensions ? "warning" : "error", kind);
        if (!g_gnu_extensions) g_scan_diag_errors++;
    }
    return val & 0xFF;
}

static int scan_escape(cc_scanner_t *s, bool *pascal) {
    char c = advance(s);
    if (pascal) *pascal = false;
    switch (c) {
        case 'a':  return '\a';
        case 'b':  return '\b';
        case 'f':  return '\f';
        case 'n':  return '\n';
        case 'r':  return '\r';
        case 't':  return '\t';
        case 'v':  return '\v';
        /* GNU \e / \E: ESC, so Linux's "\e[" console sequences keep their ESC
         * (census miscompile 9).  GNU mode only: ISO C has no \e, and the
         * ISO/ORCA modes keep the value they always gave ('e', 0x65) -- now
         * with the diagnostic ISO requires for an unknown escape. */
        case 'e':
        case 'E':
            if (g_gnu_extensions) return 27;
            scan_warn_escape(s, c, " (it is ESC with --std=gnu* or -fgnu-extensions)");
            return c;
        case 'p':
            if (g_gnu_extensions) { scan_warn_escape(s, c, ""); return c; }
            if (pascal) *pascal = true;
            return c;
        case '\\': return '\\';
        case '\'': return '\'';
        case '"':  return '"';
        case '?':  return '?';
        case '0': case '1': case '2': case '3':
        case '4': case '5': case '6': case '7': {
            /* Octal escape: 1-3 digits */
            int val = c - '0';
            if (is_oct_digit(peek_char(s))) {
                val = val * 8 + (advance(s) - '0');
                if (is_oct_digit(peek_char(s))) {
                    val = val * 8 + (advance(s) - '0');
                }
            }
            if (val > 0xFF) return scan_escape_range(s, "octal", val);
            return val;
        }
        case 'x': {
            /* Hex escape: 1+ digits */
            int val = 0;
            bool big = false;
            if (!is_hex_digit(peek_char(s))) {
                return -1;  /* Error: \x with no digits */
            }
            /* any number of digits: keep the low byte, and whether more
             * was ever set (val * 16 overflowed int past 7 digits) */
            while (is_hex_digit(peek_char(s))) {
                char h = advance(s);
                if (h >= '0' && h <= '9') val = val * 16 + (h - '0');
                else if (h >= 'a' && h <= 'f') val = val * 16 + (h - 'a' + 10);
                else val = val * 16 + (h - 'A' + 10);
                if (val > 0xFF) { big = true; val &= 0xFF; }
            }
            if (big) return scan_escape_range(s, "hex", val);
            return val;
        }
        default:
            /* Unknown escape: the character as-is, as always -- but ISO C
             * requires a diagnostic (C99 6.4.4.4), and none was given. */
            scan_warn_escape(s, c, "");
            return c;
    }
}

/*===========================================================================
 * Number Literal Scanner
 *===========================================================================*/

static cc_token_t scan_number(cc_scanner_t *s) {
    const char *start = s->source + s->pos - 1;  /* Already consumed first digit */
    int start_line = s->line;
    int start_col = s->col - 1;
    char first = start[0];
    bool is_float = false;
    bool is_hex = false;
    bool is_octal = false;
    bool is_binary = false;

    /* Float starting with dot: .5, .123e4, etc. */
    if (first == '.') {
        is_float = true;
        while (is_digit(peek_char(s)) || peek_char(s) == '\'') advance(s);
        if (peek_char(s) == 'e' || peek_char(s) == 'E') {
            advance(s);
            if (peek_char(s) == '+' || peek_char(s) == '-') advance(s);
            while (is_digit(peek_char(s)) || peek_char(s) == '\'') advance(s);
        }
    }
    /* Hex: 0x or 0X */
    else if (first == '0' && (peek_char(s) == 'x' || peek_char(s) == 'X')) {
        advance(s);  /* x/X */
        is_hex = true;
        while (is_hex_digit(peek_char(s)) || peek_char(s) == '\'') advance(s);
        /* Hex float: 0x1.0p10 or 0xAp5 */
        if (peek_char(s) == '.' || peek_char(s) == 'p' || peek_char(s) == 'P') {
            if (peek_char(s) == '.') {
                is_float = true;
                advance(s);  /* . */
                while (is_hex_digit(peek_char(s)) || peek_char(s) == '\'') advance(s);
            }
            if (peek_char(s) == 'p' || peek_char(s) == 'P') {
                is_float = true;
                advance(s);  /* p/P */
                if (peek_char(s) == '+' || peek_char(s) == '-') advance(s);
                while (is_digit(peek_char(s)) || peek_char(s) == '\'') advance(s);
            }
        }
    }
    /* Binary: 0b or 0B */
    else if (first == '0' && (peek_char(s) == 'b' || peek_char(s) == 'B')) {
        advance(s);  /* b/B */
        is_binary = true;
        while (peek_char(s) == '0' || peek_char(s) == '1' || peek_char(s) == '\'') advance(s);
    }
    /* Decimal, octal or float.  A leading 0 makes an integer octal, but a
     * floating constant's digit sequence is decimal whatever it starts with
     * (C 6.4.4.2), so the octal scan stopped `00.5` and `09e1` at their first
     * non-octal character and left the rest as an invalid suffix (CC-46). */
    else {
        while (is_digit(peek_char(s)) || peek_char(s) == '\'') advance(s);
        is_octal = first == '0' && s->source + s->pos - start > 1 &&
                   !(peek_char(s) == '.' && peek_char2(s) != '.') &&
                   peek_char(s) != 'e' && peek_char(s) != 'E';
        if (is_octal) {
            for (const char *q = start + 1; q < s->source + s->pos; q++)
                if (*q == '8' || *q == '9') {
                    static char msg[64];
                    snprintf(msg, sizeof msg, "invalid digit \"%c\" in octal constant", *q);
                    return error_token(s, msg);
                }
        }

        /* Decimal point */
        if (peek_char(s) == '.' && peek_char2(s) != '.') {
            is_float = true;
            advance(s);  /* . */
            while (is_digit(peek_char(s)) || peek_char(s) == '\'') advance(s);
        }

        /* Exponent */
        if (peek_char(s) == 'e' || peek_char(s) == 'E') {
            is_float = true;
            advance(s);  /* e/E */
            if (peek_char(s) == '+' || peek_char(s) == '-') advance(s);
            while (is_digit(peek_char(s)) || peek_char(s) == '\'') advance(s);
        }
    }

    int length = (int)(s->source + s->pos - start);
    cc_token_t tok;
    memset(&tok, 0, sizeof(tok));
    tok.file = s->file;
    tok.line = start_line;
    tok.col = start_col;
    tok.start = start;

    if (is_float) {
        /* Float suffix */
        if (peek_char(s) == 'f' || peek_char(s) == 'F') {
            advance(s);
            tok.type = TOK_FLOAT_LIT;
        } else if (peek_char(s) == 'l' || peek_char(s) == 'L') {
            advance(s);
            tok.type = TOK_DOUBLE_LIT;  /* long double */
        } else {
            tok.type = TOK_DOUBLE_LIT;
        }
        tok.length = (int)(s->source + s->pos - start);

        /* Parse value (strip digit separators).  The copy is the whole
         * constant: a 128-byte buffer cut a long one short, and strtod then
         * read a different number with no diagnostic (CC-46). */
        char sbuf[128], *buf = tok.length < (int)sizeof sbuf ? sbuf : malloc((size_t)tok.length + 1);
        if (!buf) return error_token(s, "out of memory");
        int j = 0;
        for (int i = 0; i < tok.length; i++) {
            if (start[i] != '\'') buf[j++] = start[i];
        }
        buf[j] = '\0';
        tok.val.float_val = strtod(buf, NULL);
        if (buf != sbuf) free(buf);
    } else {
        /* Integer suffixes: U, L, LL, UL, ULL, LU, LLU */
        bool is_unsigned = false;
        int long_count = 0;

        for (int i = 0; i < 4; i++) {
            char sc = peek_char(s);
            if ((sc == 'u' || sc == 'U') && !is_unsigned) {
                advance(s);
                is_unsigned = true;
            } else if ((sc == 'l' || sc == 'L') && long_count < 2) {
                advance(s);
                long_count++;
            } else {
                break;
            }
        }

        tok.length = (int)(s->source + s->pos - start);

        if (is_unsigned && long_count >= 2) tok.type = TOK_ULLONG_LIT;
        else if (long_count >= 2) tok.type = TOK_LLONG_LIT;
        else if (is_unsigned && long_count == 1) tok.type = TOK_ULONG_LIT;
        else if (is_unsigned) tok.type = TOK_UINT_LIT;
        else if (long_count == 1) tok.type = TOK_LONG_LIT;
        else tok.type = TOK_INT_LIT;

        /* Parse integer value (strip digit separators); all of it, as above */
        char sbuf[128], *buf = length < (int)sizeof sbuf ? sbuf : malloc((size_t)length + 1);
        if (!buf) return error_token(s, "out of memory");
        int j = 0;
        for (int i = 0; i < length; i++) {
            if (start[i] != '\'') buf[j++] = start[i];
        }
        buf[j] = '\0';

        errno = 0;
        if (is_hex) {
            tok.val.uint_val = strtoull(buf, NULL, 16);
        } else if (j >= 2 && buf[0] == '0' && (buf[1] == 'b' || buf[1] == 'B')) {
            tok.val.uint_val = strtoull(buf + 2, NULL, 2);
        } else if (is_octal) {
            tok.val.uint_val = strtoull(buf, NULL, 8);
        } else {
            tok.val.uint_val = strtoull(buf, NULL, 10);
        }
        int range = errno == ERANGE;
        if (buf != sbuf) free(buf);
        if (range) {
            return error_token(s, "integer literal overflow");
        }
        tok.val.int_val = (int64_t)tok.val.uint_val;

        /* C99 6.4.4.1: Unsuffixed integer literals auto-promote to the first
         * type in their candidate list that can hold the value:
         *   - decimal:       int → long → long long           (signed only)
         *   - hex/octal/bin: int → unsigned int → long → unsigned long
         *                      → long long → unsigned long long
         * 65816 model: int=16-bit, long=32-bit, long long=64-bit. */
        if (tok.type == TOK_INT_LIT && (is_hex || is_octal || is_binary)) {
            /* Non-decimal: unsigned types are candidates (6.4.4.1p5). */
            uint64_t u = tok.val.uint_val;
            if (u <= 32767ULL) {
                /* fits in int */
            } else if (u <= 65535ULL) {
                tok.type = TOK_UINT_LIT;
            } else if (u <= 2147483647ULL) {
                tok.type = TOK_LONG_LIT;
            } else if (u <= 4294967295ULL) {
                tok.type = TOK_ULONG_LIT;
            } else if (u <= 9223372036854775807ULL) {
                tok.type = TOK_LLONG_LIT;
            } else {
                tok.type = TOK_ULLONG_LIT;
            }
        } else if (tok.type == TOK_INT_LIT) {
            int64_t v = tok.val.int_val;
            if (v < -32768 || v > 32767) {
                tok.type = TOK_LONG_LIT;
                if (v < -2147483648LL || v > 2147483647LL)
                    tok.type = TOK_LLONG_LIT;
            }
        } else if (tok.type == TOK_UINT_LIT) {
            uint64_t v = tok.val.uint_val;
            if (v > 65535U) {
                tok.type = TOK_ULONG_LIT;
                if (v > 4294967295ULL)
                    tok.type = TOK_ULLONG_LIT;
            }
        }
    }

    return tok;
}

/*===========================================================================
 * String/Char Literal Scanner
 *===========================================================================*/

/* The length byte of a p-string holds 0..255; text past that cannot be counted. */
static cc_token_t pascal_too_long(cc_scanner_t *s, size_t n) {
    static char msg[128];
    snprintf(msg, sizeof(msg),
             "Pascal string of %zu bytes: the length byte holds at most 255", n);
    return error_token(s, msg);
}

static cc_token_t scan_string(cc_scanner_t *s) {
    const char *start = s->source + s->pos - 1;  /* Opening quote already consumed */
    int start_line = s->line;
    int start_col = s->col - 1;

    strbuf_reset(s);
    bool pascal = false;     /* `\p` first: byte 0 is the length, set below */

    while (s->pos < s->source_len && peek_char(s) != '"') {
        if (peek_char(s) == '\n' || (peek_char(s) == '\0' && !g_gnu_extensions)) {
            return error_token(s, "unterminated string literal");
        }
        /* Backslash-newline is a line splice (C phase 2): no character at all. */
        if (peek_char(s) == '\\' &&
            (peek_char2(s) == '\n' ||
             (peek_char2(s) == '\r' && peek_char3(s) == '\n'))) {
            advance(s);                                  /* backslash */
            if (peek_char(s) == '\r') advance(s);
            advance(s);                                  /* newline */
            continue;
        }
        if (peek_char(s) == '\\') {
            advance(s);  /* backslash */
            bool is_p = false;
            int esc = scan_escape(s, &is_p);
            if (esc < 0) return error_token(s, "invalid escape sequence");
            if (is_p && s->str_buf_len == 0) {
                pascal = true;
                esc = 0;                       /* the length byte, set below */
            } else if (is_p) {
                scan_warn_pascal_here(s);
            }
            strbuf_push(s, (char)esc);
        } else {
            strbuf_push(s, advance(s));
        }
    }

    if (s->pos >= s->source_len) {
        return error_token(s, "unterminated string literal");
    }
    advance(s);  /* closing " */

    /* A p-string's first byte is the number of bytes after it (ORCA/C Scanner.pas,
     * ch_string: sPtr^.str1[1] := chr(i-1)); a byte holds 0..255. */
    if (pascal) {
        size_t n = s->str_buf_len - 1;
        if (n > 255) return pascal_too_long(s, n);
        s->str_buf[0] = (char)n;
    }

    cc_token_t tok;
    memset(&tok, 0, sizeof(tok));
    tok.type = TOK_STRING_LIT;
    tok.file = s->file;
    tok.line = start_line;
    tok.col = start_col;
    tok.start = start;
    tok.length = (int)(s->source + s->pos - start);

    /* Store decoded string data */
    char *str_copy = malloc(s->str_buf_len + 1);
    if (str_copy) {
        /* An empty literal ("") never grows str_buf, which is still NULL. */
        if (s->str_buf_len) memcpy(str_copy, s->str_buf, s->str_buf_len);
        str_copy[s->str_buf_len] = '\0';
    }
    tok.val.str.data = str_copy;
    tok.val.str.length = s->str_buf_len;
    tok.val.str.pascal = pascal;

    return tok;
}

static cc_token_t scan_char_lit(cc_scanner_t *s) {
    const char *start = s->source + s->pos - 1;
    int start_line = s->line;
    int start_col = s->col - 1;

    /* As ORCA/C's CharConstant (Scanner.pas): every character, escapes
     * included, is packed as (value << 8) | c and the constant is the low
     * word, so 'ab' is 0x6162; it ends at the end of the line.  Only the
     * first character was kept and the rest skipped to the next apostrophe
     * anywhere, which in a skipped group swallowed the lines after it (CC-21). */
    uint32_t val = 0;
    int count = 0;
    while (s->pos < s->source_len && peek_char(s) != '\'' && peek_char(s) != '\n' &&
           !(peek_char(s) == '\0' && !g_gnu_extensions)) {
        int c;
        if (peek_char(s) == '\\') {
            advance(s);
            bool is_p = false;
            c = scan_escape(s, &is_p);
            if (c < 0) return error_token(s, "invalid escape sequence in char literal");
            if (is_p) scan_warn_pascal_here(s);
        } else {
            c = (unsigned char)advance(s);
        }
        val = (val << 8) | (uint32_t)(c & 0xFF);
        count++;
    }
    if (s->pos >= s->source_len || peek_char(s) != '\'')
        return error_token(s, "unterminated character constant");
    advance(s);  /* closing ' */
    if (count == 0) return error_token(s, "empty character constant");
    /* One character keeps its unsigned byte value; more are the low word. */
    int value = count == 1 ? (int)val : (int)(int16_t)(uint16_t)val;

    cc_token_t tok;
    memset(&tok, 0, sizeof(tok));
    tok.type = TOK_CHAR_LIT;
    tok.file = s->file;
    tok.line = start_line;
    tok.col = start_col;
    tok.start = start;
    tok.length = (int)(s->source + s->pos - start);
    tok.val.char_val = value;

    return tok;
}

/*===========================================================================
 * Public API
 *===========================================================================*/

static cc_trigraphs_t g_trigraphs = CC_TRIGRAPHS_REPLACE;
void cc_set_trigraphs(cc_trigraphs_t mode) { g_trigraphs = mode; }

/* The character trigraph ??C stands for, or 0 (C 5.2.1.1). */
static char trigraph_char(char c) {
    switch (c) {
        case '=': return '#';  case '(': return '[';  case '/': return '\\';
        case ')': return ']';  case '\'': return '^'; case '<': return '{';
        case '!': return '|';  case '>': return '}';  case '-': return '~';
        default:  return 0;
    }
}

size_t cc_normalize_line_terminators(char *buf, size_t length,
                                     size_t **splices, size_t *splice_count,
                                     const char *file) {
    size_t out = 0, count = 0, cap = 0;
    size_t *at = NULL;
    /* For GCC's warning on a trigraph left alone: where the output is, so
     * that one in a comment is not reported (unless `??/` ends a // comment,
     * where it would have spliced the next line in), and the physical line. */
    enum { TG_CODE, TG_STR, TG_CHR, TG_LINE, TG_BLOCK } tg = TG_CODE;
    int phys_line = 1;
    /* ORCA/C checks for a mark only after a line end or splice (DebugCheck,
     * from NextCh), not at the first byte of a file. */
    bool line_start = false;
    for (size_t in = 0; in < length; in++) {
        char c = buf[in];
        /* In the IIgs modes, as ORCA/C (Scanner.asm DebugCheck): a $06 or $07
         * byte at the start of a line -- the ORCA editor's debugger break and
         * auto-go marks -- is not part of the source (CC-23). */
        if (!g_gnu_extensions && line_start && (c == 0x06 || c == 0x07)) {
            line_start = false;
            continue;
        }
        line_start = false;
        if (c == '?' && in + 2 < length && buf[in + 1] == '?' && trigraph_char(buf[in + 2])) {
            if (g_trigraphs == CC_TRIGRAPHS_REPLACE) {
                c = trigraph_char(buf[in + 2]);
                in += 2;
            } else if (g_trigraphs == CC_TRIGRAPHS_WARN && !g_scan_quiet &&
                       (tg == TG_CODE || tg == TG_STR || tg == TG_CHR ||
                        (tg == TG_LINE && buf[in + 2] == '/' && in + 3 < length &&
                         (buf[in + 3] == '\n' || buf[in + 3] == '\r')))) {
                fprintf(stderr, "%s:%d: warning: trigraph '??%c' ignored\n",
                        file ? file : "<input>", phys_line, buf[in + 2]);
            }
        }
        if (c == '\r') {
            if (in + 1 < length && buf[in + 1] == '\n') in++;
            c = '\n';
        }
        /* ORCA/C ends a line at VT and FF as at LF or CR (Table.asm charKinds:
         * ch_eol): they count a line, end a directive and can follow a splicing
         * backslash.  In GNU mode they are white space inside the line, as in
         * GCC (C 6.4p3); there they were "unexpected character" (CC-20). */
        if ((c == '\v' || c == '\f') && !g_gnu_extensions) c = '\n';
        /* Phase 2: a backslash that ends a line splices it to the next (C
         * 5.1.1.2p1).  Only string literals and directives knew, so
         * `x = 5 *\` + newline + `3;` was "unexpected character" (CC-20).
         * Where the newline was is recorded, so the scanner still counts
         * it: line numbers are physical (6.10.4p2), as in ORCA/C. */
        if (c == '\\' && in + 1 < length &&
            (buf[in + 1] == '\n' || buf[in + 1] == '\r' ||
             ((buf[in + 1] == '\v' || buf[in + 1] == '\f') && !g_gnu_extensions))) {
            if (buf[in + 1] == '\r' && in + 2 < length && buf[in + 2] == '\n') in++;
            in++;
            phys_line++;
            if (splices) {
                if (count == cap) {
                    size_t ncap = cap ? cap * 2 : 16;
                    size_t *n = realloc(at, ncap * sizeof *at);
                    if (n) { at = n; cap = ncap; }
                }
                if (count < cap) at[count++] = out;
            }
            line_start = true;
            continue;
        }
        if (c == '\n') {
            line_start = true;
            phys_line++;
            if (tg != TG_BLOCK) tg = TG_CODE;   /* an unclosed literal ends too */
        } else if (tg == TG_CODE) {
            if (c == '"') tg = TG_STR;
            else if (c == '\'') tg = TG_CHR;
            else if (c == '/' && out && buf[out - 1] == '/') tg = TG_LINE;
            else if (c == '*' && out && buf[out - 1] == '/') tg = TG_BLOCK;
        } else if ((tg == TG_STR && c == '"') || (tg == TG_CHR && c == '\'')) {
            /* the closing quote, unless escaped by an odd run of backslashes */
            size_t k = out;
            while (k && buf[k - 1] == '\\') k--;
            if ((out - k) % 2 == 0) tg = TG_CODE;
        } else if (tg == TG_BLOCK && c == '/' && out && buf[out - 1] == '*') {
            tg = TG_CODE;
        }
        buf[out++] = c;
    }
    if (out < length) buf[out] = '\0';
    if (splices) { *splices = at; *splice_count = count; }
    return out;
}

void cc_scanner_init(cc_scanner_t *s, const char *source, size_t length,
                     const char *filename) {
    memset(s, 0, sizeof(*s));
    s->source = source;
    s->source_len = length;
    s->pos = 0;
    s->line = 1;
    s->col = 1;
    s->file = filename;
    s->has_peek = false;
    s->str_buf = NULL;
    s->str_buf_len = 0;
    s->str_buf_cap = 0;
}

void cc_scanner_set_splices(cc_scanner_t *s, const size_t *splices, size_t count) {
    s->splices = splices;
    s->splice_count = splices ? count : 0;
    s->splice_next = 0;
    cc_scanner_sync_line(s);             /* a file that opens with a splice */
}

void cc_scanner_free(cc_scanner_t *s) {
    free(s->str_buf);
    s->str_buf = NULL;
    s->str_buf_len = 0;
    s->str_buf_cap = 0;
}

cc_token_t cc_scan(cc_scanner_t *s) {
    /* Return peeked token if available */
    if (s->has_peek) {
        s->has_peek = false;
        return s->peek;
    }

rescan:
    cc_scanner_sync_line(s);             /* the preprocessor moves pos itself */
    skip_whitespace(s);

    /* In the IIgs modes a NUL that the scanner reaches ends the file, as in
     * ORCA/C (charKinds: ch_eof) -- not one inside a comment, which ORCA
     * skips like any other byte there (CC-23). */
    if (s->pos < s->source_len && !g_gnu_extensions && s->source[s->pos] == '\0')
        s->pos = s->source_len;

    if (s->pos >= s->source_len) {
        return make_token(s, TOK_EOF, s->source + s->source_len, 0);
    }

    s->tok_start = s->pos;
    const char *start = s->source + s->pos;
    int start_line = s->line;
    int start_col = s->col;
    char c = advance(s);

    /* Identifiers and keywords */
    if (is_ident_start(c)) {
        while (is_ident_char(peek_char(s))) advance(s);
        int length = (int)(s->source + s->pos - start);
        /* GNU __extension__ only silences pedantic diagnostics: it may stand
         * before any declaration or expression and means nothing, so it is
         * dropped here (GSnux census group A).  GNU mode only. */
        if (g_gnu_extensions && length == 13 && memcmp(start, "__extension__", 13) == 0)
            goto rescan;
        cc_token_type_t type = lookup_keyword(start, length);
        cc_token_t tok = make_token(s, type, start, length);
        tok.line = start_line;
        tok.col = start_col;
        return tok;
    }

    /* Number literals */
    if (is_digit(c)) {
        return scan_number(s);
    }

    /* String literal */
    if (c == '"') {
        return scan_string(s);
    }

    /* Character literal */
    if (c == '\'') {
        return scan_char_lit(s);
    }

    cc_token_type_t glyph = cc_orca_glyph_token((unsigned char)c);
    if (glyph != TOK_EOF) return make_token(s, glyph, start, 1);

    /* Operators and punctuation */
    switch (c) {
        case '+':
            if (match(s, '+')) return make_token(s, TOK_PLUS_PLUS, start, 2);
            if (match(s, '=')) return make_token(s, TOK_PLUS_EQ, start, 2);
            return make_token(s, TOK_PLUS, start, 1);

        case '-':
            if (match(s, '-')) return make_token(s, TOK_MINUS_MINUS, start, 2);
            if (match(s, '=')) return make_token(s, TOK_MINUS_EQ, start, 2);
            if (match(s, '>')) return make_token(s, TOK_ARROW, start, 2);
            return make_token(s, TOK_MINUS, start, 1);

        case '*':
            if (match(s, '=')) return make_token(s, TOK_STAR_EQ, start, 2);
            return make_token(s, TOK_STAR, start, 1);

        case '/':
            if (match(s, '=')) return make_token(s, TOK_SLASH_EQ, start, 2);
            return make_token(s, TOK_SLASH, start, 1);

        /* Digraphs (C95 6.4.6p3): <: :> <% %> %: %:%: are [ ] { } # ##,
         * spelt as written, in every mode as ORCA/C's scanner has them.
         * Each was two tokens, so `%:define` was no directive (CC-44). */
        case '%':
            if (match(s, '=')) return make_token(s, TOK_PERCENT_EQ, start, 2);
            if (match(s, '>')) return make_token(s, TOK_RBRACE, start, 2);
            if (match(s, ':')) {
                if (peek_char(s) == '%' && peek_char2(s) == ':') {
                    advance(s);
                    advance(s);
                    return make_token(s, TOK_HASH_HASH, start, 4);
                }
                return make_token(s, TOK_HASH, start, 2);
            }
            return make_token(s, TOK_PERCENT, start, 1);

        case '&':
            if (match(s, '&')) return make_token(s, TOK_AND_AND, start, 2);
            if (match(s, '=')) return make_token(s, TOK_AMP_EQ, start, 2);
            return make_token(s, TOK_AMP, start, 1);

        case '|':
            if (match(s, '|')) return make_token(s, TOK_OR_OR, start, 2);
            if (match(s, '=')) return make_token(s, TOK_PIPE_EQ, start, 2);
            return make_token(s, TOK_PIPE, start, 1);

        case '^':
            if (match(s, '=')) return make_token(s, TOK_CARET_EQ, start, 2);
            return make_token(s, TOK_CARET, start, 1);

        case '~':
            return make_token(s, TOK_TILDE, start, 1);

        case '!':
            if (match(s, '=')) return make_token(s, TOK_BANG_EQ, start, 2);
            return make_token(s, TOK_BANG, start, 1);

        case '=':
            if (match(s, '=')) return make_token(s, TOK_EQ_EQ, start, 2);
            return make_token(s, TOK_ASSIGN, start, 1);

        case '<':
            if (match(s, '<')) {
                if (match(s, '=')) return make_token(s, TOK_LSHIFT_EQ, start, 3);
                return make_token(s, TOK_LSHIFT, start, 2);
            }
            if (match(s, '=')) return make_token(s, TOK_LT_EQ, start, 2);
            if (match(s, ':')) return make_token(s, TOK_LBRACKET, start, 2);
            if (match(s, '%')) return make_token(s, TOK_LBRACE, start, 2);
            return make_token(s, TOK_LT, start, 1);

        case '>':
            if (match(s, '>')) {
                if (match(s, '=')) return make_token(s, TOK_RSHIFT_EQ, start, 3);
                return make_token(s, TOK_RSHIFT, start, 2);
            }
            if (match(s, '=')) return make_token(s, TOK_GT_EQ, start, 2);
            return make_token(s, TOK_GT, start, 1);

        case '(': return make_token(s, TOK_LPAREN, start, 1);
        case ')': return make_token(s, TOK_RPAREN, start, 1);
        case '[': return make_token(s, TOK_LBRACKET, start, 1);
        case ']': return make_token(s, TOK_RBRACKET, start, 1);
        case '{': return make_token(s, TOK_LBRACE, start, 1);
        case '}': return make_token(s, TOK_RBRACE, start, 1);
        case ';': return make_token(s, TOK_SEMICOLON, start, 1);
        case ':':
            if (match(s, '>')) return make_token(s, TOK_RBRACKET, start, 2);
            return make_token(s, TOK_COLON, start, 1);
        case '?': return make_token(s, TOK_QUESTION, start, 1);
        case ',': return make_token(s, TOK_COMMA, start, 1);

        case '.':
            /* Float starting with . */
            if (is_digit(peek_char(s))) {
                return scan_number(s);
            }
            if (peek_char(s) == '.' && peek_char2(s) == '.') {
                advance(s);
                advance(s);
                return make_token(s, TOK_ELLIPSIS, start, 3);
            }
            return make_token(s, TOK_DOT, start, 1);

        case '#':
            if (match(s, '#')) return make_token(s, TOK_HASH_HASH, start, 2);
            return make_token(s, TOK_HASH, start, 1);
    }

    return error_token(s, "unexpected character");
}

cc_token_t cc_peek(cc_scanner_t *s) {
    if (!s->has_peek) {
        s->peek = cc_scan(s);
        s->has_peek = true;
    }
    return s->peek;
}

/*===========================================================================
 * Token Name Table
 *===========================================================================*/

static const char *token_names[] = {
    [TOK_EOF]        = "EOF",
    [TOK_ERROR]      = "ERROR",
    [TOK_INT_LIT]    = "INT_LIT",
    [TOK_LONG_LIT]   = "LONG_LIT",
    [TOK_UINT_LIT]   = "UINT_LIT",
    [TOK_ULONG_LIT]  = "ULONG_LIT",
    [TOK_LLONG_LIT]  = "LLONG_LIT",
    [TOK_ULLONG_LIT] = "ULLONG_LIT",
    [TOK_FLOAT_LIT]  = "FLOAT_LIT",
    [TOK_DOUBLE_LIT] = "DOUBLE_LIT",
    [TOK_CHAR_LIT]   = "CHAR_LIT",
    [TOK_STRING_LIT] = "STRING_LIT",
    [TOK_IDENT]      = "IDENT",
    [TOK_AUTO]       = "auto",
    [TOK_BREAK]      = "break",
    [TOK_CASE]       = "case",
    [TOK_CHAR]       = "char",
    [TOK_CONST]      = "const",
    [TOK_CONTINUE]   = "continue",
    [TOK_DEFAULT]    = "default",
    [TOK_DO]         = "do",
    [TOK_DOUBLE]     = "double",
    [TOK_ELSE]       = "else",
    [TOK_ENUM]       = "enum",
    [TOK_EXTERN]     = "extern",
    [TOK_FLOAT]      = "float",
    [TOK_FOR]        = "for",
    [TOK_GOTO]       = "goto",
    [TOK_IF]         = "if",
    [TOK_INT]        = "int",
    [TOK_LONG]       = "long",
    [TOK_REGISTER]   = "register",
    [TOK_RETURN]     = "return",
    [TOK_SHORT]      = "short",
    [TOK_SIGNED]     = "signed",
    [TOK_SIZEOF]     = "sizeof",
    [TOK_STATIC]     = "static",
    [TOK_STRUCT]     = "struct",
    [TOK_SWITCH]     = "switch",
    [TOK_TYPEDEF]    = "typedef",
    [TOK_UNION]      = "union",
    [TOK_UNSIGNED]   = "unsigned",
    [TOK_VOID]       = "void",
    [TOK_VOLATILE]   = "volatile",
    [TOK_WHILE]      = "while",
    [TOK_BOOL]       = "_Bool",
    [TOK_INLINE]     = "inline",
    [TOK_RESTRICT]   = "restrict",
    [TOK_STATIC_ASSERT] = "_Static_assert",
    [TOK_GENERIC]    = "_Generic",
    [TOK_NORETURN]   = "_Noreturn",
    [TOK_ALIGNOF]    = "_Alignof",
    [TOK_ALIGNAS]    = "_Alignas",
    [TOK_TYPEOF]     = "typeof",
    [TOK_TYPEOF_UNQUAL] = "typeof_unqual",
    [TOK_NULLPTR]    = "nullptr",
    [TOK_PASCAL]     = "pascal",
    [TOK_COMP]       = "comp",
    [TOK_EXTENDED]   = "extended",
    [TOK_FAR]        = "__far",
    [TOK_SAVEDS]     = "__saveds",
    [TOK_ATTRIBUTE]  = "__attribute__",
    [TOK_PLUS]       = "+",
    [TOK_MINUS]      = "-",
    [TOK_STAR]       = "*",
    [TOK_SLASH]      = "/",
    [TOK_PERCENT]    = "%",
    [TOK_AMP]        = "&",
    [TOK_PIPE]       = "|",
    [TOK_CARET]      = "^",
    [TOK_TILDE]      = "~",
    [TOK_BANG]       = "!",
    [TOK_LSHIFT]     = "<<",
    [TOK_RSHIFT]     = ">>",
    [TOK_AND_AND]    = "&&",
    [TOK_OR_OR]      = "||",
    [TOK_EQ_EQ]      = "==",
    [TOK_BANG_EQ]    = "!=",
    [TOK_LT]        = "<",
    [TOK_GT]        = ">",
    [TOK_LT_EQ]     = "<=",
    [TOK_GT_EQ]     = ">=",
    [TOK_ASSIGN]     = "=",
    [TOK_PLUS_EQ]    = "+=",
    [TOK_MINUS_EQ]   = "-=",
    [TOK_STAR_EQ]    = "*=",
    [TOK_SLASH_EQ]   = "/=",
    [TOK_PERCENT_EQ] = "%=",
    [TOK_AMP_EQ]     = "&=",
    [TOK_PIPE_EQ]    = "|=",
    [TOK_CARET_EQ]   = "^=",
    [TOK_LSHIFT_EQ]  = "<<=",
    [TOK_RSHIFT_EQ]  = ">>=",
    [TOK_PLUS_PLUS]  = "++",
    [TOK_MINUS_MINUS]= "--",
    [TOK_ARROW]      = "->",
    [TOK_DOT]        = ".",
    [TOK_QUESTION]   = "?",
    [TOK_COLON]      = ":",
    [TOK_SEMICOLON]  = ";",
    [TOK_COMMA]      = ",",
    [TOK_ELLIPSIS]   = "...",
    [TOK_LPAREN]     = "(",
    [TOK_RPAREN]     = ")",
    [TOK_LBRACKET]   = "[",
    [TOK_RBRACKET]   = "]",
    [TOK_LBRACE]     = "{",
    [TOK_RBRACE]     = "}",
    [TOK_HASH]       = "#",
    [TOK_HASH_HASH]  = "##",
};

const char *cc_token_name(cc_token_type_t type) {
    if (type >= 0 && type < TOK_COUNT) {
        return token_names[type] ? token_names[type] : "???";
    }
    return "???";
}

char *cc_token_text(const cc_token_t *tok) {
    if (!tok->start || tok->length <= 0) {
        char *s = malloc(1);
        if (s) s[0] = '\0';
        return s;
    }
    char *s = malloc(tok->length + 1);
    if (s) {
        memcpy(s, tok->start, tok->length);
        s[tok->length] = '\0';
    }
    return s;
}

/* ORCA/C asm { ... } (blocker register A4e).  The mini-assembler's lexical rules, which are not
 * C's: `;` begins a comment that runs to the end of the line (a `}` or `'` inside it is text),
 * C comments are skipped, and the block ends at the first `}`.  Quoted text is copied through. */
char *cc_scanner_capture_asm_block(cc_scanner_t *s) {
    size_t cap = 256, len = 0;
    char *out = malloc(cap);
    if (!out) return NULL;
    for (;;) {
        if (s->pos >= s->source_len) { free(out); return NULL; }
        char c = advance(s);
        if (c == '}') break;
        if (c == ';') {
            while (s->pos < s->source_len && peek_char(s) != '\n') advance(s);
            continue;
        }
        if (c == '/' && peek_char(s) == '*') {
            advance(s);
            while (s->pos < s->source_len && !(peek_char(s) == '*' && peek_char2(s) == '/')) {
                if (advance(s) == '\n' && len + 1 < cap) out[len++] = '\n';
            }
            if (s->pos < s->source_len) { advance(s); advance(s); }
            c = ' ';
        } else if (c == '\'' || c == '"') {
            char q = c;
            if (len + 2 >= cap) { cap *= 2; char *t = realloc(out, cap); if (!t) { free(out); return NULL; } out = t; }
            out[len++] = c;
            while (s->pos < s->source_len && peek_char(s) != q && peek_char(s) != '\n') {
                if (len + 2 >= cap) { cap *= 2; char *t = realloc(out, cap); if (!t) { free(out); return NULL; } out = t; }
                out[len++] = advance(s);
            }
            if (peek_char(s) == q) c = advance(s); else continue;
        }
        if (len + 2 >= cap) { cap *= 2; char *t = realloc(out, cap); if (!t) { free(out); return NULL; } out = t; }
        out[len++] = c;
    }
    out[len] = '\0';
    return out;
}
