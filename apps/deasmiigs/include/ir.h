/**
 * @file ir.h
 * @brief Intermediate Representation for 65816 code analysis
 *
 * Provides a higher-level representation of 65816 code for advanced
 * analysis, optimization hints, and pseudocode generation.
 *
 * Part of the Project Rosetta Toolchain v2.0.0
 * Sprint 8.2 - Intermediate Representation
 */

#ifndef IR_H
#define IR_H

#include "deasmiigs.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * IR Operation Types
 *===========================================================================*/

/**
 * IR operation codes
 * These abstract away 65816-specific opcodes into semantic operations
 */
typedef enum {
    /* No operation */
    IR_OP_NOP = 0,

    /* Data movement */
    IR_OP_LOAD,         /* Load from memory to register */
    IR_OP_STORE,        /* Store register to memory */
    IR_OP_MOVE,         /* Register to register transfer */
    IR_OP_CONST,        /* Load immediate constant */
    IR_OP_PUSH,         /* Push to stack */
    IR_OP_POP,          /* Pop from stack */
    IR_OP_EXCHANGE,     /* Exchange registers */

    /* Arithmetic */
    IR_OP_ADD,          /* Addition */
    IR_OP_SUB,          /* Subtraction */
    IR_OP_INC,          /* Increment */
    IR_OP_DEC,          /* Decrement */
    IR_OP_MUL,          /* Multiply (synthetic) */
    IR_OP_DIV,          /* Divide (synthetic) */
    IR_OP_MOD,          /* Modulo (synthetic) */
    IR_OP_NEG,          /* Negate */

    /* Logical */
    IR_OP_AND,          /* Bitwise AND */
    IR_OP_OR,           /* Bitwise OR */
    IR_OP_XOR,          /* Bitwise XOR */
    IR_OP_NOT,          /* Bitwise NOT */
    IR_OP_SHL,          /* Shift left */
    IR_OP_SHR,          /* Shift right (logical) */
    IR_OP_ASR,          /* Arithmetic shift right */
    IR_OP_ROL,          /* Rotate left */
    IR_OP_ROR,          /* Rotate right */

    /* Comparison */
    IR_OP_CMP,          /* Compare */
    IR_OP_TEST,         /* Test bits */

    /* Control flow */
    IR_OP_BRANCH,       /* Conditional branch */
    IR_OP_JUMP,         /* Unconditional jump */
    IR_OP_CALL,         /* Function call */
    IR_OP_RETURN,       /* Function return */
    IR_OP_JUMP_TABLE,   /* Jump table dispatch */

    /* Apple IIgs specific */
    IR_OP_TOOLBOX,      /* Toolbox call */
    IR_OP_GSOS,         /* GS/OS call */
    IR_OP_PRODOS,       /* ProDOS call */
    IR_OP_INTERRUPT,    /* BRK/COP interrupt */
    IR_OP_WAIT,         /* WAI/STP */

    /* Processor state */
    IR_OP_SET_FLAG,     /* Set processor flag */
    IR_OP_CLEAR_FLAG,   /* Clear processor flag */
    IR_OP_SET_MODE,     /* Set processor mode (e.g., REP/SEP) */

    /* Memory block operations (synthetic) */
    IR_OP_MEMCPY,       /* Memory copy (detected pattern) */
    IR_OP_MEMSET,       /* Memory fill (detected pattern) */

    /* Special */
    IR_OP_PHI,          /* SSA phi function */
    IR_OP_DATA,         /* Data region marker */
    IR_OP_LABEL,        /* Label marker */
    IR_OP_COMMENT,      /* Comment marker */

    IR_OP_COUNT         /* Number of operation types */
} ir_op_t;

/*===========================================================================
 * IR Operand Types
 *===========================================================================*/

/**
 * Operand types for IR instructions
 */
typedef enum {
    IR_OPERAND_NONE = 0,    /* No operand */
    IR_OPERAND_REG,         /* CPU register */
    IR_OPERAND_IMM,         /* Immediate value */
    IR_OPERAND_MEM,         /* Memory address */
    IR_OPERAND_STACK,       /* Stack location */
    IR_OPERAND_INDIRECT,    /* Indirect memory */
    IR_OPERAND_INDEXED,     /* Indexed memory */
    IR_OPERAND_LABEL,       /* Label reference */
    IR_OPERAND_TEMP,        /* Temporary (SSA) */
    IR_OPERAND_BLOCK        /* Basic block reference */
} ir_operand_type_t;

/**
 * CPU register identifiers
 */
typedef enum {
    IR_REG_NONE = 0,
    IR_REG_A,           /* Accumulator (8 or 16 bit) */
    IR_REG_X,           /* X index (8 or 16 bit) */
    IR_REG_Y,           /* Y index (8 or 16 bit) */
    IR_REG_S,           /* Stack pointer */
    IR_REG_D,           /* Direct page register */
    IR_REG_DBR,         /* Data bank register */
    IR_REG_PBR,         /* Program bank register */
    IR_REG_P,           /* Processor status */
    IR_REG_PC,          /* Program counter */
    IR_REG_C,           /* Carry flag (for synthetic ops) */
    IR_REG_Z,           /* Zero flag */
    IR_REG_N,           /* Negative flag */
    IR_REG_V,           /* Overflow flag */
    IR_REG_TEMP,        /* Temporary register (SSA) */
    IR_REG_COUNT
} ir_reg_t;

/**
 * Condition codes for branches
 */
typedef enum {
    IR_COND_ALWAYS = 0, /* Unconditional */
    IR_COND_EQ,         /* Equal (Z=1) */
    IR_COND_NE,         /* Not equal (Z=0) */
    IR_COND_LT,         /* Less than (N!=V) */
    IR_COND_LE,         /* Less or equal */
    IR_COND_GT,         /* Greater than */
    IR_COND_GE,         /* Greater or equal (N=V) */
    IR_COND_LTU,        /* Less than unsigned (C=0) */
    IR_COND_LEU,        /* Less or equal unsigned */
    IR_COND_GTU,        /* Greater than unsigned */
    IR_COND_GEU,        /* Greater or equal unsigned (C=1) */
    IR_COND_NEG,        /* Negative (N=1) */
    IR_COND_POS,        /* Positive (N=0) */
    IR_COND_OVF,        /* Overflow (V=1) */
    IR_COND_NOVF        /* No overflow (V=0) */
} ir_cond_t;

/**
 * IR operand structure
 */
typedef struct {
    ir_operand_type_t type;     /* Operand type */
    union {
        ir_reg_t reg;           /* Register number */
        int64_t imm;            /* Immediate value */
        uint32_t addr;          /* Memory address */
        int stack_offset;       /* Stack offset */
        int temp_num;           /* SSA temporary number */
        int block_id;           /* Basic block ID */
        const char *label;      /* Label name */
    } value;
    int width;                  /* Value width in bits (8, 16, 24, 32) */
    ir_reg_t index_reg;         /* Index register for indexed modes */
    bool is_indirect;           /* Indirect access flag */
} ir_operand_t;

/*===========================================================================
 * IR Instruction
 *===========================================================================*/

/**
 * IR instruction structure
 */
typedef struct ir_inst_s {
    ir_op_t op;                 /* Operation code */
    ir_operand_t dest;          /* Destination operand */
    ir_operand_t src1;          /* First source operand */
    ir_operand_t src2;          /* Second source operand */
    ir_cond_t cond;             /* Condition (for branches) */

    /* Original instruction info */
    uint32_t address;           /* Original 65816 address */
    mnemonic_t orig_mnemonic;   /* Original 65816 mnemonic */
    addr_mode_t orig_addr_mode; /* Original addressing mode */
    int orig_size;              /* Original instruction size in bytes */

    /* Analysis annotations */
    const char *symbol;         /* Associated symbol name */
    const char *comment;        /* Analysis comment */
    uint16_t toolbox_num;       /* Toolbox call number (if IR_OP_TOOLBOX) */
    uint16_t gsos_num;          /* GS/OS call number (if IR_OP_GSOS) */

    /* SSA info */
    int def_temp;               /* Defined temporary (-1 if none) */
    int *use_temps;             /* Used temporaries */
    int use_count;              /* Number of used temps */

    /* Linked list */
    struct ir_inst_s *next;
    struct ir_inst_s *prev;
} ir_inst_t;

/*===========================================================================
 * IR Basic Block
 *===========================================================================*/

/**
 * Basic block in control flow graph
 */
typedef struct ir_block_s {
    int id;                     /* Block identifier */
    uint32_t start_addr;        /* Starting address */
    uint32_t end_addr;          /* Ending address */

    /* Instructions */
    ir_inst_t *first_inst;      /* First instruction */
    ir_inst_t *last_inst;       /* Last instruction */
    int inst_count;             /* Number of instructions */

    /* Control flow */
    struct ir_block_s **preds;  /* Predecessor blocks */
    int pred_count;
    int pred_capacity;

    struct ir_block_s **succs;  /* Successor blocks */
    int succ_count;
    int succ_capacity;

    /* Analysis data */
    bool is_entry;              /* Is function entry block */
    bool is_exit;               /* Is function exit block */
    bool is_loop_header;        /* Is loop header */
    int loop_depth;             /* Loop nesting depth */

    /* Dominator tree */
    struct ir_block_s *idom;    /* Immediate dominator */
    struct ir_block_s **dom_children; /* Dominated blocks */
    int dom_child_count;

    /* Liveness info */
    uint64_t live_in;           /* Live registers at entry (bitmask) */
    uint64_t live_out;          /* Live registers at exit */
    uint64_t def;               /* Registers defined in block */
    uint64_t use;               /* Registers used in block */

    /* Labels */
    const char *label;          /* Block label */
} ir_block_t;

/*===========================================================================
 * IR Function
 *===========================================================================*/

/**
 * Function representation
 */
typedef struct ir_func_s {
    const char *name;           /* Function name */
    uint32_t entry_addr;        /* Entry point address */
    uint32_t end_addr;          /* End address */

    /* Basic blocks */
    ir_block_t **blocks;        /* Array of basic blocks */
    int block_count;
    int block_capacity;
    ir_block_t *entry_block;    /* Entry basic block */

    /* Analysis results */
    int stack_frame_size;       /* Stack frame size */
    bool is_leaf;               /* True if no calls */
    bool uses_dp;               /* Uses direct page */
    bool modifies_dbr;          /* Modifies data bank */

    /* Calling convention info */
    uint64_t clobbered_regs;    /* Registers clobbered */
    uint64_t preserved_regs;    /* Registers preserved */
    int param_size;             /* Parameter size in bytes */
    int return_size;            /* Return value size */

    /* Detected patterns */
    bool is_toolbox_stub;       /* Is a toolbox dispatcher */
    bool is_gsos_stub;          /* Is a GS/OS dispatcher */
    bool is_interrupt_handler;  /* Is interrupt handler */

    /* Links */
    struct ir_func_s *next;
} ir_func_t;

/*===========================================================================
 * IR Module
 *===========================================================================*/

/**
 * Module (compilation unit) representation
 */
typedef struct {
    const char *name;           /* Module name */
    const char *source_file;    /* Source file (if known) */

    /* Functions */
    ir_func_t *functions;       /* Function list */
    int func_count;

    /* Global data */
    ir_block_t *data_blocks;    /* Data region blocks */
    int data_block_count;

    /* Symbol table */
    symbol_table_t *symbols;    /* Symbol table */

    /* Statistics */
    int total_instructions;
    int total_blocks;
    int total_functions;
} ir_module_t;

/*===========================================================================
 * IR Builder API
 *===========================================================================*/

/**
 * Create a new IR module
 */
ir_module_t *ir_module_create(const char *name);

/**
 * Free an IR module and all contents
 */
void ir_module_free(ir_module_t *module);

/**
 * Create a new function in the module
 */
ir_func_t *ir_func_create(ir_module_t *module, const char *name, uint32_t entry_addr);

/**
 * Create a new basic block in a function
 */
ir_block_t *ir_block_create(ir_func_t *func, int id, uint32_t start_addr);

/**
 * Add an instruction to a basic block
 */
ir_inst_t *ir_inst_add(ir_block_t *block, ir_op_t op);

/**
 * Add a predecessor to a block
 */
void ir_block_add_pred(ir_block_t *block, ir_block_t *pred);

/**
 * Add a successor to a block
 */
void ir_block_add_succ(ir_block_t *block, ir_block_t *succ);

/*===========================================================================
 * IR Generation API
 *===========================================================================*/

/**
 * Convert a disassembled instruction to IR
 */
ir_inst_t *ir_from_disasm(ir_block_t *block, const disasm_instr_t *instr,
                          const cpu_state_t *state);

/**
 * Build IR module from disassembly context
 */
ir_module_t *ir_build_from_disasm(disasm_context_t *ctx);

/*===========================================================================
 * IR Analysis API
 *===========================================================================*/

/**
 * Compute dominator tree for a function
 */
void ir_compute_dominators(ir_func_t *func);

/**
 * Compute liveness information
 */
void ir_compute_liveness(ir_func_t *func);

/**
 * Detect loop structures
 */
void ir_detect_loops(ir_func_t *func);

/**
 * Detect common patterns (toolbox calls, idioms, etc.)
 */
void ir_detect_patterns(ir_module_t *module);

/*===========================================================================
 * IR Output API
 *===========================================================================*/

/**
 * Print IR module to file
 */
void ir_print(const ir_module_t *module, FILE *fp);

/**
 * Print single function
 */
void ir_print_function(const ir_func_t *func, FILE *fp);

/**
 * Print single block
 */
void ir_print_block(const ir_block_t *block, FILE *fp);

/**
 * Print single instruction
 */
void ir_print_instruction(const ir_inst_t *inst, FILE *fp);

/**
 * Output IR as JSON
 */
void ir_print_json(const ir_module_t *module, FILE *fp);

/*===========================================================================
 * Utility Functions
 *===========================================================================*/

/**
 * Get string name of IR operation
 */
const char *ir_op_name(ir_op_t op);

/**
 * Get string name of IR register
 */
const char *ir_reg_name(ir_reg_t reg);

/**
 * Get string name of IR condition
 */
const char *ir_cond_name(ir_cond_t cond);

/**
 * Check if operation is a branch/jump
 */
bool ir_op_is_branch(ir_op_t op);

/**
 * Check if operation is a call
 */
bool ir_op_is_call(ir_op_t op);

/**
 * Check if operation modifies control flow
 */
bool ir_op_is_terminator(ir_op_t op);

#ifdef __cplusplus
}
#endif

#endif /* IR_H */
