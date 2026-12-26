/**
 * @file dialect_flags.h
 * @brief I-FLAGSCAFFOLD — the CENTRAL feature-flag registry for the Rosetta
 *        master plan (m0/ROSETTA_MASTER_PLAN.md).
 *
 * This is the ONE place every future master-plan flag declares itself.
 *
 * CORRECTION (2026-08-28 audit, ledger DOC-01/DOC-04): the paragraph below
 * asserts that every flag here is DEFAULT-OFF and INERT. That is no longer
 * true, and the exception is asymmetric in a way that will catch a reader who
 * learns only one rule. TWO flags are declared default_on = true —
 * FLAG_STRICT_EMIT and FLAG_TOOL_EMIT — and they take a different branch of
 * the gate: only the literal "0" disables them. So ROSETTA_STRICT_EMIT=""
 * leaves that flag ON while ROSETTA_LINT="" turns its flag OFF, from the
 * same-looking assignment.  (Ledger LNK-67 removed FLAG_EVAL_EXPR.)
 *
 * There is also no way to turn a default-ON flag off from the command line:
 * dialect_flags_set() can only set true, so there is no --no-<flag> spelling
 * and the environment variable is the only control.
 *
 * Read the paragraph that follows as the original design intent, not as a
 * description of current behaviour:
 *
 * Every flag here is DEFAULT-OFF and INERT: declaring a flag changes NO emitted byte
 * until a downstream feature item (I-EXPR, S-SCOPE, F-BYTEID, C-TOOL, ...)
 * actually *consumes* it. Until then this whole module is read-only scaffolding
 * with respect to the corpus — the golden invariant (the 20 owned boot files +
 * boot golden 8F4CD9894D71D06F + ctest asmiigs|liblink|linkiigs 35/35) holds by
 * construction.
 *
 * GATE IDIOM (mirrors codegen.c:402-403's relax_locals value-gate exactly):
 *   getenv() returns non-NULL for "0" and "" too, so a literal `FLAG=0` would
 *   otherwise ENABLE the feature — the trap that silently ran relax ON. Every
 *   gate here therefore tests VALUE, not mere presence:
 *       const char *v = getenv(env_name);
 *       bool on = v && v[0] && strcmp(v, "0") != 0;
 *   A CLI `--flag` OR a truthy env var turns a flag on; absence / "0" / "" = OFF.
 *
 * SHARED, SINGLE-HEADER: this header is included by both the asmiigs and the
 * linkiigs CLI (separate targets). To avoid cross-target link wiring, ONE
 * translation unit per target defines DIALECT_FLAGS_IMPL before including this
 * header to emit the (static, file-local) implementation. The registry table is
 * identical in both, so a flag added here is visible to both tools at once.
 *
 * REGISTRY (all default-OFF; "consumer item" = where it gets read for real):
 *   --super-interseg   (CLI only, ASM-187)          F-BYTEID    (SUPER compaction)
 *   --wide-reloc       env ROSETTA_WIDE_RELOC       F-BYTEID    ($E2/$E3 escalate)
 * Ledger ASM-190 removed six rows no tool read: --scope2 (S-SCOPE, byte-identical
 * either way), --express-relocs, --express-byte-exact, --honor-org,
 * --assume-tracking and --asm-branch-narrow, with their environment names.
 *   --strict-emit      env ROSETTA_STRICT_EMIT      F-FAILLOUD  (fail-loud ladder)
 *   --ingest-report    env ROSETTA_INGEST_REPORT    E-INGEST    (manifest JSON)
 *   --tool-emit        env ROSETTA_TOOL_EMIT        C-TOOL      (_TOOL self-number)
 *   --dialect-orca     env ROSETTA_DIALECT_ORCA     MASTER (sets the §5 group)
 * §5 collision sub-bindings (asmiigs consumption; DIALECT_THREEWAY §5):
 *   bind-pipe          | (ORCA shift vs MPW/Rosetta OR; explicit evaluator policy)
 *   bind-bang          ! (unimplemented; explicit asmiigs override is rejected)
 *   bind-colon         : (unimplemented; explicit asmiigs override is rejected)
 *
 * Two-tier byte-identity contract (see m0/owned_corpus.ps1 + the
 * `byte_identity_floor` ctest):
 *   TIER-1  flag-OFF re-emit of the owned corpus == boot golden (codified now).
 *   TIER-2  flag-ON re-emit of a FOREIGN fixture == an oracle (stub for the
 *           consumer items F-BYTEID / C-TOOL; documented below, not yet wired).
 */
#ifndef DIALECT_FLAGS_H
#define DIALECT_FLAGS_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Dialect of the §5 collision tokens. MPW = the default Rosetta binding. */
typedef enum {
    DIALECT_MPW = 0,   /* DEFAULT: | = OR, ! = NOT, : = label terminator */
    DIALECT_ORCA = 1   /* | / ! = bit-shift, : = L/T/C attribute select  */
} dialect_t;

/* Tri-state per-collision sub-binding: a source may pin ONE collision token to
 * a specific dialect even while the master flag picks the other (DIALECT_THREEWAY
 * §5 "selectable, not simultaneous"). DEFAULT = inherit the master dialect. */
typedef enum {
    BIND_DEFAULT = 0,  /* follow the master --dialect-orca / MPW default */
    BIND_MPW = 1,
    BIND_ORCA = 2
} bind_t;

/* Stable ids for every registered flag. Add a feature flag = add ONE entry here
 * + ONE row in dialect_flags_table[] + (optionally) a getopt long-opt. */
typedef enum {
    FLAG_SUPER_INTERSEG = 0,   /* ledger LNK-67 removed FLAG_EVAL_EXPR */
    FLAG_WIDE_RELOC,
    FLAG_STRICT_EMIT,
    FLAG_INGEST_REPORT,
    FLAG_TOOL_EMIT,
    FLAG_LINT,                /* --lint: opt-in MLI->GS/OS migration linter   */
    FLAG_DIALECT_ORCA,        /* the master flag */
    FLAG__COUNT
} flag_id_t;

/* The runtime registry state. Zero-initialize => every flag OFF, dialect = MPW,
 * every sub-binding = DEFAULT (== golden by construction). */
typedef struct {
    bool     flag[FLAG__COUNT];  /* indexed by flag_id_t */
    dialect_t dialect;           /* derived from FLAG_DIALECT_ORCA */
    bind_t   bind_pipe;          /* | */
    bind_t   bind_bang;          /* ! */
    bind_t   bind_colon;         /* : */
} dialect_flags_t;

/* One descriptor per registered flag (the single source of truth the registry,
 * the env pre-scan, and any --help dump all read from). */
typedef struct {
    flag_id_t   id;
    const char *long_opt;   /* CLI spelling WITHOUT the leading "--" */
    const char *env_name;   /* environment-variable gate name; NULL = CLI only */
    const char *consumer;   /* master-plan item that consumes it ("-" = inert) */
    const char *help;       /* one-line description */
    bool        default_on; /* downstream-readiness DEFAULT: true => ON unless the
                             * env value is the literal "0" (Brad-approved flips;
                             * each proven byte-neutral on the owned corpus). */
} dialect_flag_desc_t;

/* The registry table (defined in the IMPL block; FLAG__COUNT rows). */
extern const dialect_flag_desc_t dialect_flags_table[FLAG__COUNT];

/* ---- API (impl below, or in the per-target IMPL TU) ---------------------- */

/* Reset all flags OFF / dialect MPW / binds DEFAULT (the golden baseline). */
void dialect_flags_init(dialect_flags_t *f);

/* Apply the environment-variable gates (value-gate idiom) over the whole table.
 * Inert: only sets bits; reads nothing else. Call once at startup AFTER init so
 * a `--flag` CLI override below can still force a flag on regardless of env. */
void dialect_flags_apply_env(dialect_flags_t *f);

/* Set a flag by long-opt spelling (CLI path). Returns true if the name matched
 * a registered flag (also handles --dialect-orca -> dialect + master group and
 * the bind-pipe/bind-bang/bind-colon sub-bindings). `value` is the optarg for
 * the bind-* sub-bindings ("orca"/"mpw"); NULL for plain boolean flags. */
bool dialect_flags_set(dialect_flags_t *f, const char *long_opt, const char *value);

/* The value-gate primitive itself (exposed so existing sites like the relax
 * env read can migrate onto the ONE idiom). Returns OFF for NULL/""/"0". */
bool dialect_flag_env_on(const char *env_name);

#ifdef __cplusplus
}
#endif

/*===========================================================================
 * Implementation (single-header). Define DIALECT_FLAGS_IMPL in exactly ONE
 * translation unit per linked target before including this header.
 *===========================================================================*/
#ifdef DIALECT_FLAGS_IMPL
#include <stdlib.h>
#include <string.h>

const dialect_flag_desc_t dialect_flags_table[FLAG__COUNT] = {
    /* id                        long_opt              env_name                       consumer       help                                                                  default_on */
    /* Ledger LNK-67: the eval-expr row is gone.  OMF $EB/$F3 EXPR/LEXPR records
     * are always evaluated.  ROSETTA_EVAL_EXPR=0, which left placeholder zeros,
     * is no longer read, and --eval-expr, which changed nothing, is refused. */
    /* Ledger ASM-187: an output-format choice the caller makes on the command
     * line; the ROSETTA_SUPER_INTERSEG alias, ambient state nothing recorded,
     * is gone. */
    { FLAG_SUPER_INTERSEG,     "super-interseg",     NULL,                         "F-BYTEID",   "SUPER ($F7) interseg compaction on output",                          false },
    /* Ledger ASM-61: default ON.  OFF silently TRUNCATED any offset that did
     * not fit the compact record -- a `dc.l Proc-1` with Proc at segment
     * offset 0 (seg_offset $FFFFFFFF, live in Apple's toolbox call tables
     * once ASM-60 relocated them) was written as cINTERSEG segoff $FFFF and
     * linked 64K high.  asmiigs, the only consumer, has ignored this row since
     * ASM-184: the wide escalation is unconditional there. */
    { FLAG_WIDE_RELOC,         "wide-reloc",         "ROSETTA_WIDE_RELOC",         "F-BYTEID",   "$E2/$E3 wide-reloc escalation (>64K / seg>255)",                     true  },
    { FLAG_STRICT_EMIT,        "strict-emit",        "ROSETTA_STRICT_EMIT",        "F-FAILLOUD", "fail-loud over silent-lossy emit paths (corpus byte-dead)",           true  },
    { FLAG_INGEST_REPORT,      "ingest-report",      "ROSETTA_INGEST_REPORT",      "E-INGEST",   "per-file dialect-ingest manifest (JSON); env names the PATH, not 1/0", false },
    { FLAG_TOOL_EMIT,          "tool-emit",          "ROSETTA_TOOL_EMIT",          "C-TOOL",     "_TOOL self-numbering typed toolbox-call emit",                       true  },
    { FLAG_LINT,               "lint",               "ROSETTA_LINT",               "L-LONGTAIL", "opt-in MLI->GS/OS migration lint (flag FST-bypassing block I/O)",     false },
    { FLAG_DIALECT_ORCA,       "dialect-orca",       "ROSETTA_DIALECT_ORCA",       "MASTER",     "master: select the ORCA binding for the §5 collision tokens",        false },
};

bool dialect_flag_env_on(const char *env_name) {
    /* The value-gate idiom (mirror codegen.c:402-403): non-NULL && [0] && !="0". */
    const char *v = getenv(env_name);
    return v && v[0] && strcmp(v, "0") != 0;
}

void dialect_flags_init(dialect_flags_t *f) {
    if (!f) return;
    memset(f, 0, sizeof(*f));   /* all flags OFF, dialect MPW, binds DEFAULT */
    f->dialect = DIALECT_MPW;
    /* downstream-readiness DEFAULTS: the Brad-approved flips start ON. Each is
     * byte-neutral on the owned corpus (boot golden 8F4CD9894D71D06F held), so
     * the byte-identity floor is unaffected; env "FLAG=0" still forces OFF. */
    for (int i = 0; i < FLAG__COUNT; i++) {
        if (dialect_flags_table[i].default_on) {
            f->flag[dialect_flags_table[i].id] = true;
        }
    }
}

void dialect_flags_apply_env(dialect_flags_t *f) {
    if (!f) return;
    for (int i = 0; i < FLAG__COUNT; i++) {
        const char *env = dialect_flags_table[i].env_name;
        if (!env) continue;                 /* CLI-only row (ASM-187) */
        const char *v   = getenv(env);
        if (dialect_flags_table[i].default_on) {
            /* default-ON: ON unless the value is the literal "0" (explicit OFF).
             * Absent / "" / any other value keeps the ON default. */
            if (v && strcmp(v, "0") == 0) {
                f->flag[dialect_flags_table[i].id] = false;
            }
        } else if (dialect_flag_env_on(env)) {
            f->flag[dialect_flags_table[i].id] = true;
        }
    }
    if (f->flag[FLAG_DIALECT_ORCA]) {
        f->dialect = DIALECT_ORCA;
    }
}

static bind_t dialect_parse_bind(const char *value) {
    if (value && (value[0] == 'o' || value[0] == 'O') &&
        (value[1] == 'r' || value[1] == 'R') &&
        (value[2] == 'c' || value[2] == 'C') &&
        (value[3] == 'a' || value[3] == 'A') && value[4] == '\0') return BIND_ORCA;
    if (value && (value[0] == 'm' || value[0] == 'M') &&
        (value[1] == 'p' || value[1] == 'P') &&
        (value[2] == 'w' || value[2] == 'W') && value[3] == '\0') return BIND_MPW;
    return BIND_DEFAULT;
}

bool dialect_flags_set(dialect_flags_t *f, const char *long_opt, const char *value) {
    if (!f || !long_opt) return false;
    /* §5 collision sub-bindings: --bind-pipe/--bind-bang/--bind-colon =orca|mpw.
     * Values must be exact. asmiigs consumes pipe through its scoped evaluator
     * policy and rejects the unimplemented bang/colon overrides. */
    if (strcmp(long_opt, "bind-pipe") == 0) {
        bind_t binding = dialect_parse_bind(value);
        if (binding == BIND_DEFAULT) return false;
        f->bind_pipe = binding;
        return true;
    }
    if (strcmp(long_opt, "bind-bang") == 0) {
        bind_t binding = dialect_parse_bind(value);
        if (binding == BIND_DEFAULT) return false;
        f->bind_bang = binding;
        return true;
    }
    if (strcmp(long_opt, "bind-colon") == 0) {
        bind_t binding = dialect_parse_bind(value);
        if (binding == BIND_DEFAULT) return false;
        f->bind_colon = binding;
        return true;
    }
    for (int i = 0; i < FLAG__COUNT; i++) {
        if (strcmp(long_opt, dialect_flags_table[i].long_opt) == 0) {
            f->flag[dialect_flags_table[i].id] = true;
            if (dialect_flags_table[i].id == FLAG_DIALECT_ORCA) {
                f->dialect = DIALECT_ORCA;   /* master sets the §5 group */
            }
            return true;
        }
    }
    return false;
}

#endif /* DIALECT_FLAGS_IMPL */
#endif /* DIALECT_FLAGS_H */
