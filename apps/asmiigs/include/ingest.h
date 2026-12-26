/**
 * @file ingest.h
 * @brief E-INGEST — read-only dialect auto-detect pre-pass + per-quirk toggle
 *        table + per-file ingest manifest (`--ingest-report`).
 *
 * Master-plan item E-INGEST (m0/ROSETTA_MASTER_PLAN.md). Modeled on cc65's
 * feature.c / FindFeature (method A5): a FLAT per-quirk toggle table (NOT a
 * monolithic dialect mode) settable individually, where an unknown key
 * FAILS LOUD (FEAT_UNKNOWN). The quirk vocabulary is the ORCA-vs-MPW knob set
 * (pipe_is_shift, bang_is_shift, colon_attr_select, dotted_logical_ops,
 * geu_auto_export) — the §5 collision sub-bindings from I-FLAGSCAFFOLD
 * expressed as discrete booleans.
 *
 * READ-ONLY by construction: the pre-pass only scans markers and accumulates a
 * disposition manifest. It commits a dialect binding ONLY when the scan is
 * DECISIVE *and* no collision token would flip the result; otherwise it stays
 * at the MPW default and arms the collision tokens to FAIL-LOUD. NOTHING here
 * changes an emitted byte: all 20 owned boot files score MPW => the verbatim
 * current emit path => golden 8F4CD9894D71D06F by construction.
 */
#ifndef ASMIIGS_INGEST_H
#define ASMIIGS_INGEST_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * (1) Per-quirk toggle table (cc65 feature.c model)
 *===========================================================================*/

/* Stable id per dialect quirk. FEAT_UNKNOWN is the FindFeature fail-loud
 * sentinel (cc65 returns FEAT_UNKNOWN for an unrecognized key). */
typedef enum {
    QUIRK_PIPE_IS_SHIFT = 0,     /* `|`  ORCA bit-shift   vs MPW/Rosetta OR     */
    QUIRK_BANG_IS_SHIFT,         /* `!`  ORCA bit-shift   vs MPW/Rosetta NOT    */
    QUIRK_COLON_ATTR_SELECT,     /* `:`  ORCA L/T/C attr-select vs label term   */
    QUIRK_DOTTED_LOGICAL_OPS,    /* `.AND./.OR./.EOR./.NOT.` boolean ops        */
    QUIRK_GEU_AUTO_EXPORT,       /* GEQU auto-exports the symbol (ORCA)         */
    QUIRK__COUNT,
    QUIRK_UNKNOWN = -1           /* FindFeature fail-loud sentinel              */
} ingest_quirk_t;

/* One flat row per quirk (the single source of truth). */
typedef struct {
    ingest_quirk_t id;
    const char    *name;         /* lookup key (the .feature-style spelling)    */
    bool           mpw_default;  /* the MPW (== Rosetta default) value           */
    bool           orca_value;   /* the value an ORCA binding selects            */
} ingest_quirk_desc_t;

/* The quirk table (QUIRK__COUNT rows). */
extern const ingest_quirk_desc_t ingest_quirk_table[QUIRK__COUNT];

/* FindFeature: map a key to its quirk id, or QUIRK_UNKNOWN (caller FAILS LOUD
 * on QUIRK_UNKNOWN — there is no silent "ignore the typo"). */
ingest_quirk_t ingest_quirk_find(const char *name);

/* The live per-quirk boolean state (default = every MPW value). */
typedef struct {
    bool on[QUIRK__COUNT];       /* indexed by ingest_quirk_t                    */
} ingest_quirks_t;

/* Reset all quirks to their MPW default (the golden baseline). */
void ingest_quirks_init_mpw(ingest_quirks_t *q);

/* Snap the whole quirk block to a dialect (false = MPW, true = ORCA values). */
void ingest_quirks_set_dialect(ingest_quirks_t *q, bool orca);

/* Set ONE quirk by name. Returns true on success; false (and sets *err_unknown)
 * if the key is unknown => the CALLER fails loud. */
bool ingest_quirk_set(ingest_quirks_t *q, const char *name, bool value,
                      bool *err_unknown);

/*===========================================================================
 * (2) Auto-detect pre-pass (read-only weighted marker scan)
 *===========================================================================*/

/* How a file's dialect was decided. */
typedef enum {
    INGEST_RESOLVE_MPW_DEFAULT = 0, /* no decisive evidence -> MPW default       */
    INGEST_RESOLVE_AUTO_MPW,        /* decisive MPW markers                       */
    INGEST_RESOLVE_AUTO_ORCA,       /* decisive ORCA markers, no collision flip   */
    INGEST_RESOLVE_COLLISION        /* decisive ORCA BUT a collision token armed  */
} ingest_resolve_t;

/* Per-file disposition histogram (G3 of the ING contract). */
typedef enum {
    INGEST_DISP_ACCEPT_AND_EMIT = 0, /* bytes emitted on the resolved dialect     */
    INGEST_DISP_KNOWN_NOOP,          /* a recognized no-op directive              */
    INGEST_DISP_DIALECT_RECONCILE,   /* a token reconciled across dialects        */
    INGEST_DISP_FAIL_LOUD,           /* armed collision / unknown -> fail loud    */
    INGEST_DISP__COUNT
} ingest_disp_t;

/* Marker tallies from a single read-only file scan. */
typedef struct {
    int orca_score;             /* weighted ORCA-marker evidence                  */
    int mpw_score;              /* weighted MPW-marker evidence                    */
    int collision_tokens;       /* count of ambiguous `|`/`!`/`:` collision sites */
    int orca_hits;              /* distinct ORCA markers seen                     */
    int mpw_hits;               /* distinct MPW markers seen                      */
} ingest_scan_t;

/* The per-file manifest record. */
typedef struct {
    char             file[260];
    ingest_resolve_t resolve;
    bool             dialect_orca;          /* the resolved binding                */
    ingest_scan_t    scan;                  /* marker evidence                     */
    int              disp[INGEST_DISP__COUNT]; /* disposition histogram            */
} ingest_file_record_t;

/* The whole-run manifest accumulator (one record per pushed file). */
#define INGEST_MAX_FILES 256
typedef struct {
    bool                 active;            /* --ingest-report given?              */
    bool                 force_orca;        /* --dialect-orca master override      */
    ingest_file_record_t rec[INGEST_MAX_FILES];
    int                  count;
    /* Ledger INT-01: the TOOL's dialect, rendered by the tool.
     *
     * This is a pre-formatted JSON fragment rather than a pointer to the
     * dialect_flags registry, and deliberately so: `dialect_flags_table` is
     * defined only in the translation unit that sets DIALECT_FLAGS_IMPL (the
     * tool's main.c), so a library TU that referenced it would break every
     * test target that links this file without a main -- which is exactly what
     * happened, and is the same trap `linker.c` documents at its
     * linker_eval_expr_enabled().  The registry belongs to the tool; the
     * manifest just carries what it was told. */
    char                 dialect_json[8192];
} ingest_manifest_t;

/* Initialize the manifest accumulator. */
void ingest_manifest_init(ingest_manifest_t *m);

/* Read-only marker scan of a file BY PATH (used at filestack push). Fills *out;
 * returns false only if the file cannot be opened (caller leaves the existing
 * filestack error path in charge). The file is closed before return — this is a
 * pure pre-scan that never advances the assembler's read position. */
bool ingest_scan_file(const char *path, ingest_scan_t *out);

/* Resolve a dialect binding from a scan per the E-INGEST rule: AUTO-commit ORCA
 * only if decisive AND no collision token would flip; else MPW-default with
 * collision tokens armed FAIL-LOUD. `force_orca` (the --dialect-orca master)
 * pins ORCA regardless. Returns the resolve mode; writes the chosen dialect to
 * *out_orca and (if armed) the quirk block stays MPW so the collision tokens
 * fail loud rather than silently flip. */
ingest_resolve_t ingest_resolve(const ingest_scan_t *scan, bool force_orca,
                                bool *out_orca);

/* Push one file record onto the manifest (called per pushed COPY/INCLUDE file).
 * No-op when the manifest is inactive (so the common path costs only the scan,
 * which the pre-pass already did). Applies the resolution + seeds the
 * disposition histogram (ACCEPT-AND-EMIT for the resolved path; FAIL-LOUD if a
 * collision was armed). */
void ingest_manifest_record(ingest_manifest_t *m, const char *path,
                            const ingest_scan_t *scan);

/* Bump a disposition counter on the most-recent file record (threaded from the
 * directive/emit sites). Safe no-op when inactive or empty. */
void ingest_manifest_bump(ingest_manifest_t *m, ingest_disp_t disp);

/* Ledger ASM-178: the EXPRESSION dialect of one source file, for the operators whose meaning differs between the
 * assemblers (today `|`: ORCA/M and APW shift, MPW IIGS bitwise OR; docs/reference/ASM_DIALECTS.md).
 * Read-only scan of the file's own statements: ORCA/APW-only directives (KEEP MCOPY COPY APPEND GEQU AIF AGO AMID
 * ASEARCH AINPUT START PRIVDATA PRIVATE USING OBJCASE ABSADDR, and DC with an ORCA type letter such as I2'...')
 * against MPW-IIGS-only ones (PROC ENDP FUNC ENDF RECORD ENDR ENDM INCLUDE IMPORT EXPORT TEMPORG ELSEIF ENDIF GOTO
 * WITH ENDWITH, DC.B/W/L, DS.B/W/L, DCB.B/W/L).  Returns 1 (ORCA/APW) or 0 (MPW IIGS) when one side has evidence and
 * the other has none or at most a quarter as much, and -1 (undecided: the caller inherits the including file's
 * dialect) otherwise or when the file cannot be read. */
int ingest_expr_dialect_file(const char *path);

/*===========================================================================
 * (3) --ingest-report manifest writer
 *===========================================================================*/

/* Write the manifest as JSON to `path` (one object per file: resolved dialect,
 * how-resolved, marker evidence, disposition histogram). Returns 0 on success,
 * non-zero on a file-open error. */
int ingest_manifest_write_json(const ingest_manifest_t *m, const char *path);

/* String spellings for the JSON (also used by the unit test). */
const char *ingest_resolve_name(ingest_resolve_t r);
const char *ingest_disp_name(ingest_disp_t d);

#ifdef __cplusplus
}
#endif

#endif /* ASMIIGS_INGEST_H */
