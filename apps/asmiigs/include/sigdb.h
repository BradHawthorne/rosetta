/**
 * @file sigdb.h
 * @brief C-SIGDB lookup API over the generated signature DB (sigdb_gen.h).
 *
 * The generated table (apps/asmiigs/include/sigdb_gen.h) declares its arrays
 * `static`, so it is compiled into exactly ONE translation unit (src/sigdb.c).
 * This header exposes a tiny, stable lookup surface that the rest of asmiigs
 * (notably the C-TOOL `_TOOL` desugar in dir_rosetta.c) consumes — without
 * pulling the multi-thousand-row generated tables into every object.
 *
 * Master plan: m0/ROSETTA_MASTER_PLAN.md (items C-SIGDB, C-TOOL).
 */
#ifndef ASMIIGS_SIGDB_H
#define ASMIIGS_SIGDB_H

#include "sigdb_gen.h"   /* sig_kind_t / sig_tool_t / sig_gsos_t / sig_struct_t */

#ifdef __cplusplus
extern "C" {
#endif

/* Find a toolbox call by name (exact, case-sensitive — the canonical ORCA
 * spelling, e.g. "NewWindow", "GetNewID"). Returns the descriptor or NULL.
 * The returned pointer is into static generated storage (stable, do not free).
 *
 * NB the entry's `callnum` is the 0xFFTT word loaded into X for the toolbox
 * dispatch (JSL $E10000), e.g. NewWindow -> 0x090E, GetNewID -> 0x2003. */
const sig_tool_t *sigdb_find_tool(const char *name);

/* Find a GS/OS class-1 call by name (e.g. "CreateGS"); returns NULL if absent.
 * callnum is the 0x20NN class-1 selector, dispatcher is 0xE100A8. */
const sig_gsos_t *sigdb_find_gsos(const char *name);

/* Find a struct/record layout by type name (e.g. "WindRec"); NULL if absent. */
const sig_struct_t *sigdb_find_struct(const char *name);

/* Number of result/argument WORDS (2 bytes each) a sig_kind_t occupies on the
 * Pascal/toolbox stack: VOID=0, W2/BOOL2=1, L4/PTR4/REC4=2. This is the count
 * used to size the result-space `pha` reservation and the `pla` pull sequence
 * in the toolglue.aii frame. */
int sigdb_kind_words(sig_kind_t k);

#ifdef __cplusplus
}
#endif

#endif /* ASMIIGS_SIGDB_H */
