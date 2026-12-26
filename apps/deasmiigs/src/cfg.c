/**
 * @file cfg.c
 * @brief Control Flow Graph analysis (V2 enhanced)
 *
 * Implements:
 * - CFG building (basic blocks with types, edges)
 * - Loop detection (FOR, WHILE, DO-WHILE, infinite)
 * - Call graph construction
 * - Dominator tree computation
 * - Instruction classification helpers
 *
 * Part of Sprint 1.2 modularization.
 * V2 enhancements: block types, richer edge types, loop header/latch flags.
 */

#include "disasm_internal.h"
#include <stdlib.h>
#include <string.h>

/*===========================================================================
 * Instruction Classification Helpers (V2)
 *===========================================================================*/

/**
 * Check if instruction is a conditional branch
 */
bool is_branch_instr(uint8_t opcode) {
    switch (opcode) {
        case 0x10: case 0x30: /* BPL, BMI */
        case 0x50: case 0x70: /* BVC, BVS */
        case 0x90: case 0xB0: /* BCC, BCS */
        case 0xD0: case 0xF0: /* BNE, BEQ */
            return true;
        default:
            return false;
    }
}

/**
 * Check if instruction is unconditional jump (including BRA/BRL)
 */
bool is_jump_instr(uint8_t opcode) {
    switch (opcode) {
        case 0x4C: /* JMP abs */
        case 0x5C: /* JML long */
        case 0x6C: /* JMP (abs) */
        case 0x7C: /* JMP (abs,X) */
        case 0xDC: /* JML [abs] */
        case 0x80: /* BRA */
        case 0x82: /* BRL */
            return true;
        default:
            return false;
    }
}

/**
 * Check if instruction is a return
 */
bool is_return_instr(uint8_t opcode) {
    switch (opcode) {
        case 0x40: /* RTI */
        case 0x60: /* RTS */
        case 0x6B: /* RTL */
            return true;
        default:
            return false;
    }
}

/**
 * Check if instruction is a call
 */
bool is_call_instr(uint8_t opcode) {
    switch (opcode) {
        case 0x20: /* JSR abs */
        case 0x22: /* JSL long */
        case 0xFC: /* JSR (abs,X) */
            return true;
        default:
            return false;
    }
}

/**
 * Determine block type from terminating instruction
 */
block_type_t get_block_type_from_opcode(uint8_t opcode, bool is_entry) {
    if (is_entry) return BB_ENTRY;
    if (is_return_instr(opcode)) return BB_EXIT;
    if (is_branch_instr(opcode)) return BB_BRANCH;
    if (is_jump_instr(opcode)) {
        /* Computed jumps use JMP (abs,X) - potential switch */
        if (opcode == 0x7C) return BB_SWITCH;
        return BB_JUMP;
    }
    if (is_call_instr(opcode)) return BB_CALL;
    return BB_NORMAL;
}

/*===========================================================================
 * CFG Building
 *===========================================================================*/

/**
 * Add an edge to the control flow graph
 */
void add_cfg_edge(disasm_context_t *ctx, uint32_t from, uint32_t to,
                  edge_type_t type) {
    if (!ctx->edges) {
        ctx->edge_capacity = 128;
        ctx->edges = (cfg_edge_t*)alloc_zero(ctx->edge_capacity * sizeof(cfg_edge_t));
    }

    if (ctx->edge_count >= ctx->edge_capacity) {
        size_t new_cap = ctx->edge_capacity * 2;
        cfg_edge_t *new_arr = (cfg_edge_t*)realloc_safe(ctx->edges,
                                  new_cap * sizeof(cfg_edge_t));
        if (!new_arr) return;
        ctx->edges = new_arr;
        ctx->edge_capacity = new_cap;
    }

    cfg_edge_t *e = &ctx->edges[ctx->edge_count++];
    e->from_addr = from;
    e->to_addr = to;
    e->type = type;
}

/**
 * Add a basic block to the CFG (V2 enhanced)
 */
void add_basic_block(disasm_context_t *ctx, uint32_t start, uint32_t end,
                     bool is_entry, bool is_exit) {
    if (!ctx->blocks) {
        ctx->block_capacity = 64;
        ctx->blocks = (basic_block_t*)alloc_zero(ctx->block_capacity * sizeof(basic_block_t));
    }

    /* Check if block already exists */
    for (size_t i = 0; i < ctx->block_count; i++) {
        if (ctx->blocks[i].start == start) {
            /* Update end if larger */
            if (end > ctx->blocks[i].end) {
                ctx->blocks[i].end = end;
            }
            ctx->blocks[i].is_entry |= is_entry;
            ctx->blocks[i].is_exit |= is_exit;
            /* Update type if more specific */
            if (is_entry) ctx->blocks[i].type = BB_ENTRY;
            else if (is_exit && ctx->blocks[i].type == BB_NORMAL)
                ctx->blocks[i].type = BB_EXIT;
            return;
        }
    }

    if (ctx->block_count >= ctx->block_capacity) {
        size_t new_cap = ctx->block_capacity * 2;
        basic_block_t *new_arr = (basic_block_t*)realloc_safe(ctx->blocks,
                                     new_cap * sizeof(basic_block_t));
        if (!new_arr) return;
        ctx->blocks = new_arr;
        ctx->block_capacity = new_cap;
    }

    basic_block_t *b = &ctx->blocks[ctx->block_count++];
    memset(b, 0, sizeof(basic_block_t));  /* Zero all fields */
    b->start = start;
    b->end = end;
    b->is_entry = is_entry;
    b->is_exit = is_exit;

    /* Set block type based on flags */
    if (is_entry) b->type = BB_ENTRY;
    else if (is_exit) b->type = BB_EXIT;
    else b->type = BB_NORMAL;

    /* Initialize dominator to undefined */
    b->idom = -1;
}

/**
 * Add a basic block with explicit type (V2)
 */
void add_basic_block_typed(disasm_context_t *ctx, uint32_t start, uint32_t end,
                           block_type_t type) {
    if (!ctx->blocks) {
        ctx->block_capacity = 64;
        ctx->blocks = (basic_block_t*)alloc_zero(ctx->block_capacity * sizeof(basic_block_t));
    }

    /* Check if block already exists */
    for (size_t i = 0; i < ctx->block_count; i++) {
        if (ctx->blocks[i].start == start) {
            if (end > ctx->blocks[i].end) {
                ctx->blocks[i].end = end;
            }
            /* Keep the more specific type */
            if (type != BB_NORMAL) ctx->blocks[i].type = type;
            ctx->blocks[i].is_entry |= (type == BB_ENTRY);
            ctx->blocks[i].is_exit |= (type == BB_EXIT);
            return;
        }
    }

    if (ctx->block_count >= ctx->block_capacity) {
        size_t new_cap = ctx->block_capacity * 2;
        basic_block_t *new_arr = (basic_block_t*)realloc_safe(ctx->blocks,
                                     new_cap * sizeof(basic_block_t));
        if (!new_arr) return;
        ctx->blocks = new_arr;
        ctx->block_capacity = new_cap;
    }

    basic_block_t *b = &ctx->blocks[ctx->block_count++];
    memset(b, 0, sizeof(basic_block_t));
    b->start = start;
    b->end = end;
    b->type = type;
    b->is_entry = (type == BB_ENTRY);
    b->is_exit = (type == BB_EXIT);
    b->idom = -1;
}

/*===========================================================================
 * Loop Detection (V2 enhanced)
 *===========================================================================*/

/**
 * Mark block as loop header or latch (V2)
 */
static void mark_loop_blocks(disasm_context_t *ctx, uint32_t header_addr,
                             uint32_t latch_addr, uint32_t loop_id) {
    for (size_t i = 0; i < ctx->block_count; i++) {
        basic_block_t *b = &ctx->blocks[i];
        if (header_addr >= b->start && header_addr <= b->end) {
            b->is_loop_header = true;
            b->loop_id = loop_id;
        }
        if (latch_addr >= b->start && latch_addr <= b->end) {
            b->is_loop_latch = true;
            if (b->loop_id == 0) b->loop_id = loop_id;
        }
    }
}

/**
 * Update loop depth for blocks inside a loop
 */
static void update_loop_depth(disasm_context_t *ctx, uint32_t header_addr,
                              uint32_t tail_addr) {
    for (size_t i = 0; i < ctx->block_count; i++) {
        basic_block_t *b = &ctx->blocks[i];
        /* Block is inside loop if its address range overlaps [header, tail] */
        if (b->start >= header_addr && b->end <= tail_addr) {
            b->loop_depth++;
        }
    }
}

/**
 * Detect loops by finding back edges in the CFG (V2 enhanced)
 */
void detect_loops(disasm_context_t *ctx) {
    if (!ctx->loops) {
        ctx->loop_capacity = 32;
        ctx->loops = (loop_info_t*)alloc_zero(ctx->loop_capacity * sizeof(loop_info_t));
    }

    /* Find back edges in CFG (edge where to_addr <= from_addr).
     *
     * Only control-transfer edges within a routine (conditional branch
     * taken, unconditional branch, jump) can form a loop.  EDGE_CALL,
     * EDGE_RETURN, and EDGE_FALL_THROUGH must be excluded: a subroutine
     * defined before its caller yields a backward EDGE_CALL whose
     * to_addr <= from_addr, which would otherwise be misclassified as a
     * spurious loop back-edge. */
    for (size_t i = 0; i < ctx->edge_count; i++) {
        cfg_edge_t *e = &ctx->edges[i];
        bool is_control_edge = (e->type == EDGE_BRANCH_TAKEN ||
                                e->type == EDGE_UNCONDITIONAL ||
                                e->type == EDGE_JUMP);
        if (is_control_edge && e->to_addr <= e->from_addr) {
            /* This is a back edge - indicates a loop */
            if (ctx->loop_count >= ctx->loop_capacity) {
                size_t new_cap = ctx->loop_capacity * 2;
                loop_info_t *new_arr = (loop_info_t*)realloc_safe(ctx->loops,
                                           new_cap * sizeof(loop_info_t));
                if (!new_arr) continue;
                ctx->loops = new_arr;
                ctx->loop_capacity = new_cap;
            }

            loop_info_t *loop = &ctx->loops[ctx->loop_count];
            /* Zero the whole slot: the initial block is alloc_zero'd but the
             * realloc-grown tail is not, so fields we don't explicitly set
             * (nesting_level, branch_opcode, test_addr, ...) would otherwise be
             * read uninitialized once loop_count exceeds the initial capacity. */
            memset(loop, 0, sizeof(*loop));
            loop->header_addr = e->to_addr;
            loop->tail_addr = e->from_addr;

            /* Determine loop type */
            if (e->type == EDGE_UNCONDITIONAL || e->type == EDGE_JUMP) {
                loop->type = LOOP_INFINITE;
                loop->exit_addr = 0;
            } else if (e->type == EDGE_BRANCH_TAKEN) {
                /* Check if it's a counted loop (DEX/DEY -> BNE) */
                uint32_t offset = e->from_addr - ctx->base_address;
                if (offset >= 1 && offset < ctx->data_size) {
                    uint8_t prev_opcode = ctx->data[offset - 1];
                    /* DEX = 0xCA, DEY = 0x88, DEC A = 0x3A */
                    if (prev_opcode == 0xCA || prev_opcode == 0x88 || prev_opcode == 0x3A) {
                        loop->type = LOOP_FOR;
                    } else {
                        /* Distinguish WHILE from DO_WHILE:
                         * WHILE: condition at loop header (test before body)
                         * DO_WHILE: condition at tail (test after body) */
                        uint32_t header_offset = e->to_addr - ctx->base_address;
                        if (header_offset < ctx->data_size) {
                            uint8_t header_opcode = ctx->data[header_offset];
                            if (is_branch_instr(header_opcode)) {
                                loop->type = LOOP_WHILE;
                            } else {
                                loop->type = LOOP_DO_WHILE;
                            }
                        } else {
                            loop->type = LOOP_DO_WHILE;
                        }
                    }
                } else {
                    loop->type = LOOP_DO_WHILE;
                }

                /* Find exit edge (fall-through from branch or branch-not-taken) */
                for (size_t j = 0; j < ctx->edge_count; j++) {
                    if (ctx->edges[j].from_addr == e->from_addr &&
                        (ctx->edges[j].type == EDGE_FALL_THROUGH ||
                         ctx->edges[j].type == EDGE_BRANCH_NOT)) {
                        loop->exit_addr = ctx->edges[j].to_addr;
                        break;
                    }
                }
            }

            /* Mark header and latch blocks (V2) */
            uint32_t loop_id = (uint32_t)(ctx->loop_count + 1);
            mark_loop_blocks(ctx, loop->header_addr, loop->tail_addr, loop_id);

            /* Update loop depth for contained blocks */
            update_loop_depth(ctx, loop->header_addr, loop->tail_addr);

            ctx->loop_count++;
        }
    }
}

/*===========================================================================
 * Call Graph Construction
 *===========================================================================*/

static void add_call_edge(disasm_context_t *ctx, uint32_t caller, uint32_t callee,
                          bool is_jsl) {
    /* Check for duplicates */
    for (size_t i = 0; i < ctx->call_edge_count; i++) {
        if (ctx->call_edges[i].caller == caller &&
            ctx->call_edges[i].callee == callee) {
            return;
        }
    }

    if (!ctx->call_edges) {
        ctx->call_edge_capacity = 64;
        ctx->call_edges = (call_edge_t*)alloc_zero(
            ctx->call_edge_capacity * sizeof(call_edge_t));
    }

    if (ctx->call_edge_count >= ctx->call_edge_capacity) {
        size_t new_cap = ctx->call_edge_capacity * 2;
        call_edge_t *new_arr = (call_edge_t*)realloc_safe(ctx->call_edges,
                                   new_cap * sizeof(call_edge_t));
        if (!new_arr) return;
        ctx->call_edges = new_arr;
        ctx->call_edge_capacity = new_cap;
    }

    call_edge_t *e = &ctx->call_edges[ctx->call_edge_count++];
    e->caller = caller;
    e->callee = callee;
    e->is_jsl = is_jsl;
}

static void add_function(disasm_context_t *ctx, uint32_t addr) {
    /* Check for duplicates */
    for (size_t i = 0; i < ctx->function_count; i++) {
        if (ctx->functions[i] == addr) return;
    }

    if (!ctx->functions) {
        ctx->function_capacity = 32;
        ctx->functions = (uint32_t*)alloc_zero(
            ctx->function_capacity * sizeof(uint32_t));
    }

    if (ctx->function_count >= ctx->function_capacity) {
        size_t new_cap = ctx->function_capacity * 2;
        uint32_t *new_arr = (uint32_t*)realloc_safe(ctx->functions,
                                new_cap * sizeof(uint32_t));
        if (!new_arr) return;
        ctx->functions = new_arr;
        ctx->function_capacity = new_cap;
    }

    ctx->functions[ctx->function_count++] = addr;
}

/**
 * Build call graph from CFG edges
 */
void build_call_graph(disasm_context_t *ctx) {
    /* Build call graph from CFG edges */
    for (size_t i = 0; i < ctx->edge_count; i++) {
        cfg_edge_t *e = &ctx->edges[i];
        if (e->type == EDGE_CALL) {
            /* Determine if JSL or JSR by checking opcode */
            uint32_t offset = e->from_addr - ctx->base_address;
            bool is_jsl = false;
            if (offset < ctx->data_size) {
                is_jsl = (ctx->data[offset] == 0x22);  /* JSL = 0x22, JSR = 0x20 */
            }

            add_call_edge(ctx, e->from_addr, e->to_addr, is_jsl);
            add_function(ctx, e->to_addr);
        }
    }

    /* Also add entry point as a function */
    if (ctx->block_count > 0) {
        for (size_t i = 0; i < ctx->block_count; i++) {
            if (ctx->blocks[i].is_entry) {
                add_function(ctx, ctx->blocks[i].start);
            }
        }
    }

    /* Sort functions by address */
    if (ctx->function_count > 1) {
        for (size_t i = 0; i < ctx->function_count - 1; i++) {
            for (size_t j = i + 1; j < ctx->function_count; j++) {
                if (ctx->functions[j] < ctx->functions[i]) {
                    uint32_t tmp = ctx->functions[i];
                    ctx->functions[i] = ctx->functions[j];
                    ctx->functions[j] = tmp;
                }
            }
        }
    }
}

/*===========================================================================
 * Call Graph Queries
 *===========================================================================*/

/**
 * Count callers for a function
 */
size_t count_callers(disasm_context_t *ctx, uint32_t func_addr) {
    size_t count = 0;
    for (size_t i = 0; i < ctx->call_edge_count; i++) {
        if (ctx->call_edges[i].callee == func_addr) count++;
    }
    return count;
}

/**
 * Count callees from a call site
 */
size_t count_callees(disasm_context_t *ctx, uint32_t caller_addr) {
    size_t count = 0;
    for (size_t i = 0; i < ctx->call_edge_count; i++) {
        if (ctx->call_edges[i].caller == caller_addr) count++;
    }
    return count;
}

/*===========================================================================
 * Dominator Analysis
 *===========================================================================*/

/**
 * Find the block index containing an address
 */
int find_block_index(disasm_context_t *ctx, uint32_t addr) {
    for (size_t i = 0; i < ctx->block_count; i++) {
        if (addr >= ctx->blocks[i].start && addr <= ctx->blocks[i].end) {
            return (int)i;
        }
    }
    return -1;
}

/**
 * Check if there's an edge from block i to block j
 */
static bool has_edge(disasm_context_t *ctx, int from_idx, int to_idx) {
    if (from_idx < 0 || to_idx < 0) return false;

    uint32_t from_end = ctx->blocks[from_idx].end;
    uint32_t to_start = ctx->blocks[to_idx].start;

    for (size_t i = 0; i < ctx->edge_count; i++) {
        cfg_edge_t *e = &ctx->edges[i];
        /* Edge from the end of from_block to start of to_block */
        if (e->from_addr >= ctx->blocks[from_idx].start &&
            e->from_addr <= from_end &&
            e->to_addr == to_start) {
            return true;
        }
    }
    return false;
}

/**
 * Compute dominators using iterative algorithm
 */
void compute_dominators(disasm_context_t *ctx) {
    if (ctx->block_count == 0) return;
    if (ctx->dom_tree_computed) return;

    size_t n = ctx->block_count;

    /* Allocate immediate dominator array */
    ctx->idom = (int32_t*)alloc_zero(n * sizeof(int32_t));
    if (!ctx->idom) return;

    /* Initialize: entry block dominates itself, others undefined */
    for (size_t i = 0; i < n; i++) {
        ctx->idom[i] = -1;  /* Undefined */
    }

    /* Find entry block (first block with is_entry set) */
    int entry_idx = -1;
    for (size_t i = 0; i < n; i++) {
        if (ctx->blocks[i].is_entry) {
            entry_idx = (int)i;
            break;
        }
    }
    if (entry_idx < 0) entry_idx = 0;  /* Default to first block */

    ctx->idom[entry_idx] = entry_idx;  /* Entry dominates itself */

    /* Iterative dominator computation (simplified algorithm) */
    bool changed = true;
    int iterations = 0;
    const int max_iterations = 100;  /* Prevent infinite loops */

    while (changed && iterations < max_iterations) {
        changed = false;
        iterations++;

        for (size_t b = 0; b < n; b++) {
            if ((int)b == entry_idx) continue;  /* Skip entry */

            /* Find predecessors of block b */
            int new_idom = -1;
            for (size_t p = 0; p < n; p++) {
                if (has_edge(ctx, (int)p, (int)b)) {
                    /* p is a predecessor of b */
                    if (ctx->idom[p] != -1) {
                        if (new_idom == -1) {
                            new_idom = (int)p;
                        } else {
                            /* Intersect: find common dominator.  Blocks are in
                             * address order, not reverse-postorder, so the
                             * finger walk isn't guaranteed to converge on an
                             * irreducible/back-edge CFG.  Cap the iterations
                             * (each step moves a finger up the idom tree, depth
                             * < n) so a malformed CFG can't hang the
                             * disassembler; on non-convergence treat the idom
                             * as undefined. */
                            /* Ledger DSM-24.  The OUTER loop was capped
                             * against non-convergence; the INNER walks
                             * were not, and that is where it hangs.
                             * The entry block is its own dominator
                             * (`idom[entry] = entry`), so once a finger
                             * reaches it `finger = idom[finger]` never
                             * changes -- and if the other finger is
                             * numerically below it the `>` test stays
                             * true forever.  The outer guard never gets
                             * a turn.  Measured on a real Apple module
                             * (`GSToolbox/FontMgr/scale.asm`, 59 blocks,
                             * 80 edges): the disassembler never finished,
                             * 400 seconds and counting.
                             *
                             * Stop climbing when a finger cannot move --
                             * that is the self-dominating entry, or a
                             * -1 -- and abandon the intersect when an
                             * outer pass moves neither, which is the
                             * documented "treat the idom as undefined"
                             * outcome this code already intended. */
                            int finger1 = new_idom;
                            int finger2 = (int)p;
                            int guard = 0;
                            int cap = (int)(2 * n + 8);
                            while (finger1 != finger2 && guard++ < cap) {
                                int was1 = finger1, was2 = finger2;
                                while (finger1 > finger2 && finger1 != -1) {
                                    int up = ctx->idom[finger1];
                                    if (up == finger1) break;  /* entry */
                                    finger1 = up;
                                }
                                while (finger2 > finger1 && finger2 != -1) {
                                    int up = ctx->idom[finger2];
                                    if (up == finger2) break;  /* entry */
                                    finger2 = up;
                                }
                                if (finger1 == was1 && finger2 == was2) break;
                            }
                            new_idom = (finger1 == finger2) ? finger1 : -1;
                        }
                    }
                }
            }

            if (new_idom != -1 && ctx->idom[b] != new_idom) {
                ctx->idom[b] = new_idom;
                changed = true;
            }
        }
    }

    ctx->dom_tree_computed = 1;
}

/**
 * Check if block a dominates block b
 */
bool block_dominates(disasm_context_t *ctx, size_t a, size_t b) {
    if (!ctx->idom) return false;
    if (a == b) return true;

    /* Walk up the dominator tree from b */
    int current = (int)b;
    int max_steps = (int)ctx->block_count + 1;  /* Prevent infinite loop */

    while (current != -1 && max_steps-- > 0) {
        if (ctx->idom[current] == (int)a) return true;
        if (ctx->idom[current] == current) break;  /* Reached entry */
        current = ctx->idom[current];
    }

    return false;
}

/**
 * Get dominator tree depth of a block
 */
int get_dom_depth(disasm_context_t *ctx, int block_idx) {
    if (block_idx < 0 || !ctx->idom) return 0;

    int depth = 0;
    int current = block_idx;
    int max_steps = (int)ctx->block_count + 1;

    while (ctx->idom[current] != current && max_steps-- > 0) {
        depth++;
        current = ctx->idom[current];
        if (current == -1) break;
    }

    return depth;
}
