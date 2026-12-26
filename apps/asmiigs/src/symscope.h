/**
 * @file symscope.h
 * @brief The scope-key serializer for PROC-local and @-cheap-local labels.
 *
 * codegen.c, expressions.c and resolve.c store a scoped label under a string
 * key built here, so the encoding lives in one place:
 *   GLOBAL -> name verbatim
 *   SEG    -> "_s%u_%s"        (dot/underscore/plain locals, per segment)
 *   OUTER  -> "_s%u_l%u_%s"    (@-cheap-locals, per outer label; per-PROC aliases)
 *
 * Ledger ASM-190 removed S-SCOPE (--scope2 / ROSETTA_SCOPE2) and its cc65-style
 * trampoline (ROSETTA_SCOPE2_TRAMPOLINE): the scope tree served only the
 * trampoline, the trampoline promoted nothing on any source tried, and no
 * output differed with either switch set.  An unresolved @-local is not
 * promoted to an enclosing symbol; MPW and ORCA/M scope @/local labels between
 * non-local labels.
 */
#ifndef ASMIIGS_SYMSCOPE_H
#define ASMIIGS_SYMSCOPE_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "lib65816_symbols.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The category of a name as the call sites classify it. */
typedef enum {
    SYMSCOPE_GLOBAL = 0,   /* unscoped -- ENTRY/PROC names, ~MAIN data, ... */
    SYMSCOPE_SEG,          /* per-segment: "_s%u_%s"  (dot/underscore/plain locals) */
    SYMSCOPE_OUTER         /* per-outer-label: "_s%u_l%u_%s"  (@-cheap-locals) */
} symscope_class_t;

/* The serializer's context: the symbol table the keys are looked up in. */
typedef struct {
    symbol_table_t  *symbols;
} symscope_t;

void symscope_init(symscope_t *s, symbol_table_t *symbols);

/* Produce the storage key for `name` in (seg, outer_id, class).  The result is
 * written into out[0..out_sz) and a pointer to it is returned (or `name` itself
 * for GLOBAL).  Never returns NULL for a non-NULL name. */
const char *symscope_make_key(symscope_t *s, const char *name,
                              symscope_class_t cls, uint16_t seg, uint32_t outer_id,
                              char *out, size_t out_sz);

#ifdef __cplusplus
}
#endif

#endif /* ASMIIGS_SYMSCOPE_H */
