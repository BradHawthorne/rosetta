/**
 * @file ir.c
 * @brief Intermediate Representation implementation
 *
 * Provides IR generation, analysis, and output for 65816 code.
 *
 * Part of the Project Rosetta Toolchain v2.0.0
 * Sprint 8.2 - Intermediate Representation
 */

#include "ir.h"
#include "disasm_internal.h"
#include "lib65816_cpu.h"
#include "platform_compat.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/*===========================================================================
 * Operation Name Tables
 *===========================================================================*/

static const char *g_op_names[IR_OP_COUNT] = {
    [IR_OP_NOP]       = "nop",
    [IR_OP_LOAD]      = "load",
    [IR_OP_STORE]     = "store",
    [IR_OP_MOVE]      = "move",
    [IR_OP_CONST]     = "const",
    [IR_OP_PUSH]      = "push",
    [IR_OP_POP]       = "pop",
    [IR_OP_EXCHANGE]  = "xchg",
    [IR_OP_ADD]       = "add",
    [IR_OP_SUB]       = "sub",
    [IR_OP_INC]       = "inc",
    [IR_OP_DEC]       = "dec",
    [IR_OP_MUL]       = "mul",
    [IR_OP_DIV]       = "div",
    [IR_OP_MOD]       = "mod",
    [IR_OP_NEG]       = "neg",
    [IR_OP_AND]       = "and",
    [IR_OP_OR]        = "or",
    [IR_OP_XOR]       = "xor",
    [IR_OP_NOT]       = "not",
    [IR_OP_SHL]       = "shl",
    [IR_OP_SHR]       = "shr",
    [IR_OP_ASR]       = "asr",
    [IR_OP_ROL]       = "rol",
    [IR_OP_ROR]       = "ror",
    [IR_OP_CMP]       = "cmp",
    [IR_OP_TEST]      = "test",
    [IR_OP_BRANCH]    = "br",
    [IR_OP_JUMP]      = "jmp",
    [IR_OP_CALL]      = "call",
    [IR_OP_RETURN]    = "ret",
    [IR_OP_JUMP_TABLE] = "jmptbl",
    [IR_OP_TOOLBOX]   = "toolbox",
    [IR_OP_GSOS]      = "gsos",
    [IR_OP_PRODOS]    = "prodos",
    [IR_OP_INTERRUPT] = "int",
    [IR_OP_WAIT]      = "wait",
    [IR_OP_SET_FLAG]  = "setf",
    [IR_OP_CLEAR_FLAG] = "clrf",
    [IR_OP_SET_MODE]  = "setm",
    [IR_OP_MEMCPY]    = "memcpy",
    [IR_OP_MEMSET]    = "memset",
    [IR_OP_PHI]       = "phi",
    [IR_OP_DATA]      = "data",
    [IR_OP_LABEL]     = "label",
    [IR_OP_COMMENT]   = "comment"
};

static const char *g_reg_names[IR_REG_COUNT] = {
    [IR_REG_NONE] = "none",
    [IR_REG_A]    = "A",
    [IR_REG_X]    = "X",
    [IR_REG_Y]    = "Y",
    [IR_REG_S]    = "S",
    [IR_REG_D]    = "D",
    [IR_REG_DBR]  = "DBR",
    [IR_REG_PBR]  = "PBR",
    [IR_REG_P]    = "P",
    [IR_REG_PC]   = "PC",
    [IR_REG_C]    = "C",
    [IR_REG_Z]    = "Z",
    [IR_REG_N]    = "N",
    [IR_REG_V]    = "V",
    [IR_REG_TEMP] = "t"
};

static const char *g_cond_names[] = {
    [IR_COND_ALWAYS] = "",
    [IR_COND_EQ]     = "eq",
    [IR_COND_NE]     = "ne",
    [IR_COND_LT]     = "lt",
    [IR_COND_LE]     = "le",
    [IR_COND_GT]     = "gt",
    [IR_COND_GE]     = "ge",
    [IR_COND_LTU]    = "ltu",
    [IR_COND_LEU]    = "leu",
    [IR_COND_GTU]    = "gtu",
    [IR_COND_GEU]    = "geu",
    [IR_COND_NEG]    = "neg",
    [IR_COND_POS]    = "pos",
    [IR_COND_OVF]    = "ovf",
    [IR_COND_NOVF]   = "novf"
};

static void print_json_string(FILE *fp, const char *str) {
    const unsigned char *p = (const unsigned char *)(str ? str : "");
    fputc('"', fp);
    while (*p) {
        switch (*p) {
            case '\"': fputs("\\\"", fp); break;
            case '\\': fputs("\\\\", fp); break;
            case '\b': fputs("\\b", fp); break;
            case '\f': fputs("\\f", fp); break;
            case '\n': fputs("\\n", fp); break;
            case '\r': fputs("\\r", fp); break;
            case '\t': fputs("\\t", fp); break;
            default:
                if (*p < 0x20) {
                    fprintf(fp, "\\u%04X", (unsigned int)*p);
                } else {
                    fputc((char)*p, fp);
                }
                break;
        }
        p++;
    }
    fputc('"', fp);
}

/*===========================================================================
 * String Utilities
 *===========================================================================*/

const char *ir_op_name(ir_op_t op) {
    if (op >= 0 && op < IR_OP_COUNT) {
        return g_op_names[op];
    }
    return "unknown";
}

const char *ir_reg_name(ir_reg_t reg) {
    if (reg >= 0 && reg < IR_REG_COUNT) {
        return g_reg_names[reg];
    }
    return "?";
}

const char *ir_cond_name(ir_cond_t cond) {
    if (cond >= 0 && cond <= IR_COND_NOVF) {
        return g_cond_names[cond];
    }
    return "?";
}

/*===========================================================================
 * Operation Classification
 *===========================================================================*/

bool ir_op_is_branch(ir_op_t op) {
    return op == IR_OP_BRANCH || op == IR_OP_JUMP || op == IR_OP_JUMP_TABLE;
}

bool ir_op_is_call(ir_op_t op) {
    return op == IR_OP_CALL || op == IR_OP_TOOLBOX ||
           op == IR_OP_GSOS || op == IR_OP_PRODOS;
}

bool ir_op_is_terminator(ir_op_t op) {
    return ir_op_is_branch(op) || ir_op_is_call(op) ||
           op == IR_OP_RETURN || op == IR_OP_INTERRUPT;
}

/*===========================================================================
 * Memory Allocation
 *===========================================================================*/

ir_module_t *ir_module_create(const char *name) {
    ir_module_t *module = calloc(1, sizeof(ir_module_t));
    if (!module) return NULL;

    if (name) {
        module->name = strdup(name);
    }

    return module;
}

void ir_module_free(ir_module_t *module) {
    if (!module) return;

    /* Free functions */
    ir_func_t *func = module->functions;
    while (func) {
        ir_func_t *next = func->next;

        /* Free blocks in function */
        for (int i = 0; i < func->block_count; i++) {
            ir_block_t *block = func->blocks[i];
            if (block) {
                /* Free instructions */
                ir_inst_t *inst = block->first_inst;
                while (inst) {
                    ir_inst_t *next_inst = inst->next;
                    free(inst->use_temps);
                    free(inst);
                    inst = next_inst;
                }

                /* Free predecessor/successor arrays */
                free(block->preds);
                free(block->succs);
                free(block->dom_children);
                free(block);
            }
        }
        free(func->blocks);
        free((void *)func->name);
        free(func);
        func = next;
    }

    free((void *)module->name);
    free((void *)module->source_file);
    free(module);
}

ir_func_t *ir_func_create(ir_module_t *module, const char *name, uint32_t entry_addr) {
    ir_func_t *func = calloc(1, sizeof(ir_func_t));
    if (!func) return NULL;

    if (name) {
        func->name = strdup(name);
    }
    func->entry_addr = entry_addr;
    func->block_capacity = 16;
    func->blocks = calloc(func->block_capacity, sizeof(ir_block_t *));

    /* Add to module's function list */
    if (module) {
        func->next = module->functions;
        module->functions = func;
        module->func_count++;
    }

    return func;
}

ir_block_t *ir_block_create(ir_func_t *func, int id, uint32_t start_addr) {
    ir_block_t *block = calloc(1, sizeof(ir_block_t));
    if (!block) return NULL;

    block->id = id;
    block->start_addr = start_addr;
    block->pred_capacity = 4;
    block->succ_capacity = 4;
    block->preds = calloc(block->pred_capacity, sizeof(ir_block_t *));
    block->succs = calloc(block->succ_capacity, sizeof(ir_block_t *));

    /* Add to function */
    if (func) {
        if (func->block_count >= func->block_capacity) {
            func->block_capacity *= 2;
            func->blocks = realloc(func->blocks,
                                   func->block_capacity * sizeof(ir_block_t *));
        }
        func->blocks[func->block_count++] = block;

        if (func->block_count == 1) {
            func->entry_block = block;
            block->is_entry = true;
        }
    }

    return block;
}

ir_inst_t *ir_inst_add(ir_block_t *block, ir_op_t op) {
    ir_inst_t *inst = calloc(1, sizeof(ir_inst_t));
    if (!inst) return NULL;

    inst->op = op;
    inst->def_temp = -1;

    /* Add to block's instruction list */
    if (block) {
        inst->prev = block->last_inst;
        if (block->last_inst) {
            block->last_inst->next = inst;
        } else {
            block->first_inst = inst;
        }
        block->last_inst = inst;
        block->inst_count++;
    }

    return inst;
}

void ir_block_add_pred(ir_block_t *block, ir_block_t *pred) {
    if (!block || !pred) return;

    if (block->pred_count >= block->pred_capacity) {
        block->pred_capacity *= 2;
        block->preds = realloc(block->preds,
                               block->pred_capacity * sizeof(ir_block_t *));
    }
    block->preds[block->pred_count++] = pred;
}

void ir_block_add_succ(ir_block_t *block, ir_block_t *succ) {
    if (!block || !succ) return;

    if (block->succ_count >= block->succ_capacity) {
        block->succ_capacity *= 2;
        block->succs = realloc(block->succs,
                               block->succ_capacity * sizeof(ir_block_t *));
    }
    block->succs[block->succ_count++] = succ;
}

/*===========================================================================
 * 65816 to IR Conversion
 *===========================================================================*/

/**
 * Map 65816 mnemonic to IR operation
 */
static ir_op_t mnemonic_to_ir_op(mnemonic_t mnem) {
    switch (mnem) {
        /* Load operations */
        case I_LDA: case I_LDX: case I_LDY:
            return IR_OP_LOAD;

        /* Store operations */
        case I_STA: case I_STX: case I_STY:
        case I_STZ:
            return IR_OP_STORE;

        /* Transfer operations */
        case I_TAX: case I_TAY: case I_TXA: case I_TYA:
        case I_TXS: case I_TSX: case I_TXY: case I_TYX:
        case I_TCD: case I_TDC: case I_TCS: case I_TSC:
            return IR_OP_MOVE;

        /* Stack push */
        case I_PHA: case I_PHX: case I_PHY:
        case I_PHP: case I_PHB: case I_PHD: case I_PHK:
        case I_PEA: case I_PEI: case I_PER:
            return IR_OP_PUSH;

        /* Stack pull */
        case I_PLA: case I_PLX: case I_PLY:
        case I_PLP: case I_PLB: case I_PLD:
            return IR_OP_POP;

        /* Exchange */
        case I_XBA: case I_XCE:
            return IR_OP_EXCHANGE;

        /* Arithmetic */
        case I_ADC:
            return IR_OP_ADD;
        case I_SBC:
            return IR_OP_SUB;
        case I_INC: case I_INX: case I_INY:
            return IR_OP_INC;
        case I_DEC: case I_DEX: case I_DEY:
            return IR_OP_DEC;

        /* Logical */
        case I_AND:
            return IR_OP_AND;
        case I_ORA:
            return IR_OP_OR;
        case I_EOR:
            return IR_OP_XOR;
        case I_ASL:
            return IR_OP_SHL;
        case I_LSR:
            return IR_OP_SHR;
        case I_ROL:
            return IR_OP_ROL;
        case I_ROR:
            return IR_OP_ROR;

        /* Compare */
        case I_CMP: case I_CPX: case I_CPY:
            return IR_OP_CMP;
        case I_BIT: case I_TSB: case I_TRB:
            return IR_OP_TEST;

        /* Branches */
        case I_BRA: case I_BRL:
            return IR_OP_JUMP;
        case I_BCC: case I_BCS: case I_BEQ: case I_BNE:
        case I_BMI: case I_BPL: case I_BVC: case I_BVS:
            return IR_OP_BRANCH;

        /* Jumps */
        case I_JMP: case I_JML:
            return IR_OP_JUMP;

        /* Calls */
        case I_JSR: case I_JSL:
            return IR_OP_CALL;

        /* Returns */
        case I_RTS: case I_RTL: case I_RTI:
            return IR_OP_RETURN;

        /* Flag operations */
        case I_SEC: case I_SED: case I_SEI:
            return IR_OP_SET_FLAG;
        case I_CLC: case I_CLD: case I_CLI: case I_CLV:
            return IR_OP_CLEAR_FLAG;
        case I_REP: case I_SEP:
            return IR_OP_SET_MODE;

        /* Interrupts */
        case I_BRK: case I_COP:
            return IR_OP_INTERRUPT;
        case I_WAI: case I_STP:
            return IR_OP_WAIT;

        /* No operation */
        case I_NOP: case I_WDM:
            return IR_OP_NOP;

        /* Block moves */
        case I_MVP: case I_MVN:
            return IR_OP_MEMCPY;

        default:
            return IR_OP_NOP;
    }
}

/**
 * Get the destination register for a mnemonic
 */
static ir_reg_t get_dest_reg(mnemonic_t mnem) {
    switch (mnem) {
        case I_LDA: case I_PLA: case I_TXA: case I_TYA:
        case I_ADC: case I_SBC: case I_AND: case I_ORA:
        case I_EOR: case I_ASL: case I_LSR: case I_ROL:
        case I_ROR: case I_TSC: case I_TDC: case I_XBA:
            return IR_REG_A;

        case I_LDX: case I_PLX: case I_TAX: case I_TYX:
        case I_TSX: case I_INX: case I_DEX:
            return IR_REG_X;

        case I_LDY: case I_PLY: case I_TAY: case I_TXY:
        case I_INY: case I_DEY:
            return IR_REG_Y;

        case I_TXS: case I_TCS:
            return IR_REG_S;

        case I_TCD:
            return IR_REG_D;

        case I_PLD:
            return IR_REG_D;

        case I_PLB:
            return IR_REG_DBR;

        case I_PLP:
            return IR_REG_P;

        default:
            return IR_REG_NONE;
    }
}

/**
 * Get the source register for a mnemonic
 */
static ir_reg_t get_src_reg(mnemonic_t mnem) {
    switch (mnem) {
        case I_STA: case I_PHA: case I_TAX: case I_TAY:
        case I_TCS: case I_TCD: case I_CMP:
            return IR_REG_A;

        case I_STX: case I_PHX: case I_TXA: case I_TXY:
        case I_TXS: case I_CPX:
            return IR_REG_X;

        case I_STY: case I_PHY: case I_TYA: case I_TYX:
        case I_CPY:
            return IR_REG_Y;

        case I_TSX: case I_TSC:
            return IR_REG_S;

        case I_TDC:
            return IR_REG_D;

        case I_PHD:
            return IR_REG_D;

        case I_PHB:
            return IR_REG_DBR;

        case I_PHK:
            return IR_REG_PBR;

        case I_PHP:
            return IR_REG_P;

        default:
            return IR_REG_NONE;
    }
}

/**
 * Map branch mnemonic to condition code
 */
static ir_cond_t branch_to_cond(mnemonic_t mnem) {
    switch (mnem) {
        case I_BEQ: return IR_COND_EQ;
        case I_BNE: return IR_COND_NE;
        case I_BCC: return IR_COND_LTU;  /* Carry clear = unsigned less */
        case I_BCS: return IR_COND_GEU;  /* Carry set = unsigned greater/equal */
        case I_BMI: return IR_COND_NEG;
        case I_BPL: return IR_COND_POS;
        case I_BVC: return IR_COND_NOVF;
        case I_BVS: return IR_COND_OVF;
        case I_BRA: case I_BRL:
            return IR_COND_ALWAYS;
        default:
            return IR_COND_ALWAYS;
    }
}

ir_inst_t *ir_from_disasm(ir_block_t *block, const disasm_instr_t *instr,
                          const cpu_state_t *state) {
    if (!block || !instr) return NULL;

    ir_op_t op = mnemonic_to_ir_op(instr->mnemonic);
    ir_inst_t *ir = ir_inst_add(block, op);
    if (!ir) return NULL;

    /* Copy original instruction info */
    ir->address = instr->address;
    ir->orig_mnemonic = instr->mnemonic;
    ir->orig_addr_mode = instr->addr_mode;
    ir->orig_size = instr->byte_count;

    /* Determine register width from CPU state */
    int a_width = (state && state->m_flag) ? 8 : 16;
    int xy_width = (state && state->x_flag) ? 8 : 16;

    /* Set up destination operand */
    ir_reg_t dest_reg = get_dest_reg(instr->mnemonic);
    if (dest_reg != IR_REG_NONE) {
        ir->dest.type = IR_OPERAND_REG;
        ir->dest.value.reg = dest_reg;
        ir->dest.width = (dest_reg == IR_REG_A) ? a_width :
                         (dest_reg == IR_REG_X || dest_reg == IR_REG_Y) ? xy_width : 16;
    }

    /* Set up source operand based on addressing mode */
    ir_reg_t src_reg = get_src_reg(instr->mnemonic);

    switch (instr->addr_mode) {
        case AM_IMMEDIATE:
            if (src_reg != IR_REG_NONE) {
                /* Transfer instruction */
                ir->src1.type = IR_OPERAND_REG;
                ir->src1.value.reg = src_reg;
            } else {
                /* Immediate value */
                ir->src1.type = IR_OPERAND_IMM;
                ir->src1.value.imm = instr->operand;
                ir->src1.width = (op == IR_OP_LOAD) ?
                    ((instr->mnemonic == I_LDA) ? a_width : xy_width) : 8;
            }
            break;

        case AM_ACCUMULATOR:
            ir->src1.type = IR_OPERAND_REG;
            ir->src1.value.reg = IR_REG_A;
            ir->src1.width = a_width;
            /* Dest is also A for shifts/rotates */
            if (ir->dest.type == IR_OPERAND_NONE) {
                ir->dest.type = IR_OPERAND_REG;
                ir->dest.value.reg = IR_REG_A;
                ir->dest.width = a_width;
            }
            break;

        case AM_IMPLIED:
            if (src_reg != IR_REG_NONE) {
                ir->src1.type = IR_OPERAND_REG;
                ir->src1.value.reg = src_reg;
                ir->src1.width = (src_reg == IR_REG_A) ? a_width :
                                 (src_reg == IR_REG_X || src_reg == IR_REG_Y) ? xy_width : 16;
            }
            break;

        case AM_DIRECT_PAGE:
        case AM_ABSOLUTE:
        case AM_ABSOLUTE_LONG:
            ir->src1.type = IR_OPERAND_MEM;
            ir->src1.value.addr = instr->operand;
            ir->src1.width = (instr->addr_mode == AM_DIRECT_PAGE) ? 8 :
                             (instr->addr_mode == AM_ABSOLUTE) ? 16 : 24;
            break;

        case AM_DP_X:
        case AM_ABSOLUTE_X:
        case AM_ABSOLUTE_X_LONG:
            ir->src1.type = IR_OPERAND_INDEXED;
            ir->src1.value.addr = instr->operand;
            ir->src1.index_reg = IR_REG_X;
            break;

        case AM_DP_Y:
        case AM_ABSOLUTE_Y:
            ir->src1.type = IR_OPERAND_INDEXED;
            ir->src1.value.addr = instr->operand;
            ir->src1.index_reg = IR_REG_Y;
            break;

        case AM_DP_INDIRECT:
        case AM_ABSOLUTE_INDIRECT:
        case AM_DP_INDIRECT_LONG:
        case AM_ABSOLUTE_INDIRECT_LONG:
            ir->src1.type = IR_OPERAND_INDIRECT;
            ir->src1.value.addr = instr->operand;
            ir->src1.is_indirect = true;
            break;

        case AM_DP_INDIRECT_X:
            ir->src1.type = IR_OPERAND_INDIRECT;
            ir->src1.value.addr = instr->operand;
            ir->src1.index_reg = IR_REG_X;
            ir->src1.is_indirect = true;
            break;

        case AM_DP_INDIRECT_Y:
        case AM_DP_INDIRECT_LONG_Y:
            ir->src1.type = IR_OPERAND_INDIRECT;
            ir->src1.value.addr = instr->operand;
            ir->src1.index_reg = IR_REG_Y;
            ir->src1.is_indirect = true;
            break;

        case AM_STACK_RELATIVE:
            ir->src1.type = IR_OPERAND_STACK;
            ir->src1.value.stack_offset = instr->operand;
            break;

        case AM_SR_INDIRECT_Y:
            ir->src1.type = IR_OPERAND_STACK;
            ir->src1.value.stack_offset = instr->operand;
            ir->src1.index_reg = IR_REG_Y;
            ir->src1.is_indirect = true;
            break;

        case AM_RELATIVE:
        case AM_RELATIVE_LONG:
            /* Branch target */
            ir->src1.type = IR_OPERAND_LABEL;
            ir->src1.value.addr = instr->address + instr->byte_count +
                                  (int16_t)instr->operand;
            ir->cond = branch_to_cond(instr->mnemonic);
            break;

        default:
            break;
    }

    /* Copy label and comment if present */
    if (instr->label) {
        ir->symbol = instr->label;
    }
    if (instr->comment) {
        ir->comment = instr->comment;
    }

    return ir;
}

/*===========================================================================
 * Pattern Detection
 *===========================================================================*/

/**
 * Check if an instruction sequence is a toolbox call
 * Pattern: LDX #$xxxx; JSL $E10000
 */
static bool detect_toolbox_call(ir_block_t *block, ir_inst_t *inst) {
    if (!inst || !inst->next) return false;
    (void)block;

    /* Look for LDX #imm followed by JSL $E10000 */
    if (inst->orig_mnemonic == I_LDX &&
        inst->orig_addr_mode == AM_IMMEDIATE &&
        inst->next->orig_mnemonic == I_JSL) {

        ir_inst_t *jsl = inst->next;
        if (jsl->src1.type == IR_OPERAND_MEM &&
            jsl->src1.value.addr == 0xE10000) {
            /* Found toolbox call - merge into single IR instruction */
            jsl->op = IR_OP_TOOLBOX;
            jsl->toolbox_num = (uint16_t)inst->src1.value.imm;
            return true;
        }
    }
    return false;
}

/**
 * Check if an instruction sequence is a GS/OS call
 * Pattern: JSL $E100A8; DW callnum; DD parmaddr
 */
static bool detect_gsos_call(ir_block_t *block, ir_inst_t *inst) {
    if (!inst) return false;
    (void)block;

    if (inst->orig_mnemonic == I_JSL &&
        inst->src1.type == IR_OPERAND_MEM &&
        inst->src1.value.addr == 0xE100A8) {
        /* This is a GS/OS call - the call number follows */
        inst->op = IR_OP_GSOS;
        return true;
    }
    return false;
}

void ir_detect_patterns(ir_module_t *module) {
    if (!module) return;

    for (ir_func_t *func = module->functions; func; func = func->next) {
        for (int i = 0; i < func->block_count; i++) {
            ir_block_t *block = func->blocks[i];
            if (!block) continue;

            for (ir_inst_t *inst = block->first_inst; inst; inst = inst->next) {
                detect_toolbox_call(block, inst);
                detect_gsos_call(block, inst);
            }
        }
    }
}

/*===========================================================================
 * Analysis Functions
 *===========================================================================*/

void ir_compute_dominators(ir_func_t *func) {
    if (!func || !func->entry_block) return;

    /* Simple iterative dominator computation */
    /* Initialize: dom(entry) = {entry}, dom(n) = all nodes */
    func->entry_block->idom = NULL;  /* Entry has no dominator */

    bool changed = true;
    while (changed) {
        changed = false;
        for (int i = 0; i < func->block_count; i++) {
            ir_block_t *block = func->blocks[i];
            if (!block || block == func->entry_block) continue;

            /* Find new immediate dominator from predecessors */
            ir_block_t *new_idom = NULL;
            for (int p = 0; p < block->pred_count; p++) {
                ir_block_t *pred = block->preds[p];
                if (!pred) continue;

                if (new_idom == NULL) {
                    new_idom = pred;
                } else {
                    /* Find common dominator - simplified */
                    /* In full implementation, use intersection */
                }
            }

            if (block->idom != new_idom) {
                block->idom = new_idom;
                changed = true;
            }
        }
    }
}

void ir_compute_liveness(ir_func_t *func) {
    if (!func) return;

    /* Initialize use/def sets for each block */
    for (int i = 0; i < func->block_count; i++) {
        ir_block_t *block = func->blocks[i];
        if (!block) continue;

        block->def = 0;
        block->use = 0;

        for (ir_inst_t *inst = block->first_inst; inst; inst = inst->next) {
            /* Record uses (before def in this block) */
            if (inst->src1.type == IR_OPERAND_REG && inst->src1.value.reg < 64) {
                if (!(block->def & (1ULL << inst->src1.value.reg))) {
                    block->use |= (1ULL << inst->src1.value.reg);
                }
            }
            if (inst->src2.type == IR_OPERAND_REG && inst->src2.value.reg < 64) {
                if (!(block->def & (1ULL << inst->src2.value.reg))) {
                    block->use |= (1ULL << inst->src2.value.reg);
                }
            }

            /* Record defs */
            if (inst->dest.type == IR_OPERAND_REG && inst->dest.value.reg < 64) {
                block->def |= (1ULL << inst->dest.value.reg);
            }
        }
    }

    /* Iterative dataflow for liveness */
    bool changed = true;
    while (changed) {
        changed = false;
        /* Process blocks in reverse order */
        for (int i = func->block_count - 1; i >= 0; i--) {
            ir_block_t *block = func->blocks[i];
            if (!block) continue;

            /* live_out = union of live_in of successors */
            uint64_t new_out = 0;
            for (int s = 0; s < block->succ_count; s++) {
                if (block->succs[s]) {
                    new_out |= block->succs[s]->live_in;
                }
            }

            /* live_in = use | (live_out - def) */
            uint64_t new_in = block->use | (new_out & ~block->def);

            if (block->live_in != new_in || block->live_out != new_out) {
                block->live_in = new_in;
                block->live_out = new_out;
                changed = true;
            }
        }
    }
}

void ir_detect_loops(ir_func_t *func) {
    if (!func) return;

    /* Simple back-edge detection */
    /* A back edge is an edge from B to A where A dominates B */
    for (int i = 0; i < func->block_count; i++) {
        ir_block_t *block = func->blocks[i];
        if (!block) continue;

        for (int s = 0; s < block->succ_count; s++) {
            ir_block_t *succ = block->succs[s];
            if (!succ) continue;

            /* Check if successor dominates this block (back edge) */
            ir_block_t *dom = block->idom;
            while (dom) {
                if (dom == succ) {
                    /* Found back edge - succ is loop header */
                    succ->is_loop_header = true;
                    break;
                }
                dom = dom->idom;
            }
        }
    }

    /* Compute loop depth (simplified - just mark headers) */
    for (int i = 0; i < func->block_count; i++) {
        ir_block_t *block = func->blocks[i];
        if (!block) continue;

        if (block->is_loop_header) {
            block->loop_depth = 1;
        }
    }
}

/*===========================================================================
 * Output Functions
 *===========================================================================*/

static void print_operand(const ir_operand_t *op, FILE *fp) {
    if (!op || !fp) return;

    switch (op->type) {
        case IR_OPERAND_NONE:
            break;

        case IR_OPERAND_REG:
            fprintf(fp, "%s", ir_reg_name(op->value.reg));
            if (op->width && op->width != 16) {
                fprintf(fp, ".%d", op->width);
            }
            break;

        case IR_OPERAND_IMM:
            if (op->value.imm < 0) {
                fprintf(fp, "#-%lld", (long long)-op->value.imm);
            } else {
                fprintf(fp, "#$%llX", (unsigned long long)op->value.imm);
            }
            break;

        case IR_OPERAND_MEM:
            fprintf(fp, "[$%06X]", op->value.addr);
            break;

        case IR_OPERAND_STACK:
            fprintf(fp, "[S+%d]", op->value.stack_offset);
            break;

        case IR_OPERAND_INDIRECT:
            fprintf(fp, "*[$%04X]", op->value.addr);
            if (op->index_reg != IR_REG_NONE) {
                fprintf(fp, "+%s", ir_reg_name(op->index_reg));
            }
            break;

        case IR_OPERAND_INDEXED:
            fprintf(fp, "[$%04X+%s]", op->value.addr, ir_reg_name(op->index_reg));
            break;

        case IR_OPERAND_LABEL:
            fprintf(fp, "L_%06X", op->value.addr);
            break;

        case IR_OPERAND_TEMP:
            fprintf(fp, "t%d", op->value.temp_num);
            break;

        case IR_OPERAND_BLOCK:
            fprintf(fp, "BB%d", op->value.block_id);
            break;
    }
}

void ir_print_instruction(const ir_inst_t *inst, FILE *fp) {
    if (!inst || !fp) return;

    /* Address */
    fprintf(fp, "  %06X: ", inst->address);

    /* Operation with condition */
    if (inst->cond != IR_COND_ALWAYS && inst->cond != 0) {
        fprintf(fp, "%s.%s ", ir_op_name(inst->op), ir_cond_name(inst->cond));
    } else {
        fprintf(fp, "%-8s ", ir_op_name(inst->op));
    }

    /* Destination */
    if (inst->dest.type != IR_OPERAND_NONE) {
        print_operand(&inst->dest, fp);
        if (inst->src1.type != IR_OPERAND_NONE) {
            fprintf(fp, " <- ");
        }
    }

    /* Sources */
    if (inst->src1.type != IR_OPERAND_NONE) {
        print_operand(&inst->src1, fp);
    }
    if (inst->src2.type != IR_OPERAND_NONE) {
        fprintf(fp, ", ");
        print_operand(&inst->src2, fp);
    }

    /* Special annotations */
    if (inst->op == IR_OP_TOOLBOX) {
        fprintf(fp, " ; Toolbox $%04X", inst->toolbox_num);
    } else if (inst->op == IR_OP_GSOS) {
        fprintf(fp, " ; GS/OS $%04X", inst->gsos_num);
    }

    /* Comment */
    if (inst->comment) {
        fprintf(fp, " ; %s", inst->comment);
    }

    fprintf(fp, "\n");
}

void ir_print_block(const ir_block_t *block, FILE *fp) {
    if (!block || !fp) return;

    fprintf(fp, "BB%d:", block->id);
    if (block->label) {
        fprintf(fp, " (%s)", block->label);
    }
    if (block->is_entry) {
        fprintf(fp, " [entry]");
    }
    if (block->is_exit) {
        fprintf(fp, " [exit]");
    }
    if (block->is_loop_header) {
        fprintf(fp, " [loop header]");
    }
    fprintf(fp, "\n");

    /* Predecessors */
    if (block->pred_count > 0) {
        fprintf(fp, "  ; preds: ");
        for (int i = 0; i < block->pred_count; i++) {
            if (i > 0) fprintf(fp, ", ");
            fprintf(fp, "BB%d", block->preds[i]->id);
        }
        fprintf(fp, "\n");
    }

    /* Instructions */
    for (ir_inst_t *inst = block->first_inst; inst; inst = inst->next) {
        ir_print_instruction(inst, fp);
    }

    /* Successors */
    if (block->succ_count > 0) {
        fprintf(fp, "  ; succs: ");
        for (int i = 0; i < block->succ_count; i++) {
            if (i > 0) fprintf(fp, ", ");
            fprintf(fp, "BB%d", block->succs[i]->id);
        }
        fprintf(fp, "\n");
    }

    fprintf(fp, "\n");
}

void ir_print_function(const ir_func_t *func, FILE *fp) {
    if (!func || !fp) return;

    fprintf(fp, "function %s @ $%06X", func->name ? func->name : "unknown",
            func->entry_addr);

    if (func->is_leaf) fprintf(fp, " [leaf]");
    if (func->is_toolbox_stub) fprintf(fp, " [toolbox]");
    if (func->is_gsos_stub) fprintf(fp, " [gsos]");
    if (func->is_interrupt_handler) fprintf(fp, " [irq]");

    fprintf(fp, " {\n");

    for (int i = 0; i < func->block_count; i++) {
        ir_print_block(func->blocks[i], fp);
    }

    fprintf(fp, "}\n\n");
}

void ir_print(const ir_module_t *module, FILE *fp) {
    if (!module || !fp) return;

    fprintf(fp, "; IR Module: %s\n", module->name ? module->name : "unnamed");
    if (module->source_file) {
        fprintf(fp, "; Source: %s\n", module->source_file);
    }
    fprintf(fp, "; Functions: %d, Blocks: %d, Instructions: %d\n\n",
            module->func_count, module->total_blocks, module->total_instructions);

    for (ir_func_t *func = module->functions; func; func = func->next) {
        ir_print_function(func, fp);
    }
}

void ir_print_json(const ir_module_t *module, FILE *fp) {
    if (!module || !fp) return;

    fprintf(fp, "{\n");
    fprintf(fp, "  \"name\": ");
    print_json_string(fp, module->name ? module->name : "unnamed");
    fprintf(fp, ",\n");
    fprintf(fp, "  \"functions\": [\n");

    bool first_func = true;
    for (ir_func_t *func = module->functions; func; func = func->next) {
        if (!first_func) fprintf(fp, ",\n");
        first_func = false;

        fprintf(fp, "    {\n");
        fprintf(fp, "      \"name\": ");
        print_json_string(fp, func->name ? func->name : "unknown");
        fprintf(fp, ",\n");
        fprintf(fp, "      \"entry_addr\": \"0x%06X\",\n", func->entry_addr);
        fprintf(fp, "      \"block_count\": %d,\n", func->block_count);
        fprintf(fp, "      \"is_leaf\": %s,\n", func->is_leaf ? "true" : "false");
        fprintf(fp, "      \"blocks\": [\n");

        for (int i = 0; i < func->block_count; i++) {
            ir_block_t *block = func->blocks[i];
            if (i > 0) fprintf(fp, ",\n");

            fprintf(fp, "        {\n");
            fprintf(fp, "          \"id\": %d,\n", block->id);
            fprintf(fp, "          \"start_addr\": \"0x%06X\",\n", block->start_addr);
            fprintf(fp, "          \"inst_count\": %d,\n", block->inst_count);
            fprintf(fp, "          \"is_loop_header\": %s\n",
                    block->is_loop_header ? "true" : "false");
            fprintf(fp, "        }");
        }

        fprintf(fp, "\n      ]\n");
        fprintf(fp, "    }");
    }

    fprintf(fp, "\n  ]\n");
    fprintf(fp, "}\n");
}

/*===========================================================================
 * High-level IR Building
 *===========================================================================*/

/**
 * Build a complete IR module from disassembled code
 *
 * This function converts the disassembled code into a higher-level
 * intermediate representation suitable for analysis and optimization.
 */
ir_module_t *ir_build_from_disasm(disasm_context_t *ctx) {
    if (!ctx) return NULL;

    /* Create the module */
    const char *name = ctx->options.input_file ?
                       ctx->options.input_file : "module";
    ir_module_t *module = ir_module_create(name);
    if (!module) return NULL;

    module->symbols = ctx->symbols;

    /* If no blocks analyzed, nothing to convert */
    if (ctx->block_count == 0) {
        return module;
    }

    /* Build function mapping: find function entry points */
    typedef struct {
        uint32_t entry_addr;
        size_t first_block_idx;
        size_t block_count;
        ir_func_t *ir_func;
    } func_map_t;

    func_map_t *func_map = NULL;
    size_t func_count = 0;
    size_t func_capacity = 0;

    /* Phase 1: Identify functions from entry blocks */
    for (size_t i = 0; i < ctx->block_count; i++) {
        basic_block_t *bb = &ctx->blocks[i];
        if (!bb->is_entry) continue;

        /* Add new function entry */
        if (func_count >= func_capacity) {
            size_t new_cap = func_capacity == 0 ? 16 : func_capacity * 2;
            func_map_t *new_map = realloc(func_map, new_cap * sizeof(func_map_t));
            if (!new_map) {
                free(func_map);
                ir_module_free(module);
                return NULL;
            }
            func_map = new_map;
            func_capacity = new_cap;
        }

        func_map[func_count].entry_addr = bb->start;
        func_map[func_count].first_block_idx = i;
        func_map[func_count].block_count = 0;
        func_map[func_count].ir_func = NULL;
        func_count++;
    }

    /* If no functions found, treat all code as one function */
    if (func_count == 0 && ctx->block_count > 0) {
        func_map = malloc(sizeof(func_map_t));
        if (!func_map) {
            ir_module_free(module);
            return NULL;
        }
        func_map[0].entry_addr = ctx->blocks[0].start;
        func_map[0].first_block_idx = 0;
        func_map[0].block_count = ctx->block_count;
        func_map[0].ir_func = NULL;
        func_count = 1;
        func_capacity = 1;
    }

    /* Phase 2: Count blocks per function */
    for (size_t f = 0; f < func_count; f++) {
        uint32_t next_func_addr = (f + 1 < func_count) ?
                                  func_map[f + 1].entry_addr : UINT32_MAX;

        for (size_t i = func_map[f].first_block_idx; i < ctx->block_count; i++) {
            if (ctx->blocks[i].start >= next_func_addr) break;
            func_map[f].block_count++;
        }
    }

    /* Phase 3: Create IR functions and blocks */
    for (size_t f = 0; f < func_count; f++) {
        char func_name[64];
        snprintf(func_name, sizeof(func_name), "func_%06X", func_map[f].entry_addr);

        /* Look up symbol name */
        const char *sym_name = symtab_name_for_value(ctx->symbols, func_map[f].entry_addr);
        if (sym_name) {
            snprintf(func_name, sizeof(func_name), "%s", sym_name);
        }

        ir_func_t *ir_func = ir_func_create(module, func_name, func_map[f].entry_addr);
        if (!ir_func) continue;

        func_map[f].ir_func = ir_func;

        /* Create IR blocks for each basic block */
        for (size_t b = 0; b < func_map[f].block_count; b++) {
            size_t bb_idx = func_map[f].first_block_idx + b;
            if (bb_idx >= ctx->block_count) break;

            basic_block_t *bb = &ctx->blocks[bb_idx];
            ir_block_t *ir_block = ir_block_create(ir_func, (int)b, bb->start);
            if (!ir_block) continue;

            ir_block->end_addr = bb->end;
            ir_block->is_loop_header = false;  /* Will be detected later */

            /* Disassemble and convert instructions in this block */
            if (ctx->data && bb->start >= ctx->base_address) {
                uint32_t offset = bb->start - ctx->base_address;
                uint32_t end_offset = bb->end - ctx->base_address;
                if (end_offset > ctx->data_size) end_offset = (uint32_t)ctx->data_size;

                cpu_state_t state;
                cpu_state_init(&state);
                /* Use bb->mflag/xflag if available */

                while (offset < end_offset) {
                    disasm_instr_t instr;
                    int bytes = disasm_instruction(ctx->data + offset,
                                                   ctx->data_size - offset,
                                                   ctx->base_address + offset,
                                                   &state, &instr);
                    if (bytes <= 0) break;

                    /* Convert to IR */
                    ir_from_disasm(ir_block, &instr, &state);

                    offset += (uint32_t)bytes;

                    /* Update CPU state for M/X flags */
                    if (instr.mnemonic == I_REP || instr.mnemonic == I_SEP) {
                        if (instr.mnemonic == I_REP) {
                            if (instr.operand & 0x20) state.m_flag = false;
                            if (instr.operand & 0x10) state.x_flag = false;
                        } else {
                            if (instr.operand & 0x20) state.m_flag = true;
                            if (instr.operand & 0x10) state.x_flag = true;
                        }
                    }
                }
            }
        }
    }

    /* Phase 4: Connect block successors/predecessors from CFG edges */
    for (size_t e = 0; e < ctx->edge_count; e++) {
        cfg_edge_t *edge = &ctx->edges[e];

        /* Find source and target blocks/functions */
        ir_block_t *src_block = NULL;
        ir_block_t *dst_block = NULL;

        for (size_t f = 0; f < func_count; f++) {
            ir_func_t *func = func_map[f].ir_func;
            if (!func || !func->blocks) continue;

            for (int bi = 0; bi < func->block_count; bi++) {
                ir_block_t *b = func->blocks[bi];
                if (!b) continue;
                if (b->start_addr <= edge->from_addr && edge->from_addr < b->end_addr) {
                    src_block = b;
                }
                if (b->start_addr == edge->to_addr) {
                    dst_block = b;
                }
            }
        }

        if (src_block && dst_block) {
            ir_block_add_succ(src_block, dst_block);
            ir_block_add_pred(dst_block, src_block);
        }
    }

    /* Phase 5: Mark loop headers from loop analysis */
    for (size_t l = 0; l < ctx->loop_count; l++) {
        loop_info_t *li = &ctx->loops[l];

        for (size_t f = 0; f < func_count; f++) {
            ir_func_t *func = func_map[f].ir_func;
            if (!func || !func->blocks) continue;

            for (int bi = 0; bi < func->block_count; bi++) {
                ir_block_t *b = func->blocks[bi];
                if (b && b->start_addr == li->header_addr) {
                    b->is_loop_header = true;
                    break;
                }
            }
        }
    }

    /* Update statistics */
    module->total_functions = (int)func_count;
    for (size_t f = 0; f < func_count; f++) {
        ir_func_t *func = func_map[f].ir_func;
        if (func && func->blocks) {
            module->total_blocks += func->block_count;
            for (int bi = 0; bi < func->block_count; bi++) {
                ir_block_t *b = func->blocks[bi];
                if (b) {
                    module->total_instructions += b->inst_count;
                }
            }
        }
    }

    free(func_map);
    return module;
}
