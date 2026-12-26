/**
 * @file ssa.c
 * @brief SSA (Static Single Assignment) optimization pass
 *
 * Performs SSA-based optimizations on the p-code IR:
 *   1. Constant propagation (forward known constants through uses)
 *   2. Dead store elimination (remove stores never read)
 *   3. Copy propagation (eliminate redundant copies)
 *
 * This operates at the p-code level on linear IR, using the basic block
 * structure from dag.c. Rather than full SSA construction (phi functions,
 * dominator frontier), we use a practical approach:
 *   - Constant propagation within and across basic blocks
 *   - Liveness analysis for dead store elimination
 *   - Forward substitution for copy propagation
 *
 * The implementation avoids the complexity of full SSA (phi insertion,
 * renaming, destruction) since the p-code peephole in optimize.c already
 * handles many local patterns. This pass targets inter-block optimizations
 * that the linear peephole cannot reach.
 */

#include "libcg_ir.h"
#include "libcg_codegen.h"
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

/*===========================================================================
 * Constant Propagation
 *
 * Track known constant values for local variables across the IR.
 * When a LOD references a local whose value is a known constant,
 * replace the LOD with LDC.
 *===========================================================================*/

#define MAX_LOCALS 128

/* A load or store of a volatile local is an access the program makes: it
 * is never replaced by a value, removed, or used as a copy (TST-21). */
static bool vol_cell(const cg_volatile_set_t *vs, const cg_ir_node_t *n) {
    return vs && cg_volatile_local(vs, n->q, cg_type_size(n->optype));
}

typedef struct {
    bool known;
    int16_t value;
} const_val_t;

static int propagate_constants(cg_ir_node_t *head, const cg_volatile_set_t *vs) {
    if (!head) return 0;

    const_val_t locals[MAX_LOCALS];
    memset(locals, 0, sizeof(locals));

    int changes = 0;
    cg_ir_node_t *prev = NULL;

    for (cg_ir_node_t *n = head; n; prev = n, n = n->next) {
        switch (n->opcode) {
        case DC_LAB:
            /* At label targets, invalidate everything (could be jumped to) */
            memset(locals, 0, sizeof(locals));
            break;

        case PC_STR:
            /* Check if previous node is LDC — if so, track the constant */
            if (cg_type_is_word_sized(n->optype) && n->q >= 0 && n->q < MAX_LOCALS) {
                if (prev && prev->opcode == PC_LDC && cg_type_is_word_sized(prev->optype) &&
                    !vol_cell(vs, n)) {
                    locals[n->q].known = true;
                    locals[n->q].value = prev->operand.word_val;
                } else {
                    /* Non-constant store: invalidate */
                    locals[n->q].known = false;
                }
            }
            break;

        case PC_LOD:
            /* If we know the constant value, replace with LDC */
            if (cg_type_is_word_sized(n->optype) &&
                n->q >= 0 && n->q < MAX_LOCALS &&
                locals[n->q].known && !vol_cell(vs, n)) {
                n->opcode = PC_LDC;
                n->operand.word_val = locals[n->q].value;
                changes++;
            }
            break;

        case PC_CUP:
        case PC_CUI:
        case PC_ASM:
        case PC_STO:
            /* Function calls, inline assembly and indirect stores invalidate all */
            memset(locals, 0, sizeof(locals));
            break;

        default:
            break;
        }
    }

    return changes;
}

/*===========================================================================
 * Dead Store Elimination
 *
 * A store to a local is dead if the local is overwritten before being read.
 * Pattern: STR x, ...(no LOD x)..., STR x → first STR is dead
 *
 * Conservative: only eliminate within straight-line code (no labels/branches
 * between the two stores).
 *===========================================================================*/

static int eliminate_dead_stores(cg_ir_node_t **head, cg_ir_node_t **tail,
                                 const cg_volatile_set_t *vs) {
    if (!head || !*head) return 0;

    int changes = 0;

    /* For each STR, scan forward for another STR to the same offset
     * without an intervening LOD or branch */
    for (cg_ir_node_t *n = *head; n; n = n->next) {
        if (n->opcode != PC_STR) continue;
        if (!cg_type_is_word_sized(n->optype)) continue;
        if (vol_cell(vs, n)) continue;
        int target_off = n->q;
        if (target_off < 0) continue;

        bool can_eliminate = false;
        cg_ir_node_t *scan = n->next;

        while (scan) {
            /* Hit a label or branch: stop (could be jumped to/from) */
            if (scan->opcode == DC_LAB || scan->opcode == PC_FJP ||
                scan->opcode == PC_TJP || scan->opcode == PC_UJP ||
                scan->opcode == PC_XJP || scan->opcode == PC_RET ||
                scan->opcode == DC_ENP) {
                break;
            }

            /* If the local is read, this store is not dead */
            if (scan->opcode == PC_LOD && scan->q == target_off) {
                break;
            }
            if (scan->opcode == PC_LLA && scan->q == target_off) {
                break; /* Address taken — might be read indirectly */
            }

            /* If the local is stored again, the first store is dead */
            if (scan->opcode == PC_STR && scan->q == target_off) {
                can_eliminate = true;
                break;
            }

            /* An indirect read/write could reach this local through a pointer
             * whose address was taken EARLIER (before this forward window, so
             * the PC_LLA guard above doesn't catch it).  Conservatively stop so
             * a live store feeding such an access isn't eliminated. */
            if (scan->opcode == PC_IND || scan->opcode == PC_LDA ||
                scan->opcode == PC_STO) {
                break;
            }

            /* Call might read locals via pointer */
            if (scan->opcode == PC_CUP || scan->opcode == PC_CUI || scan->opcode == PC_ASM) {
                break;
            }

            scan = scan->next;
        }

        if (can_eliminate) {
            /* The store (STR) is dead. We also need to remove the
             * value production that feeds it. The node before STR
             * pushed the value. We can't easily find it in general,
             * so just NOP the STR and let the value become a dead
             * push that optimize.c can clean up with load-store peephole. */
            n->opcode = PC_POP;
            n->optype = CG_TYPE_VOID;
            n->q = 2; /* Discard the word that was going to be stored */
            changes++;
        }
    }

    (void)tail;
    return changes;
}

/*===========================================================================
 * Copy Propagation
 *
 * Pattern: LOD x, STR y → y is a copy of x
 * Subsequent LOD y can be replaced with LOD x (if x hasn't changed)
 *
 * This is a simple forward substitution within straight-line code.
 *===========================================================================*/

typedef struct {
    int src_offset;     /* -1 = no known copy */
} copy_info_t;

static int propagate_copies(cg_ir_node_t *head, const cg_volatile_set_t *vs) {
    if (!head) return 0;

    copy_info_t copies[MAX_LOCALS];
    for (int i = 0; i < MAX_LOCALS; i++) {
        copies[i].src_offset = -1;
    }

    int changes = 0;

    for (cg_ir_node_t *n = head; n; n = n->next) {
        /* Detect LOD x, STR y pattern */
        if (n->opcode == PC_LOD && cg_type_is_word_sized(n->optype) &&
            n->next && n->next->opcode == PC_STR &&
            cg_type_is_word_sized(n->next->optype)) {
            int src = n->q;
            int dst = n->next->q;
            if (dst >= 0 && dst < MAX_LOCALS && src >= 0 &&
                !vol_cell(vs, n) && !vol_cell(vs, n->next)) {
                copies[dst].src_offset = src;
            }
        }

        /* Apply copy propagation on LOD */
        if (n->opcode == PC_LOD && cg_type_is_word_sized(n->optype) &&
            n->q >= 0 && n->q < MAX_LOCALS) {
            int off = n->q;
            if (copies[off].src_offset >= 0) {
                /* Replace LOD y with LOD x */
                n->q = copies[off].src_offset;
                changes++;
            }
        }

        /* STR invalidates copies TO this location and FROM this location */
        if (n->opcode == PC_STR && n->q >= 0 && n->q < MAX_LOCALS) {
            int off = n->q;
            /* Invalidate: this local was overwritten */
            copies[off].src_offset = -1;
            /* Also invalidate any copy that had this as source */
            for (int i = 0; i < MAX_LOCALS; i++) {
                if (copies[i].src_offset == off) {
                    copies[i].src_offset = -1;
                }
            }
        }

        /* Labels, branches, calls invalidate all */
        if (n->opcode == DC_LAB || n->opcode == PC_CUP || n->opcode == PC_ASM ||
            n->opcode == PC_CUI || n->opcode == PC_STO ||
            n->opcode == PC_FJP || n->opcode == PC_TJP ||
            n->opcode == PC_UJP) {
            for (int i = 0; i < MAX_LOCALS; i++) {
                copies[i].src_offset = -1;
            }
        }
    }

    return changes;
}

/*===========================================================================
 * Public API
 *===========================================================================*/

int cg_ssa_optimize(cg_ir_node_t **head, cg_ir_node_t **tail,
                    void *dag_ctx) {
    return cg_ssa_optimize_vs(head, tail, dag_ctx, NULL);
}

int cg_ssa_optimize_vs(cg_ir_node_t **head, cg_ir_node_t **tail,
                       void *dag_ctx, const cg_volatile_set_t *vs) {
    if (!head || !*head) return 0;
    if (vs && vs->all) return 0;
    (void)dag_ctx; /* Used for block structure; passes work on linear IR */

    int total = 0;
    int pass_changes;
    int iterations = 0;
    const int max_iterations = 5;

    do {
        pass_changes = 0;
        pass_changes += propagate_constants(*head, vs);
        pass_changes += eliminate_dead_stores(head, tail, vs);
        pass_changes += propagate_copies(*head, vs);

        /* Run peephole to clean up after our changes */
        if (pass_changes > 0) {
            pass_changes += cg_optimize_function_vs(head, tail, vs);
        }

        total += pass_changes;
        iterations++;
    } while (pass_changes > 0 && iterations < max_iterations);

    return total;
}
