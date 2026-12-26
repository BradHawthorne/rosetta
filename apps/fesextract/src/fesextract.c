/*
 * fesextract — Front-End-Surface Extractor for the GS/OS toolbox dispatch tables.
 *
 * THE KEYSTONE of the GS/OS conformance toolchain. It statically parses each
 * toolset's dispatch CallTable from the GS/OS 6.0.1 source and emits the
 * single shared FRONT-END CONTRACT artifact, consumed by:
 *   - the linkiigs front-end-contract linter (a modified build that moves/removes a frozen
 *     func# / version-word is rejected),
 *   - the gssquared front/back discriminator + generated call-name table.
 *
 * THE ONE CANONICAL KEY:  callword = (func << 8) | toolset   (16-bit).
 *   This is simultaneously the value gssquared keys g_iigs_last_result on, the
 *   per-entry comment in the GS/OS source (`DC.L LoadTools-1 ;0e01`), and the
 *   lcc-816/cciigs inline(word,vector) binding word. No consumer re-derives it.
 *   func# = the 1-based TABLE ORDINAL (the dispatch index = the ABI floor); the
 *   source comment is cross-check only — POSITION is authoritative.
 *
 * FRONT/BACK SEAM, encoded in the artifact itself: each function carries BOTH a
 * public `name` (frozen — the linter compares it, the discriminator displays it)
 * and an internal `symbol` (the GS/OS source label — FREE to change in a back-end
 * rework). A back-end reimplementation that keeps (tool,func,name,impl,version)
 * re-extracts byte-identically; a front-end change (reorder/remove/renumber)
 * changes the contract and is rejected.
 *
 * SCOPE (v1, honest): the TOOLBOX by-number surface (DC.L count-cell + DC.L
 * entries — verified in TL/MM/QD/EM source). DEFERRED + flagged, never silently
 * skipped:  (a) the GS/OS class-1 file-call ABI (a separate front-end leg, sourced
 * from the Loader/SCM region, NOT the device dispatcher);  (b) DC.W/FPT-format
 * tables (Window Manager) — detected and reported, not guessed;  (c) public
 * record/field layouts (a --with-records fast-follow).
 *
 * Standalone C11, no Rosetta-lib dependency.
 */

#include "rosetta_version.h"
#include "rosetta_build_commit.h"   /* ROS-3: --version names the commit */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>

/* ------------------------------------------------------------------ model -- */

typedef enum { IMPL_LIVE = 0, IMPL_SPARE = 1, IMPL_NOTIMP = 2 } fes_impl_t;

static const char *impl_str(fes_impl_t i) {
    return i == IMPL_LIVE ? "live" : (i == IMPL_SPARE ? "spare" : "notimp");
}

typedef struct {
    int        func;        /* 1-based ordinal = the dispatch index = the floor   */
    uint16_t   callword;    /* (func << 8) | toolset                              */
    fes_impl_t impl;
    char       name[40];    /* public ABI name (symbol sans -1), "" for spare/nim */
    char       symbol[48];  /* internal GS/OS source label (free in the back end) */
    int        in_bytes;    /* input-param byte count from the EndCall<N>/ErrOut<N>
                               epilogue (a front-end ABI shape fact); -1 = unknown */
} fes_func_t;

typedef struct {
    int         tool;
    char        display[40];
    char        shortn[16];
    char        file[512];
    char        label[48];
    char        endlabel[48];
    char        version[16];     /* authoritative front-end version word (manifest) */
    int         declared;        /* = nfunc + 1, by construction (count cell)        */
    int         deferred;        /* 1 = recognized-but-not-parsed (e.g. .W/FPT)      */
    char        defer_reason[128];
    fes_func_t *funcs;
    int         nfunc, capfunc;
    int         named, orphan;   /* toolnames cross-check: live-matched / notimp-but-ABI-named */
} fes_toolset_t;

typedef struct {
    fes_toolset_t *ts;
    int            n, cap;
} fes_contract_t;

/* ------------------------------------------------------------ house FNV-1a -- */
/* TRUNCATED non-standard house basis — pb_ / oracle / render goldens use THIS, not
 * canonical FNV. Drift-gate for the contract artifact; must be consistent only. */
#define FES_FNV_BASIS  1469598103934665603ULL
#define FES_FNV_PRIME  1099511628211ULL

static uint64_t fnv_init(void) { return FES_FNV_BASIS; }
static uint64_t fnv_byte(uint64_t h, unsigned char b) { h ^= b; h *= FES_FNV_PRIME; return h; }
static uint64_t fnv_buf(uint64_t h, const void *p, size_t n) {
    const unsigned char *q = (const unsigned char *)p;
    for (size_t i = 0; i < n; i++) h = fnv_byte(h, q[i]);
    return h;
}

/* ----------------------------------------------------------- small helpers -- */

static char *xstrdup(const char *s) {
    size_t n = strlen(s) + 1;
    char *r = (char *)malloc(n);
    if (!r) { fprintf(stderr, "fesextract: OOM\n"); exit(70); }
    memcpy(r, s, n);
    return r;
}

static void copy_field(char *dst, size_t cap, const char *src) {
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

/* in-place: strip leading/trailing ASCII whitespace; returns the start. */
static char *trim(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) e--;
    *e = '\0';
    return s;
}

/* case-insensitive compare */
static int ieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return *a == *b;
}

/* first whitespace-delimited token of `s` into `out` (cap-bounded). */
static void first_token(const char *s, char *out, size_t cap) {
    while (*s && isspace((unsigned char)*s)) s++;
    size_t i = 0;
    while (*s && !isspace((unsigned char)*s) && i + 1 < cap) out[i++] = *s++;
    out[i] = '\0';
}

/* case-insensitive compare of the first n chars (b has no embedded NULs). */
static int ieq_n(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
    return 1;
}

/* Find a DC.L or DC.W directive token ANYWHERE on the line (it may be label-
 * prefixed, e.g. "FPT  DC.W (ENDFPT-FPT)/4" or "STFPT DC.W ..."). Returns a
 * pointer to the operand (whitespace skipped) or NULL; *is_word=1 for DC.W. The
 * token must sit on a word boundary so "DC.Lx"/"xDC.L" do not false-match. */
static const char *find_dc(const char *line, int *is_word) {
    for (const char *p = line; *p; p++) {
        if ((p == line || isspace((unsigned char)p[-1])) &&
            (p[0] == 'd' || p[0] == 'D') && (p[1] == 'c' || p[1] == 'C') && p[2] == '.' &&
            (p[3] == 'l' || p[3] == 'L' || p[3] == 'w' || p[3] == 'W') &&
            (p[4] == '\0' || isspace((unsigned char)p[4]))) {
            *is_word = (p[3] == 'w' || p[3] == 'W');
            const char *op = p + 4;
            while (*op && isspace((unsigned char)*op)) op++;
            return op;
        }
    }
    return NULL;
}

/* ------------------------------------------------------------- file loader -- */
/* Reads the whole file and NORMALISES line endings: bare-CR (classic Mac, the
 * GS/OS-source footgun) and CRLF both become LF, so the line walker is uniform. */
static char *load_normalized(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0) { fclose(f); return NULL; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    /* normalise: \r\n -> \n, lone \r -> \n */
    size_t w = 0;
    for (size_t r = 0; r < got; r++) {
        char c = buf[r];
        if (c == '\r') { buf[w++] = '\n'; if (r + 1 < got && buf[r + 1] == '\n') r++; }
        else buf[w++] = c;
    }
    buf[w] = '\0';
    if (out_len) *out_len = w;
    return buf;
}

/* Reads the whole file VERBATIM (no line-ending normalisation) — for the binary
 * contract.bin baseline, where bytes (incl. 0x0d) must survive untouched. */
static char *load_raw(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0) { fclose(f); return NULL; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[got] = '\0';
    if (out_len) *out_len = got;
    return buf;
}

/* ------------------------------------------------------------ table parser -- */
/* sentinel survey (source-grounded, extensible) — these consume an ordinal but
 * are NOT a live public call.  -1 bias is OPTIONAL (history: "BasicInit did not
 * include -1"), so we strip a trailing -1 if present and classify the core. */
static fes_impl_t classify_entry(const char *operand, char *name_out, char *sym_out) {
    char buf[80];
    copy_field(buf, sizeof buf, operand);
    /* cut a trailing comment if any survived */
    char *semi = strchr(buf, ';');
    if (semi) *semi = '\0';
    char *core = trim(buf);
    copy_field(sym_out, 48, core);            /* internal symbol = the raw operand */

    /* strip the optional -1 dispatch bias */
    size_t n = strlen(core);
    if (n >= 2 && core[n - 2] == '-' && core[n - 1] == '1') core[n - 2] = '\0';
    core = trim(core);

    if (ieq(core, "oEndCall0")) { name_out[0] = '\0'; return IMPL_SPARE; }
    if (ieq(core, "NotImp"))    { name_out[0] = '\0'; return IMPL_NOTIMP; }
    if (ieq(core, "Reserved"))  { name_out[0] = '\0'; return IMPL_NOTIMP; } /* WindMgr stub */
    if (ieq(core, "nil"))       { name_out[0] = '\0'; return IMPL_NOTIMP; }
    if (strcmp(core, "0") == 0) { name_out[0] = '\0'; return IMPL_NOTIMP; }

    copy_field(name_out, 40, core);
    return IMPL_LIVE;
}

static void ts_add_func(fes_toolset_t *ts, fes_func_t fn) {
    if (ts->nfunc == ts->capfunc) {
        ts->capfunc = ts->capfunc ? ts->capfunc * 2 : 64;
        ts->funcs = (fes_func_t *)realloc(ts->funcs, (size_t)ts->capfunc * sizeof(fes_func_t));
        if (!ts->funcs) { fprintf(stderr, "fesextract: OOM\n"); exit(70); }
    }
    ts->funcs[ts->nfunc++] = fn;
}

/* ----------------------------------- behavioral field: input parameter bytes -- */
/* Each live toolbox function exits through an EndCall<N> / ErrOut<N> epilogue where N
 * = the number of INPUT parameter bytes it strips (EndCall4 = 4 = e.g. Multiply's two
 * word operands). That N is the call's input-parameter SHAPE — an ABI fact the
 * name/number front-end gate is blind to, exactly the behavioral dimension the
 * back-end conformance must enumerate. Harvested from the function body when
 * it lives in this toolset's own source file (graceful -1 otherwise). */
static const char *line_after(const char *p) {
    const char *e = strchr(p, '\n');
    return e ? e + 1 : NULL;
}

/* a DEFINITION line whose first token is exactly `name` (a label at column 0) — refs
 * like `DC.L name-1` / `ENTRY name` start with another token, so they're skipped. */
static const char *find_def_line(const char *src, const char *name) {
    size_t nl = strlen(name);
    for (const char *p = src; p; p = line_after(p)) {
        if (strncmp(p, name, nl) == 0) {
            unsigned char c = (unsigned char)p[nl];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\0') return p;
        }
    }
    return NULL;
}

/* first EndCall<N> / ErrOut<N> / BusyEC<N> / BusyErr<N> token in [body,end) -> N. */
static int scan_end_bytes(const char *body, const char *end) {
    for (const char *q = body; q < end; q++) {
        if (q != body && isalnum((unsigned char)q[-1])) continue;   /* token start only */
        size_t rem = (size_t)(end - q);
        const char *kw = NULL;
        if      (rem >= 7 && strncmp(q, "EndCall", 7) == 0) kw = q + 7;
        else if (rem >= 7 && strncmp(q, "BusyErr", 7) == 0) kw = q + 7;
        else if (rem >= 6 && strncmp(q, "ErrOut",  6) == 0) kw = q + 6;
        else if (rem >= 6 && strncmp(q, "BusyEC",  6) == 0) kw = q + 6;
        if (kw && kw < end && isdigit((unsigned char)*kw)) return atoi(kw);
    }
    return -1;
}

static void harvest_in_bytes(fes_toolset_t *ts, const char *src) {
    for (int j = 0; j < ts->nfunc; j++) {
        fes_func_t *fn = &ts->funcs[j];
        fn->in_bytes = -1;
        if (fn->impl != IMPL_LIVE || !fn->name[0]) continue;
        const char *body = find_def_line(src, fn->name);
        if (!body) continue;
        /* bound the body at the closing ENDP (or a 4 KB cap) so we read THIS func only */
        const char *end = body;
        for (const char *p = line_after(body); p; p = line_after(p)) {
            const char *t = p;
            while (*t == ' ' || *t == '\t') t++;
            if (strncmp(t, "ENDP", 4) == 0) {
                const char *e = strchr(p, '\n'); end = e ? e : p + strlen(p); break;
            }
            if (p - body > 4096) { end = p; break; }
            end = p + strlen(p);
        }
        fn->in_bytes = scan_end_bytes(body, end);
    }
}

/* ----------------------- conditional-assembly evaluator (table-internal) --- */
/* Some dispatch tables wrap entries in `if/elseif/else/endif` (e.g. TL's
 * `if RAMVersion=1 then ... else ... endif`). The INACTIVE branch's DC.L lines
 * must NOT be counted or every later ordinal desyncs. Undefined assembler symbols
 * default to 0 and RAMVersion=0 selects the ROM (else) branch — so TLStartUp /
 * TLShutDown stay live at func 2/3 (the canonical ABI). Extend cfg_symbol as more
 * table-internal conditionals are found (the toolnames cross-check in --check
 * flags a desync: a notimp slot the ABI gives a public name = an "orphan"). */
static long cfg_symbol(const char *name) {
    if (ieq(name, "RAMVersion")) return 0;        /* ROM build, not RAM */
    return 0;                                      /* undefined => 0 (assembler default) */
}

static long eval_term(const char *s) {
    char b[64];
    copy_field(b, sizeof b, s);
    char *t = trim(b);
    if (!*t) return 0;
    if (t[0] == '$') return (long)strtol(t + 1, NULL, 16);
    if (isdigit((unsigned char)t[0]) ||
        ((t[0] == '-' || t[0] == '+') && isdigit((unsigned char)t[1])))
        return (long)strtol(t, NULL, 10);
    return cfg_symbol(t);
}

/* evaluate the expression between `if`/`elseif` and the trailing `then`: one
 * comparison (= <> >= <= > <) or a bare truthy term. */
static int eval_cond(const char *expr) {
    char e[256];
    copy_field(e, sizeof e, expr);
    char *t = trim(e);
    size_t n = strlen(t);
    if (n >= 5 && ieq_n(t + n - 4, "then", 4) && isspace((unsigned char)t[n - 5])) {
        t[n - 5] = '\0';
        t = trim(t);
    }
    char *op = NULL; int oplen = 0;
    for (char *q = t; *q; q++)
        if ((q[0] == '<' && q[1] == '>') || (q[0] == '>' && q[1] == '=') ||
            (q[0] == '<' && q[1] == '=')) { op = q; oplen = 2; break; }
    if (!op)
        for (char *q = t; *q; q++)
            if (*q == '=' || *q == '<' || *q == '>') { op = q; oplen = 1; break; }
    if (!op) return eval_term(t) != 0;
    char lhs[128];
    size_t L = (size_t)(op - t);
    if (L >= sizeof lhs) L = sizeof lhs - 1;
    memcpy(lhs, t, L); lhs[L] = '\0';
    long a = eval_term(lhs), b = eval_term(op + oplen);
    if (oplen == 2) return op[0] == '<' && op[1] == '>' ? a != b
                         : (op[0] == '>' ? a >= b : a <= b);
    return op[0] == '=' ? a == b : (op[0] == '>' ? a > b : a < b);
}

/* Parse one toolset's table out of an already-normalised text buffer.
 * Auto-detects the count-cell dialect by FORM (DC.L-PROC | DC.W-FPT | DC.L-FPT):
 * after the manifest label, the first DC.L/DC.W whose operand begins with '(' is
 * the (End-Start)/k count cell; a DC.W count is followed by a DC.W pad word
 * (skipped); each subsequent DC.L is a dense `sym-1` entry, read until the manifest
 * end label / ENDP / END. Honours table-internal if/elseif/else/endif so only the
 * ACTIVE branch's entries are counted. Handles count cells at a bare inner label
 * (Here/TheBeginning/TheStart) and label-prefixed forms (`FPT DC.W (...)`).
 * Returns 0 ok, 1 deferred (label or count not found), -1 hard error. */
static int parse_table(fes_toolset_t *ts, char *text) {
    char *p = text;
    int   in_table = 0, seen_count = 0;
    char  tok[64];
    struct { int active, any; } cond[16];
    int   cdepth = 0;
#define EMIT_ACTIVE (cdepth == 0 ? 1 : cond[cdepth - 1].active)

    while (*p) {
        char *nl = strchr(p, '\n');
        char  saved = 0;
        if (nl) { saved = *nl; *nl = '\0'; }

        char line[1024];
        copy_field(line, sizeof line, p);
        char *t = trim(line);
        first_token(t, tok, sizeof tok);

        if (!in_table) {
            if (ieq(tok, ts->label)) { in_table = 1; cdepth = 0; }
        }
        if (in_table) {
            if (ieq(tok, ts->endlabel) || ieq(tok, "ENDP") || ieq(tok, "END")) {
                if (nl) *nl = saved;
                return 0;                               /* end of table */
            }
            /* conditional-assembly directives — tracked even when inactive */
            if (ieq(tok, "if")) {
                int c = EMIT_ACTIVE && eval_cond(t + 2);
                if (cdepth < 16) { cond[cdepth].active = c; cond[cdepth].any = c; cdepth++; }
            } else if (ieq(tok, "elseif")) {
                if (cdepth) {
                    int parent = (cdepth >= 2) ? cond[cdepth - 2].active : 1;
                    if (cond[cdepth - 1].any) cond[cdepth - 1].active = 0;
                    else { int c = parent && eval_cond(t + 6);
                           cond[cdepth - 1].active = c; cond[cdepth - 1].any |= c; }
                }
            } else if (ieq(tok, "else")) {
                if (cdepth) {
                    int parent = (cdepth >= 2) ? cond[cdepth - 2].active : 1;
                    cond[cdepth - 1].active = cond[cdepth - 1].any ? 0 : parent;
                }
            } else if (ieq(tok, "endif") || ieq(tok, "fin")) {
                if (cdepth) cdepth--;
            } else if (EMIT_ACTIVE && t[0] != ';' && t[0] != '*' && t[0] != '\0') {
                int is_word = 0;
                const char *operand = find_dc(t, &is_word);
                if (operand) {
                    if (!seen_count) {
                        if (operand[0] == '(') seen_count = 1;   /* the count cell */
                    } else if (!is_word) {
                        fes_func_t fn;
                        memset(&fn, 0, sizeof fn);
                        fn.func     = ts->nfunc + 1;    /* 1-based ordinal = the floor */
                        fn.callword = (uint16_t)((fn.func << 8) | (ts->tool & 0xFF));
                        fn.impl     = classify_entry(operand, fn.name, fn.symbol);
                        ts_add_func(ts, fn);
                    }
                    /* a DC.W after the count == the FPT pad/alignment word: skipped */
                }
            }
        }
        if (nl) { *nl = saved; p = nl + 1; } else break;
    }
#undef EMIT_ACTIVE

    if (!in_table) {
        ts->deferred = 1;
        snprintf(ts->defer_reason, sizeof ts->defer_reason,
                 "table label '%s' not found (check manifest)", ts->label);
        return 1;
    }
    if (!seen_count) {
        ts->deferred = 1;
        snprintf(ts->defer_reason, sizeof ts->defer_reason,
                 "no (End-Start)/k count cell found after label '%s'", ts->label);
        return 1;
    }
    return 0;     /* reached EOF after entries — tolerate (ENDP/END usually present) */
}

/* ------------------------------------------------------------- manifest --- */
/* line = whitespace-separated key=value; quotes allowed for name. */
static int parse_kv(const char *line, const char *key, char *out, size_t cap) {
    size_t klen = strlen(key);
    const char *p = line;
    while ((p = strstr(p, key)) != NULL) {
        if ((p == line || isspace((unsigned char)p[-1])) && p[klen] == '=') {
            p += klen + 1;
            size_t i = 0;
            if (*p == '"') {
                p++;
                while (*p && *p != '"' && i + 1 < cap) out[i++] = *p++;
            } else {
                while (*p && !isspace((unsigned char)*p) && i + 1 < cap) out[i++] = *p++;
            }
            out[i] = '\0';
            return 1;
        }
        p += klen;
    }
    return 0;
}

static void ct_add(fes_contract_t *ct, fes_toolset_t ts) {
    if (ct->n == ct->cap) {
        ct->cap = ct->cap ? ct->cap * 2 : 16;
        ct->ts = (fes_toolset_t *)realloc(ct->ts, (size_t)ct->cap * sizeof(fes_toolset_t));
        if (!ct->ts) { fprintf(stderr, "fesextract: OOM\n"); exit(70); }
    }
    ct->ts[ct->n++] = ts;
}

static int load_manifest(fes_contract_t *ct, const char *manifest, const char *src_root) {
    size_t len = 0;
    char  *text = load_normalized(manifest, &len);
    if (!text) { fprintf(stderr, "fesextract: cannot open manifest %s\n", manifest); return -1; }

    int rc = 0;
    char *p = text;
    while (*p) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = '\0';
        char line[1024];
        copy_field(line, sizeof line, p);
        char *t = trim(line);
        if (t[0] && t[0] != '#') {
            fes_toolset_t ts;
            memset(&ts, 0, sizeof ts);
            char num[16], rel[256];
            if (parse_kv(t, "tool", num, sizeof num) &&
                parse_kv(t, "file", rel, sizeof rel) &&
                parse_kv(t, "label", ts.label, sizeof ts.label)) {
                ts.tool = atoi(num);
                if (!parse_kv(t, "end", ts.endlabel, sizeof ts.endlabel))
                    copy_field(ts.endlabel, sizeof ts.endlabel, "TheEnd");
                parse_kv(t, "name", ts.display, sizeof ts.display);
                parse_kv(t, "short", ts.shortn, sizeof ts.shortn);
                parse_kv(t, "version", ts.version, sizeof ts.version);
                snprintf(ts.file, sizeof ts.file, "%s/%s", src_root, rel);

                char *src = load_normalized(ts.file, NULL);
                if (!src) {
                    fprintf(stderr, "fesextract: cannot open source %s\n", ts.file);
                    rc = -1;
                } else {
                    int pr = parse_table(&ts, src);
                    harvest_in_bytes(&ts, src);     /* behavioral field: input-param bytes */
                    free(src);
                    if (pr < 0) rc = -1;
                    ts.declared = ts.nfunc + 1;     /* count cell = N+1, by construction */
                }
                ct_add(ct, ts);
            } else {
                fprintf(stderr, "fesextract: malformed manifest line: %s\n", t);
                rc = -1;
            }
        }
        if (nl) p = nl + 1; else break;
    }
    free(text);
    return rc;
}

/* --------------------------------------------------------------- emitters -- */

static uint64_t contract_hash(const fes_contract_t *ct) {
    uint64_t h = fnv_init();
    for (int i = 0; i < ct->n; i++) {
        const fes_toolset_t *ts = &ct->ts[i];
        h = fnv_byte(h, (unsigned char)ts->tool);
        h = fnv_buf(h, ts->version, strlen(ts->version));
        for (int j = 0; j < ts->nfunc; j++) {
            const fes_func_t *fn = &ts->funcs[j];
            h = fnv_byte(h, (unsigned char)(fn->callword & 0xFF));
            h = fnv_byte(h, (unsigned char)(fn->callword >> 8));
            h = fnv_byte(h, (unsigned char)fn->impl);
            h = fnv_buf(h, fn->name, strlen(fn->name));
            h = fnv_byte(h, (unsigned char)fn->in_bytes);   /* behavioral: input-param shape */
        }
    }
    return h;
}

static void json_escape(FILE *o, const char *s) {
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') { fputc('\\', o); fputc(*s, o); }
        else fputc(*s, o);
    }
}

static int emit_json(const fes_contract_t *ct, const char *path) {
    FILE *o = strcmp(path, "-") == 0 ? stdout : fopen(path, "wb");
    if (!o) { fprintf(stderr, "fesextract: cannot write %s\n", path); return -1; }
    fprintf(o, "{\n  \"schemaVersion\": 1,\n");
    fprintf(o, "  \"callKey\": \"func<<8 | toolset\",\n");
    fprintf(o, "  \"contractHash\": \"%016llx\",\n", (unsigned long long)contract_hash(ct));
    fprintf(o, "  \"toolsets\": [\n");
    for (int i = 0; i < ct->n; i++) {
        const fes_toolset_t *ts = &ct->ts[i];
        fprintf(o, "    {\n      \"toolNumber\": %d,\n", ts->tool);
        fprintf(o, "      \"name\": \""); json_escape(o, ts->display); fprintf(o, "\",\n");
        fprintf(o, "      \"shortName\": \""); json_escape(o, ts->shortn); fprintf(o, "\",\n");
        fprintf(o, "      \"versionWord\": \"%s\",\n", ts->version[0] ? ts->version : "");
        fprintf(o, "      \"declaredCount\": %d,\n      \"entryCount\": %d,\n",
                ts->declared, ts->nfunc);
        if (ts->deferred) {
            fprintf(o, "      \"deferred\": true,\n      \"deferReason\": \"%s\",\n", ts->defer_reason);
        }
        fprintf(o, "      \"functions\": [");
        for (int j = 0; j < ts->nfunc; j++) {
            const fes_func_t *fn = &ts->funcs[j];
            fprintf(o, "%s\n        {\"func\": %d, \"callword\": \"0x%04x\", \"impl\": \"%s\", \"name\": \"",
                    j ? "," : "", fn->func, fn->callword, impl_str(fn->impl));
            json_escape(o, fn->name);
            fprintf(o, "\", \"symbol\": \""); json_escape(o, fn->symbol);
            fprintf(o, "\", \"inBytes\": %d}", fn->in_bytes);
        }
        fprintf(o, "%s]\n    }%s\n", ts->nfunc ? "\n      " : "", i + 1 < ct->n ? "," : "");
    }
    fprintf(o, "  ]\n}\n");
    if (o != stdout) fclose(o);
    return 0;
}

/* generated name table for gssquared (generic banner — no project-internal identifiers). */
static int emit_header(const fes_contract_t *ct, const char *path) {
    FILE *o = fopen(path, "wb");
    if (!o) { fprintf(stderr, "fesextract: cannot write %s\n", path); return -1; }
    fprintf(o, "/* Apple IIgs Tool Locator call-name table (generated). DO NOT EDIT. */\n");
    fprintf(o, "/* key = (func<<8)|toolset; generated by fesextract. */\n");
    fprintf(o, "#ifndef IIGS_CALLNAMES_GEN_H\n#define IIGS_CALLNAMES_GEN_H\n\n");
    fprintf(o, "typedef struct { unsigned short callword; const char *name; } iigs_callname_t;\n\n");
    fprintf(o, "static const iigs_callname_t iigs_callnames[] = {\n");
    for (int i = 0; i < ct->n; i++) {
        const fes_toolset_t *ts = &ct->ts[i];
        for (int j = 0; j < ts->nfunc; j++) {
            const fes_func_t *fn = &ts->funcs[j];
            if (fn->impl == IMPL_LIVE)
                fprintf(o, "    { 0x%04x, \"%s\" },\n", fn->callword, fn->name);
        }
    }
    fprintf(o, "};\n\n#endif\n");
    fclose(o);
    return 0;
}

/* ----------------------------------------------------- packed contract.bin -- */
/* Frozen-baseline format for the linter: stores exactly the hashed front-end
 * fields (tool, version, per-func callword/impl/name) — NOT the symbol (the free
 * back-end side, invisible to the contract). Length-prefixed, little-endian. */
static void put_u8 (FILE *o, unsigned v)      { fputc((int)(v & 0xFF), o); }
static void put_u16(FILE *o, unsigned v)      { put_u8(o, v); put_u8(o, v >> 8); }
static void put_u32(FILE *o, unsigned long v) { for (int i = 0; i < 4; i++) put_u8(o, (unsigned)(v >> (8 * i))); }
static void put_u64(FILE *o, uint64_t v)      { for (int i = 0; i < 8; i++) put_u8(o, (unsigned)(v >> (8 * i))); }
static void put_str(FILE *o, const char *s)   { size_t n = strlen(s); if (n > 255) n = 255; put_u8(o, (unsigned)n); fwrite(s, 1, n, o); }

static int emit_bin(const fes_contract_t *ct, const char *path) {
    FILE *o = fopen(path, "wb");
    if (!o) { fprintf(stderr, "fesextract: cannot write %s\n", path); return -1; }
    fwrite("FESC", 1, 4, o);
    put_u32(o, 1);                              /* format version */
    put_u64(o, contract_hash(ct));
    put_u32(o, (unsigned long)ct->n);
    for (int i = 0; i < ct->n; i++) {
        const fes_toolset_t *ts = &ct->ts[i];
        put_u16(o, (unsigned)ts->tool);
        put_str(o, ts->version);
        put_u16(o, (unsigned)ts->nfunc);
        for (int j = 0; j < ts->nfunc; j++) {
            const fes_func_t *fn = &ts->funcs[j];
            put_u16(o, fn->callword);
            put_u8(o, (unsigned)fn->impl);
            put_str(o, fn->name);
        }
    }
    fclose(o);
    return 0;
}

typedef struct { const unsigned char *p, *e; int bad; } fes_rdr;
static unsigned      g8 (fes_rdr *r) { if (r->p >= r->e) { r->bad = 1; return 0; } return *r->p++; }
static unsigned      g16(fes_rdr *r) { unsigned a = g8(r), b = g8(r); return a | (b << 8); }
static unsigned long g32(fes_rdr *r) { unsigned long v = 0; for (int i = 0; i < 4; i++) v |= (unsigned long)g8(r) << (8 * i); return v; }
static uint64_t      g64(fes_rdr *r) { uint64_t v = 0; for (int i = 0; i < 8; i++) v |= (uint64_t)g8(r) << (8 * i); return v; }
static void          gstr(fes_rdr *r, char *out, size_t cap) {
    unsigned n = g8(r); size_t i = 0;
    for (; i < n; i++) { unsigned c = g8(r); if (i + 1 < cap) out[i] = (char)c; }
    out[i < cap ? i : cap - 1] = '\0';
}

static int load_contract_bin(const char *path, fes_contract_t *ct, uint64_t *stored_hash) {
    size_t len = 0;
    char *buf = load_raw(path, &len);
    if (!buf) { fprintf(stderr, "fesextract: cannot open baseline %s\n", path); return -1; }
    fes_rdr r = { (const unsigned char *)buf, (const unsigned char *)buf + len, 0 };
    char magic[4]; for (int i = 0; i < 4; i++) magic[i] = (char)g8(&r);
    if (memcmp(magic, "FESC", 4) != 0) {
        fprintf(stderr, "fesextract: %s is not a contract.bin (bad magic)\n", path);
        free(buf); return -1;
    }
    (void)g32(&r);                              /* format version */
    if (stored_hash) *stored_hash = g64(&r);
    unsigned long nts = g32(&r);
    for (unsigned long i = 0; i < nts && !r.bad; i++) {
        fes_toolset_t ts; memset(&ts, 0, sizeof ts);
        ts.tool = (int)g16(&r);
        gstr(&r, ts.version, sizeof ts.version);
        unsigned nf = g16(&r);
        for (unsigned j = 0; j < nf && !r.bad; j++) {
            fes_func_t fn; memset(&fn, 0, sizeof fn);
            fn.callword = (uint16_t)g16(&r);
            fn.impl = (fes_impl_t)g8(&r);
            gstr(&r, fn.name, sizeof fn.name);
            fn.func = (int)j + 1;
            ts_add_func(&ts, fn);
        }
        ts.declared = ts.nfunc + 1;
        ct_add(ct, ts);
    }
    free(buf);
    if (r.bad) { fprintf(stderr, "fesextract: baseline %s truncated\n", path); return -1; }
    return 0;
}

/* -------------------------------------------------------- contract linter -- */
static const fes_func_t *find_func(const fes_toolset_t *ts, uint16_t cw) {
    for (int j = 0; j < ts->nfunc; j++) if (ts->funcs[j].callword == cw) return &ts->funcs[j];
    return NULL;
}
static const fes_toolset_t *find_ts(const fes_contract_t *ct, int tool) {
    for (int i = 0; i < ct->n; i++) if (ct->ts[i].tool == tool) return &ct->ts[i];
    return NULL;
}

/* The FRONT-DOOR GATE. Compares a frozen baseline to the current extraction.
 * FAIL (front-end broken): a frozen func REMOVED, its impl changed, or its public
 * name changed; a whole toolset removed. WARN: a toolset version word changed.
 * ALLOWED (additive / "expanded front end"): brand-new funcs or toolsets the
 * baseline never had; and ANY symbol change (the back end is not stored). Returns
 * the FAIL count (0 = front-end preserved). */
static int diff_contracts(const fes_contract_t *frozen, const fes_contract_t *cur) {
    int fails = 0, warns = 0, adds = 0;
    for (int i = 0; i < frozen->n; i++) {
        const fes_toolset_t *fz = &frozen->ts[i];
        const fes_toolset_t *cu = find_ts(cur, fz->tool);
        if (!cu) { fprintf(stderr, "  FAIL  tool %d REMOVED entirely\n", fz->tool); fails++; continue; }
        if (strcmp(fz->version, cu->version) != 0) {
            fprintf(stderr, "  WARN  tool %d version %s -> %s\n", fz->tool, fz->version, cu->version); warns++;
        }
        for (int j = 0; j < fz->nfunc; j++) {
            const fes_func_t *ff = &fz->funcs[j];
            const fes_func_t *cf = find_func(cu, ff->callword);
            if (!cf) { fprintf(stderr, "  FAIL  0x%04x (%s) REMOVED\n", ff->callword, ff->name[0] ? ff->name : "-"); fails++; continue; }
            if (ff->impl != cf->impl)
                { fprintf(stderr, "  FAIL  0x%04x impl %s -> %s\n", ff->callword, impl_str(ff->impl), impl_str(cf->impl)); fails++; }
            if (strcmp(ff->name, cf->name) != 0)
                { fprintf(stderr, "  FAIL  0x%04x name '%s' -> '%s'\n", ff->callword, ff->name, cf->name); fails++; }
        }
    }
    for (int i = 0; i < cur->n; i++) {
        const fes_toolset_t *cu = &cur->ts[i];
        const fes_toolset_t *fz = find_ts(frozen, cu->tool);
        for (int j = 0; j < cu->nfunc; j++)
            if (!fz || !find_func(fz, cu->funcs[j].callword)) adds++;
    }
    fprintf(stderr, "  contract diff: %d FAIL, %d WARN, %d added (additive)\n", fails, warns, adds);
    return fails;
}

static void free_contract(fes_contract_t *ct) {
    for (int i = 0; i < ct->n; i++) free(ct->ts[i].funcs);
    free(ct->ts);
}

/* ---------------------------------------------------- public-name map ------ */
/* Debugger/toolnames.aii is the in-source authority for PUBLIC call names: lines
 * `ToolCall <Name>,<HHTT>` where the 4-hex literal IS the callword (func<<8|tool,
 * e.g. QDStartUp,0204). This fixes QD's internal Core* -> public QDStartUp and the
 * MMStartup -> MMStartUp capitalisation. The dispatch SYMBOL stays the GS/OS source
 * label (the free back-end side of the seam); only the NAME column is overridden. */
typedef struct { uint16_t callword; char name[40]; } fes_name_t;
typedef struct { fes_name_t *v; int n, cap; } fes_namemap_t;

static void nm_add(fes_namemap_t *m, uint16_t cw, const char *name) {
    if (m->n == m->cap) {
        m->cap = m->cap ? m->cap * 2 : 512;
        m->v = (fes_name_t *)realloc(m->v, (size_t)m->cap * sizeof(fes_name_t));
        if (!m->v) { fprintf(stderr, "fesextract: OOM\n"); exit(70); }
    }
    m->v[m->n].callword = cw;
    copy_field(m->v[m->n].name, sizeof m->v[m->n].name, name);
    m->n++;
}

/* parse `ToolCall <Name>,<callword>` lines; commented (`;`/`*`) lines skipped, so
 * `;  ToolCall Unknown,xxxx` placeholders and `if SpongeMan then` directives are
 * ignored harmlessly (all live ToolCall lines are taken; last definition wins). */
static int load_toolnames(const char *path, fes_namemap_t *m) {
    char *text = load_normalized(path, NULL);
    if (!text) return -1;
    char *p = text;
    while (*p) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = '\0';
        char line[1024];
        copy_field(line, sizeof line, p);
        char *t = trim(line);
        if (t[0] && t[0] != ';' && t[0] != '*') {
            const char *tc = NULL;
            for (const char *q = t; *q; q++)
                if ((q == t || isspace((unsigned char)q[-1])) &&
                    ieq_n(q, "ToolCall", 8) && isspace((unsigned char)q[8])) { tc = q + 8; break; }
            if (tc) {
                while (*tc && isspace((unsigned char)*tc)) tc++;
                char nm[40]; size_t i = 0;
                while (*tc && *tc != ',' && !isspace((unsigned char)*tc) && i + 1 < sizeof nm)
                    nm[i++] = *tc++;
                nm[i] = '\0';
                const char *comma = strchr(tc, ',');
                if (comma && nm[0]) {
                    const char *h = comma + 1;
                    while (*h && isspace((unsigned char)*h)) h++;
                    unsigned v = 0; int nd = 0;
                    while (*h && isxdigit((unsigned char)*h) && nd < 4) {
                        char c = *h++;
                        v = v * 16 + (unsigned)(c <= '9' ? c - '0'
                                                         : (tolower((unsigned char)c) - 'a' + 10));
                        nd++;
                    }
                    if (nd > 0) nm_add(m, (uint16_t)v, nm);
                }
            }
        }
        if (nl) p = nl + 1; else break;
    }
    free(text);
    return 0;
}

static const char *nm_lookup(const fes_namemap_t *m, uint16_t cw) {
    for (int i = m->n - 1; i >= 0; i--)          /* last definition wins */
        if (m->v[i].callword == cw) return m->v[i].name;
    return NULL;
}

/* Override each LIVE func's public name from the map (symbol kept verbatim) and
 * compute the per-toolset cross-check: `named` = live funcs the ABI map names;
 * `orphan` = notimp/spare slots the ABI map DOES name (a desync canary — the
 * ROM stubs a few real calls, so a small orphan count can be legitimate, but a
 * spike signals a mis-counted conditional / wrong ordinal). */
static int apply_toolnames(fes_contract_t *ct, const fes_namemap_t *m) {
    int filled = 0;
    for (int i = 0; i < ct->n; i++) {
        fes_toolset_t *ts = &ct->ts[i];
        ts->named = ts->orphan = 0;
        for (int j = 0; j < ts->nfunc; j++) {
            fes_func_t *fn = &ts->funcs[j];
            const char *pub = nm_lookup(m, fn->callword);
            if (fn->impl == IMPL_LIVE) {
                if (pub && pub[0]) { copy_field(fn->name, sizeof fn->name, pub); ts->named++; filled++; }
            } else if (pub && pub[0]) {
                ts->orphan++;
            }
        }
    }
    return filled;
}

/* ----------------------------------------------------- class-1 file calls -- */
/* The GS/OS class-1/class-0 file-call ABI (Create/Open/Read/...). SCM.src's
 * `info_ptr` is a flat call-number-indexed DC.W table: count cell
 * (end_info_ptr-info_ptr)/2, then one `DC.W <descriptor> ;$NN-<name>` per call
 * $01.. (dense/contiguous, so the 1-based ordinal IS the call number). The public
 * name comes from the SAME ToolCall map, in Debugger/dosnames.aii (the call# is
 * 0x00NN for class-0 or 0x20NN for class-1-only). This is the file-call front-end
 * FLOOR — the analogue of the toolbox callword floor. The 2-level descriptor
 * scripts (pcount / param shape / ctype) are a documented refinement, not here. */
typedef struct { int call; char name[40]; char symbol[48]; } fes_class1_t;

static int extract_class1(const char *scm_path, const fes_namemap_t *names, const char *out) {
    char *text = load_normalized(scm_path, NULL);
    if (!text) { fprintf(stderr, "fesextract: cannot open SCM source %s\n", scm_path); return -1; }
    fes_class1_t *calls = NULL; int n = 0, cap = 0;
    char *p = text; int in_tbl = 0, seen_count = 0; char tok[64];
    while (*p) {
        char *nl = strchr(p, '\n'); char saved = 0; if (nl) { saved = *nl; *nl = '\0'; }
        char line[1024]; copy_field(line, sizeof line, p); char *t = trim(line);
        first_token(t, tok, sizeof tok);
        if (!in_tbl) { if (ieq(tok, "info_ptr")) in_tbl = 1; }
        if (in_tbl) {
            if (ieq(tok, "end_info_ptr")) { if (nl) *nl = saved; break; }
            if (t[0] != ';' && t[0] != '*' && t[0] != '\0') {
                int is_word = 0; const char *op = find_dc(t, &is_word);
                if (op) {
                    if (!seen_count) { if (op[0] == '(') seen_count = 1; }  /* the (end-start)/2 count */
                    else {
                        fes_class1_t c; memset(&c, 0, sizeof c);
                        c.call = n + 1;                                    /* 1-based ordinal = call# */
                        char sym[80]; copy_field(sym, sizeof sym, op);
                        char *semi = strchr(sym, ';'); if (semi) *semi = '\0';
                        copy_field(c.symbol, sizeof c.symbol, trim(sym));
                        const char *nm = nm_lookup(names, (uint16_t)c.call);          /* class-0 0x00NN */
                        if (!nm) nm = nm_lookup(names, (uint16_t)(0x2000 | c.call));   /* class-1 0x20NN */
                        if (nm) copy_field(c.name, sizeof c.name, nm);
                        if (n == cap) { cap = cap ? cap * 2 : 64;
                            calls = (fes_class1_t *)realloc(calls, (size_t)cap * sizeof *calls);
                            if (!calls) { fprintf(stderr, "fesextract: OOM\n"); exit(70); } }
                        calls[n++] = c;
                    }
                }
            }
        }
        if (nl) { *nl = saved; p = nl + 1; } else break;
    }
    free(text);
    if (!in_tbl || !seen_count) {
        fprintf(stderr, "fesextract: class-1 info_ptr table not found in %s\n", scm_path);
        free(calls); return -1;
    }
    uint64_t h = fnv_init();
    for (int i = 0; i < n; i++) {
        h = fnv_byte(h, (unsigned char)calls[i].call);
        h = fnv_buf(h, calls[i].name, strlen(calls[i].name));
    }
    FILE *o = strcmp(out, "-") == 0 ? stdout : fopen(out, "wb");
    if (!o) { fprintf(stderr, "fesextract: cannot write %s\n", out); free(calls); return -1; }
    fprintf(o, "{\n  \"schemaVersion\": 1,\n  \"surface\": \"gsos-class1-filecalls\",\n");
    fprintf(o, "  \"callKey\": \"1-based call number; class-1 wire = 0x2000|call\",\n");
    fprintf(o, "  \"contractHash\": \"%016llx\",\n  \"callCount\": %d,\n  \"calls\": [",
            (unsigned long long)h, n);
    for (int i = 0; i < n; i++) {
        fprintf(o, "%s\n    {\"call\": %d, \"wireClass1\": \"0x%04x\", \"name\": \"",
                i ? "," : "", calls[i].call, 0x2000 | calls[i].call);
        json_escape(o, calls[i].name);
        fprintf(o, "\", \"symbol\": \""); json_escape(o, calls[i].symbol); fprintf(o, "\"}");
    }
    fprintf(o, "%s]\n}\n", n ? "\n  " : "");
    if (o != stdout) fclose(o);

    /* validation summary vs the well-known wire numbers (sanity, not a gate) */
    struct { int call; const char *want; } known[] = {
        {0x01, "CREATE"}, {0x06, "GET_FILE_INFO"}, {0x10, "OPEN"}, {0x12, "READ"},
        {0x13, "WRITE"}, {0x14, "CLOSE"} };
    int okc = 0, kn = (int)(sizeof known / sizeof known[0]);
    for (int k = 0; k < kn; k++)
        for (int i = 0; i < n; i++)
            if (calls[i].call == known[k].call) {
                int ok = !strcmp(calls[i].name, known[k].want);
                fprintf(stderr, "  class1 $%04X %-16s %s\n", 0x2000 | known[k].call,
                        calls[i].name[0] ? calls[i].name : "(unnamed)", ok ? "OK" : "MISMATCH");
                okc += ok; break;
            }
    fprintf(stderr, "  class-1: %d calls, hash %016llx, %d/%d known wire #s match\n",
            n, (unsigned long long)h, okc, kn);
    free(calls);
    return 0;
}

/* ---------------------------------------------------------------- selftest -- */
/* Validates the parser end-to-end on an embedded canonical table, including the
 * bare-CR footgun, count-cell skip, comment-out skip, sentinel classification,
 * and -1-optional handling. No source tree or fixtures required. */
static int selftest_dcl(void) {
    /* note the bare \r line endings — exercises the normaliser */
    static const char *src =
        "CallTable\tPROC EXPORT\r"
        "\tDC.L (TheEnd-CallTable)/4 ; num calls + 1\r"
        "\tDC.L FooInit-1\t\t; 1\r"
        "\tDC.L oEndCall0-1\t; 2 spare\r"
        "\tDC.L 0\t\t\t; 3 notimp\r"
        ";\tDC.L Commented-1\t; commented out, NOT live\r"
        "\tDC.L BarCall\t\t; 4  no -1 bias\r"
        "TheEnd\tENDP\r"
        "\tEND\r";
    char *buf = xstrdup(src);
    /* normalise in place (mirror load_normalized) */
    size_t w = 0;
    for (size_t r = 0; buf[r]; r++) {
        if (buf[r] == '\r') { buf[w++] = '\n'; if (buf[r + 1] == '\n') r++; }
        else buf[w++] = buf[r];
    }
    buf[w] = '\0';

    fes_toolset_t ts;
    memset(&ts, 0, sizeof ts);
    ts.tool = 4;
    copy_field(ts.label, sizeof ts.label, "CallTable");
    copy_field(ts.endlabel, sizeof ts.endlabel, "TheEnd");
    int pr = parse_table(&ts, buf);
    free(buf);

    int ok = 1;
#define CHK(c, m) do { if (!(c)) { fprintf(stderr, "selftest FAIL: %s\n", m); ok = 0; } } while (0)
    CHK(pr == 0, "parse returned error");
    CHK(ts.nfunc == 4, "expected 4 functions");
    ts.declared = ts.nfunc + 1;
    CHK(ts.declared == 5, "declared count should be 5 (entries+1)");
    if (ts.nfunc == 4) {
        CHK(ts.funcs[0].impl == IMPL_LIVE && strcmp(ts.funcs[0].name, "FooInit") == 0
            && ts.funcs[0].func == 1 && ts.funcs[0].callword == 0x0104, "func1 FooInit live 0x0104");
        CHK(ts.funcs[1].impl == IMPL_SPARE && ts.funcs[1].callword == 0x0204, "func2 spare");
        CHK(ts.funcs[2].impl == IMPL_NOTIMP, "func3 notimp (DC.L 0)");
        CHK(ts.funcs[3].impl == IMPL_LIVE && strcmp(ts.funcs[3].name, "BarCall") == 0,
            "func4 BarCall live (no -1 bias)");
    }
#undef CHK
    free(ts.funcs);
    return ok;
}

/* FPT dialect: DC.W count + DC.W 0 pad + DC.L sym-1 entries, a label-prefixed
 * count cell, lowercase dc.l, the 'Reserved' stub sentinel, and a non-count
 * (IMPORT/EXPORT) preamble between the PROC label and the count. */
static int selftest_fpt(void) {
    static const char *src =
        "WindowCallTable\tPROC EXPORT\r"
        "\tIMPORT SomethingElse\r"
        "\tEXPORT FPT\r"
        "FPT\tDC.W (ENDFPT-FPT)/4\r"
        "\tDC.W 0\r"
        "\tDC.L WindBootInit-1\t;$010E\r"
        "\tDC.L Reserved-1\t\t;$020E stub\r"
        "\tdc.l NewWindow-1\t;$030E lowercase\r"
        "\tEXPORT ENDFPT\r"
        "ENDFPT\tANOP\r"
        "\tENDP\r";
    char *buf = xstrdup(src);
    size_t w = 0;
    for (size_t r = 0; buf[r]; r++) {
        if (buf[r] == '\r') { buf[w++] = '\n'; if (buf[r + 1] == '\n') r++; }
        else buf[w++] = buf[r];
    }
    buf[w] = '\0';

    fes_toolset_t ts;
    memset(&ts, 0, sizeof ts);
    ts.tool = 14;
    copy_field(ts.label, sizeof ts.label, "WindowCallTable");
    copy_field(ts.endlabel, sizeof ts.endlabel, "ENDFPT");
    int pr = parse_table(&ts, buf);
    free(buf);

    int ok = 1;
#define CHK(c, m) do { if (!(c)) { fprintf(stderr, "selftest FAIL: %s\n", m); ok = 0; } } while (0)
    CHK(pr == 0, "FPT parse returned error/deferred");
    CHK(ts.nfunc == 3, "FPT expected 3 functions (count + pad word skipped)");
    if (ts.nfunc == 3) {
        CHK(ts.funcs[0].impl == IMPL_LIVE && ts.funcs[0].callword == 0x010E,
            "FPT func1 WindBootInit live 0x010E");
        CHK(ts.funcs[1].impl == IMPL_NOTIMP, "FPT func2 'Reserved' stub -> notimp");
        CHK(ts.funcs[2].impl == IMPL_LIVE && strcmp(ts.funcs[2].name, "NewWindow") == 0
            && ts.funcs[2].callword == 0x030E, "FPT func3 NewWindow live (lowercase dc.l) 0x030E");
    }
#undef CHK
    free(ts.funcs);
    return ok;
}

/* build a tiny contract in memory for the diff self-test */
static void tc_ts(fes_contract_t *ct, int tool, const char *ver) {
    fes_toolset_t ts; memset(&ts, 0, sizeof ts);
    ts.tool = tool; copy_field(ts.version, sizeof ts.version, ver);
    ct_add(ct, ts);
}
static void tc_fn(fes_contract_t *ct, int callword, fes_impl_t impl, const char *name) {
    fes_toolset_t *ts = &ct->ts[ct->n - 1];
    fes_func_t fn; memset(&fn, 0, sizeof fn);
    fn.callword = (uint16_t)callword; fn.impl = impl;
    copy_field(fn.name, sizeof fn.name, name); fn.func = ts->nfunc + 1;
    ts_add_func(ts, fn);
}

/* the linter: identical => 0 fails; additive (new func) => 0 fails; a changed
 * impl or a renamed frozen func => >=1 fail (the front door is broken). */
static int selftest_diff(void) {
    int ok = 1;
#define CHK(c, m) do { if (!(c)) { fprintf(stderr, "selftest FAIL: %s\n", m); ok = 0; } } while (0)
    fes_contract_t base; memset(&base, 0, sizeof base);
    tc_ts(&base, 4, "0x8306"); tc_fn(&base, 0x0204, IMPL_LIVE, "QDStartUp");
    tc_fn(&base, 0x0304, IMPL_LIVE, "QDShutDown"); tc_fn(&base, 0x0704, IMPL_SPARE, "");

    fes_contract_t same; memset(&same, 0, sizeof same);
    tc_ts(&same, 4, "0x8306"); tc_fn(&same, 0x0204, IMPL_LIVE, "QDStartUp");
    tc_fn(&same, 0x0304, IMPL_LIVE, "QDShutDown"); tc_fn(&same, 0x0704, IMPL_SPARE, "");
    CHK(contract_hash(&base) == contract_hash(&same), "identical contracts hash-equal");
    CHK(diff_contracts(&base, &same) == 0, "identical => 0 fails");

    fes_contract_t added; memset(&added, 0, sizeof added);
    tc_ts(&added, 4, "0x8306"); tc_fn(&added, 0x0204, IMPL_LIVE, "QDStartUp");
    tc_fn(&added, 0x0304, IMPL_LIVE, "QDShutDown"); tc_fn(&added, 0x0704, IMPL_SPARE, "");
    tc_fn(&added, 0xd904, IMPL_LIVE, "NewQDCall");
    CHK(diff_contracts(&base, &added) == 0, "added func => 0 fails (additive)");

    fes_contract_t broke; memset(&broke, 0, sizeof broke);
    tc_ts(&broke, 4, "0x8306"); tc_fn(&broke, 0x0204, IMPL_NOTIMP, "");
    tc_fn(&broke, 0x0304, IMPL_LIVE, "QDShutDown"); tc_fn(&broke, 0x0704, IMPL_SPARE, "");
    CHK(diff_contracts(&base, &broke) >= 1, "frozen-func impl change => fail");

    fes_contract_t ren; memset(&ren, 0, sizeof ren);
    tc_ts(&ren, 4, "0x8306"); tc_fn(&ren, 0x0204, IMPL_LIVE, "QDStartUpX");
    tc_fn(&ren, 0x0304, IMPL_LIVE, "QDShutDown"); tc_fn(&ren, 0x0704, IMPL_SPARE, "");
    CHK(diff_contracts(&base, &ren) >= 1, "frozen-func rename => fail");
#undef CHK
    free_contract(&base); free_contract(&same); free_contract(&added);
    free_contract(&broke); free_contract(&ren);
    return ok;
}

static int selftest(void) {
    int ok = selftest_dcl() & selftest_fpt() & selftest_diff();  /* & : run all regardless */
    if (ok) printf("fesextract selftest: PASS (DC.L-PROC + DC.W-FPT + contract diff)\n");
    else    fprintf(stderr, "fesextract selftest: FAIL\n");
    return ok ? 0 : 1;
}

/* -------------------------------------------------------------------- main -- */
static void usage(void) {
    fprintf(stderr,
        "fesextract — front-end-surface extractor (GS/OS conformance keystone)\n"
        "usage:\n"
        "  fesextract --manifest <m> --src-root <gsos-src> --out <json>\n"
        "             [--toolnames <rel>] [--emit-header <callnames.h>]\n"
        "             [--emit-bin <baseline.bin>] [--baseline <frozen.bin>] [--check]\n"
        "  fesextract --class1 <SCM.src> --src-root <gsos-src> [--toolnames dosnames.aii] [--out <json>]\n"
        "  fesextract --selftest\n"
        "\n"
        "  --class1     extract the GS/OS file-call front-end (SCM.src info_ptr table)\n"
        "  --emit-bin   freeze the current contract to a packed baseline\n"
        "  --baseline   FRONT-DOOR GATE: diff current vs a frozen baseline; a removed/\n"
        "               renamed/impl-changed frozen call exits nonzero (additive OK)\n");
}

int main(int argc, char **argv) {
    const char *manifest = NULL, *src_root = NULL, *out = "-", *header = NULL;
    const char *toolnames = NULL, *binout = NULL, *baseline = NULL, *class1path = NULL;
    int do_check = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--selftest") == 0) return selftest();
        else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) manifest = argv[++i];
        else if (strcmp(argv[i], "--src-root") == 0 && i + 1 < argc) src_root = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out = argv[++i];
        else if (strcmp(argv[i], "--emit-header") == 0 && i + 1 < argc) header = argv[++i];
        else if (strcmp(argv[i], "--toolnames") == 0 && i + 1 < argc) toolnames = argv[++i];
        else if (strcmp(argv[i], "--emit-bin") == 0 && i + 1 < argc) binout = argv[++i];
        else if (strcmp(argv[i], "--baseline") == 0 && i + 1 < argc) baseline = argv[++i];
        else if (strcmp(argv[i], "--class1") == 0 && i + 1 < argc) class1path = argv[++i];
        else if (strcmp(argv[i], "--check") == 0) do_check = 1;
        else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) { usage(); return 0; }
        /* Ledger DOC-03: every tool reports the canonical version and
         * accepts --version / --help, exiting 0. */
        else if (strcmp(argv[i], "--version") == 0) {
            printf("fesextract %s (Project Rosetta Toolchain)\n",
                   FESEXTRACT_VERSION_STRING);
            printf("commit %s\n", ROSETTA_GIT_COMMIT);
            return 0;
        }
        else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(); return 0;
        }
        else { fprintf(stderr, "fesextract: unknown arg '%s'\n", argv[i]); usage(); return 2; }
    }
    /* --class1: the GS/OS file-call front-end leg (separate machinery; no manifest).
     * Point --toolnames at Debugger/dosnames.aii for the public call names. */
    if (class1path) {
        if (!src_root) { usage(); return 2; }
        char scmpath[768];
        snprintf(scmpath, sizeof scmpath, "%s/%s", src_root, class1path);
        fes_namemap_t nm; memset(&nm, 0, sizeof nm);
        if (toolnames) {
            char tnpath[768];
            snprintf(tnpath, sizeof tnpath, "%s/%s", src_root, toolnames);
            if (load_toolnames(tnpath, &nm) != 0)
                fprintf(stderr, "fesextract: warning: cannot load --toolnames %s (class-1 names blank)\n", tnpath);
        }
        int crc = extract_class1(scmpath, &nm, out);
        free(nm.v);
        return crc == 0 ? 0 : 1;
    }

    if (!manifest || !src_root) { usage(); return 2; }

    fes_contract_t ct;
    memset(&ct, 0, sizeof ct);
    int rc = load_manifest(&ct, manifest, src_root);

    /* fill the public NAME column from the in-source authority (relative to
     * --src-root). Absent => names stay symbol-derived (Core-aliases and
     * capitalisation NOT corrected). Applied before --check/emit so the
     * contractHash sees public names. */
    if (rc == 0 && toolnames) {
        char tnpath[768];
        snprintf(tnpath, sizeof tnpath, "%s/%s", src_root, toolnames);
        fes_namemap_t nm; memset(&nm, 0, sizeof nm);
        if (load_toolnames(tnpath, &nm) == 0) {
            int filled = apply_toolnames(&ct, &nm);
            if (do_check) fprintf(stderr, "  names  %d public names applied from %s\n", filled, toolnames);
        } else {
            fprintf(stderr, "fesextract: warning: cannot load --toolnames %s (names from symbols)\n", tnpath);
        }
        free(nm.v);
    }

    /* --check: the conformance primitive — declared==entries+1 for every table,
     * and report deferrals. A back-end rework must not break these invariants. */
    if (do_check) {
        int bad = 0;
        for (int i = 0; i < ct.n; i++) {
            const fes_toolset_t *ts = &ct.ts[i];
            if (ts->deferred)
                fprintf(stderr, "  DEFER  tool %-3d %-14s %s\n", ts->tool, ts->display, ts->defer_reason);
            else if (ts->declared != ts->nfunc + 1) { bad = 1;
                fprintf(stderr, "  BAD    tool %-3d declared %d != entries+1 %d\n",
                        ts->tool, ts->declared, ts->nfunc + 1); }
            else
                fprintf(stderr, "  OK     tool %-3d %-19s %3d funcs  v=%-6s  named %3d%s\n",
                        ts->tool, ts->display, ts->nfunc, ts->version[0] ? ts->version : "?",
                        ts->named, ts->orphan ? "  <-- ORPHAN: recheck conditional/ordinal" : "");
        }
        if (bad) rc = -1;
    }

    if (rc == 0) {
        if (emit_json(&ct, out) != 0) rc = -1;
        if (header && emit_header(&ct, header) != 0) rc = -1;
        if (binout && emit_bin(&ct, binout) != 0) rc = -1;
    }

    /* --baseline: the FRONT-DOOR GATE. Compare the current extraction to a frozen
     * contract.bin; non-additive front-end drift => nonzero exit. */
    if (rc == 0 && baseline) {
        fes_contract_t frozen; memset(&frozen, 0, sizeof frozen);
        uint64_t fh = 0;
        if (load_contract_bin(baseline, &frozen, &fh) != 0) {
            /* load may fail AFTER partially populating frozen (e.g. a truncated
             * contract.bin adds some toolsets, then trips r.bad): free it here
             * too, else those allocations leak on the failure path. */
            rc = -1; free_contract(&frozen);
        } else {
            uint64_t ch = contract_hash(&ct);
            if (ch == fh) {
                fprintf(stderr, "  contract PRESERVED (hash %016llx identical to baseline)\n",
                        (unsigned long long)ch);
            } else {
                fprintf(stderr, "  contract CHANGED (baseline %016llx -> current %016llx)\n",
                        (unsigned long long)fh, (unsigned long long)ch);
                if (diff_contracts(&frozen, &ct) > 0) rc = -1;   /* front-end broken */
            }
            free_contract(&frozen);
        }
    }

    free_contract(&ct);
    return rc == 0 ? 0 : 1;
}
