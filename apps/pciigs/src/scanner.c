/**
 * @file scanner.c
 * @brief pciigs Pascal Lexer
 *
 * Tokenizes Pascal source into a stream of tokens.
 * Handles: identifiers (case-insensitive), integers, reals, strings,
 * char literals (#nn), operators, and Pascal reserved words.
 * Comments: { ... }, (* ... *), and // (ORCA-compatible extension).
 */

#include "pc_internal.h"
#include "platform_compat.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>

/*===========================================================================
 * Reserved Word Table
 *===========================================================================*/

typedef struct {
    const char *word;
    pc_token_type_t type;
} keyword_entry_t;

static const keyword_entry_t keywords[] = {
    {"and",            PC_TOK_AND},
    {"array",          PC_TOK_ARRAY},
    {"begin",          PC_TOK_BEGIN},
    {"case",           PC_TOK_CASE},
    {"comp",           PC_TOK_COMP},
    {"const",          PC_TOK_CONST},
    {"div",            PC_TOK_DIV},
    {"do",             PC_TOK_DO},
    {"double",         PC_TOK_DOUBLE},
    {"downto",         PC_TOK_DOWNTO},
    {"else",           PC_TOK_ELSE},
    {"end",            PC_TOK_END},
    {"extended",       PC_TOK_EXTENDED},
    {"extern",         PC_TOK_EXTERN},
    /* Note: "external" is NOT a scanner keyword — APW source uses it
       both as a calling-convention modifier and as a record-field name
       (MIDI.p's MiDriverInfo.external).  parse_proc_or_func_decl
       recognises it contextually via current_text_is after the header's
       terminating semicolon. */
    {"false",          PC_TOK_FALSE},
    {"file",           PC_TOK_FILE},
    {"for",            PC_TOK_FOR},
    {"forward",        PC_TOK_FORWARD},
    {"function",       PC_TOK_FUNCTION},
    {"goto",           PC_TOK_GOTO},
    {"if",             PC_TOK_IF},
    {"implementation", PC_TOK_IMPLEMENTATION},
    {"in",             PC_TOK_IN},
    {"inline",         PC_TOK_INLINE},
    {"interface",      PC_TOK_INTERFACE},
    {"label",          PC_TOK_LABEL},
    {"mod",            PC_TOK_MOD},
    {"nil",            PC_TOK_NIL},
    {"not",            PC_TOK_NOT},
    {"of",             PC_TOK_OF},
    {"or",             PC_TOK_OR},
    {"otherwise",      PC_TOK_OTHERWISE},
    {"packed",         PC_TOK_PACKED},
    {"prodos",         PC_TOK_PRODOS},
    {"procedure",      PC_TOK_PROCEDURE},
    {"program",        PC_TOK_PROGRAM},
    {"record",         PC_TOK_RECORD},
    {"repeat",         PC_TOK_REPEAT},
    /* Note: "segment" is NOT a scanner keyword.  Apple/UCSD use it as
     * `SEGMENT PROCEDURE name;` to mark a procedure as overlay-loadable,
     * but Apple Pascal also lets `segment` be used as an ordinary
     * identifier (variable name, record field, etc., as in
     * GS/OS-source CodeGen.p).  Parser recognises it contextually via
     * current_text_is at points where PROCEDURE/FUNCTION are expected. */
    {"set",            PC_TOK_SET},
    {"shl",            PC_TOK_SHL},
    {"shr",            PC_TOK_SHR},
    {"string",         PC_TOK_STRING},
    {"then",           PC_TOK_THEN},
    {"to",             PC_TOK_TO},
    {"tool",           PC_TOK_TOOL},
    {"true",           PC_TOK_TRUE},
    {"type",           PC_TOK_TYPE},
    /* Note: "unit" is NOT a scanner keyword.  ISO 7185 doesn't define it;
     * Borland/UCSD/APW use it as the top-level header for separately-
     * compilable modules, but Apple Pascal also accepts UNIT as an
     * ordinary identifier (parameter name, variable, field — as in
     * Wizardry V's `FUNCTION DISK_FIND_FILE( UNIT: INTEGER; ...)`).
     * Parser recognises it contextually via current_text_is at the
     * single point where it matters (pc_parse top-level branch). */
    {"until",          PC_TOK_UNTIL},
    {"uses",           PC_TOK_USES},
    {"var",            PC_TOK_VAR},
    {"while",          PC_TOK_WHILE},
    {"with",           PC_TOK_WITH},
    {"xor",            PC_TOK_XOR},
    {NULL, PC_TOK_EOF}
};

static pc_token_type_t lookup_keyword(const char *text, int length) {
    /* Lowercase copy for case-insensitive match */
    char lower[64];
    if (length >= (int)sizeof(lower)) return PC_TOK_IDENT;
    for (int i = 0; i < length; i++)
        lower[i] = (char)tolower((unsigned char)text[i]);
    lower[length] = '\0';

    for (const keyword_entry_t *kw = keywords; kw->word; kw++) {
        if (strcmp(lower, kw->word) == 0)
            return kw->type;
    }
    return PC_TOK_IDENT;
}

/*===========================================================================
 * Token Names
 *===========================================================================*/

const char *pc_token_name(pc_token_type_t type) {
    switch (type) {
        case PC_TOK_EOF:       return "EOF";
        case PC_TOK_ERROR:     return "ERROR";
        case PC_TOK_INT_LIT:   return "INT_LIT";
        case PC_TOK_REAL_LIT:  return "REAL_LIT";
        case PC_TOK_CHAR_LIT:  return "CHAR_LIT";
        case PC_TOK_STRING_LIT:return "STRING_LIT";
        case PC_TOK_IDENT:     return "IDENT";
        case PC_TOK_AND:       return "AND";
        case PC_TOK_ARRAY:     return "ARRAY";
        case PC_TOK_BEGIN:     return "BEGIN";
        case PC_TOK_CASE:      return "CASE";
        case PC_TOK_CONST:     return "CONST";
        case PC_TOK_DIV:       return "DIV";
        case PC_TOK_DO:        return "DO";
        case PC_TOK_DOWNTO:    return "DOWNTO";
        case PC_TOK_ELSE:      return "ELSE";
        case PC_TOK_END:       return "END";
        case PC_TOK_FILE:      return "FILE";
        case PC_TOK_FOR:       return "FOR";
        case PC_TOK_FORWARD:   return "FORWARD";
        case PC_TOK_FUNCTION:  return "FUNCTION";
        case PC_TOK_GOTO:      return "GOTO";
        case PC_TOK_IF:        return "IF";
        case PC_TOK_IN:        return "IN";
        case PC_TOK_LABEL:     return "LABEL";
        case PC_TOK_MOD:       return "MOD";
        case PC_TOK_NIL:       return "NIL";
        case PC_TOK_NOT:       return "NOT";
        case PC_TOK_OF:        return "OF";
        case PC_TOK_OR:        return "OR";
        case PC_TOK_OTHERWISE: return "OTHERWISE";
        case PC_TOK_PACKED:    return "PACKED";
        case PC_TOK_PROCEDURE: return "PROCEDURE";
        case PC_TOK_PROGRAM:   return "PROGRAM";
        case PC_TOK_RECORD:    return "RECORD";
        case PC_TOK_REPEAT:    return "REPEAT";
        case PC_TOK_SET:       return "SET";
        case PC_TOK_STRING:    return "STRING";
        case PC_TOK_THEN:      return "THEN";
        case PC_TOK_TO:        return "TO";
        case PC_TOK_TYPE:      return "TYPE";
        case PC_TOK_UNIT:      return "UNIT";
        case PC_TOK_UNTIL:     return "UNTIL";
        case PC_TOK_USES:      return "USES";
        case PC_TOK_VAR:       return "VAR";
        case PC_TOK_WHILE:     return "WHILE";
        case PC_TOK_WITH:      return "WITH";
        case PC_TOK_IMPLEMENTATION: return "IMPLEMENTATION";
        case PC_TOK_INTERFACE: return "INTERFACE";
        case PC_TOK_INLINE:    return "INLINE";
        case PC_TOK_XOR:       return "XOR";
        case PC_TOK_SHL:       return "SHL";
        case PC_TOK_SHR:       return "SHR";
        case PC_TOK_TOOL:      return "TOOL";
        case PC_TOK_PRODOS:    return "PRODOS";
        case PC_TOK_EXTERN:    return "EXTERN";
        case PC_TOK_DOUBLE:    return "DOUBLE";
        case PC_TOK_EXTENDED:  return "EXTENDED";
        case PC_TOK_COMP:      return "COMP";
        case PC_TOK_TRUE:      return "TRUE";
        case PC_TOK_FALSE:     return "FALSE";
        case PC_TOK_PLUS:      return "PLUS";
        case PC_TOK_MINUS:     return "MINUS";
        case PC_TOK_STAR:      return "STAR";
        case PC_TOK_SLASH:     return "SLASH";
        case PC_TOK_EQ:        return "EQ";
        case PC_TOK_NE:        return "NE";
        case PC_TOK_LT:        return "LT";
        case PC_TOK_GT:        return "GT";
        case PC_TOK_LE:        return "LE";
        case PC_TOK_GE:        return "GE";
        case PC_TOK_ASSIGN:    return "ASSIGN";
        case PC_TOK_DOTDOT:    return "DOTDOT";
        case PC_TOK_CARET:     return "CARET";
        case PC_TOK_AT:        return "AT";
        case PC_TOK_LPAREN:    return "LPAREN";
        case PC_TOK_RPAREN:    return "RPAREN";
        case PC_TOK_LBRACKET:  return "LBRACKET";
        case PC_TOK_RBRACKET:  return "RBRACKET";
        case PC_TOK_DOT:       return "DOT";
        case PC_TOK_COMMA:     return "COMMA";
        case PC_TOK_SEMICOLON: return "SEMICOLON";
        case PC_TOK_COLON:     return "COLON";
        case PC_TOK_HASH:      return "HASH";
        default: return "UNKNOWN";
    }
}

char *pc_token_text(const pc_token_t *tok) {
    if (!tok || !tok->start || tok->length <= 0)
        return strdup("");
    char *buf = malloc(tok->length + 1);
    if (!buf) return strdup("");
    memcpy(buf, tok->start, tok->length);
    buf[tok->length] = '\0';
    return buf;
}

/*===========================================================================
 * Scanner Implementation
 *===========================================================================*/

void pc_scanner_init(pc_scanner_t *s, const char *source, size_t length,
                     const char *filename) {
    memset(s, 0, sizeof(*s));
    s->source = source;
    s->source_len = length;
    s->pos = 0;
    s->line = 1;
    s->col = 1;
    s->file = filename ? filename : "<input>";
    s->has_peek = false;
    s->str_buf = NULL;
    s->str_buf_len = 0;
    s->str_buf_cap = 0;
    s->include_depth = 0;
    s->include_dirs = NULL;
    s->include_dir_count = 0;
}

void pc_scanner_free(pc_scanner_t *s) {
    /* Free pooled $I-include resources all at once.  Tokens scanned from
     * included files may have outlived their frame pops via AST node
     * tok-copies; the pool keeps `tok.file` and `tok.start` valid until
     * the scanner itself is destroyed (well after sema completes). */
    for (int i = 0; i < s->file_pool_count; i++) {
        free(s->file_name_pool[i]);
        free(s->file_source_pool[i]);
    }
    free(s->file_name_pool);
    free(s->file_source_pool);
    s->file_name_pool = NULL;
    s->file_source_pool = NULL;
    s->file_pool_count = 0;
    s->file_pool_cap = 0;
    free(s->str_buf);
    s->str_buf = NULL;
}

/* Append a (source, name) pair to the include-pool so the scanner owns
 * them.  After this call the scanner is responsible for freeing them at
 * pc_scanner_free time; callers MUST NOT free directly. */
static bool pc_scanner_pool_add(pc_scanner_t *s, char *src, char *name) {
    if (s->file_pool_count >= s->file_pool_cap) {
        int new_cap = s->file_pool_cap < 8 ? 8 : s->file_pool_cap * 2;
        char **nn = (char **)realloc(s->file_name_pool, new_cap * sizeof(char *));
        char **ns = (char **)realloc(s->file_source_pool, new_cap * sizeof(char *));
        if (!nn || !ns) {
            free(nn ? nn : s->file_name_pool);
            free(ns ? ns : s->file_source_pool);
            s->file_name_pool = NULL;
            s->file_source_pool = NULL;
            return false;
        }
        s->file_name_pool = nn;
        s->file_source_pool = ns;
        s->file_pool_cap = new_cap;
    }
    s->file_name_pool[s->file_pool_count] = name;
    s->file_source_pool[s->file_pool_count] = src;
    s->file_pool_count++;
    return true;
}

void pc_scanner_set_include_dirs(pc_scanner_t *s, const char *const *dirs, int count) {
    s->include_dirs = dirs;
    s->include_dir_count = count;
}

/*===========================================================================
 * $I include-file support
 *===========================================================================*/

/* Read entire file into a malloc'd buffer (NUL-terminated).  Returns NULL on
 * failure.  Length stored in *out_len. */
static char *pc_read_include_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0) { fclose(f); return NULL; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t n = fread(buf, 1, (size_t)sz, f);
    buf[n] = '\0';
    fclose(f);
    if (out_len) *out_len = n;
    return buf;
}

/* Extract the directory portion of a path into out_buf (NUL-terminated).
 * Returns true if a directory component was found, false otherwise. */
static bool pc_path_dirname(const char *path, char *out_buf, size_t out_size) {
    if (!path || !out_buf || out_size == 0) return false;
    const char *last_sep = NULL;
    for (const char *p = path; *p; ++p) {
        if (*p == '/' || *p == '\\') last_sep = p;
    }
    if (!last_sep) { out_buf[0] = '\0'; return false; }
    size_t len = (size_t)(last_sep - path);
    if (len >= out_size) len = out_size - 1;
    memcpy(out_buf, path, len);
    out_buf[len] = '\0';
    return true;
}

/* Try to open <base><ext> and return its content.  *out_path set to the
 * winning path on success (caller frees). */
static char *pc_try_open(const char *base, const char *ext,
                         size_t *out_len, char **out_path) {
    size_t blen = strlen(base);
    size_t elen = strlen(ext);
    char *full = (char *)malloc(blen + elen + 1);
    if (!full) return NULL;
    memcpy(full, base, blen);
    memcpy(full + blen, ext, elen);
    full[blen + elen] = '\0';
    char *content = pc_read_include_file(full, out_len);
    if (content) { *out_path = full; return content; }
    free(full);
    return NULL;
}

/* Resolve a $I filename against the current frame's directory and -I dirs.
 * Strips UCSD volume prefix (anything up to and including last ':') and
 * tries common extensions if the bare name doesn't exist.  Returns malloc'd
 * file content on success; sets *out_len and *out_path (caller frees both).
 * Returns NULL if not found. */
static char *pc_resolve_include(pc_scanner_t *s, const char *raw_name,
                                size_t *out_len, char **out_path) {
    /* Strip UCSD volume prefix: anything up to and including the last ':'.
     * Path drives like C:\foo on Windows would be misinterpreted, so only
     * strip when the prefix doesn't look like a Windows drive letter. */
    const char *name = raw_name;
    const char *colon = NULL;
    for (const char *p = raw_name; *p; ++p) {
        if (*p == ':') colon = p;
    }
    if (colon) {
        /* Heuristic: if the colon is at position 1 and followed by \ or /,
         * it's a Windows drive — keep the path intact. */
        bool is_drive = (colon == raw_name + 1) &&
                        (colon[1] == '\\' || colon[1] == '/');
        if (!is_drive) name = colon + 1;
    }
    /* Skip leading whitespace */
    while (*name == ' ' || *name == '\t') name++;

    /* Extension fallback list: try as-is first, then common UCSD/Pascal
     * extensions.  Wizardry uses .TEXT.txt (the .txt suffix added when
     * the UCSD disk image was extracted on a modern host). */
    static const char *exts[] = {
        "",
        ".TEXT.txt", ".text.txt",
        ".TEXT", ".text",
        ".pas", ".PAS", ".p", ".P",
        ".pii", ".PII", ".inc", ".INC",
        NULL
    };

    /* Search order: 1) as-is (absolute or cwd-relative), 2) directory of
     * current source frame, 3) each -I directory. */
    char dirbuf[1024];
    const char *bases[64];
    int base_count = 0;
    bases[base_count++] = "";
    if (pc_path_dirname(s->file, dirbuf, sizeof(dirbuf))) {
        /* Need trailing separator */
        size_t dl = strlen(dirbuf);
        if (dl + 1 < sizeof(dirbuf)) {
            dirbuf[dl] = '/';
            dirbuf[dl + 1] = '\0';
        }
        bases[base_count++] = dirbuf;
    }
    char dirbufs[16][1024];
    for (int i = 0; i < s->include_dir_count && base_count < 64 && i < 16; i++) {
        const char *d = s->include_dirs[i];
        size_t dl = strlen(d);
        if (dl + 1 >= sizeof(dirbufs[i])) continue;
        memcpy(dirbufs[i], d, dl);
        if (dl > 0 && d[dl - 1] != '/' && d[dl - 1] != '\\') {
            dirbufs[i][dl] = '/';
            dirbufs[i][dl + 1] = '\0';
        } else {
            dirbufs[i][dl] = '\0';
        }
        bases[base_count++] = dirbufs[i];
    }

    for (int bi = 0; bi < base_count; bi++) {
        char combined[2048];
        size_t bl = strlen(bases[bi]);
        size_t nl = strlen(name);
        if (bl + nl >= sizeof(combined)) continue;
        memcpy(combined, bases[bi], bl);
        memcpy(combined + bl, name, nl);
        combined[bl + nl] = '\0';
        for (int ei = 0; exts[ei]; ei++) {
            char *content = pc_try_open(combined, exts[ei], out_len, out_path);
            if (content) return content;
        }
    }
    return NULL;
}

/* Push the current source position onto the include stack and swap to
 * new source.  Adds (new_source, new_file) to the scanner-level pool so
 * they outlive any subsequent pops — tokens scanned here may still be
 * referenced via AST node tok-copies after the frame pops.  On failure
 * frees new_source and new_file directly (no pool transfer). */
static bool pc_push_include(pc_scanner_t *s, char *new_source,
                            size_t new_len, char *new_file) {
    if (s->include_depth >= PC_MAX_INCLUDE_DEPTH) {
        free(new_source);
        free(new_file);
        return false;
    }
    if (!pc_scanner_pool_add(s, new_source, new_file)) {
        free(new_source);
        free(new_file);
        return false;
    }
    pc_source_frame_t *fr = &s->include_stack[s->include_depth++];
    fr->source = s->source;
    fr->source_len = s->source_len;
    fr->pos = s->pos;
    fr->line = s->line;
    fr->col = s->col;
    fr->file = s->file;

    s->source = new_source;
    s->source_len = new_len;
    s->pos = 0;
    s->line = 1;
    s->col = 1;
    s->file = new_file;
    return true;
}

/* If we're at end-of-source and an include frame is stacked, pop it and
 * resume the parent frame.  Returns true if a pop happened.  Does NOT
 * free the popped frame's source/file — those are owned by the include
 * pool (see pc_scanner_pool_add) and outlive the frame for token-pointer
 * safety. */
static bool pc_try_pop_include(pc_scanner_t *s) {
    if (s->pos < s->source_len) return false;
    if (s->include_depth == 0) return false;
    pc_source_frame_t *fr = &s->include_stack[--s->include_depth];
    s->source = fr->source;
    s->source_len = fr->source_len;
    s->pos = fr->pos;
    s->line = fr->line;
    s->col = fr->col;
    s->file = fr->file;
    return true;
}

static char peek_ch(pc_scanner_t *s) {
    if (s->pos >= s->source_len) return '\0';
    return s->source[s->pos];
}

static char peek_ch2(pc_scanner_t *s) {
    if (s->pos + 1 >= s->source_len) return '\0';
    return s->source[s->pos + 1];
}

static char advance(pc_scanner_t *s) {
    if (s->pos >= s->source_len) return '\0';
    char c = s->source[s->pos++];
    if (c == '\n') { s->line++; s->col = 1; }
    else if (c == '\r') {
        /* Classic Mac / Apple IIgs CR-only line terminator.  Count as
           one line break; absorb a trailing LF so CRLF files don't
           double-count. */
        s->line++;
        s->col = 1;
        if (s->pos < s->source_len && s->source[s->pos] == '\n') {
            s->pos++;
        }
    }
    else { s->col++; }
    return c;
}

/* Forward declaration — recursive descent for $I includes.  Returns true
 * (and fills out_include_arg) if this directive is a $I that needs a
 * source frame pushed AFTER the comment is fully consumed.  Returns false
 * for all other directives. */
static bool process_compiler_directive(pc_scanner_t *s, const char *dir,
                                       int end_close_a, int end_close_b,
                                       char *out_include_arg,
                                       int out_include_size);

/* Resolve and push an $I include given the raw filename from a directive. */
static void push_include_from_directive(pc_scanner_t *s, const char *raw) {
    size_t inc_len = 0;
    char *inc_path = NULL;
    char *content = pc_resolve_include(s, raw, &inc_len, &inc_path);
    if (!content) {
        fprintf(stderr, "%s:%d: warning: $I include not found: '%s'\n",
                s->file, s->line, raw);
        return;
    }
    if (!pc_push_include(s, content, inc_len, inc_path)) {
        fprintf(stderr, "%s:%d: error: $I include depth exceeded\n",
                s->file, s->line);
        free(content);
        free(inc_path);
    }
}

/* True if we're at the comment terminator for this directive's form.
 * For {$...}: end_a='}', end_b=0 — terminator is just '}'.
 * For (*$...*): end_a='*', end_b=')' — terminator is "*)" (two chars). */
static bool at_directive_end(pc_scanner_t *s, int end_a, int end_b) {
    if (s->pos >= s->source_len) return true;
    if (end_b == 0) return peek_ch(s) == (char)end_a;
    return peek_ch(s) == (char)end_a && peek_ch2(s) == (char)end_b;
}

/* Read directive argument string until end-of-directive, into out_buf.
 * Strips surrounding whitespace and matching single-quotes.  Returns
 * length written (NUL-terminated).  Stops at end_a/end_b but does NOT
 * consume the terminator. */
static int read_directive_arg(pc_scanner_t *s, char *out_buf, int out_size,
                              int end_a, int end_b) {
    /* Skip leading whitespace */
    while (s->pos < s->source_len && !at_directive_end(s, end_a, end_b) &&
           isspace((unsigned char)peek_ch(s)))
        advance(s);

    bool quoted = false;
    if (s->pos < s->source_len && peek_ch(s) == '\'') {
        advance(s);
        quoted = true;
    }

    int n = 0;
    while (s->pos < s->source_len && n < out_size - 1) {
        if (quoted) {
            if (peek_ch(s) == '\'') { advance(s); break; }
        } else {
            if (at_directive_end(s, end_a, end_b)) break;
        }
        out_buf[n++] = advance(s);
    }
    /* Trim trailing whitespace for unquoted args */
    if (!quoted) {
        while (n > 0 && isspace((unsigned char)out_buf[n - 1])) n--;
    }
    out_buf[n] = '\0';
    return n;
}

static bool process_compiler_directive(pc_scanner_t *s, const char *dir,
                                       int end_a, int end_b,
                                       char *out_include_arg,
                                       int out_include_size) {
    if (out_include_arg && out_include_size > 0) out_include_arg[0] = '\0';

    if (strcmp(dir, "rtl") == 0) {
        s->rtl_mode = true;
    } else if (strcmp(dir, "j+") == 0 || strcmp(dir, "j-") == 0) {
        s->j_extern = dir[1] == '+';   /* the name scan keeps the sign: {$J+} */
    } else if (strcmp(dir, "j") == 0) {
        /* Ledger PC-J.  MPW Pascal {$J+}: the global variables declared after it are
         * external (defined in another module); {$J-} ends that.  Teach's uWindow and
         * uImport declare PutDialog640/GetDialog640 so; MacRez.asm defines them. */
        if (s->pos < s->source_len && (peek_ch(s) == '+' || peek_ch(s) == '-'))
            s->j_extern = peek_ch(s) == '+';
    } else if (strcmp(dir, "optimize") == 0 || strcmp(dir, "o") == 0) {
        if (s->pos < s->source_len && isdigit((unsigned char)peek_ch(s)))
            s->optimize_level = peek_ch(s) - '0';
    } else if (strcmp(dir, "keep") == 0) {
        read_directive_arg(s, s->keep_name, sizeof(s->keep_name), end_a, end_b);
    } else if (strcmp(dir, "segment") == 0) {
        read_directive_arg(s, s->segment_name, sizeof(s->segment_name),
                           end_a, end_b);
    } else if (strcmp(dir, "i") == 0 || strcmp(dir, "include") == 0) {
        /* $I file — defer push until after the comment is closed.  UCSD
         * form is `(*$I VOLUME:NAME *)`; Borland form is `{$I 'filename'}`.
         * Apple/Borland also use $I+ / $I- as the "I/O checking" toggle —
         * skip those. */
        if (!out_include_arg || out_include_size == 0) return false;
        int rlen = read_directive_arg(s, out_include_arg, out_include_size,
                                      end_a, end_b);
        if (rlen == 0 || out_include_arg[0] == '+' || out_include_arg[0] == '-') {
            out_include_arg[0] = '\0';
            return false;
        }
        return true;
    }
    /* All other directives ($r-, $v-, $l, $s, $u, etc.) silently ignored */
    return false;
}

static void skip_whitespace_and_comments(pc_scanner_t *s) {
    for (;;) {
        /* Skip whitespace */
        while (s->pos < s->source_len && isspace((unsigned char)s->source[s->pos])) {
            advance(s);
        }

        /* If we ran out of source in the current frame, pop $I includes */
        while (s->pos >= s->source_len && pc_try_pop_include(s)) {
            /* After popping, skip whitespace in the parent frame too. */
            while (s->pos < s->source_len &&
                   isspace((unsigned char)s->source[s->pos]))
                advance(s);
        }

        if (s->pos >= s->source_len) return;

        /* { ... } comment — check for {$directive} */
        if (peek_ch(s) == '{') {
            advance(s);
            char pending_include[512];
            pending_include[0] = '\0';
            if (peek_ch(s) == '$') {
                advance(s); /* skip $ */
                char dir[32];
                int dlen = 0;
                while (s->pos < s->source_len && peek_ch(s) != '}' &&
                       !isspace((unsigned char)peek_ch(s)) &&
                       dlen < 31) {
                    dir[dlen++] = (char)tolower((unsigned char)advance(s));
                }
                dir[dlen] = '\0';
                while (s->pos < s->source_len && peek_ch(s) != '}' &&
                       isspace((unsigned char)peek_ch(s)))
                    advance(s);
                process_compiler_directive(s, dir, '}', 0,
                                           pending_include,
                                           (int)sizeof(pending_include));
            }
            while (s->pos < s->source_len && peek_ch(s) != '}')
                advance(s);
            if (peek_ch(s) == '}') advance(s);
            if (pending_include[0]) push_include_from_directive(s, pending_include);
            continue;
        }

        /* (* ... *) comment — also check for (*$directive*) */
        if (peek_ch(s) == '(' && peek_ch2(s) == '*') {
            advance(s); advance(s); /* skip (* */
            char pending_include[512];
            pending_include[0] = '\0';
            if (peek_ch(s) == '$') {
                advance(s); /* skip $ */
                char dir[32];
                int dlen = 0;
                while (s->pos < s->source_len && dlen < 31 &&
                       !isspace((unsigned char)peek_ch(s)) &&
                       !(peek_ch(s) == '*' && peek_ch2(s) == ')')) {
                    dir[dlen++] = (char)tolower((unsigned char)advance(s));
                }
                dir[dlen] = '\0';
                while (s->pos < s->source_len &&
                       isspace((unsigned char)peek_ch(s)) &&
                       !(peek_ch(s) == '*' && peek_ch2(s) == ')'))
                    advance(s);
                process_compiler_directive(s, dir, '*', ')',
                                           pending_include,
                                           (int)sizeof(pending_include));
            }
            while (s->pos < s->source_len) {
                if (peek_ch(s) == '*' && peek_ch2(s) == ')') {
                    advance(s); advance(s);
                    break;
                }
                advance(s);
            }
            if (pending_include[0]) push_include_from_directive(s, pending_include);
            continue;
        }

        /* // line comment (ORCA-compatible extension) */
        if (peek_ch(s) == '/' && peek_ch2(s) == '/') {
            while (s->pos < s->source_len && peek_ch(s) != '\n')
                advance(s);
            continue;
        }

        break;
    }
}

static void str_buf_reset(pc_scanner_t *s) {
    s->str_buf_len = 0;
}

static void str_buf_push(pc_scanner_t *s, char c) {
    if (s->str_buf_len + 1 >= s->str_buf_cap) {
        int new_cap = s->str_buf_cap < 64 ? 64 : s->str_buf_cap * 2;
        s->str_buf = realloc(s->str_buf, new_cap);
        s->str_buf_cap = new_cap;
    }
    s->str_buf[s->str_buf_len++] = c;
}

static pc_token_t make_token(pc_scanner_t *s, pc_token_type_t type,
                             const char *start, int length) {
    pc_token_t tok;
    memset(&tok, 0, sizeof(tok));
    tok.type = type;
    tok.file = s->file;
    tok.line = s->line;
    tok.col = s->col;
    tok.start = start;
    tok.length = length;
    return tok;
}

static pc_token_t scan_number(pc_scanner_t *s) {
    const char *start = s->source + s->pos;
    int start_col = s->col;
    bool is_real = false;

    /* Check for hex: $xx */
    if (peek_ch(s) == '$') {
        advance(s); /* skip $ */
        while (s->pos < s->source_len && isxdigit((unsigned char)peek_ch(s)))
            advance(s);
        int len = (int)(s->source + s->pos - start);
        pc_token_t tok = make_token(s, PC_TOK_INT_LIT, start, len);
        tok.line = s->line;
        tok.col = start_col;
        /* Parse hex value */
        errno = 0;
        tok.val.int_val = strtoll(start + 1, NULL, 16);
        if (errno == ERANGE) {
            tok.type = PC_TOK_ERROR;
            return tok;
        }
        return tok;
    }

    while (s->pos < s->source_len && isdigit((unsigned char)peek_ch(s)))
        advance(s);

    /* Check for decimal point (not .. range) */
    if (peek_ch(s) == '.' && peek_ch2(s) != '.') {
        is_real = true;
        advance(s); /* skip . */
        while (s->pos < s->source_len && isdigit((unsigned char)peek_ch(s)))
            advance(s);
    }

    /* Check for exponent */
    if (peek_ch(s) == 'e' || peek_ch(s) == 'E') {
        is_real = true;
        advance(s);
        if (peek_ch(s) == '+' || peek_ch(s) == '-') advance(s);
        while (s->pos < s->source_len && isdigit((unsigned char)peek_ch(s)))
            advance(s);
    }

    int len = (int)(s->source + s->pos - start);
    pc_token_t tok = make_token(s, is_real ? PC_TOK_REAL_LIT : PC_TOK_INT_LIT,
                                start, len);
    tok.line = s->line;
    tok.col = start_col;
    if (is_real) {
        tok.val.real_val = strtod(start, NULL);
    } else {
        errno = 0;
        tok.val.int_val = strtoll(start, NULL, 10);
        if (errno == ERANGE) {
            tok.type = PC_TOK_ERROR;
            return tok;
        }
    }
    return tok;
}

static pc_token_t scan_string(pc_scanner_t *s) {
    int start_line = s->line;
    int start_col = s->col;
    const char *start = s->source + s->pos;

    advance(s); /* skip opening ' */
    str_buf_reset(s);

    for (;;) {
        if (s->pos >= s->source_len) {
            s->error_count++;
            snprintf(s->error_msg, sizeof(s->error_msg),
                     "unterminated string literal");
            return make_token(s, PC_TOK_ERROR, start, 1);
        }
        char c = peek_ch(s);
        if (c == '\'') {
            advance(s);
            /* Double quote = escaped quote */
            if (peek_ch(s) == '\'') {
                str_buf_push(s, '\'');
                advance(s);
            } else {
                break; /* end of string */
            }
        } else {
            str_buf_push(s, c);
            advance(s);
        }
    }

    int total_len = (int)(s->source + s->pos - start);
    pc_token_t tok;

    if (s->str_buf_len == 1) {
        /* Single character = char literal */
        tok = make_token(s, PC_TOK_CHAR_LIT, start, total_len);
        tok.val.char_val = (unsigned char)s->str_buf[0];
    } else {
        /* String literal */
        char *str_copy = malloc(s->str_buf_len + 1);
        if (str_copy) {
            memcpy(str_copy, s->str_buf, s->str_buf_len);
            str_copy[s->str_buf_len] = '\0';
        }
        tok = make_token(s, PC_TOK_STRING_LIT, start, total_len);
        tok.val.str.data = str_copy;
        tok.val.str.length = s->str_buf_len;
    }
    tok.line = start_line;
    tok.col = start_col;
    return tok;
}

static pc_token_t scan_char_literal(pc_scanner_t *s) {
    /* #nn syntax for char by ordinal value */
    const char *start = s->source + s->pos;
    int start_col = s->col;
    advance(s); /* skip # */

    if (!isdigit((unsigned char)peek_ch(s))) {
        pc_token_t tok = make_token(s, PC_TOK_HASH, start, 1);
        tok.col = start_col;
        return tok;
    }

    while (s->pos < s->source_len && isdigit((unsigned char)peek_ch(s)))
        advance(s);

    int len = (int)(s->source + s->pos - start);
    pc_token_t tok = make_token(s, PC_TOK_CHAR_LIT, start, len);
    tok.line = s->line;
    tok.col = start_col;
    errno = 0;
    tok.val.char_val = (int)strtol(start + 1, NULL, 10);
    if (errno == ERANGE) {
        tok.type = PC_TOK_ERROR;
        return tok;
    }
    return tok;
}

pc_token_t pc_scan(pc_scanner_t *s) {
    if (s->has_peek) {
        s->has_peek = false;
        return s->peek;
    }

    skip_whitespace_and_comments(s);
    if (s->pos >= s->source_len)
        return make_token(s, PC_TOK_EOF, s->source + s->pos, 0);

    char c = peek_ch(s);
    const char *start = s->source + s->pos;
    int start_line = s->line;
    int start_col = s->col;

    /* Identifiers and keywords */
    if (isalpha((unsigned char)c) || c == '_') {
        while (s->pos < s->source_len &&
               (isalnum((unsigned char)peek_ch(s)) || peek_ch(s) == '_'))
            advance(s);
        int len = (int)(s->source + s->pos - start);
        pc_token_type_t type = lookup_keyword(start, len);
        pc_token_t tok = make_token(s, type, start, len);
        tok.line = start_line;
        tok.col = start_col;
        return tok;
    }

    /* Numbers: decimal or $hex */
    if (isdigit((unsigned char)c) || c == '$') {
        return scan_number(s);
    }

    /* String literals */
    if (c == '\'') {
        return scan_string(s);
    }

    /* Char literal by ordinal: #nn */
    if (c == '#') {
        return scan_char_literal(s);
    }

    /* Two-character operators */
    char c2 = peek_ch2(s);

    if (c == ':' && c2 == '=') {
        advance(s); advance(s);
        pc_token_t tok = make_token(s, PC_TOK_ASSIGN, start, 2);
        tok.line = start_line; tok.col = start_col;
        return tok;
    }
    if (c == '<' && c2 == '>') {
        advance(s); advance(s);
        pc_token_t tok = make_token(s, PC_TOK_NE, start, 2);
        tok.line = start_line; tok.col = start_col;
        return tok;
    }
    if (c == '<' && c2 == '=') {
        advance(s); advance(s);
        pc_token_t tok = make_token(s, PC_TOK_LE, start, 2);
        tok.line = start_line; tok.col = start_col;
        return tok;
    }
    if (c == '>' && c2 == '=') {
        advance(s); advance(s);
        pc_token_t tok = make_token(s, PC_TOK_GE, start, 2);
        tok.line = start_line; tok.col = start_col;
        return tok;
    }
    if (c == '.' && c2 == '.') {
        advance(s); advance(s);
        pc_token_t tok = make_token(s, PC_TOK_DOTDOT, start, 2);
        tok.line = start_line; tok.col = start_col;
        return tok;
    }
    /* (. and .) as alternative brackets */
    if (c == '(' && c2 == '.') {
        advance(s); advance(s);
        pc_token_t tok = make_token(s, PC_TOK_LBRACKET, start, 2);
        tok.line = start_line; tok.col = start_col;
        return tok;
    }
    if (c == '.' && c2 == ')') {
        advance(s); advance(s);
        pc_token_t tok = make_token(s, PC_TOK_RBRACKET, start, 2);
        tok.line = start_line; tok.col = start_col;
        return tok;
    }

    /* Single-character tokens */
    advance(s);
    pc_token_type_t type;
    switch (c) {
        case '+':  type = PC_TOK_PLUS;      break;
        case '-':  type = PC_TOK_MINUS;      break;
        case '*':  type = PC_TOK_STAR;       break;
        case '/':  type = PC_TOK_SLASH;      break;
        case '=':  type = PC_TOK_EQ;         break;
        case '<':  type = PC_TOK_LT;         break;
        case '>':  type = PC_TOK_GT;         break;
        case '^':  type = PC_TOK_CARET;      break;
        case '@':  type = PC_TOK_AT;         break;
        case '(':  type = PC_TOK_LPAREN;     break;
        case ')':  type = PC_TOK_RPAREN;     break;
        case '[':  type = PC_TOK_LBRACKET;   break;
        case ']':  type = PC_TOK_RBRACKET;   break;
        case '.':  type = PC_TOK_DOT;        break;
        case ',':  type = PC_TOK_COMMA;      break;
        case ';':  type = PC_TOK_SEMICOLON;  break;
        case ':':  type = PC_TOK_COLON;      break;
        default:
            s->error_count++;
            snprintf(s->error_msg, sizeof(s->error_msg),
                     "unexpected character '%c' (0x%02X)", c, (unsigned char)c);
            type = PC_TOK_ERROR;
            break;
    }

    pc_token_t tok = make_token(s, type, start, 1);
    tok.line = start_line;
    tok.col = start_col;
    return tok;
}

pc_token_t pc_peek(pc_scanner_t *s) {
    if (!s->has_peek) {
        s->peek = pc_scan(s);
        s->has_peek = true;
    }
    return s->peek;
}
