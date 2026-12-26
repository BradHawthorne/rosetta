/**
 * @file libcg_codegen.h
 * @brief Code generation entry points
 *
 * Functions to generate 65816 assembly from p-code IR.
 */

#ifndef LIBCG_CODEGEN_H
#define LIBCG_CODEGEN_H

#include "libcg_ir.h"
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Generate 65816 assembly from the built p-code IR.
 *
 * Runs the full pipeline: optimize IR → generate native code → peephole → emit.
 *
 * @param builder  The builder containing p-code IR
 * @param output   Output file for assembly text
 * @return 0 on success, nonzero on error
 */
int cg_generate(cg_builder_t *builder, FILE *output);

/**
 * Generate assembly for a single function's IR.
 * Called internally by cg_generate() for each function.
 *
 * @param builder  The builder
 * @param func_ir  Head of the function's IR node list
 * @param output   Output file
 * @return 0 on success
 */
int cg_generate_function(cg_builder_t *builder, cg_ir_node_t *func_ir, FILE *output);

/**
 * Optimize a function's IR node list.
 * Runs multiple passes (constant fold, strength reduce, identity eliminate,
 * branch simplify, dead code remove, load-store peephole).
 *
 * @param head  Pointer to IR list head
 * @param tail  Pointer to IR list tail
 * @return Total number of optimizations applied
 */
int cg_optimize_function(cg_ir_node_t **head, cg_ir_node_t **tail);

/** Direct local access (ledger CG-04), used by the LLA lowering.
 *  cg_fold_local_index folds `LLA; LDC k; [CNV]; PXA` into the slot;
 *  cg_local_store_of finds the STO that consumes an LLA's address. */
int cg_fold_local_index(cg_ir_node_t *lla, int fold_member);
cg_ir_node_t *cg_local_store_of(cg_ir_node_t *lla);

/** As cg_optimize_function, for a function that accesses a volatile object:
 *  a discarded load is kept, since the access itself is the effect (CG-05). */
int cg_optimize_function_volatile(cg_ir_node_t **head, cg_ir_node_t **tail);

/** As cg_optimize_function, keeping a discarded load of any object in `vs`
 *  (NULL: none) and every discarded load when `vs->all` (TST-21). */
int cg_optimize_function_vs(cg_ir_node_t **head, cg_ir_node_t **tail,
                            const cg_volatile_set_t *vs);

/**
 * Native 65816 peephole optimizer.
 * Buffers assembly output and applies pattern-based rewrites.
 */

/** Begin buffering assembly lines for peephole optimization */
void cg_peephole_begin(void);

/** The buffered function accesses a volatile object: skip every rule that
 *  deletes or replaces a memory load (ledger CG-05). Reset by begin. */
void cg_peephole_set_volatile(bool on);

/** The volatile operands of the buffered function (TST-21): global symbol
 *  names, and direct-page byte ranges [lo, hi) for its volatile locals and
 *  parameters.  No rule deletes or replaces a load of one of these; loads
 *  of anything else stay optimisable.  The arrays are copied.  Reset by
 *  begin. */
void cg_peephole_set_volatile_operands(const char *const *globals, int nglobals,
                                       const int *dp_lo, const int *dp_hi,
                                       int nranges);

/** Add a line of assembly text to the peephole buffer */
void cg_peephole_add_line(const char *line);

/** Run peephole optimization on the buffered lines */
int cg_peephole_optimize(void);

/** Emit the optimized lines to the output file */
void cg_peephole_emit(FILE *out);

/** End buffering (reset for next function) */
void cg_peephole_end(void);

/** Free peephole resources */
void cg_peephole_free(void);

/*===========================================================================
 * DAG Builder (dag.c)
 *===========================================================================*/

/**
 * Build basic blocks from a function's linear IR.
 * Splits at labels and branches, computes CFG edges.
 *
 * @param ir_head  Head of function IR
 * @param ir_tail  Tail of function IR
 * @param out_ctx  Receives opaque DAG context (free with cg_dag_free)
 * @return Number of basic blocks created
 */
int cg_dag_build_blocks(cg_ir_node_t *ir_head, cg_ir_node_t *ir_tail,
                        void **out_ctx);

/** Run DAG-based common subexpression elimination */
int cg_dag_cse(void *dag_ctx);

/** Compute dominator tree (Cooper-Harvey-Kennedy algorithm) */
void cg_dag_compute_dominators(void *dag_ctx);

/** Get number of basic blocks */
int cg_dag_block_count(const void *dag_ctx);

/** Get block info */
void cg_dag_get_block_info(const void *dag_ctx, int block_id,
                           int *node_count, int *succ_count,
                           int *pred_count);

/** Get immediate dominator of a block */
int cg_dag_get_block_idom(const void *dag_ctx, int block_id);

/** Dump DAG structure to file */
void cg_dag_dump(const void *dag_ctx, FILE *out);

/** Free DAG context */
void cg_dag_free(void *dag_ctx);

/*===========================================================================
 * SSA Optimization Pass (ssa.c)
 *===========================================================================*/

/**
 * Run SSA-based optimizations on a function's IR.
 * Performs constant propagation, dead store elimination,
 * and copy propagation.
 *
 * @param head     Pointer to IR list head
 * @param tail     Pointer to IR list tail
 * @param dag_ctx  DAG context (from cg_dag_build_blocks), or NULL
 * @return Total number of optimizations applied
 */
int cg_ssa_optimize(cg_ir_node_t **head, cg_ir_node_t **tail,
                    void *dag_ctx);

/** As cg_ssa_optimize, leaving every load and store of a local in `vs`
 *  as written (TST-21).  `vs->all` is not supported: skip the pass. */
int cg_ssa_optimize_vs(cg_ir_node_t **head, cg_ir_node_t **tail,
                       void *dag_ctx, const cg_volatile_set_t *vs);

/*===========================================================================
 * Accumulator generator (gen_acc.c, ledger CG-acc-1)
 *===========================================================================*/

/**
 * Generate one function with the accumulator generator: values in A, locals
 * and parameters in the direct page (MPW IIGS C's frame).  All or nothing:
 * when the function has an operation the generator does not cover, nothing
 * is emitted and false is returned; the caller then uses the stack generator.
 * The ABI is the stack generator's.
 */
#include "libcg_emit.h"
/** The names of the data the unit being generated defines; the array must
 *  outlive the cg_acc_function() calls.  The accumulator generator addresses
 *  these far and any other global absolute (ledger CG-acc-9). */
void cg_acc_set_defined(const char *const *names, int count);

/** Of those, the ones the MPW shape lays out in `~globals`: reached absolute,
 *  through the data bank, as MPW IIGS C reached a scalar (ledger
 *  CG-mpw-data).  NULL/0 for none. */
void cg_acc_set_near(const char *const *names, int count);

/** Emit the text of an asm statement whose operands name no local or
 *  parameter (ledger CG-acc-16: the accumulator generator resolves those to
 *  its own frame first). */
void cg_gen_emit_asm(cg_emitter_t *e, const char *text);

/** Why the last cg_acc_function() call returned false. */
const char *cg_acc_reason(void);

bool cg_acc_function(cg_emitter_t *e, const char *name, const char *entry_alias,
                     bool is_private, const cg_ir_node_t *ir,
                     const cg_local_set_t *locals, int param_size);

/** Ledger CG-acc-default: whether the accumulator generator writes the forms
 *  only MPW IIGS C's bytes need (--shape=mpw).  Set before cg_acc_function(). */
void cg_acc_set_mpw_shape(bool on);

#ifdef __cplusplus
}
#endif

#endif /* LIBCG_CODEGEN_H */
