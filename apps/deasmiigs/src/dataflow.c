/**
 * @file dataflow.c
 * @brief Data flow analysis for disassembly
 *
 * Implements:
 * - Register value tracking (constants, memory, computed)
 * - Forward dataflow analysis
 * - Value source classification
 *
 * Part of Sprint 1.2 modularization.
 */

#include "disasm_internal.h"
#include <stdlib.h>
#include <string.h>

static bool is_code_addr(const disasm_context_t *ctx, uint32_t addr) {
    if (!ctx || !ctx->is_code) return false;
    if (addr < ctx->base_address) return false;
    uint32_t off = addr - ctx->base_address;
    if (off >= ctx->data_size) return false;
    return (ctx->is_code[off / 8] & (1 << (off % 8))) != 0;
}

static void seed_unknown_state(dataflow_state_t *s, uint32_t addr) {
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->addr = addr;
    s->valid = true;
    s->seeded = true;   /* ledger DSM-09 */
    s->a.source = VAL_UNKNOWN;
    s->x.source = VAL_UNKNOWN;
    s->y.source = VAL_UNKNOWN;
    s->dp.source = VAL_UNKNOWN;
}

static bool reg_value_equal(const reg_value_t *a, const reg_value_t *b) {
    if (!a || !b) return false;
    return a->source == b->source &&
           a->value == b->value &&
           a->mem_addr == b->mem_addr;
}

static bool merge_reg_value(reg_value_t *dst, const reg_value_t *src) {
    if (!dst || !src) return false;
    if (reg_value_equal(dst, src)) return false;
    if (dst->source == VAL_UNKNOWN && dst->value == 0 && dst->mem_addr == 0 &&
        dst->def_addr == 0) {
        return false;
    }
    dst->source = VAL_UNKNOWN;
    dst->value = 0;
    dst->mem_addr = 0;
    dst->def_addr = 0;
    return true;
}

static bool merge_dataflow_state(dataflow_state_t *dst, const dataflow_state_t *src) {
    bool changed = false;

    if (!dst || !src) return false;
    if (!dst->valid) {
        *dst = *src;
        dst->valid = true;
        return true;
    }

    changed |= merge_reg_value(&dst->a, &src->a);
    changed |= merge_reg_value(&dst->x, &src->x);
    changed |= merge_reg_value(&dst->y, &src->y);
    changed |= merge_reg_value(&dst->dp, &src->dp);
    return changed;
}

static void cpu_state_for_addr(const disasm_context_t *ctx, uint32_t addr, cpu_state_t *out) {
    if (!ctx || !out) return;
    *out = ctx->cpu_state;

    if (!ctx->state_map || addr < ctx->base_address) return;
    uint32_t off = addr - ctx->base_address;
    if (off >= ctx->data_size) return;

    uint8_t mask = ctx->state_map[off];
    if (mask == 0) return;

    uint8_t idx = 0;
    while (idx < 8 && (mask & (1u << idx)) == 0) idx++;
    if (idx < 8) {
        out->m_flag = (idx & 1) != 0;
        out->x_flag = (idx & 2) != 0;
        out->e32_flag = (idx & 4) != 0;
    }
}

static bool in_range_addr(const disasm_context_t *ctx, uint32_t addr) {
    return ctx &&
           addr >= ctx->base_address &&
           addr < ctx->base_address + ctx->data_size;
}

/*===========================================================================
 * Data Flow State Management
 *===========================================================================*/

/**
 * Get or create dataflow state using hash table for O(1) lookup
 */
dataflow_state_t* get_dataflow_state(disasm_context_t *ctx, uint32_t addr) {
    if (!ctx->dataflow_hash || ctx->dataflow_hash_size == 0) {
        /* Fallback to linear search if hash not initialized */
        for (size_t i = 0; i < ctx->dataflow_capacity; i++) {
            if (ctx->dataflow[i].valid && ctx->dataflow[i].addr == addr) {
                return &ctx->dataflow[i];
            }
        }
        for (size_t i = 0; i < ctx->dataflow_capacity; i++) {
            if (!ctx->dataflow[i].valid) {
                ctx->dataflow[i].addr = addr;
                ctx->dataflow[i].valid = true;
                return &ctx->dataflow[i];
            }
        }
        return NULL;
    }

    /* Hash lookup with linear probing */
    size_t mask = ctx->dataflow_hash_size - 1;
    size_t slot = (size_t)(addr * 2654435761U) & mask;  /* Golden ratio hash */

    for (size_t probe = 0; probe < ctx->dataflow_hash_size; probe++) {
        size_t idx = (slot + probe) & mask;
        uint32_t stored = ctx->dataflow_hash[idx];

        if (stored == UINT32_MAX) {
            /* Empty slot - find a dataflow entry to use */
            for (size_t i = 0; i < ctx->dataflow_capacity; i++) {
                if (!ctx->dataflow[i].valid) {
                    ctx->dataflow[i].addr = addr;
                    ctx->dataflow[i].valid = true;
                    ctx->dataflow_hash[idx] = (uint32_t)i;
                    return &ctx->dataflow[i];
                }
            }
            return NULL;  /* No space in dataflow array */
        }

        if (stored < ctx->dataflow_capacity &&
            ctx->dataflow[stored].valid &&
            ctx->dataflow[stored].addr == addr) {
            return &ctx->dataflow[stored];
        }
    }

    return NULL;  /* Hash table full */
}

/*===========================================================================
 * Dataflow Update
 *===========================================================================*/

/**
 * Update register state based on instruction
 */
void update_dataflow(disasm_context_t *ctx, uint32_t addr,
                     uint8_t opcode, const uint8_t *operand_bytes,
                     dataflow_state_t *in_state, dataflow_state_t *out_state,
                     const cpu_state_t *cpu) {
    (void)ctx;  /* Currently unused but may be needed for future enhancements */

    /* Copy input state to output */
    if (in_state) {
        *out_state = *in_state;
    }
    out_state->addr = addr;
    out_state->valid = true;

    /* Determine immediate operand sizes based on CPU flags */
    bool m16 = cpu && !cpu->m_flag;  /* 16-bit accumulator if m_flag is clear */
    bool x16 = cpu && !cpu->x_flag;  /* 16-bit index if x_flag is clear */

    /* Track common operations */
    switch (opcode) {
        /* LDA immediate */
        case 0xA9:
            out_state->a.source = VAL_CONSTANT;
            if (m16) {
                out_state->a.value = operand_bytes[0] | (operand_bytes[1] << 8);
            } else {
                out_state->a.value = operand_bytes[0];
            }
            out_state->a.def_addr = addr;
            break;

        /* LDX immediate */
        case 0xA2:
            out_state->x.source = VAL_CONSTANT;
            if (x16) {
                out_state->x.value = operand_bytes[0] | (operand_bytes[1] << 8);
            } else {
                out_state->x.value = operand_bytes[0];
            }
            out_state->x.def_addr = addr;
            break;

        /* LDY immediate */
        case 0xA0:
            out_state->y.source = VAL_CONSTANT;
            if (x16) {
                out_state->y.value = operand_bytes[0] | (operand_bytes[1] << 8);
            } else {
                out_state->y.value = operand_bytes[0];
            }
            out_state->y.def_addr = addr;
            break;

        /* LDA absolute/zp */
        case 0xAD: case 0xA5:
            out_state->a.source = VAL_MEMORY;
            out_state->a.mem_addr = operand_bytes[0] | (opcode == 0xAD ? (operand_bytes[1] << 8) : 0);
            out_state->a.def_addr = addr;
            break;

        /* TAX - transfer A to X */
        case 0xAA:
            out_state->x = out_state->a;
            out_state->x.def_addr = addr;
            break;

        /* TAY - transfer A to Y */
        case 0xA8:
            out_state->y = out_state->a;
            out_state->y.def_addr = addr;
            break;

        /* TXA - transfer X to A */
        case 0x8A:
            out_state->a = out_state->x;
            out_state->a.def_addr = addr;
            break;

        /* TYA - transfer Y to A */
        case 0x98:
            out_state->a = out_state->y;
            out_state->a.def_addr = addr;
            break;

        /* INX/DEX */
        case 0xE8: case 0xCA:
            if (out_state->x.source == VAL_CONSTANT) {
                out_state->x.value += (opcode == 0xE8) ? 1 : -1;
            } else {
                out_state->x.source = VAL_COMPUTED;
            }
            out_state->x.def_addr = addr;
            break;

        /* INY/DEY */
        case 0xC8: case 0x88:
            if (out_state->y.source == VAL_CONSTANT) {
                out_state->y.value += (opcode == 0xC8) ? 1 : -1;
            } else {
                out_state->y.source = VAL_COMPUTED;
            }
            out_state->y.def_addr = addr;
            break;

        /* PHA - push A */
        case 0x48:
            /* A goes to stack, can't track easily */
            break;

        /* PLA - pull A */
        case 0x68:
            out_state->a.source = VAL_STACK;
            out_state->a.def_addr = addr;
            break;

        /* TCD - transfer C to DP */
        case 0x5B:
            if (out_state->a.source == VAL_CONSTANT) {
                out_state->dp.source = VAL_CONSTANT;
                out_state->dp.value = out_state->a.value;
            } else {
                out_state->dp.source = VAL_COMPUTED;
            }
            out_state->dp.def_addr = addr;
            break;

        default:
            /* Ledger DSM-10.  This arm marked A computed for exactly five
             * IMMEDIATE ALU opcodes.  Every other instruction that writes A --
             * `LDA abs,X`, `LDA (dp),Y`, the non-immediate ALU forms, the
             * shifts, XBA, PLB, PLD, TSC/TDC -- fell through leaving the
             * PREVIOUS constant in place, and that stale value was then printed
             * as an annotation.  A wrong constant stated as fact is worse than
             * no annotation: the reader has no way to tell it from a real one.
             *
             * The write set is handled below, from the opcode table, rather
             * than by extending this list -- the same move DSM-10's first half
             * made for index-register reads, and for the same reason. */
            break;
    }

    /* Anything this function did not model explicitly, but which the opcode
     * table says WRITES a register, becomes COMPUTED -- i.e. known-unknown.
     * A register the switch did handle has its def_addr set to this address
     * already, so it is left alone. */
    uint8_t reg_usage = get_opcode_reg_usage(opcode);
    if ((reg_usage & REG_A_WRITE) && out_state->a.def_addr != addr) {
        out_state->a.source = VAL_COMPUTED;
        out_state->a.def_addr = addr;
    }
    if ((reg_usage & REG_X_WRITE) && out_state->x.def_addr != addr) {
        out_state->x.source = VAL_COMPUTED;
        out_state->x.def_addr = addr;
    }
    if ((reg_usage & REG_Y_WRITE) && out_state->y.def_addr != addr) {
        out_state->y.source = VAL_COMPUTED;
        out_state->y.def_addr = addr;
    }
}

/*===========================================================================
 * Dataflow Computation
 *===========================================================================*/

/**
 * Perform data flow analysis on code
 */
void compute_dataflow(disasm_context_t *ctx) {
    if (ctx->dataflow_computed) return;
    if (!ctx->is_code) return;

    /* Allocate dataflow states */
    ctx->dataflow_capacity = ctx->data_size;
    ctx->dataflow = (dataflow_state_t*)alloc_zero(
        ctx->dataflow_capacity * sizeof(dataflow_state_t));
    if (!ctx->dataflow) return;

    /* Initialize hash table for O(1) state lookup */
    /* Round capacity up to next power of 2 with 50% load factor */
    size_t hash_size = 256;
    while (hash_size < ctx->dataflow_capacity * 2) hash_size *= 2;
    ctx->dataflow_hash_size = hash_size;
    ctx->dataflow_hash = (uint32_t*)malloc(hash_size * sizeof(uint32_t));
    if (ctx->dataflow_hash) {
        for (size_t i = 0; i < hash_size; i++) {
            ctx->dataflow_hash[i] = UINT32_MAX;  /* Empty marker */
        }
    }

    /* Worklist of addresses requiring transfer/propagation. */
    size_t queue_cap = ctx->data_size > 0 ? ctx->data_size : 1;
    uint32_t *queue = (uint32_t*)malloc(queue_cap * sizeof(uint32_t));
    uint8_t *queued = (uint8_t*)alloc_zero((ctx->data_size + 7) / 8);
    size_t q_head = 0, q_tail = 0;

    if (!queue || !queued) {
        free(queue);
        free(queued);
        return;
    }

#define ENQUEUE_ADDR(_addr) do { \
        uint32_t _a = (_addr); \
        if (is_code_addr(ctx, _a)) { \
            uint32_t _off = _a - ctx->base_address; \
            uint8_t _mask = (uint8_t)(1u << (_off % 8)); \
            if ((queued[_off / 8] & _mask) == 0) { \
                if (q_tail >= queue_cap) { \
                    size_t _new_cap = queue_cap * 2; \
                    uint32_t *_new_q = (uint32_t*)realloc(queue, _new_cap * sizeof(uint32_t)); \
                    if (_new_q) { \
                        queue = _new_q; \
                        queue_cap = _new_cap; \
                    } \
                } \
                if (q_tail < queue_cap) { \
                    queue[q_tail++] = _a; \
                    queued[_off / 8] |= _mask; \
                } \
            } \
        } \
    } while (0)

#define DEQUEUE_ADDR(_out) do { \
        (_out) = queue[q_head++]; \
        { \
            uint32_t _off = (_out) - ctx->base_address; \
            queued[_off / 8] &= (uint8_t)~(1u << (_off % 8)); \
        } \
    } while (0)

    /* Seed analysis at primary entry and discovered function entries. */
    if (is_code_addr(ctx, ctx->base_address)) {
        dataflow_state_t *entry = get_dataflow_state(ctx, ctx->base_address);
        if (entry) seed_unknown_state(entry, ctx->base_address);
        ENQUEUE_ADDR(ctx->base_address);
    }
    for (size_t i = 0; i < ctx->block_count; i++) {
        if (!ctx->blocks[i].is_entry) continue;
        if (!is_code_addr(ctx, ctx->blocks[i].start)) continue;
        dataflow_state_t *entry = get_dataflow_state(ctx, ctx->blocks[i].start);
        if (entry && !entry->valid) seed_unknown_state(entry, ctx->blocks[i].start);
        ENQUEUE_ADDR(ctx->blocks[i].start);
    }

    while (q_head < q_tail) {
        uint32_t addr;
        DEQUEUE_ADDR(addr);

        if (!in_range_addr(ctx, addr) || !is_code_addr(ctx, addr)) continue;
        uint32_t offset = addr - ctx->base_address;

        dataflow_state_t *in_state = get_dataflow_state(ctx, addr);
        if (!in_state) continue;
        /* DSM-09: `valid` is true the moment the slot is ALLOCATED, so this
         * has to ask whether a state was ever put there. */
        if (!in_state->seeded) seed_unknown_state(in_state, addr);

        cpu_state_t cpu;
        cpu_state_for_addr(ctx, addr, &cpu);

        disasm_instr_t instr;
        int len = disasm_instruction_internal(ctx->data + offset,
                                              ctx->data_size - offset,
                                              addr, &cpu, ctx->options.cpu_target,
                                              &instr);
        if (len <= 0) continue;

        dataflow_state_t out_state = {0};
        update_dataflow(ctx, addr, ctx->data[offset],
                        ctx->data + offset + 1, in_state, &out_state, &cpu);

        const opcode_info_t *info = lib65816_get_opcode(ctx->data[offset]);

        /* Calls clobber register assumptions at return site unless modeled. */
        if (info && (info->flags & F_CALL)) {
            out_state.a.source = VAL_UNKNOWN;
            out_state.x.source = VAL_UNKNOWN;
            out_state.y.source = VAL_UNKNOWN;
            out_state.dp.source = VAL_UNKNOWN;
        }

        uint32_t succ_addrs[2] = {0, 0};
        size_t succ_count = 0;
        uint32_t next_addr = addr + (uint32_t)len;

        if (info && (info->flags & (F_BRANCH | F_JUMP | F_CALL))) {
            uint32_t target = 0;
            if (instr.addr_mode == AM_RELATIVE) {
                int8_t rel = (int8_t)instr.operand;
                target = addr + (uint32_t)len + (int32_t)rel;
            } else if (instr.addr_mode == AM_RELATIVE_LONG) {
                int16_t rel = (int16_t)instr.operand;
                target = addr + (uint32_t)len + (int32_t)rel;
            } else if (instr.addr_mode == AM_ABSOLUTE) {
                target = (ctx->base_address & 0xFF0000) | instr.operand;
            } else if (instr.addr_mode == AM_ABSOLUTE_LONG) {
                target = instr.operand;
            }

            if ((info->flags & F_BRANCH) && !(info->flags & F_INDIRECT)) {
                if (in_range_addr(ctx, target)) succ_addrs[succ_count++] = target;
                if (in_range_addr(ctx, next_addr)) succ_addrs[succ_count++] = next_addr;
            } else if ((info->flags & F_JUMP) && !(info->flags & F_INDIRECT)) {
                if (in_range_addr(ctx, target)) succ_addrs[succ_count++] = target;
            } else if (info->flags & F_CALL) {
                if (in_range_addr(ctx, next_addr)) succ_addrs[succ_count++] = next_addr;
            }
        } else if (!info || ((info->flags & (F_RETURN | F_STOP)) == 0)) {
            if (in_range_addr(ctx, next_addr)) succ_addrs[succ_count++] = next_addr;
        }

        for (size_t si = 0; si < succ_count; si++) {
            uint32_t succ = succ_addrs[si];
            if (!is_code_addr(ctx, succ)) continue;

            dataflow_state_t *succ_state = get_dataflow_state(ctx, succ);
            if (!succ_state) continue;
            /* DSM-09: first ARRIVAL, not first allocation.  Testing `valid`
             * here meant this branch never ran, and the merge below folded a
             * blank all-unknown state over every computed one -- so the
             * analysis produced correct out-states and discarded all of them. */
            if (!succ_state->seeded) {
                *succ_state = out_state;
                succ_state->addr = succ;
                succ_state->valid = true;
                succ_state->seeded = true;
                ENQUEUE_ADDR(succ);
                continue;
            }

            if (merge_dataflow_state(succ_state, &out_state)) {
                succ_state->addr = succ;
                ENQUEUE_ADDR(succ);
            }
        }
    }

    free(queue);
    free(queued);

#undef ENQUEUE_ADDR
#undef DEQUEUE_ADDR

    ctx->dataflow_computed = true;
}

/*===========================================================================
 * Utility Functions
 *===========================================================================*/

/**
 * Get string description of value source
 */
const char* value_source_str(value_source_t src) {
    switch (src) {
        case VAL_CONSTANT: return "const";
        case VAL_MEMORY:   return "mem";
        case VAL_COMPUTED: return "computed";
        case VAL_STACK:    return "stack";
        default:           return "?";
    }
}
