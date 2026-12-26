/**
 * @file dag.c
 * @brief DAG (Directed Acyclic Graph) builder for p-code IR
 *
 * Converts linear p-code instruction streams into expression DAGs
 * within basic blocks. This enables:
 *   1. Common subexpression elimination (CSE)
 *   2. Better instruction selection in gen.c
 *   3. Foundation for SSA-based optimizations
 *
 * Algorithm:
 *   - Split IR into basic blocks at labels and branches
 *   - For each block, simulate the stack to build expression trees
 *   - Hash-cons nodes: identical operations with identical children
 *     share a single DAG node (automatic CSE)
 */

#include "libcg_ir.h"
#include "libcg_codegen.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*===========================================================================
 * Basic Block
 *===========================================================================*/

#define MAX_BLOCKS 2048

typedef struct cg_basic_block {
    int id;
    cg_ir_node_t *first;        /* First IR node in this block */
    cg_ir_node_t *last;         /* Last IR node in this block */
    int node_count;

    /* CFG edges */
    int succ[2];                /* Successor block IDs (-1 = none) */
    int succ_count;
    int *pred;                  /* Predecessor block IDs */
    int pred_count;
    int pred_cap;

    /* Dominance info (computed by SSA pass) */
    int idom;                   /* Immediate dominator block ID */
    int dom_depth;              /* Depth in dominator tree */
} cg_basic_block_t;

/*===========================================================================
 * DAG Context
 *===========================================================================*/

typedef struct {
    cg_basic_block_t blocks[MAX_BLOCKS];
    int block_count;

    /* Label → block ID mapping */
    int label_to_block[8192];   /* label_id → block index */
    int max_label;
} cg_dag_ctx_t;

static void add_pred(cg_basic_block_t *bb, int pred_id) {
    if (bb->pred_count >= bb->pred_cap) {
        int new_cap = bb->pred_cap ? bb->pred_cap * 2 : 4;
        int *new_pred = realloc(bb->pred, new_cap * sizeof(int));
        if (!new_pred) return;
        bb->pred = new_pred;
        bb->pred_cap = new_cap;
    }
    bb->pred[bb->pred_count++] = pred_id;
}

/*===========================================================================
 * Block Splitting
 *
 * Split a function's linear IR into basic blocks.
 * Block boundaries occur at:
 *   - Labels (DC_LAB) — start of a new block
 *   - Branches (FJP, TJP, UJP, XJP) — end of current block
 *   - Returns (PC_RET) — end of current block
 *   - Function entry (PC_ENT) — start of first block
 *   - Function end (DC_ENP) — end of last block
 *===========================================================================*/

static bool is_branch(pcode_t op) {
    return op == PC_FJP || op == PC_TJP || op == PC_UJP || op == PC_XJP;
}

static bool is_block_terminator(pcode_t op) {
    return is_branch(op) || op == PC_RET || op == DC_ENP;
}

int cg_dag_build_blocks(cg_ir_node_t *ir_head, cg_ir_node_t *ir_tail,
                        void **out_ctx) {
    if (!ir_head || !out_ctx) return 0;
    (void)ir_tail;

    cg_dag_ctx_t *ctx = calloc(1, sizeof(*ctx));
    if (!ctx) return 0;
    *out_ctx = ctx;

    memset(ctx->label_to_block, -1, sizeof(ctx->label_to_block));

    /* First pass: identify block starts */
    /* A new block starts at:
     *   - The first instruction (PC_ENT)
     *   - Any DC_LAB
     *   - The instruction after any branch/return */

    int cur_block = -1;

    for (cg_ir_node_t *n = ir_head; n; n = n->next) {
        bool start_new = false;

        if (cur_block < 0) {
            start_new = true;
        } else if (n->opcode == DC_LAB) {
            start_new = true;
        }

        if (start_new && ctx->block_count < MAX_BLOCKS) {
            cur_block = ctx->block_count++;
            cg_basic_block_t *bb = &ctx->blocks[cur_block];
            bb->id = cur_block;
            bb->first = n;
            bb->last = n;
            bb->node_count = 1;
            bb->succ[0] = bb->succ[1] = -1;
            bb->idom = -1;

            if (n->opcode == DC_LAB && n->q >= 0 && n->q < 8192) {
                ctx->label_to_block[n->q] = cur_block;
                if (n->q > ctx->max_label) ctx->max_label = n->q;
            }
        } else if (cur_block >= 0) {
            ctx->blocks[cur_block].last = n;
            ctx->blocks[cur_block].node_count++;
        }

        /* After a terminator, force the next instruction to start a new block */
        if (is_block_terminator(n->opcode)) {
            cur_block = -1;
        }
    }

    /* Second pass: compute CFG edges */
    for (int i = 0; i < ctx->block_count; i++) {
        cg_basic_block_t *bb = &ctx->blocks[i];
        cg_ir_node_t *last = bb->last;
        if (!last) continue;

        switch (last->opcode) {
        case PC_FJP:
        case PC_TJP:
            /* Conditional branch: fall-through + target */
            if (i + 1 < ctx->block_count) {
                bb->succ[bb->succ_count++] = i + 1;    /* fall-through */
            }
            if (last->q >= 0 && last->q < 8192 &&
                ctx->label_to_block[last->q] >= 0) {
                bb->succ[bb->succ_count++] = ctx->label_to_block[last->q];
            }
            break;

        case PC_UJP:
            /* Unconditional branch: target only */
            if (last->q >= 0 && last->q < 8192 &&
                ctx->label_to_block[last->q] >= 0) {
                bb->succ[bb->succ_count++] = ctx->label_to_block[last->q];
            }
            break;

        case PC_RET:
        case DC_ENP:
            /* No successors (function exit) */
            break;

        default:
            /* Fall-through to next block */
            if (i + 1 < ctx->block_count) {
                bb->succ[bb->succ_count++] = i + 1;
            }
            break;
        }
    }

    /* Third pass: compute predecessors from successors */
    for (int i = 0; i < ctx->block_count; i++) {
        cg_basic_block_t *bb = &ctx->blocks[i];
        for (int s = 0; s < bb->succ_count; s++) {
            int succ_id = bb->succ[s];
            if (succ_id >= 0 && succ_id < ctx->block_count) {
                add_pred(&ctx->blocks[succ_id], i);
            }
        }
    }

    return ctx->block_count;
}

/*===========================================================================
 * DAG-based Common Subexpression Elimination
 *
 * Within each basic block, track value numbering:
 * - Each stack slot gets a "value number"
 * - If we compute the same operation on the same value numbers,
 *   reuse the existing result
 *
 * For the p-code stack machine, this maps to detecting patterns like:
 *   LOD x; LOD y; ADI  →  value V1
 *   LOD x; LOD y; ADI  →  reuse V1 (replace second sequence with DUP)
 *===========================================================================*/

#define MAX_VN 512

typedef struct {
    pcode_t op;
    cg_type_t type;
    int left_vn;            /* Value number of left operand */
    int right_vn;           /* Value number of right operand */
    int32_t const_val;      /* For LDC: the constant value */
    const char *name;       /* For LDO/SRO: global name */
    int offset;             /* For LOD/STR: local offset */
    cg_ir_node_t *def_node; /* The IR node that defines this value */
} vn_entry_t;

typedef struct {
    vn_entry_t entries[MAX_VN];
    int count;

    /* Simulated stack of value numbers */
    int stack[256];
    int sp;

    /* Variable → current value number mapping (for locals) */
    int local_vn[256];      /* offset → value number */

    int changes;
} vn_ctx_t;

static int vn_find_or_create(vn_ctx_t *vn, pcode_t op, cg_type_t type,
                             int left, int right, int32_t cval,
                             const char *name, int offset,
                             cg_ir_node_t *node) {
    /* Search existing entries for a match */
    for (int i = 0; i < vn->count; i++) {
        vn_entry_t *e = &vn->entries[i];
        if (e->op == op && e->type == type &&
            e->left_vn == left && e->right_vn == right) {
            /* For constants, also check value */
            if (op == PC_LDC && e->const_val != cval) continue;
            /* For globals, check name */
            if ((op == PC_LDO || op == PC_LAO) && name && e->name) {
                if (strcmp(e->name, name) != 0) continue;
            }
            /* For locals, check offset */
            if ((op == PC_LOD || op == PC_LLA) && e->offset != offset) continue;
            return i;
        }
    }

    /* Create new entry */
    if (vn->count >= MAX_VN) return vn->count - 1;
    int id = vn->count++;
    vn_entry_t *e = &vn->entries[id];
    e->op = op;
    e->type = type;
    e->left_vn = left;
    e->right_vn = right;
    e->const_val = cval;
    e->name = name;
    e->offset = offset;
    e->def_node = node;
    return id;
}

static void vn_push(vn_ctx_t *vn, int value_number) {
    if (vn->sp < 256) vn->stack[vn->sp++] = value_number;
}

static int vn_pop(vn_ctx_t *vn) {
    if (vn->sp > 0) return vn->stack[--vn->sp];
    return -1;
}

static bool is_pure_binop(pcode_t op) {
    switch (op) {
        case PC_ADI: case PC_SBI: case PC_MPI: case PC_DVI: case PC_MOD:
        case PC_BAD: case PC_BIO: case PC_BXR: case PC_SHL: case PC_SHR:
        case PC_ASR:
        case PC_EQU: case PC_NEQ: case PC_GRT: case PC_GEQ:
        case PC_LES: case PC_LEQ:
            return true;
        default:
            return false;
    }
}

static int cse_block(cg_basic_block_t *bb) {
    vn_ctx_t vn;
    memset(&vn, 0, sizeof(vn));
    memset(vn.local_vn, -1, sizeof(vn.local_vn));

    for (cg_ir_node_t *n = bb->first; n; n = n->next) {
        switch (n->opcode) {
        case PC_LDC: {
            int id = vn_find_or_create(&vn, PC_LDC, n->optype,
                                       -1, -1, n->operand.word_val,
                                       NULL, 0, n);
            vn_push(&vn, id);
            break;
        }

        case PC_LOD: {
            /* Check if we already know this local's value */
            int off = n->q;
            if (off >= 0 && off < 256 && vn.local_vn[off] >= 0) {
                /* Reuse known value — but keep the LOD for now
                 * (gen.c needs it; a more advanced pass could eliminate) */
                vn_push(&vn, vn.local_vn[off]);
            } else {
                int id = vn_find_or_create(&vn, PC_LOD, n->optype,
                                           -1, -1, 0, NULL, off, n);
                vn_push(&vn, id);
                if (off >= 0 && off < 256) vn.local_vn[off] = id;
            }
            break;
        }

        case PC_LDO: {
            int id = vn_find_or_create(&vn, PC_LDO, n->optype,
                                       -1, -1, 0, n->str, 0, n);
            vn_push(&vn, id);
            break;
        }

        case PC_LLA: {
            int id = vn_find_or_create(&vn, PC_LLA, CG_TYPE_POINTER,
                                       -1, -1, 0, NULL, n->q, n);
            vn_push(&vn, id);
            break;
        }

        case PC_LAO: {
            int id = vn_find_or_create(&vn, PC_LAO, CG_TYPE_POINTER,
                                       -1, -1, 0, n->str, 0, n);
            vn_push(&vn, id);
            break;
        }

        case PC_STR: {
            /* Store kills the local's value number */
            int val_vn = vn_pop(&vn);
            int off = n->q;
            if (off >= 0 && off < 256) {
                vn.local_vn[off] = val_vn;
            }
            break;
        }

        case PC_SRO: {
            /* Store to global — pop value, invalidate globals */
            vn_pop(&vn);
            break;
        }

        case PC_STO: {
            /* Store indirect — pop addr and value */
            vn_pop(&vn);
            vn_pop(&vn);
            /* Invalidate all local VNs (aliasing) */
            memset(vn.local_vn, -1, sizeof(vn.local_vn));
            break;
        }

        default:
            if (is_pure_binop(n->opcode)) {
                int right = vn_pop(&vn);
                int left = vn_pop(&vn);
                int id = vn_find_or_create(&vn, n->opcode, n->optype,
                                           left, right, 0, NULL, 0, n);
                vn_push(&vn, id);
                /* NOT-YET-IMPLEMENTED (advertised as O2 CSE): if `id` already
                 * existed with a def_node != n, this is a redundant re-computation
                 * of a pure expression that CSE would replace with a reference to
                 * the prior def (and bump vn.changes).  That rewrite is not built,
                 * so value numbers are only *tracked* here — no IR is rewritten
                 * and vn.changes stays 0 for the CSE case.  See cg_dag_cse(). */
            } else if (n->opcode == PC_NGI || n->opcode == PC_BNT ||
                       n->opcode == PC_NOT || n->opcode == PC_ABI) {
                int operand = vn_pop(&vn);
                int id = vn_find_or_create(&vn, n->opcode, n->optype,
                                           operand, -1, 0, NULL, 0, n);
                vn_push(&vn, id);
            } else if (n->opcode == PC_DUP) {
                if (vn.sp > 0) {
                    vn_push(&vn, vn.stack[vn.sp - 1]);
                }
            } else if (n->opcode == PC_POP) {
                vn_pop(&vn);
            } else if (n->opcode == PC_FJP || n->opcode == PC_TJP) {
                vn_pop(&vn);  /* Consume condition */
            } else if (n->opcode == PC_ASM) {
                /* Inline assembly may read or write anything */
                memset(vn.local_vn, -1, sizeof(vn.local_vn));
            } else if (n->opcode == PC_CUP) {
                /* Function call: invalidate everything, push result */
                memset(vn.local_vn, -1, sizeof(vn.local_vn));
                if (n->optype != CG_TYPE_VOID) {
                    int id = vn_find_or_create(&vn, PC_CUP, n->optype,
                                               -1, -1, 0, n->str, 0, n);
                    vn_push(&vn, id);
                }
            } else if (n->opcode == PC_INC || n->opcode == PC_DEC) {
                int operand = vn_pop(&vn);
                int id = vn_find_or_create(&vn, n->opcode, n->optype,
                                           operand, -1, n->q, NULL, 0, n);
                vn_push(&vn, id);
            }
            /* Labels, line numbers, etc. don't affect the value stack */
            break;
        }

        if (n == bb->last) break;
    }

    return vn.changes;
}

/*===========================================================================
 * Public API
 *===========================================================================*/

/*
 * cg_dag_cse: run local value numbering over each basic block.
 *
 * GAP / NOT-YET-IMPLEMENTED: despite the name, this performs NO
 * common-subexpression *elimination*.  cse_block() builds value numbers but
 * never rewrites the IR for a re-computed pure expression, so it does not
 * remove any redundancy and returns 0 (vn.changes is only bumped by the
 * PC_STR/local-tracking paths, not by CSE).  Callers MUST NOT assume O2 CSE
 * actually fires — a non-zero return does NOT imply eliminated subexpressions.
 * Implementing the rewrite (replace the recompute with a DUP/reference of the
 * prior def_node and bump vn.changes) is tracked as deferred work; see the
 * "NOT-YET-IMPLEMENTED" note in cse_block()'s pure-binop case.
 */
int cg_dag_cse(void *dag_ctx) {
    cg_dag_ctx_t *ctx = (cg_dag_ctx_t *)dag_ctx;
    if (!ctx) return 0;

    int total = 0;
    for (int i = 0; i < ctx->block_count; i++) {
        total += cse_block(&ctx->blocks[i]);
    }
    return total;
}

int cg_dag_block_count(const void *dag_ctx) {
    const cg_dag_ctx_t *ctx = (const cg_dag_ctx_t *)dag_ctx;
    return ctx ? ctx->block_count : 0;
}

void cg_dag_get_block_info(const void *dag_ctx, int block_id,
                           int *node_count, int *succ_count,
                           int *pred_count) {
    const cg_dag_ctx_t *ctx = (const cg_dag_ctx_t *)dag_ctx;
    if (!ctx || block_id < 0 || block_id >= ctx->block_count) {
        if (node_count) *node_count = 0;
        if (succ_count) *succ_count = 0;
        if (pred_count) *pred_count = 0;
        return;
    }
    const cg_basic_block_t *bb = &ctx->blocks[block_id];
    if (node_count) *node_count = bb->node_count;
    if (succ_count) *succ_count = bb->succ_count;
    if (pred_count) *pred_count = bb->pred_count;
}

int cg_dag_get_block_idom(const void *dag_ctx, int block_id) {
    const cg_dag_ctx_t *ctx = (const cg_dag_ctx_t *)dag_ctx;
    if (!ctx || block_id < 0 || block_id >= ctx->block_count) return -1;
    return ctx->blocks[block_id].idom;
}

void cg_dag_free(void *dag_ctx) {
    cg_dag_ctx_t *ctx = (cg_dag_ctx_t *)dag_ctx;
    if (!ctx) return;
    for (int i = 0; i < ctx->block_count; i++) {
        free(ctx->blocks[i].pred);
    }
    free(ctx);
}

/*===========================================================================
 * Dominator Tree Construction (Cooper-Harvey-Kennedy algorithm)
 *
 * Used by SSA pass to compute dominance frontiers for phi placement.
 * Simple, iterative algorithm that converges quickly.
 *===========================================================================*/

static int intersect(const cg_dag_ctx_t *ctx, int b1, int b2) {
    int f1 = b1, f2 = b2;
    int limit = ctx->block_count + 2;
    while (f1 != f2 && limit-- > 0) {
        while (f1 > f2 && f1 >= 0 && f1 < ctx->block_count)
            f1 = ctx->blocks[f1].idom;
        while (f2 > f1 && f2 >= 0 && f2 < ctx->block_count)
            f2 = ctx->blocks[f2].idom;
    }
    return (f1 >= 0 && f1 < ctx->block_count) ? f1 : 0;
}

void cg_dag_compute_dominators(void *dag_ctx) {
    cg_dag_ctx_t *ctx = (cg_dag_ctx_t *)dag_ctx;
    if (!ctx || ctx->block_count == 0) return;

    /* Initialize: entry block dominates itself */
    for (int i = 0; i < ctx->block_count; i++) {
        ctx->blocks[i].idom = -1;
    }
    ctx->blocks[0].idom = 0;

    /* Iterate until convergence */
    bool changed = true;
    int max_iter = ctx->block_count * 2 + 10;
    while (changed) {
        changed = false;
        if (--max_iter <= 0) break;
        /* Process all blocks except entry in reverse postorder
         * (for simplicity, use forward order which still converges) */
        for (int b = 1; b < ctx->block_count; b++) {
            cg_basic_block_t *bb = &ctx->blocks[b];

            /* Find first processed predecessor */
            int new_idom = -1;
            for (int p = 0; p < bb->pred_count; p++) {
                int pred = bb->pred[p];
                if (pred >= 0 && pred < ctx->block_count &&
                    ctx->blocks[pred].idom >= 0) {
                    new_idom = pred;
                    break;
                }
            }
            if (new_idom < 0) continue;

            /* Intersect with remaining processed predecessors */
            for (int p = 0; p < bb->pred_count; p++) {
                int pred = bb->pred[p];
                if (pred == new_idom) continue;
                if (pred >= 0 && pred < ctx->block_count &&
                    ctx->blocks[pred].idom >= 0) {
                    new_idom = intersect(ctx, pred, new_idom);
                }
            }

            if (bb->idom != new_idom) {
                bb->idom = new_idom;
                changed = true;
            }
        }
    }

    /* Compute dominator tree depths */
    for (int i = 0; i < ctx->block_count; i++) {
        int depth = 0;
        int b = i;
        while (b != 0 && b >= 0 && b < ctx->block_count &&
               ctx->blocks[b].idom != b) {
            depth++;
            b = ctx->blocks[b].idom;
            if (depth > ctx->block_count) break; /* safety */
        }
        ctx->blocks[i].dom_depth = depth;
    }
}

void cg_dag_dump(const void *dag_ctx, FILE *out) {
    const cg_dag_ctx_t *ctx = (const cg_dag_ctx_t *)dag_ctx;
    if (!ctx || !out) return;

    fprintf(out, "; === DAG: %d basic blocks ===\n", ctx->block_count);
    for (int i = 0; i < ctx->block_count; i++) {
        const cg_basic_block_t *bb = &ctx->blocks[i];
        fprintf(out, "; BB%d: %d nodes, idom=BB%d", i, bb->node_count, bb->idom);
        if (bb->succ_count > 0) {
            fprintf(out, ", succ=[");
            for (int s = 0; s < bb->succ_count; s++) {
                if (s > 0) fprintf(out, ",");
                fprintf(out, "BB%d", bb->succ[s]);
            }
            fprintf(out, "]");
        }
        if (bb->pred_count > 0) {
            fprintf(out, ", pred=[");
            for (int p = 0; p < bb->pred_count; p++) {
                if (p > 0) fprintf(out, ",");
                fprintf(out, "BB%d", bb->pred[p]);
            }
            fprintf(out, "]");
        }
        fprintf(out, "\n");
    }
}
