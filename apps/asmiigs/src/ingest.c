/**
 * @file ingest.c
 * @brief E-INGEST implementation — per-quirk toggle table + read-only dialect
 *        auto-detect pre-pass + the --ingest-report manifest.
 *
 * See ingest.h for the contract. EVERYTHING here is read-only with respect to
 * emitted bytes: the marker scan never advances the assembler read position
 * (it opens the file independently and closes it), the resolver defaults to MPW
 * unless the evidence is DECISIVE and collision-free, and the manifest is pure
 * diagnostics. The 20 owned boot files all score MPW => the verbatim emit path
 * => boot golden 8F4CD9894D71D06F unchanged by construction.
 */
#include "ingest.h"

#include "rosetta_version.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef _MSC_VER
#define strncasecmp _strnicmp
#define strcasecmp  _stricmp
#else
#include <strings.h>
#endif

/*===========================================================================
 * (1) Per-quirk toggle table (cc65 feature.c model)
 *===========================================================================*/

const ingest_quirk_desc_t ingest_quirk_table[QUIRK__COUNT] = {
    /* id                        name                 mpw   orca */
    { QUIRK_PIPE_IS_SHIFT,      "pipe_is_shift",      false, true },
    { QUIRK_BANG_IS_SHIFT,      "bang_is_shift",      false, true },
    { QUIRK_COLON_ATTR_SELECT,  "colon_attr_select",  false, true },
    { QUIRK_DOTTED_LOGICAL_OPS, "dotted_logical_ops", false, true },
    { QUIRK_GEU_AUTO_EXPORT,    "geu_auto_export",    false, true },
};

ingest_quirk_t ingest_quirk_find(const char *name) {
    if (!name) return QUIRK_UNKNOWN;
    for (int i = 0; i < QUIRK__COUNT; i++) {
        if (strcasecmp(name, ingest_quirk_table[i].name) == 0) {
            return ingest_quirk_table[i].id;
        }
    }
    return QUIRK_UNKNOWN;   /* FindFeature fail-loud sentinel */
}

void ingest_quirks_init_mpw(ingest_quirks_t *q) {
    if (!q) return;
    for (int i = 0; i < QUIRK__COUNT; i++) {
        q->on[i] = ingest_quirk_table[i].mpw_default;
    }
}

void ingest_quirks_set_dialect(ingest_quirks_t *q, bool orca) {
    if (!q) return;
    for (int i = 0; i < QUIRK__COUNT; i++) {
        q->on[i] = orca ? ingest_quirk_table[i].orca_value
                        : ingest_quirk_table[i].mpw_default;
    }
}

bool ingest_quirk_set(ingest_quirks_t *q, const char *name, bool value,
                      bool *err_unknown) {
    if (err_unknown) *err_unknown = false;
    if (!q) return false;
    ingest_quirk_t id = ingest_quirk_find(name);
    if (id == QUIRK_UNKNOWN) {
        if (err_unknown) *err_unknown = true;  /* caller FAILS LOUD */
        return false;
    }
    q->on[id] = value;
    return true;
}

/*===========================================================================
 * (2) Read-only weighted marker scan
 *===========================================================================*/

/* A marker is a token that, found at a line's mnemonic position, weighs toward
 * one dialect. Weights: STRONG=3 (near-unique to a dialect), WEAK=1 (suggestive
 * but shared). The decisive threshold (below) demands a STRONG-class margin so
 * a single shared token never flips a binding. */
#define W_STRONG 3
#define W_WEAK   1

typedef struct { const char *kw; int weight; } marker_t;

/* ORCA markers (DIALECT_THREEWAY §1):
 *   KEEP / GEQU / START / DATA  = ORCA segment+global vocabulary
 *   AIF / AGO                   = ORCA open-code conditional macro flow
 *   &SYSCNT / &-prefixed labels = ORCA macro-variable substitution
 *   dotted logical ops          = ORCA boolean operators */
static const marker_t k_orca_markers[] = {
    { "keep",  W_STRONG },
    { "gequ",  W_STRONG },
    { "start", W_WEAK   },   /* START is also a label name in places -> WEAK */
    { "data",  W_WEAK   },
    { "aif",   W_STRONG },
    { "ago",   W_STRONG },
    { NULL, 0 }
};

/* MPW markers:
 *   temporg                = MPW-only PROC operand (very strong)
 *   IF / ELSEIF            = MPW conditional vocabulary
 *   ENTRY / EXPORT         = MPW global vocabulary
 *   MCOPY                  = MPW macro-file include
 *   case                   = MPW case directive */
static const marker_t k_mpw_markers[] = {
    { "temporg", W_STRONG },
    { "elseif",  W_STRONG },
    { "entry",   W_WEAK   },
    { "export",  W_WEAK   },
    { "mcopy",   W_STRONG },
    { NULL, 0 }
};

/* Extract the first whitespace-delimited token starting at *p into buf.
 * Returns the position just past the token. */
static const char *first_token(const char *p, char *buf, size_t bufsz) {
    size_t n = 0;
    while (*p == ' ' || *p == '\t') p++;
    while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' &&
           n + 1 < bufsz) {
        buf[n++] = *p++;
    }
    buf[n] = '\0';
    return p;
}

/* Does a marker keyword appear as the mnemonic (2nd token) or the directive
 * (1st token in a label-less line)? We test both positions so `label ENTRY x`
 * and `       temporg ...` both register. Case-insensitive. */
static int marker_weight(const marker_t *table, const char *tok) {
    if (!tok || !tok[0]) return 0;
    for (int i = 0; table[i].kw; i++) {
        if (strcasecmp(tok, table[i].kw) == 0) return table[i].weight;
    }
    return 0;
}

bool ingest_scan_file(const char *path, ingest_scan_t *out) {
    if (out) memset(out, 0, sizeof(*out));
    if (!path || !out) return false;

    FILE *fp = fopen(path, "rb");
    if (!fp) return false;   /* leave the normal filestack open-error in charge */

    char line[1024];
    size_t pos = 0;
    int ch;
    bool seen_orca[16] = { false }, seen_mpw[16] = { false };

    for (;;) {
        ch = fgetc(fp);
        bool eol = (ch == '\n' || ch == '\r' || ch == EOF);
        if (!eol) {
            if (pos + 1 < sizeof(line)) line[pos++] = (char)ch;
            continue;
        }
        /* CRLF: swallow the paired LF after CR. */
        if (ch == '\r') {
            int nx = fgetc(fp);
            if (nx != '\n' && nx != EOF) ungetc(nx, fp);
        }
        line[pos] = '\0';

        /* --- scan one logical line --- */
        const char *p = line;
        /* Skip a full-line comment (`*` in col 1, or `;`). */
        while (*p == ' ' || *p == '\t') p++;
        if (*p != '*' && *p != ';' && *p != '\0') {
            char t1[64], t2[64];
            const char *after1 = first_token(line, t1, sizeof(t1));
            (void)first_token(after1, t2, sizeof(t2));

            /* The dialect keyword may be token 1 (label-less) or token 2
             * (after a label). Weigh whichever position matches a marker. */
            for (int which = 0; which < 2; which++) {
                const char *tok = (which == 0) ? t1 : t2;
                int w;
                if ((w = marker_weight(k_orca_markers, tok)) > 0) {
                    out->orca_score += w;
                    int idx = w; (void)idx;
                    for (int i = 0; k_orca_markers[i].kw; i++) {
                        if (strcasecmp(tok, k_orca_markers[i].kw) == 0 &&
                            i < 16 && !seen_orca[i]) {
                            seen_orca[i] = true; out->orca_hits++;
                        }
                    }
                }
                if ((w = marker_weight(k_mpw_markers, tok)) > 0) {
                    out->mpw_score += w;
                    for (int i = 0; k_mpw_markers[i].kw; i++) {
                        if (strcasecmp(tok, k_mpw_markers[i].kw) == 0 &&
                            i < 16 && !seen_mpw[i]) {
                            seen_mpw[i] = true; out->mpw_hits++;
                        }
                    }
                }
            }

            /* &SYSCNT / &-prefixed macro vars: an ORCA macro-substitution
             * marker found anywhere the line begins with `&`. */
            if (line[0] == '&') {
                out->orca_score += W_STRONG;
            }

            /* Collision-token census: a bare `|`/`!` used as an operator, or a
             * trailing `:` attribute selector, are tokens whose MEANING differs
             * between dialects. Count them so the resolver can arm FAIL-LOUD
             * rather than silently pick a binding. We only look in the operand
             * region (after token 2) and ignore quotes/comments. */
            {
                int in_q = 0; char qc = 0;
                for (const char *c = after1; *c; c++) {
                    if (in_q) { if (*c == qc) in_q = 0; continue; }
                    if (*c == '\'' || *c == '"') { in_q = 1; qc = *c; continue; }
                    if (*c == ';') break;  /* inline comment */
                    if (*c == '|' || *c == '!') out->collision_tokens++;
                }
            }
        }

        if (ch == EOF) break;
        pos = 0;
    }

    fclose(fp);
    return true;
}

/*===========================================================================
 * Resolver
 *===========================================================================*/

/* Decisive = a STRONG-class net margin (>= W_STRONG) toward one dialect AND at
 * least one distinct marker hit on the winning side. */
#define DECISIVE_MARGIN W_STRONG

ingest_resolve_t ingest_resolve(const ingest_scan_t *scan, bool force_orca,
                                bool *out_orca) {
    if (out_orca) *out_orca = false;
    if (!scan) return INGEST_RESOLVE_MPW_DEFAULT;

    if (force_orca) {                 /* --dialect-orca master pins ORCA */
        if (out_orca) *out_orca = true;
        return INGEST_RESOLVE_AUTO_ORCA;
    }

    int net_orca = scan->orca_score - scan->mpw_score;

    if (net_orca >= DECISIVE_MARGIN && scan->orca_hits > 0) {
        /* Decisive ORCA. AUTO-commit ONLY if no collision token would flip the
         * meaning under the other binding; otherwise stay MPW + arm FAIL-LOUD. */
        if (scan->collision_tokens > 0) {
            if (out_orca) *out_orca = false;  /* stay MPW; tokens fail loud */
            return INGEST_RESOLVE_COLLISION;
        }
        if (out_orca) *out_orca = true;
        return INGEST_RESOLVE_AUTO_ORCA;
    }
    if (-net_orca >= DECISIVE_MARGIN && scan->mpw_hits > 0) {
        if (out_orca) *out_orca = false;
        return INGEST_RESOLVE_AUTO_MPW;
    }
    /* Indecisive -> MPW default (the byte-identity-preserving path). */
    if (out_orca) *out_orca = false;
    return INGEST_RESOLVE_MPW_DEFAULT;
}

/*===========================================================================
 * (3) Manifest accumulator + JSON writer
 *===========================================================================*/

void ingest_manifest_init(ingest_manifest_t *m) {
    if (!m) return;
    memset(m, 0, sizeof(*m));
}

void ingest_manifest_record(ingest_manifest_t *m, const char *path,
                            const ingest_scan_t *scan) {
    if (!m || !m->active || !path || !scan) return;
    if (m->count >= INGEST_MAX_FILES) return;

    ingest_file_record_t *r = &m->rec[m->count++];
    memset(r, 0, sizeof(*r));
    strncpy(r->file, path, sizeof(r->file) - 1);
    r->scan = *scan;

    bool orca = false;
    r->resolve = ingest_resolve(scan, m->force_orca, &orca);
    r->dialect_orca = orca;

    /* Seed the disposition histogram: a resolved file ACCEPTs-AND-EMITs on its
     * binding; an armed collision is a FAIL-LOUD disposition. */
    if (r->resolve == INGEST_RESOLVE_COLLISION) {
        r->disp[INGEST_DISP_FAIL_LOUD]++;
    } else {
        r->disp[INGEST_DISP_ACCEPT_AND_EMIT]++;
    }
}

void ingest_manifest_bump(ingest_manifest_t *m, ingest_disp_t disp) {
    if (!m || !m->active || m->count <= 0) return;
    if (disp < 0 || disp >= INGEST_DISP__COUNT) return;
    m->rec[m->count - 1].disp[disp]++;
}

const char *ingest_resolve_name(ingest_resolve_t r) {
    switch (r) {
        case INGEST_RESOLVE_MPW_DEFAULT: return "MPW-DEFAULT";
        case INGEST_RESOLVE_AUTO_MPW:    return "AUTO-MPW";
        case INGEST_RESOLVE_AUTO_ORCA:   return "AUTO-ORCA";
        case INGEST_RESOLVE_COLLISION:   return "COLLISION-MPW-FAILLOUD";
    }
    return "?";
}

const char *ingest_disp_name(ingest_disp_t d) {
    switch (d) {
        case INGEST_DISP_ACCEPT_AND_EMIT:   return "ACCEPT-AND-EMIT";
        case INGEST_DISP_KNOWN_NOOP:        return "KNOWN-NOOP";
        case INGEST_DISP_DIALECT_RECONCILE: return "DIALECT-RECONCILE";
        case INGEST_DISP_FAIL_LOUD:         return "FAIL-LOUD";
        case INGEST_DISP__COUNT:            break;
    }
    return "?";
}

/* JSON-escape a path (backslashes + quotes) into buf. */
static void json_escape(const char *s, char *buf, size_t bufsz) {
    size_t n = 0;
    for (; s && *s && n + 2 < bufsz; s++) {
        if (*s == '\\' || *s == '"') { buf[n++] = '\\'; }
        buf[n++] = *s;
    }
    buf[n] = '\0';
}

/* ---------------------------------------------------------------------------
 * Ledger INT-01: record the TOOL's dialect, not just the source's.
 *
 * The manifest already recorded, per input file, which dialect the SOURCE was
 * detected as.  It recorded nothing about the assembler that read it -- and at
 * least two environment variables provably change emitted bytes on real
 * GS/OS source (ROSETTA_MPW_RECORDS, ROSETTA_ATLOCAL_RELOC),
 * with roughly forty more that can.  So two builds of identical source under
 * different ambient state produced different objects and nothing in either
 * artefact distinguished them.
 *
 * That is not hypothetical: byte_diff_serial is a ratchet and
 * byte_diff_ad35driver compares against a golden this toolchain produced, so
 * both would absorb a dialect change as though it were a code change.
 *
 * A 64-bit FNV-1a digest is enough for "did this input change?", which is the
 * question a build record has to answer.  It is deliberately NOT called a
 * checksum: it is not collision-resistant and nothing security-bearing may
 * depend on it.
 * ------------------------------------------------------------------------- */
static unsigned long long ingest_digest_file(const char *path, long *out_size)
{
    FILE *fp = fopen(path, "rb");
    if (out_size) *out_size = -1;
    if (!fp) return 0ULL;
    unsigned long long h = 14695981039346656037ULL;   /* FNV-1a 64 basis */
    long n = 0;
    int c;
    while ((c = fgetc(fp)) != EOF) {
        h ^= (unsigned char)c;
        h *= 1099511628211ULL;                        /* FNV-1a 64 prime */
        n++;
    }
    fclose(fp);
    if (out_size) *out_size = n;
    return h;
}

int ingest_manifest_write_json(const ingest_manifest_t *m, const char *path) {
    if (!m || !path) return 1;
    FILE *fp = fopen(path, "wb");
    if (!fp) return 1;

    fprintf(fp, "{\n");
    fprintf(fp, "  \"schema\": \"rosetta-ingest-manifest-v2\",\n");
    fprintf(fp, "  \"tool\": \"asmiigs\",\n");
    fprintf(fp, "  \"tool_version\": \"%s\",\n", ASMIIGS_VERSION_STRING);
    fprintf(fp, "  \"item\": \"E-INGEST\",\n");
    fprintf(fp, "  \"force_orca\": %s,\n", m->force_orca ? "true" : "false");

    /* INT-01: the tool's own dialect, rendered by the tool (see ingest.h). */
    if (m->dialect_json[0]) {
        fputs(m->dialect_json, fp);
    } else {
        fprintf(fp, "  \"toolchain_dialect\": null,\n");
    }
    fprintf(fp, "  \"file_count\": %d,\n", m->count);
    fprintf(fp, "  \"files\": [\n");
    for (int i = 0; i < m->count; i++) {
        const ingest_file_record_t *r = &m->rec[i];
        char esc[600];
        json_escape(r->file, esc, sizeof(esc));
        fprintf(fp, "    {\n");
        {
            long fsize = -1;
            unsigned long long dg = ingest_digest_file(r->file, &fsize);
            fprintf(fp, "      \"file\": \"%s\",\n", esc);
            fprintf(fp, "      \"bytes\": %ld,\n", fsize);
            fprintf(fp, "      \"fnv1a64\": \"%016llX\",\n", dg);
        }
        fprintf(fp, "      \"dialect\": \"%s\",\n", r->dialect_orca ? "ORCA" : "MPW");
        /* ASM-178: the per-file expression dialect vote (ingest_expr_dialect_file).  "undecided" files inherit the
         * dialect of the file that included them at assembly time; the main input defaults to MPW. */
        {
            int ed = ingest_expr_dialect_file(r->file);
            fprintf(fp, "      \"expr_dialect\": \"%s\",\n", ed > 0 ? "ORCA" : ed == 0 ? "MPW" : "undecided");
        }
        fprintf(fp, "      \"resolved\": \"%s\",\n", ingest_resolve_name(r->resolve));
        fprintf(fp, "      \"evidence\": { \"orca_score\": %d, \"mpw_score\": %d, "
                    "\"orca_hits\": %d, \"mpw_hits\": %d, \"collision_tokens\": %d },\n",
                r->scan.orca_score, r->scan.mpw_score, r->scan.orca_hits,
                r->scan.mpw_hits, r->scan.collision_tokens);
        fprintf(fp, "      \"dispositions\": {");
        for (int d = 0; d < INGEST_DISP__COUNT; d++) {
            fprintf(fp, "%s \"%s\": %d", d ? "," : "",
                    ingest_disp_name((ingest_disp_t)d), r->disp[d]);
        }
        fprintf(fp, " }\n");
        fprintf(fp, "    }%s\n", (i + 1 < m->count) ? "," : "");
    }
    fprintf(fp, "  ]\n");
    fprintf(fp, "}\n");
    fclose(fp);
    return 0;
}

/*===========================================================================
 * Ledger ASM-178: per-file expression dialect (see ingest.h)
 *===========================================================================*/
static int dialect_word(const char *tok, const char *const *list) {
    for (int i = 0; list[i]; i++) if (strcasecmp(tok, list[i]) == 0) return 1;
    return 0;
}

int ingest_expr_dialect_file(const char *path) {
    static const char *const orca_only[] = { "keep", "mcopy", "copy", "append", "gequ", "aif", "ago", "amid",
        "asearch", "ainput", "start", "privdata", "private", "using", "objcase", "absaddr", NULL };
    static const char *const mpw_only[] = { "proc", "endp", "func", "endf", "record", "endr", "endm", "include",
        "import", "export", "temporg", "elseif", "endif", "goto", "with", "endwith",
        "dc.b", "dc.w", "dc.l", "ds.b", "ds.w", "ds.l", "dcb.b", "dcb.w", "dcb.l", NULL };
    if (!path) return -1;
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    long orca = 0, mpw = 0;
    char line[1024];
    size_t pos = 0;
    int ch;
    for (;;) {
        ch = fgetc(fp);
        bool eol = (ch == '\n' || ch == '\r' || ch == EOF);
        if (!eol) { if (pos + 1 < sizeof(line)) line[pos++] = (char)ch; continue; }
        line[pos] = '\0';
        pos = 0;
        const char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p && *p != '*' && *p != ';' && *p != '!') {
            char op[64], arg[64];
            const char *q = line;
            if (line[0] != ' ' && line[0] != '\t') {           /* skip the label field */
                while (*q && *q != ' ' && *q != '\t') q++;
            }
            q = first_token(q, op, sizeof(op));
            (void)first_token(q, arg, sizeof(arg));
            if (op[0]) {
                if (dialect_word(op, orca_only)) orca++;
                else if (dialect_word(op, mpw_only)) mpw++;
                else if (strcasecmp(op, "dc") == 0) {
                    /* ORCA's typed constant: [count] type-letter [length] quote, e.g. I2'..', 4i1'..', C'..' */
                    const char *a = arg;
                    while (*a >= '0' && *a <= '9') a++;
                    if (*a && strchr("IiAaCcHhBbEeFfDdRrSs", *a)) {
                        a++;
                        while (*a >= '0' && *a <= '9') a++;
                        if (*a == '\'') orca++;
                    }
                }
            }
        }
        if (ch == EOF) break;
    }
    fclose(fp);
    if (orca > 0 && mpw * 4 <= orca) return 1;
    if (mpw > 0 && orca * 4 <= mpw) return 0;
    return -1;
}
