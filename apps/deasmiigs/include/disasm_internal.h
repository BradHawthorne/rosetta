/**
 * @file disasm_internal.h
 * @brief Internal type definitions for disassembler modules
 *
 * This header contains shared types and declarations used across
 * the disassembler's internal modules (cfg, patterns, dataflow, etc.)
 *
 * Part of the Sprint 1.2 modularization effort.
 */

#ifndef DISASM_INTERNAL_H
#define DISASM_INTERNAL_H

#include "deasmiigs.h"
#include "hw_context.h"           /* Phase 4: For iigs_subsystem_t */
#include "symbolic_annotate.h"    /* Phase 4: For annot_verbosity_t */
#include "user_symbols.h"         /* Sprint 2.3: User symbol database */
#include "hw/io_patterns.h"       /* Phase 4: I/O pattern sequence detection */
#include "structs.h"              /* Sprint 6.3: Structure definitions */
#include "project.h"              /* Sprint 6.4: Project file support */
#include "lib65816.h"
#include "lib65816_opcodes.h"
#include "lib65816_omf.h"
#include "lib65816_symbols.h"
#include "lib65816_cpu.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * API Compatibility Macros
 * Maps old API names to lib65816 names
 *===========================================================================*/

/* Addressing mode compatibility */
#define ADDR_DP             AM_DIRECT_PAGE
#define ADDR_DP_X           AM_DP_X
#define ADDR_DP_Y           AM_DP_Y
#define ADDR_DP_IND         AM_DP_INDIRECT
#define ADDR_DP_IND_X       AM_DP_INDIRECT_X
#define ADDR_DP_IND_Y       AM_DP_INDIRECT_Y
#define ADDR_DP_IND_LONG    AM_DP_INDIRECT_LONG
#define ADDR_DP_IND_LONG_Y  AM_DP_INDIRECT_LONG_Y
#define ADDR_SR             AM_STACK_RELATIVE
#define ADDR_SR_IND_Y       AM_SR_INDIRECT_Y
#define ADDR_ABS            AM_ABSOLUTE
#define ADDR_ABS_X          AM_ABSOLUTE_X
#define ADDR_ABS_Y          AM_ABSOLUTE_Y
#define ADDR_LONG           AM_ABSOLUTE_LONG
#define ADDR_LONG_X         AM_ABSOLUTE_X_LONG

/* Mnemonic compatibility */
#define MN_STA              I_STA
#define MN_STX              I_STX
#define MN_STY              I_STY
#define MN_STZ              I_STZ
#define MN_LDA              I_LDA
#define MN_LDX              I_LDX
#define MN_LDY              I_LDY
#define MN_JSR              I_JSR
#define MN_JSL              I_JSL
#define MN_JMP              I_JMP
#define MN_JML              I_JML
#define MN_RTS              I_RTS
#define MN_RTL              I_RTL
#define MN_RTI              I_RTI
#define MN_BRA              I_BRA
#define MN_BRL              I_BRL
#define MN_BEQ              I_BEQ
#define MN_BNE              I_BNE
#define MN_BCC              I_BCC
#define MN_BCS              I_BCS
#define MN_BPL              I_BPL
#define MN_BMI              I_BMI
#define MN_BVC              I_BVC
#define MN_BVS              I_BVS
#define MN_PHA              I_PHA
#define MN_PLA              I_PLA
#define MN_PHX              I_PHX
#define MN_PLX              I_PLX
#define MN_PHY              I_PHY
#define MN_PLY              I_PLY
#define MN_PHP              I_PHP
#define MN_PLP              I_PLP
#define MN_PHB              I_PHB
#define MN_PLB              I_PLB
#define MN_PHD              I_PHD
#define MN_PLD              I_PLD
#define MN_PHK              I_PHK
#define MN_PEA              I_PEA
#define MN_PEI              I_PEI
#define MN_PER              I_PER
#define MN_REP              I_REP
#define MN_SEP              I_SEP
#define MN_DEX              I_DEX
#define MN_DEY              I_DEY
#define MN_INX              I_INX
#define MN_INY              I_INY

/* Instruction modifier flags */
#define F_MODIFY_A          0x0100
#define F_MODIFY_X          0x0200
#define F_MODIFY_Y          0x0400

/*===========================================================================
 * Character Classification (Iteration 53)
 *===========================================================================*/

#define CHAR_PRINTABLE     0x01
#define CHAR_HIGH_PRINT    0x02
#define CHAR_NULL          0x04
#define CHAR_ANY_PRINTABLE (CHAR_PRINTABLE | CHAR_HIGH_PRINT)

extern const uint8_t g_char_class[256];
extern const uint8_t g_disasm_toupper[256];

#define IS_PRINTABLE(c) (g_char_class[(uint8_t)(c)] & CHAR_PRINTABLE)
#define IS_HIGH_PRINTABLE(c) (g_char_class[(uint8_t)(c)] & CHAR_HIGH_PRINT)
#define IS_ANY_PRINTABLE(c) (g_char_class[(uint8_t)(c)] & CHAR_ANY_PRINTABLE)
#define DISASM_TOUPPER(c) (g_disasm_toupper[(uint8_t)(c)])

/*===========================================================================
 * Simple Disassembly Context
 * Used by standalone analysis functions
 *===========================================================================*/

typedef struct {
    const uint8_t *data;        /* Raw binary data */
    size_t         data_len;    /* Length of data */
    uint32_t       load_addr;   /* Load address */
    bool           m_flag;      /* M flag (true = 8-bit A) */
    bool           x_flag;      /* X flag (true = 8-bit X/Y) */
} disasm_t;

/*===========================================================================
 * Function Compatibility Stubs
 *===========================================================================*/

#define get_instruction_length(op, data, len)  lib65816_get_instruction_size((op), true, true, false)
#define get_instruction_size(op, m, x)  lib65816_get_instruction_size((op), (m), (x), false)
#define get_opcode_table()      NULL  /* Not used in core functionality - analysis functions may need update */

/* Symbol lookup - use lib65816 functions */
/* symtab_find_by_value is now a real function in lib65816_symbols.h (returns symbol_t*) */
/* symtab_name_for_value is a convenience wrapper (returns const char*) */
#define symtab_lookup_by_value(st, v)   symtab_name_for_value((st), (v))
#define symtab_lookup_by_addr(st, a)    symtab_name_for_value((st), (a))

/* ROM lookup - implemented in symbol_lookup.c */
/* Declarations are at end of file; implementations in symbol_lookup.c */

/*===========================================================================
 * Code Region Classification
 *===========================================================================*/

typedef enum {
    REGION_UNKNOWN,
    REGION_CODE,
    REGION_DATA,
    REGION_JUMP_TABLE,
    REGION_STRING,
    REGION_POINTER_TABLE,
    REGION_BITMAP,
    REGION_MIXED
} region_type_t;

typedef struct {
    uint32_t      start;
    uint32_t      end;
    region_type_t type;
} region_t;

typedef struct {
    uint32_t        start_addr;
    uint32_t        end_addr;
    region_type_t   type;
    float           confidence;
    uint16_t        flags;
    char            label[32];
} region_info_t;

/*===========================================================================
 * Control Flow Graph (CFG) Structures
 *===========================================================================*/

/* Basic block types (V2 enhanced) */
typedef enum {
    BB_NORMAL = 0,         /* Normal sequential block */
    BB_ENTRY,              /* Function entry point */
    BB_EXIT,               /* Function exit (RTS/RTL/RTI) */
    BB_BRANCH,             /* Conditional branch */
    BB_JUMP,               /* Unconditional jump */
    BB_CALL,               /* Subroutine call */
    BB_SWITCH              /* Computed jump (switch table) */
} block_type_t;

/* Edge types (V2 enhanced) */
typedef enum {
    EDGE_FALL_THROUGH = 0, /* Sequential execution */
    EDGE_BRANCH_TAKEN,     /* Conditional branch taken */
    EDGE_BRANCH_NOT,       /* Conditional branch not taken */
    EDGE_UNCONDITIONAL,    /* Unconditional (legacy alias) */
    EDGE_JUMP,             /* Unconditional jump */
    EDGE_CALL,             /* Call edge */
    EDGE_RETURN,           /* Return edge */
    EDGE_EXCEPTION         /* Interrupt/exception */
} edge_type_t;

typedef struct {
    uint32_t      from_addr;
    uint32_t      to_addr;
    edge_type_t   type;
    uint32_t      condition;    /* Condition code for branches */
} cfg_edge_t;

/* Basic block (V2 enhanced) */
typedef struct {
    uint32_t      start;
    uint32_t      end;
    block_type_t  type;          /* Block type */
    bool          is_entry;      /* Is function entry */
    bool          is_exit;       /* Is function exit */

    /* Instruction info */
    size_t        instr_count;   /* Number of instructions */

    /* Successor/predecessor tracking */
    size_t        succ_count;    /* Number of successors */
    size_t        pred_count;    /* Number of predecessors */
    uint32_t      succ[2];       /* Successor block indices (up to 2) */
    edge_type_t   succ_type[2];  /* Successor edge types */

    /* Dominator info (embedded) */
    int32_t       idom;          /* Immediate dominator index */
    uint32_t      dom_level;     /* Dominator tree depth */

    /* Loop info */
    uint32_t      loop_depth;    /* Loop nesting depth */
    uint32_t      loop_id;       /* Loop containing this block (0 = none) */
    bool          is_loop_header;/* Is this a loop header? */
    bool          is_loop_latch; /* Is this a loop latch (back edge source)? */

    /* Flags */
    bool          visited;       /* Visited during traversal */
    bool          reachable;     /* Reachable from entry */
} basic_block_t;

/* Loop types (enhanced) */
typedef enum {
    LOOP_NONE = 0,
    LOOP_FOR,
    LOOP_WHILE,
    LOOP_DO_WHILE,
    LOOP_INFINITE,
    LOOP_COUNTED,       /* Counted loop (DEX/DEY -> BNE) */
    LOOP_UNKNOWN        /* Unknown loop structure */
} loop_type_t;

/* Loop variable types */
typedef enum {
    LOOP_VAR_NONE = 0,
    LOOP_VAR_COUNTER,    /* Decrementing counter (DEX->BNE) */
    LOOP_VAR_ITERATOR,   /* Incrementing iterator (INX->CPX->BNE) */
    LOOP_VAR_INDEX,      /* Array index variable */
    LOOP_VAR_POINTER,    /* Pointer being incremented */
    LOOP_VAR_FLAG,       /* Boolean flag controlling loop */
    LOOP_VAR_ACCUMULATOR /* Accumulator used as counter */
} loop_var_type_t;

/* Loop variable info */
typedef struct {
    loop_var_type_t type;
    char            reg;           /* 'A', 'X', 'Y', or 'M' (memory) */
    uint16_t        mem_addr;      /* Memory address if type is memory */
    uint32_t        init_addr;     /* Where variable is initialized */
    uint32_t        modify_addr;   /* Where variable is modified in loop */
    uint32_t        test_addr;     /* Where variable is tested */
    int32_t         init_value;    /* Initial value (if constant) */
    int32_t         end_value;     /* End value (if constant) */
    int32_t         step;          /* Step size (-1, +1, +2, etc.) */
    char            name[16];      /* Auto-generated name */
    bool            is_register;   /* True if in register, false if memory */
} loop_var_t;

/* Induction variable type (Phase 4) */
typedef enum {
    INDUCT_NONE = 0,
    INDUCT_X,
    INDUCT_Y,
    INDUCT_A
} induction_var_t;

/* Counted loop induction info (Phase 4) */
typedef struct {
    induction_var_t type;
    int step;               /* +1 or -1 */
    int init_value;
    int final_value;
} loop_induction_t;

/* Loop info (enhanced with Iteration 38 features + Phase 4) */
typedef struct {
    /* Basic addresses */
    uint32_t      header_addr;    /* Loop header (first instruction) */
    uint32_t      tail_addr;      /* Loop tail (back edge) */
    uint32_t      exit_addr;      /* Exit address */

    /* Extended addresses (Iteration 38) */
    uint32_t      test_addr;      /* Condition test address */
    uint32_t      body_start;     /* Body start address */
    uint32_t      body_end;       /* Body end address */

    loop_type_t   type;           /* Detected loop type */
    uint8_t       nesting_level;  /* Nesting depth (0 = outermost) */
    uint8_t       branch_opcode;  /* Branch instruction opcode */
    bool          is_backward;    /* True if backward branch */

    /* Phase 4: Parent/inner tracking */
    uint32_t      parent_head;    /* Header of parent loop (0 if none) */
    bool          is_inner;       /* True if this is an innermost loop */

    /* Loop variable info */
    bool          has_counter;    /* Uses a loop counter */
    loop_var_t    counter;        /* Counter variable info */

    /* Analysis results */
    size_t        iteration_count;/* Estimated iterations (0 = unknown) */
    bool          has_break;      /* Contains break/early exit */
    bool          has_continue;   /* Contains continue */
} loop_info_t;

/*===========================================================================
 * Pattern Recognition
 *===========================================================================*/

typedef enum {
    PATTERN_NONE,
    PATTERN_TOOLBOX_CALL,
    PATTERN_GSOS_CALL,
    PATTERN_PRODOS_MLI,
    PATTERN_PROLOGUE,
    PATTERN_EPILOGUE,
    PATTERN_STACK_FRAME,
    PATTERN_SWITCH_TABLE,
    PATTERN_STRING_PRINT,
    PATTERN_MEMORY_MOVE,
    PATTERN_LOOP_COUNTER,
    PATTERN_NULL_CHECK,
    PATTERN_PARAM_PUSH,
    PATTERN_INTERRUPT,
    PATTERN_ZERO_PAGE_PTR,
    PATTERN_VIDEO_MODE,
    PATTERN_SOUND_DOC,
    PATTERN_ADB_ACCESS,
    PATTERN_BANK_SWITCH,
    PATTERN_SOFTSWITCH,
    PATTERN_DISPATCH_TABLE,
    PATTERN_ROM_VECTOR,
    PATTERN_SELF_MODIFY,
    PATTERN_CONST_LOAD,
    PATTERN_ARRAY_ACCESS,
    PATTERN_STRUCT_ACCESS,
    PATTERN_STRING_TABLE,
    PATTERN_POINTER_TABLE,
    PATTERN_VECTOR_TABLE
} pattern_type_t;

typedef struct {
    pattern_type_t type;
    uint32_t       start_addr;
    uint32_t       end_addr;
    char           description[64];
} pattern_match_t;

static inline uint8_t pattern_confidence_default(pattern_type_t type) {
    static const uint8_t conf[] = {
        0,   /* NONE */
        95,  /* TOOLBOX_CALL */
        95,  /* GSOS_CALL */
        95,  /* PRODOS_MLI */
        70,  /* PROLOGUE */
        70,  /* EPILOGUE */
        75,  /* STACK_FRAME */
        80,  /* SWITCH_TABLE */
        70,  /* STRING_PRINT */
        80,  /* MEMORY_MOVE */
        70,  /* LOOP_COUNTER */
        65,  /* NULL_CHECK */
        75,  /* PARAM_PUSH */
        85,  /* INTERRUPT */
        60,  /* ZERO_PAGE_PTR */
        85,  /* VIDEO_MODE */
        85,  /* SOUND_DOC */
        85,  /* ADB_ACCESS */
        85,  /* BANK_SWITCH */
        85,  /* SOFTSWITCH */
        80,  /* DISPATCH_TABLE */
        90,  /* ROM_VECTOR */
        80,  /* SELF_MODIFY */
        60,  /* CONST_LOAD */
        60,  /* ARRAY_ACCESS */
        60,  /* STRUCT_ACCESS */
        70,  /* STRING_TABLE */
        70,  /* POINTER_TABLE */
        70   /* VECTOR_TABLE */
    };
    size_t count = sizeof(conf) / sizeof(conf[0]);
    return (type >= 0 && (size_t)type < count) ? conf[type] : 50;
}

/*===========================================================================
 * String Detection
 *===========================================================================*/

typedef enum {
    STRING_C,
    STRING_PASCAL,
    STRING_GS,
    STRING_HIGH_ASCII,
    STRING_RAW
} string_type_t;

typedef struct {
    uint32_t      addr;
    uint16_t      length;
    string_type_t type;
    bool          high_bit;
} string_info_t;

/*===========================================================================
 * Data Flow Analysis
 *===========================================================================*/

typedef enum {
    VAL_UNKNOWN,
    VAL_CONSTANT,
    VAL_MEMORY,
    VAL_COMPUTED,
    VAL_STACK
} value_source_t;

typedef struct {
    value_source_t source;
    uint32_t       value;
    uint32_t       mem_addr;
    uint32_t       def_addr;
} reg_value_t;

typedef struct {
    uint32_t       addr;
    reg_value_t    a;
    reg_value_t    x;
    reg_value_t    y;
    reg_value_t    dp;
    bool           valid;
    /* Ledger DSM-09.  `valid` was doing two jobs: "this slot is taken"
     * and "this slot holds a computed state".  `get_dataflow_state` sets
     * it when it CREATES an entry, so the propagation's "first arrival at
     * this successor -- copy the incoming state" branch could never run,
     * and every successor merged a blank all-unknown state over the real
     * one.  The analysis computed correct out-states and then discarded
     * every one of them.  This flag is the second job. */
    bool           seeded;
} dataflow_state_t;

/*===========================================================================
 * Constant Propagation
 *===========================================================================*/

typedef struct {
    uint32_t       addr;
    uint32_t       value;
    uint8_t        size;
    char           target[32];
    uint32_t       use_count;
    bool           propagated;
} const_def_t;

/*===========================================================================
 * Array Access Detection
 *===========================================================================*/

typedef enum {
    ARRAY_BYTE,
    ARRAY_WORD,
    ARRAY_LONG,
    ARRAY_STRUCT
} array_element_t;

typedef struct {
    uint32_t        base_addr;
    uint32_t        access_addr;
    array_element_t element_type;
    uint16_t        element_size;
    uint16_t        max_index;
    char            index_reg;
    bool            is_indirect;
} array_info_t;

/*===========================================================================
 * Call Graph
 *===========================================================================*/

typedef struct {
    uint32_t       caller;
    uint32_t       callee;
    bool           is_jsl;
} call_edge_t;

typedef struct {
    uint32_t       addr;
    uint32_t      *callers;
    size_t         caller_count;
    uint32_t      *callees;
    size_t         callee_count;
} call_node_t;

/*===========================================================================
 * Data Type Inference
 *===========================================================================*/

/* Inferred data types */
typedef enum {
    DTYPE_UNKNOWN = 0,
    DTYPE_BYTE,         /* 8-bit unsigned */
    DTYPE_SBYTE,        /* 8-bit signed */
    DTYPE_WORD,         /* 16-bit unsigned */
    DTYPE_SWORD,        /* 16-bit signed */
    DTYPE_LONG,         /* 24-bit address */
    DTYPE_DWORD,        /* 32-bit value */
    DTYPE_POINTER,      /* 16-bit pointer */
    DTYPE_FAR_PTR,      /* 24-bit pointer */
    DTYPE_STRING,       /* Null-terminated string */
    DTYPE_PSTRING,      /* Pascal string (length-prefixed) */
    DTYPE_ARRAY_BYTE,   /* Array of bytes */
    DTYPE_ARRAY_WORD,   /* Array of words */
    DTYPE_STRUCT,       /* Structure/record */
    DTYPE_BOOL,         /* Boolean (0/1) */
    DTYPE_CHAR,         /* ASCII character */
    DTYPE_ENUM,         /* Enumeration value */
    DTYPE_BITFIELD,     /* Bitfield value */
    DTYPE_FIXED,        /* Fixed-point number */
    DTYPE_TOOLBOX_RESULT /* Toolbox result code */
} data_type_t;

/*===========================================================================
 * Call Site Analysis Types
 *===========================================================================*/

/* Parameter location for call site analysis */
typedef enum {
    PARAM_LOC_NONE = 0,     /* No parameter */
    PARAM_LOC_REG_A,        /* In A register */
    PARAM_LOC_REG_X,        /* In X register */
    PARAM_LOC_REG_Y,        /* In Y register */
    PARAM_LOC_STACK,        /* On stack */
    PARAM_LOC_DIRECT_PAGE,  /* In direct page */
    PARAM_LOC_INLINE,       /* Inline after call */
    PARAM_LOC_GLOBAL        /* In global memory */
} param_location_t;

/* Parameter info at call site */
typedef struct {
    param_location_t location;
    int16_t          offset;        /* Stack/DP offset */
    data_type_t      type;          /* Inferred type */
    size_t           size;          /* Size in bytes */
    bool             is_input;      /* Input parameter */
    bool             is_output;     /* Output parameter */
    char             name[32];      /* Generated name */
} call_param_t;

/* Call site information */
typedef struct {
    uint32_t         call_addr;     /* Address of call instruction */
    uint32_t         target_addr;   /* Target function address */
    bool             is_jsl;        /* true=JSL, false=JSR */
    call_param_t     params[16];    /* Inferred parameters */
    size_t           param_count;
    call_param_t     returns[4];    /* Return values */
    size_t           return_count;
    size_t           stack_adjust;  /* Bytes popped by callee */

    /* Inline parameter info (Sprint 5.2) */
    bool             uses_inline_params; /* Parameters after call */
    size_t           inline_param_size;  /* Size of inline params in bytes */

    /* Toolbox call info */
    bool             is_toolbox_call;    /* IIgs Toolbox call */
    uint16_t         toolbox_num;        /* Toolbox function number */

    /* GS/OS inline call info (Sprint 5.2) */
    bool             is_gsos_call;       /* GS/OS inline call (JSL $E100A8) */
    uint16_t         gsos_call_num;      /* GS/OS call number */
    uint32_t         gsos_pblock;        /* GS/OS parameter block address */

    /* ProDOS MLI call info (Sprint 5.2) */
    bool             is_prodos_call;     /* ProDOS MLI call (JSR $BF00) */
    uint8_t          prodos_call_num;    /* ProDOS call number */
    uint16_t         prodos_param_addr;  /* ProDOS parameter address */
} call_site_t;

/*===========================================================================
 * ROM Vector Table
 *===========================================================================*/

typedef struct {
    uint32_t    addr;
    const char *name;
    const char *description;
} rom_vector_t;

extern const rom_vector_t rom_vectors[];

/*===========================================================================
 * Function Signature Types (Iteration 44)
 *===========================================================================*/

/* Parameter passing convention */
typedef enum {
    PARAM_CONV_UNKNOWN   = 0,
    PARAM_CONV_STACK     = 1,    /* Passed on stack (generic) */
    PARAM_CONV_REGISTER  = 2,    /* Passed in A/X/Y registers */
    PARAM_CONV_DIRECT    = 3,    /* Passed via direct page */
    PARAM_CONV_TOOLBOX   = 4,    /* IIgs toolbox convention */
    PARAM_CONV_C         = 5,    /* C convention: caller cleans stack */
    PARAM_CONV_PASCAL    = 6,    /* Pascal convention: callee cleans stack */
    PARAM_CONV_INLINE    = 7     /* Inline parameters after call (GS/OS style) */
} param_conv_t;

/* Return value convention */
typedef enum {
    RET_CONV_UNKNOWN    = 0,
    RET_CONV_NONE       = 1,    /* No return value (void) */
    RET_CONV_A          = 2,    /* Return in A (8 or 16 bit) */
    RET_CONV_X          = 3,    /* Return in X */
    RET_CONV_Y          = 4,    /* Return in Y */
    RET_CONV_AX         = 5,    /* Return in A:X (32-bit) */
    RET_CONV_CARRY      = 6,    /* Return status in carry flag */
    RET_CONV_STACK      = 7     /* Return value pushed on stack */
} return_conv_t;

/* Inferred parameter */
typedef struct {
    uint8_t  size;              /* Size in bytes (1, 2, 4) */
    uint8_t  location;          /* 0=stack, 1=A, 2=X, 3=Y, 4=DP */
    int16_t  offset;            /* Stack offset or DP offset */
    uint8_t  inferred_type;     /* 0=unknown, 1=byte, 2=word, 3=long, 4=ptr, 5=handle */
    bool     is_input;          /* true=input param, false=output */
    char     name[16];          /* Inferred name if any */
} func_param_info_t;

/* Inferred function signature */
typedef struct {
    uint32_t         entry_addr;        /* Function entry point */
    uint32_t         end_addr;          /* End of function */
    char             name[64];          /* Function name (if known) */

    /* Calling convention */
    param_conv_t     param_conv;        /* Parameter passing convention */
    return_conv_t    return_conv;       /* Return value convention */
    bool             is_jsl;            /* true=JSL/RTL, false=JSR/RTS */

    /* Parameters */
    func_param_info_t params[16];       /* Inferred parameters */
    size_t           param_count;       /* Number of parameters */
    size_t           total_param_bytes; /* Total bytes for all params */

    /* Return value */
    uint8_t          return_size;       /* Return value size (0=none) */
    uint8_t          return_type;       /* 0=unknown, 1=byte, 2=word, etc. */

    /* Stack frame info */
    int16_t          frame_size;        /* Local variable frame size */
    int16_t          stack_adjust;      /* Net stack adjustment */
    bool             has_frame;         /* Uses TSC/TCS frame setup */

    /* Register usage */
    bool             uses_a;
    bool             uses_x;
    bool             uses_y;
    bool             uses_dp;
    bool             preserves_a;
    bool             preserves_x;
    bool             preserves_y;
    bool             preserves_dp;

    /* Function classification */
    bool             is_leaf;           /* No calls to other functions */
    bool             is_interrupt;      /* Interrupt handler (RTI) */
    bool             is_toolbox;        /* Toolbox-style call */
    bool             is_callback;       /* Callback function */

    /* Confidence */
    uint8_t          confidence;        /* 0-100% */
} func_signature_t;

/*===========================================================================
 * Constant Propagation Types (Iteration 39)
 *===========================================================================*/

/* Value lattice states for constant propagation */
typedef enum {
    CONST_UNDEF     = 0,  /* Undefined/uninitialized */
    CONST_VALUE     = 1,  /* Known constant value */
    CONST_RANGE     = 2,  /* Known to be in range [min, max] */
    CONST_NONZERO   = 3,  /* Known to be non-zero */
    CONST_ZERO      = 4,  /* Known to be zero */
    CONST_UNKNOWN   = 5   /* Could be anything */
} const_state_t;

/* Register identifiers for constant tracking */
typedef enum {
    CREG_A    = 0,   /* Accumulator */
    CREG_X    = 1,   /* X index register */
    CREG_Y    = 2,   /* Y index register */
    CREG_S    = 3,   /* Stack pointer */
    CREG_DP   = 4,   /* Direct page register */
    CREG_DBR  = 5,   /* Data bank register */
    CREG_PBR  = 6,   /* Program bank register */
    CREG_P    = 7,   /* Processor status */
    CREG_COUNT
} const_reg_t;

/* A constant value with state */
typedef struct {
    const_state_t state;    /* Value state */
    uint32_t value;         /* Constant value (if CONST_VALUE) */
    uint32_t min_val;       /* Minimum value (if CONST_RANGE) */
    uint32_t max_val;       /* Maximum value (if CONST_RANGE) */
    uint32_t def_addr;      /* Address where defined */
    uint8_t width;          /* Value width: 1=8-bit, 2=16-bit */
} const_val_t;

/* Constant value at a memory location */
typedef struct {
    uint32_t addr;          /* Memory address */
    const_val_t value;      /* Constant value */
    bool is_absolute;       /* True if absolute address */
    bool is_dp;             /* True if direct page relative */
} const_mem_t;

/* Constant propagation context */
typedef struct {
    const_val_t regs[CREG_COUNT];  /* Register values */

    const_mem_t *mem_consts;       /* Memory constants */
    size_t mem_count;              /* Number of memory constants */
    size_t mem_capacity;           /* Allocated capacity */

    /* Statistics */
    size_t constants_found;        /* Total constants identified */
    size_t loads_optimized;        /* LDA/LDX/LDY with known value */
    size_t branches_resolved;      /* Branches with known outcome */
    size_t compares_resolved;      /* Compares with known result */

    /* Current processor state */
    bool m_flag;                   /* M flag (1=8-bit A) */
    bool x_flag;                   /* X flag (1=8-bit X/Y) */
} constprop_ctx_t;

/*===========================================================================
 * Type Inference (type_inference.c)
 *===========================================================================*/

/* Maximum type entries */
#define TYPE_ENTRY_MAX 512

/* Inferred type classifications */
typedef enum {
    ITYPE_UNKNOWN       = 0,        /* Type not yet determined */
    ITYPE_BYTE          = 1,        /* 8-bit value */
    ITYPE_WORD          = 2,        /* 16-bit value */
    ITYPE_LONG          = 3,        /* 24-bit address/value */
    ITYPE_POINTER       = 4,        /* 16-bit pointer */
    ITYPE_LONG_POINTER  = 5,        /* 24-bit pointer */
    ITYPE_STRING        = 6,        /* String data */
    ITYPE_PASCAL_STRING = 7,        /* Length-prefixed string */
    ITYPE_ARRAY         = 8,        /* Array access pattern */
    ITYPE_STRUCT        = 9,        /* Structure access pattern */
    ITYPE_FLAG          = 10,       /* Boolean/flag */
    ITYPE_COUNTER       = 11,       /* Loop counter */
    ITYPE_HANDLE        = 12,       /* GS/OS handle */
    ITYPE_TOOLCALL      = 13,       /* Toolbox parameter */
    ITYPE_SIGNED        = 0x40,     /* Modifier: signed */
    ITYPE_CONST         = 0x80,     /* Modifier: constant */
} infer_type_t;

/* Type inference entry - merged features from dtype2_info_t (Sprint 1.2) */
typedef struct {
    uint32_t address;               /* Memory address */
    infer_type_t type;              /* Inferred type */
    uint8_t confidence;             /* 0-100 confidence level */
    uint16_t element_size;          /* For arrays: element size */
    uint16_t struct_size;           /* For structs: total size */
    uint32_t read_count;            /* Number of read accesses */
    uint32_t write_count;           /* Number of write accesses */
    bool is_indexed;                /* Accessed with index register (array hint) */
    bool is_indirect;               /* Accessed indirectly (pointer deref) */
    char name[32];                  /* Suggested name */
} type_entry_t;

/* Type inference context */
typedef struct {
    type_entry_t entries[TYPE_ENTRY_MAX];
    size_t entry_count;

    /* Statistics */
    size_t bytes_typed;
    size_t words_typed;
    size_t pointers_typed;
    size_t arrays_typed;
    size_t structs_typed;

    /* Options */
    uint8_t min_confidence;         /* Minimum confidence to report */
    bool infer_signedness;          /* Try to infer signed/unsigned */
    bool infer_names;               /* Generate suggested names */
    bool trace;
    FILE *trace_fp;
} type_ctx_t;

/*===========================================================================
 * Switch/Case Detection (switch_case.c)
 *===========================================================================*/

/* Switch implementation type */
typedef enum {
    SWITCH_UNKNOWN    = 0,   /* Unknown type */
    SWITCH_JUMP_TABLE = 1,   /* JMP (abs,X) with table */
    SWITCH_CMP_CHAIN  = 2,   /* Series of CMP/BEQ */
    SWITCH_COMPUTED   = 3,   /* ASL A; TAX; JMP (table,X) */
    SWITCH_INDEXED    = 4,   /* Computed index into table */
    SWITCH_BINARY     = 5,   /* Binary search pattern */
} switch_type_t;

/* Case entry */
typedef struct {
    int32_t value;           /* Case value */
    uint32_t target;         /* Target address */
    bool is_default;         /* True if default case */
    bool is_fallthrough;     /* Falls through to next case */
    char label[32];          /* Generated label */
} case_entry_t;

/* Switch structure */
typedef struct {
    uint32_t start_addr;     /* Switch start (compare instruction) */
    uint32_t table_addr;     /* Jump table address (if applicable) */
    uint32_t default_addr;   /* Default case address */
    uint32_t end_addr;       /* End of switch construct */

    switch_type_t type;      /* Implementation type */

    case_entry_t *cases;     /* Case entries (dynamically allocated) */
    size_t case_count;
    size_t case_capacity;

    uint8_t index_reg;       /* Index register ('A', 'X', 'Y') */
    uint8_t element_size;    /* 2 for word table, 3 for long */
    int32_t min_value;       /* Minimum case value */
    int32_t max_value;       /* Maximum case value */
    bool has_range_check;    /* Has bounds checking */
    bool has_default;        /* Has default case */
} switch_info_t;

/* Switch detection context */
typedef struct {
    switch_info_t *switches; /* Detected switches */
    size_t switch_count;
    size_t switch_capacity;

    /* Statistics */
    size_t jump_table_count;
    size_t cmp_chain_count;
    size_t computed_count;
    size_t total_cases;
    size_t max_cases;

    /* Options */
    bool detect_range_checks;
    bool detect_cmp_chains;
    bool generate_labels;
} switch_ctx_t;

/*===========================================================================
 * Function Information (legacy)
 *===========================================================================*/

typedef struct {
    uint32_t entry;
    uint32_t end;
    int16_t  stack_depth;
    uint8_t  param_bytes;
    bool     is_leaf;
    bool     uses_dp;
    bool     returns_value;
    /* Register analysis (Sprint 5.5) */
    uint8_t  reg_usage;          /* Bitmask of registers used */
    uint8_t  written_before_read;/* Registers written before read (outputs) */
    uint8_t  call_conv;          /* Calling convention (call_conv_t) */
} func_info_t;

/*===========================================================================
 * Variable Tracking
 *===========================================================================*/

typedef struct {
    uint32_t func_entry;
    uint8_t  location;      /* 0=ZP, 1=DP, 2=stack, 3=absolute */
    uint16_t offset;
    uint8_t  size;
    uint32_t first_def;
    uint32_t last_use;
    char     name[32];
} var_info_t;

/*===========================================================================
 * Cross-Reference
 *===========================================================================*/

/* Legacy simple xref type - kept for backward compatibility */
typedef struct {
    uint32_t from_addr;
    uint32_t to_addr;
    uint8_t  ref_type;      /* 0=code call, 1=code jump, 2=data read, 3=data write */
} xref_t;

/* Enhanced cross-reference types (disasm-specific, prefixed to avoid lib65816 conflicts) */
typedef enum {
    DISASM_XREF_CALL = 0,     /* JSR/JSL call */
    DISASM_XREF_JUMP,         /* JMP branch */
    DISASM_XREF_BRANCH,       /* Conditional branch (Bxx) */
    DISASM_XREF_DATA_READ,    /* Data read (LDA, LDX, LDY, etc.) */
    DISASM_XREF_DATA_WRITE,   /* Data write (STA, STX, STY, etc.) */
    DISASM_XREF_INDIRECT,     /* Indirect reference (JMP (abs)) */
    DISASM_XREF_TABLE,        /* Table entry */
    DISASM_XREF_OFFSET        /* Offset calculation */
} disasm_xref_type_t;

typedef struct {
    uint32_t from_addr;         /* Address of referencing instruction */
    uint32_t to_addr;           /* Target address */
    disasm_xref_type_t type;    /* Type of reference */
    uint8_t opcode;             /* Instruction opcode */
} disasm_xref_entry_t;

typedef struct {
    disasm_xref_entry_t *refs;  /* Dynamic array of references */
    size_t ref_count;           /* Number of references */
    size_t capacity;            /* Allocated capacity */

    /* Statistics */
    size_t call_refs;           /* Call references */
    size_t jump_refs;           /* Jump references */
    size_t branch_refs;         /* Branch references */
    size_t data_refs;           /* Data references */

    /* Ledger DSM-89.  An absolute operand in OMF input is SEGMENT-relative,
     * and this pass has no access to the object; without a resolver it reads
     * every operand as a flat image address (DSM-31, DSM-87).  When set, the
     * resolver returns the target the object's record names for the operand
     * at `operand_addr` of `size` bytes, or sets `*is_constant` when no
     * record covers it -- a ROM or tool address, not a place in this image. */
    uint32_t (*resolve)(void *user, uint32_t operand_addr, int size,
                        uint32_t raw_target, bool *is_constant);
    void *resolve_user;
} disasm_xref_ctx_t;

/*===========================================================================
 * Expression Simplification
 *===========================================================================*/

typedef enum {
    EXPR_CONST,        /* Constant value */
    EXPR_REG,          /* Register (A, X, Y, S, etc.) */
    EXPR_MEM,          /* Memory reference */
    EXPR_ADD,          /* Addition */
    EXPR_SUB,          /* Subtraction */
    EXPR_MUL,          /* Multiplication */
    EXPR_DIV,          /* Division */
    EXPR_AND,          /* Bitwise AND */
    EXPR_OR,           /* Bitwise OR */
    EXPR_XOR,          /* Bitwise XOR */
    EXPR_SHL,          /* Shift left */
    EXPR_SHR,          /* Shift right */
    EXPR_NEG,          /* Negation */
    EXPR_NOT           /* Bitwise NOT */
} expr_type_t;

typedef struct expr_node {
    expr_type_t type;
    union {
        uint32_t const_val;       /* For EXPR_CONST */
        uint8_t reg_id;           /* For EXPR_REG (0=A, 1=X, 2=Y, 3=S) */
        uint32_t mem_addr;        /* For EXPR_MEM */
        struct {
            struct expr_node *left;
            struct expr_node *right;
        } binary;
        struct expr_node *unary;
    } data;
    bool is_simplified;
} expr_node_t;

typedef struct {
    expr_node_t **nodes;          /* All allocated nodes */
    size_t node_count;
    size_t capacity;
    size_t simplifications;       /* Count of simplifications made */
    size_t identities_applied;    /* Identity optimizations (x+0, x*1, etc.) */
    size_t strength_reductions;   /* Strength reductions (x*2 -> x<<1, etc.) */
} expr_simplify_ctx_t;

/*===========================================================================
 * Stack Depth Tracking
 *===========================================================================*/

typedef struct {
    uint32_t addr;              /* Instruction address */
    uint8_t opcode;             /* Instruction opcode */
    int16_t depth_change;       /* Change in stack depth */
    int16_t depth_after;        /* Stack depth after instruction */
} stack_event_t;

typedef struct {
    stack_event_t *events;      /* Stack events */
    size_t event_count;
    size_t capacity;

    int16_t current_depth;      /* Current stack depth */
    int16_t min_depth;          /* Minimum depth (negative = locals) */
    int16_t max_depth;          /* Maximum depth */
    int16_t entry_depth;        /* Depth at function entry */

    size_t push_count;          /* Push operations */
    size_t pull_count;          /* Pull operations */
    size_t jsr_count;           /* JSR/JSL calls */
    size_t rts_count;           /* RTS/RTL returns */

    bool has_imbalance;         /* Stack imbalance detected */
    uint32_t imbalance_addr;    /* Address of imbalance */
} stack_depth_ctx_t;

/*===========================================================================
 * Data Type Inference (Analysis Pass - Iteration 34)
 *===========================================================================*/

typedef struct {
    uint32_t address;       /* Memory address */
    data_type_t type;       /* Inferred type (uses existing data_type_t) */
    uint16_t size;          /* Size in bytes (if known) */
    uint8_t confidence;     /* Confidence level (0-100) */
    char name[64];          /* Suggested variable name */
    size_t read_count;      /* Number of reads */
    size_t write_count;     /* Number of writes */
    bool is_indexed;        /* Accessed with index register */
    bool is_indirect;       /* Accessed indirectly */
} dtype2_info_t;

typedef struct {
    dtype2_info_t *types;   /* Type entries */
    size_t type_count;
    size_t capacity;

    size_t bytes_inferred;     /* Bytes with type inference */
    size_t words_inferred;     /* Words with type inference */
    size_t pointers_inferred;  /* Pointers identified */
    size_t arrays_inferred;    /* Arrays identified */
    size_t structs_inferred;   /* Structures identified */
} dtype2_ctx_t;

/*===========================================================================
 * Forward Declarations for Types Used in Context
 *===========================================================================*/

/* Forward declare frame_info_t (full definition in stack_frame.c section) */
typedef struct frame_info_s frame_info_t;

/* Forward declare liveness_result_t (full definition in liveness.c section) */
typedef struct liveness_result_s liveness_result_t;

/* Forward declare opt_ctx_t (full definition in opt_hints.c section) */
typedef struct opt_ctx_s opt_ctx_t;

/* Forward declare stack_analysis_t (full definition in stack_analysis section) */
typedef struct stack_analysis_s stack_analysis_t;

/*===========================================================================
 * I/O Pattern Annotation (Phase 4: sequence detection)
 *===========================================================================*/

typedef struct {
    uint32_t            start_addr;     /* First instruction address of pattern */
    io_pattern_type_t   type;           /* Detected pattern type */
    const char         *description;    /* Pattern description */
    uint8_t             kind;           /* io_pattern_kind_t */
} io_pattern_annotation_t;

typedef enum {
    IO_PATTERN_KIND_SEQUENCE = 0,
    IO_PATTERN_KIND_SINGLE   = 1
} io_pattern_kind_t;

/* jump_tables.c - Jump Table Types (forward, needed by context struct) */
typedef struct {
    uint32_t      table_addr;    /* Address of jump table */
    uint32_t      dispatch_addr; /* Address of dispatch code */
    uint32_t      targets[64];   /* Resolved target addresses */
    /* Ledger DSM-07.  An RTS dispatch table stores each target MINUS ONE,
     * because RTS pops the address and adds 1.  `targets[]` holds the resolved
     * (incremented) address, which is what the analysis wants -- but the data
     * emitter was writing those resolved values back out as DW, so a table
     * reading `2F 20 / 31 20 / 33 20` re-assembled as `30 20 / 32 20 / 34 20`
     * and the round trip was broken by one byte per entry.  Keep what was
     * actually in the image. */
    uint32_t      raw_targets[64]; /* Exactly as stored in the binary */
    int           target_count;  /* Number of targets */
    uint8_t       entry_size;    /* Size per entry (2, 3, or 4) */
    bool          is_indirect;   /* true = JMP (tbl,X), false = direct */
    bool          rts_dispatch;  /* targets[] == raw_targets[] + 1 */
    /* Ledger DSM-79.  In OMF input the dispatch operand and every entry are
     * SEGMENT-relative; `table_addr` above is the flat image address of the
     * table (already rebased), and `seg_base` is what to add to an entry to
     * reach its flat address.  0 for a raw binary. */
    uint32_t      seg_base;
} jump_table_t;

/* tail_calls.c - Tail Call Types (forward, needed by context struct) */
typedef enum {
    TAIL_NONE,              /* Not a tail call */
    TAIL_JMP_DIRECT,        /* JMP addr (direct tail call) */
    TAIL_JMP_INDIRECT,      /* JMP (addr) or JMP (addr,X) */
    TAIL_BRA_TO_RTS,        /* BRA to shared RTS */
    TAIL_SIBLING,           /* Jump to sibling function */
    TAIL_TRAMPOLINE         /* Jump through trampoline */
} tail_call_type_t;

typedef struct {
    uint32_t        call_addr;      /* Address of tail call */
    uint32_t        target_addr;    /* Target of tail call */
    tail_call_type_t type;          /* Type of tail call */
    bool            is_conditional; /* True if conditional tail call */
    char            target_name[64]; /* Target function name if known */
} tail_call_t;

/*===========================================================================
 * Segment Boundary Tracking (multi-segment OMF round-trip)
 *===========================================================================*/

typedef struct {
    char        name[256];      /* Segment name (OMF allows 255; EXT-07) */
    uint32_t    offset;         /* Byte offset in unified buffer */
    uint32_t    length;         /* Segment data length */
    uint16_t    kind;           /* OMF segment kind */
    uint32_t    org;            /* OMF segment ORG (DSM-108) */
    char        load_name[11];  /* OMF LOADNAME, trailing blanks dropped (DSM-120) */
} seg_boundary_t;

/*===========================================================================
 * Disassembler Context Structure
 *===========================================================================*/

struct disasm_context_s {
    disasm_options_t    options;

    /* Input data */
    uint8_t            *data;
    size_t              data_size;
    uint32_t            base_address;

    /* OMF source */
    omf_file_t         *omf;

    /* Segment boundaries (multi-segment OMF) */
    seg_boundary_t     *seg_boundaries;
    size_t              seg_boundary_count;

    /* Ledger DSM-35.  Which bytes of the image an OMF relocation covers.
     * An operand the object relocates is an ADDRESS; an operand it does not
     * is a CONSTANT, and naming a constant after whatever label happens to
     * sit at that offset rewrites the program.  `VD.asm` pushes literal
     * zeroes -- `PEA $0000`, three in a row -- and they came back as
     * `pea !VDStartup`, which reassembled to a real address.
     *
     * Only meaningful when the object actually carries relocations; a raw
     * binary has none and nothing can be concluded from their absence. */
    uint8_t            *reloc_cover;      /* one bit per image byte */
    bool                has_reloc_info;   /* the object told us anything */
    /* Ledger DSM-85.  For every image byte, the SIZE of the relocation
     * record that starts there (0 = none; any shift, intra- or
     * intersegment).  A decode that covers a record's first byte without
     * being its opcode-plus-one contradicts the object, and the width
     * decision (DSM-27) counts that exactly as it counts a straddled label. */
    uint8_t            *rec_start_size;
    /* Ledger DSM-32: every INTERSEG patch site, by flat offset, so an operand
     * can be emitted as `&SEGREF(segment, offset)` instead of a literal. */
    struct interseg_site *interseg_sites;
    size_t              interseg_site_count;
    /* Ledger DSM-94: every expression record naming an external symbol --
     * `$EB EXPR` for an operand or a data word, `$EE RELEXPR` for a branch
     * displacement -- by flat offset, so the operand is emitted as the name
     * the object imports instead of the placeholder it stores. */
    struct extern_site  *extern_sites;
    size_t              extern_site_count;
    /* Ledger DSM-95: segment offsets the tool dispatcher RTLs into, which it
     * enters in full native mode -- a contract, not an inference. */
    uint32_t           *dispatch_entries;
    size_t              dispatch_entry_count;
    /* Ledger DSM-107: per-segment entry width chosen from the records when
     * no width flag was given -- flat segment start, 1 = 16/16, 0 = 8/8.
     * Segments whose two readings tie are not listed. */
    uint32_t           *entry_width_off;
    uint8_t            *entry_width_wide;
    size_t              entry_width_count;
    /* Ledger DSM-116: the records decided the object's entry width (the
     * two readings did not tie), so it outranks the entry's own bytes. */
    bool                entry_width_decided;

    /* Ledger DSM-52: the intra-segment sibling of interseg_sites.  A `$F5`
     * cRELOC names the target as a SEGMENT-RELATIVE value, so `tflat` is that
     * value resolved into the flat image -- no inference, the record says it. */
    struct intraseg_site *intraseg_sites;
    size_t              intraseg_site_count;

    /* Ledger DSM-80: the `shift=-16` cRELOCs -- the BANK WORD of an address,
     * `pea ^Label` / `lda #^Label`.  Kept apart from intraseg_sites, whose
     * consumers assume shift 0 and would name the bank word as the low word. */
    struct intraseg_site *bankword_sites;
    size_t              bankword_site_count;
    /* Ledger DSM-33 / ASM-SELECT: `shift=-8` cRELOCs -- `lda #>Label`. */
    struct intraseg_site *selector_sites;
    size_t              selector_site_count;
    /* The addresses the emitter's walk LANDS on (one bit per image byte),
     * kept from the orphan-equate pass.  A symbol at any other address is
     * emitted as `Name EQU $xxxx`, which asmiigs treats as absolute -- so
     * `^Name` assembles to 0 there.  NULL until that pass has run. */
    uint8_t            *landable;
    /* Ledger DSM-82.  The orphan walk is a SIMULATION of the emitter's walk,
     * and where the two disagree a name is emitted as `Name EQU $xxxx` at
     * the top AND as a label further down.  The self-check, which re-reads
     * the emitted text anyway, finds those names, records their addresses
     * here, and the second emit pass ORs this into `landable` so the EQU is
     * not emitted and `^Name` is allowed.  The names the orphan pass emitted
     * are kept so the self-check knows what to look for. */
    uint8_t            *landable_fix;
    char              **orphan_names;
    uint32_t           *orphan_addrs;
    size_t              orphan_count;
    size_t              dsm82_fixups;

    /* Symbol table */
    symbol_table_t     *symbols;

    /* Regions */
    region_t           *regions;
    size_t              region_count;
    size_t              region_capacity;

      /* Code flow analysis */
      uint8_t            *visited;
      uint8_t            *state_map;   /* Per-address CPU state bitmask (M/X/E32) */
      uint8_t            *is_code;
    uint8_t            *is_data;
    uint8_t            *is_heuristic;  /* Bitmap: 1 = discovered via heuristic, not direct trace */
    /* Bitmap: 1 = a real CPU was OBSERVED executing this byte (--coverage).
     * This is evidence, not inference, so it outranks every heuristic in this
     * file.  Ledger INT-13: before this existed, coverage-seeded bytes were
     * indistinguishable from guesses, and the strict-CPU path happily re-marked
     * an observed instruction as data -- inverting the "positive evidence ONLY"
     * contract that deasmiigs.h states.  Nothing may set is_data on a byte that
     * is set here; a conflict is a diagnostic, never a silent reclassification. */
    uint8_t            *is_proven;
    uint8_t            *coverage_modes; /* Validated A2COV2 start/mode observations */
    size_t              coverage_conflicts;  /* proven bytes the CPU model rejected */
    uint32_t           *targets;
    size_t              target_count;
    size_t              target_capacity;

    /* Control Flow Graph */
    basic_block_t      *blocks;
    size_t              block_count;
    size_t              block_capacity;
    cfg_edge_t         *edges;
    size_t              edge_count;
    size_t              edge_capacity;

    /* Loop information */
    loop_info_t        *loops;
    size_t              loop_count;
    size_t              loop_capacity;

    /* Pattern matches */
    pattern_match_t    *patterns;
    size_t              pattern_count;
    size_t              pattern_capacity;

    /* Detected strings */
    string_info_t      *strings;
    size_t              string_count;
    size_t              string_capacity;

    /* Pass 5B: Inline branch condition comment count */
    size_t              branch_cond_count;

    /* Dominator analysis */
    int32_t            *idom;
    bool               *dominates;
    size_t              dom_tree_computed;

    /* Data flow analysis */
    dataflow_state_t   *dataflow;
    size_t              dataflow_capacity;
    bool                dataflow_computed;
    uint32_t           *dataflow_hash;
    size_t              dataflow_hash_size;

    /* Call graph */
    call_edge_t        *call_edges;
    size_t              call_edge_count;
    size_t              call_edge_capacity;
    uint32_t           *functions;
    size_t              function_count;
    size_t              function_capacity;

    /* Call site analysis */
    call_site_t        *call_sites;
    size_t              call_site_count;
    size_t              call_site_capacity;

    /* Function signatures */
    func_signature_t   *func_sigs;
    size_t              func_sig_count;
    size_t              func_sig_capacity;

    /* Constant propagation */
    constprop_ctx_t    *constprop;
    type_ctx_t         *type_ctx;
    switch_ctx_t       *switch_ctx;
    disasm_xref_ctx_t  *disasm_xref_ctx;
    expr_simplify_ctx_t *expr_simplify_ctx;
    stack_depth_ctx_t  *stack_depth_ctx;
    opt_ctx_t          *opt_ctx;             /* Sprint 1.6: Optimization hints */
    dtype2_ctx_t       *dtype2_ctx;

    /* Function boundaries */
    func_info_t        *func_info;
    size_t              func_info_count;
    size_t              func_info_capacity;

    /* Stack frames (Sprint 5.3) */
    frame_info_t       *stack_frames;
    size_t              stack_frame_count;
    size_t              stack_frame_capacity;

    /* Stack balance analysis (P1: cached for inline annotations) */
    stack_analysis_t   *stack_analyses;
    size_t              stack_analysis_count;
    size_t              stack_analysis_capacity;

    /* AI-generated annotations (multi-pass enrichment) */
    char              **ai_func_names;        /* AI-suggested names indexed by func_sigs */
    char              **ai_func_descriptions; /* AI "why" descriptions indexed by func_sigs */
    void               *ai_ctx;               /* ai_context_t* for enrichment (opaque) */
    bool                ai_name_mode;         /* Enable AI naming pass */
    bool                ai_describe_mode;     /* Enable AI description pass */

    /* Liveness results (Sprint 5.4) */
    liveness_result_t  *liveness_results;
    size_t              liveness_count;
    size_t              liveness_capacity;

    /* Structure definitions (Sprint 6.3) */
    udef_db_t          *struct_db;          /* Built-in + custom structures */
    udef_db_t          *custom_struct_db;   /* User-loaded structures */

    /* Project file support (Sprint 6.4) */
    project_t          *project;            /* Active project (NULL if none) */

    /* Variable scope tracking */
    var_info_t         *variables;
    size_t              var_count;
    size_t              var_capacity;

    /* Cross-reference table */
    xref_t             *xrefs;
    size_t              xref_count;
    size_t              xref_capacity;

    /* Output */
    FILE               *output;

    /* Phase 4 Integration: Hardware context for I/O tracking */
    hw_context_t        hw_context;

    /* Phase 4: I/O pattern sequence annotations */
    io_pattern_annotation_t *io_pattern_annots;
    size_t              io_pattern_annot_count;
    size_t              io_pattern_annot_capacity;

    /* CFG recovery: cached jump table and tail call results */
    jump_table_t       *jump_tables;
    int                 jump_table_count;
    tail_call_t        *tail_calls;
    int                 tail_call_count;

    /* Sprint 2.3: User symbol database */
    user_symbol_db_t   *user_symbols;

    /* Sprint 2.5: Instruction cache for opt_hints and analysis */
    disasm_instr_t     *instr_cache;
    size_t              instr_cache_count;
    size_t              instr_cache_capacity;
    uint32_t           *instr_addr_map;     /* Address-to-index mapping (sorted) */
    size_t              instr_addr_map_size;

    /* Equate tracking: collect used equate names for EQU block emission */
    struct {
        uint32_t addr;
        char *name;          /* strdup'd — freed in disasm_free */
        char *description;   /* strdup'd or NULL — freed in disasm_free */
        uint8_t  category;   /* 0=hw, 1=rom, 2=zp, 3=prodos, 4=luma */
    } *used_equates;
    size_t              used_equate_count;

    /* Ledger DSM-59.  Names the emitter must NOT substitute, because a first
     * pass proved nothing defines them.  deasmiigs picks a name at a REFERRING
     * site by asking the symbol table, while the decision to DEFINE that name
     * is taken independently by whichever emitter later walks those bytes --
     * nothing connects the two, so a reference can be emitted for a label that
     * never appears.  Populated from the self-check's own definition detector
     * between the two passes; empty on pass one and on any run that needs no
     * second pass. */
    char              **suppressed_names;
    size_t              suppressed_count;
    size_t              used_equate_capacity;

    /* Per-function keyboard context: set by output walker for each function.
     * When true, CMP/CPX/CPY #imm substitutes full KEY_* names.
     * When false, only universal keys (RETURN, ESC, SPACE, arrows) are named. */
    bool                func_reads_kbd;

    /* DOS command detection (BLOAD/BSAVE/BRUN cross-reference) */
    #define MAX_DOS_COMMANDS 128
    struct {
        uint32_t call_addr;     /* address of JSR instruction */
        char     command[8];    /* "BLOAD", "BSAVE", "BRUN" */
        char     filename[32];  /* parsed filename */
        uint32_t load_addr;     /* parsed A$xxxx address, or 0 if absent */
        bool     has_addr;      /* true if A$xxxx was present */
    } dos_commands[MAX_DOS_COMMANDS];
    int                 dos_command_count;

    /* State */
    cpu_state_t         cpu_state;
    int                 error_count;
};

/* Ledger DSM-32: one INTERSEG relocation site.
 * `flat` is the offset of the patched BYTES in the concatenated image;
 * `seg` is the OMF segment number the record names (1-based) and `toff` the
 * offset inside it. */
/* `shift` is the record's OMF shift (0, or -16 for the bank word of the target
 * address).  Ledger DSM-80: a shifted INTERSEG cannot be said in source --
 * `^&SEGREF(...)` does not assemble -- so its consumers must decline it. */
struct interseg_site { uint32_t flat; uint32_t toff; uint16_t seg; uint8_t size;
                       int8_t shift; };
/* `flat`/`tflat` are IMAGE-relative (base_address not included), like
 * interseg_site.flat; `val` is the SEGMENT-relative target the record
 * actually stores, which is what the data bytes hold before linking.
 * Keeping both is the point: DSM-31 and DSM-38 were each one of these
 * two used where the other belonged. */
/* Ledger DSM-108.  `org` is the segment's ORG.  asmiigs writes the record's
 * value ORG-relative and the field ORG-absolute (OMF_ADDRESS_CONVENTIONS.md),
 * so the bytes to compare an operand with are `val + org`: `site_stored`.
 * GQuit's `seg_gldr` ORG $6800 matched none of its 470 sites. */
struct intraseg_site { uint32_t flat; uint32_t tflat; uint32_t val;
                       uint8_t size; int8_t shift; uint32_t org; };
static inline uint32_t site_stored(const struct intraseg_site *s) {
    return s->val + s->org;
}
/* Ledger DSM-94.  `name` points into the segment's extern_refs, which the
 * context's OMF owns.  `rel_origin` is nonzero for a RELEXPR. */
struct extern_site { uint32_t flat; int32_t addend; const char *name;
                     uint8_t size; int8_t shift; uint8_t rel_origin; };

/* Ledger DSM-94: the external reference whose field STARTS at `addr` with
 * width `len`, or NULL. */
const struct extern_site *disasm_extern_at(const disasm_context_t *ctx,
                                           uint32_t addr, int len);
/* Ledger DSM-94: `name`, `name+N` or `name-N` for site `x` into `buf`. */
void disasm_extern_spell(char *buf, size_t buf_size, const struct extern_site *x);
/* Ledger DSM-32: the INTERSEG record covering these bytes, or NULL. */
const struct interseg_site *disasm_interseg_at(disasm_context_t *ctx,
                                               uint32_t addr, int len);
/* LOOPX-04.  True when the `nbytes`-wide field of INTERSEG site `s` holds the
 * value a LINKER wrote there: the record's target resolved in this image's own
 * flat layout (the target segment's flat base plus `toff`, plus base_address),
 * shifted by the record's shift.  A linked load file stores that, not the
 * unshifted record offset an object stores, so the DSM-49/50/81 "stored value
 * equals the target" guard must accept either form. */
bool disasm_interseg_field_linked(const disasm_context_t *ctx,
                                  const struct interseg_site *s,
                                  uint32_t stored, int nbytes);
const struct intraseg_site *disasm_intraseg_at(disasm_context_t *ctx,
                                              uint32_t addr, int len);
/* Ledger DSM-80: the `shift=-16` cRELOC whose patched bytes START at `addr`. */
const struct intraseg_site *disasm_bankword_at(disasm_context_t *ctx,
                                              uint32_t addr, int len);
/* Ledger DSM-33: the `shift=-8` cRELOC whose patched bytes START at `addr`. */
const struct intraseg_site *disasm_selector_at(disasm_context_t *ctx,
                                              uint32_t addr, int len);
/* Ledger DSM-79: the flat offset at which the segment containing `flat_off`
 * begins -- 0 for a single-segment image or a raw binary. */
uint32_t disasm_flat_seg_base(const disasm_context_t *ctx, uint32_t flat_off);
/* ...and the flat offset at which that segment ENDS (exclusive); the image
 * size when there are no boundaries. */
uint32_t disasm_flat_seg_end(const disasm_context_t *ctx, uint32_t flat_off);
/* Ledger DSM-33: spell size=2 data field as relocatable anchor+$delta
 * (bankword => anchor+$delta>>16). */
bool disasm_spell_field_anchor(disasm_context_t *ctx, symbol_table_t *symbols,
                               uint32_t tflat, bool bankword,
                               char *buf, size_t buf_size);
/* Ledger DSM-123: a two-byte data field carrying a shift=-8/+8 record,
 * spelled `Label>>8` / `Label-1<<8` (or anchor+$delta). */
bool disasm_spell_selector_field(disasm_context_t *ctx, symbol_table_t *symbols,
                                 uint32_t addr, uint32_t stored,
                                 char *buf, size_t buf_size);
/* Ledger DSM-79: `resolve_jump_table` for a table whose address and entries
 * are relative to the segment starting at flat `seg_base`. */
int resolve_jump_table_seg(disasm_context_t *ctx, uint32_t seg_base,
                           uint32_t table_addr, int entry_size,
                           int max_entries, jump_table_t *table);

/* Ledger DSM-39: true when the object carries NO relocation over these bytes.
 * False whenever nothing is known -- silence is ignorance, not evidence. */
bool disasm_bytes_unrelocated(disasm_context_t *ctx, uint32_t addr, int len);

/*===========================================================================
 * Utility Functions (shared across modules)
 *===========================================================================*/

/* Memory allocation with zero initialization */
void* alloc_zero(size_t size);
void* realloc_safe(void *ptr, size_t size);

/* ROM vector lookup */
const char* lookup_rom_vector(uint32_t addr);
const char* lookup_rom_description(uint32_t addr);

/* Opcode compatibility wrapper */
static inline int opcode_lookup(uint8_t opcode, bool m_flag, bool x_flag,
                                 mnemonic_t *mnemonic, addr_mode_t *mode) {
    const opcode_info_t *info = lib65816_get_opcode(opcode);
    if (info) {
        if (mnemonic) *mnemonic = info->mnemonic;
        if (mode) *mode = info->addr_mode;
        return lib65816_get_instruction_size(opcode, m_flag, x_flag, false);
    }
    return 0;
}

/*===========================================================================
 * Shared Helper Functions
 * Used by multiple modules
 *===========================================================================*/

/* Loop type to string conversion */
const char* loop_type_str(loop_type_t type);

/* Lookup functions */
const loop_info_t* find_loop_at(disasm_context_t *ctx, uint32_t addr);
const loop_info_t* find_loop_tail_at(disasm_context_t *ctx, uint32_t addr);
const pattern_match_t* find_pattern_at(disasm_context_t *ctx, uint32_t addr);
const string_info_t* find_string_at(disasm_context_t *ctx, uint32_t addr);
bool is_data_at(disasm_context_t *ctx, uint32_t addr);
/* Ledger DSM-92: the emitter's own code-or-data ladder (output.c), exported so
 * the DSM-70 instruction-start scan sees the segment exactly as the output
 * walk does. */
bool disasm_byte_is_data_for_output(disasm_context_t *ctx, size_t off);

/* Call graph helpers */
size_t count_callers(disasm_context_t *ctx, uint32_t func_addr);
size_t count_callees(disasm_context_t *ctx, uint32_t func_addr);

/* Dataflow state lookup */
dataflow_state_t* get_dataflow_state(disasm_context_t *ctx, uint32_t addr);

/* Internal disassembly (with CPU target) */
int disasm_instruction_internal(const uint8_t *data, size_t size, uint32_t address,
                                 const cpu_state_t *state, cpu_target_t cpu_target,
                                 disasm_instr_t *out);

/*===========================================================================
 * Sprint 2.5: Instruction Cache API
 *===========================================================================*/

/**
 * Add an instruction to the cache
 *
 * @param ctx Disassembly context
 * @param instr Instruction to cache (copied)
 * @return true if added successfully
 */
bool instr_cache_add(disasm_context_t *ctx, const disasm_instr_t *instr);

/**
 * Get instruction at address from cache
 *
 * @param ctx Disassembly context
 * @param addr Address to look up
 * @return Pointer to cached instruction, or NULL if not found
 */
disasm_instr_t* instr_cache_get(disasm_context_t *ctx, uint32_t addr);

/**
 * Get range of instructions from cache
 *
 * @param ctx Disassembly context
 * @param start Start address (inclusive)
 * @param end End address (exclusive)
 * @param out Output array (caller-provided)
 * @param max_out Maximum entries to return
 * @return Number of instructions found
 */
size_t instr_cache_get_range(disasm_context_t *ctx, uint32_t start, uint32_t end,
                              disasm_instr_t **out, size_t max_out);

/**
 * Build address lookup map for efficient searching
 * Called after all instructions are cached
 *
 * @param ctx Disassembly context
 */
void instr_cache_build_map(disasm_context_t *ctx);

/**
 * Free instruction cache
 *
 * @param ctx Disassembly context
 */
void instr_cache_free(disasm_context_t *ctx);

/*===========================================================================
 * Module Function Declarations
 * These will be implemented in separate .c files as part of modularization
 *===========================================================================*/

/* cfg.c - Control Flow Graph (V2 enhanced) */
void add_cfg_edge(disasm_context_t *ctx, uint32_t from, uint32_t to, edge_type_t type);
void add_basic_block(disasm_context_t *ctx, uint32_t start, uint32_t end,
                     bool is_entry, bool is_exit);
void add_basic_block_typed(disasm_context_t *ctx, uint32_t start, uint32_t end,
                           block_type_t type);
void detect_loops(disasm_context_t *ctx);
void build_call_graph(disasm_context_t *ctx);
void compute_dominators(disasm_context_t *ctx);
int find_block_index(disasm_context_t *ctx, uint32_t addr);
bool block_dominates(disasm_context_t *ctx, size_t dom, size_t target);
int get_dom_depth(disasm_context_t *ctx, int block_idx);

/* Instruction classification helpers (V2) */
bool is_branch_instr(uint8_t opcode);
bool is_jump_instr(uint8_t opcode);
bool is_return_instr(uint8_t opcode);
bool is_call_instr(uint8_t opcode);
block_type_t get_block_type_from_opcode(uint8_t opcode, bool is_entry);

/* loops.c - Loop Analysis (consolidated) */
void analyze_loops(disasm_context_t *ctx);
void analyze_loop_variables(disasm_context_t *ctx);
void analyze_loop_structure(disasm_context_t *ctx);
int detect_loop_variables(disasm_context_t *ctx, const loop_info_t *loop,
                          loop_var_t *vars, int max_vars);
void calculate_loop_nesting(disasm_context_t *ctx);
void print_loop_analysis(disasm_context_t *ctx, FILE *fp);
const char* loop_type_name(loop_type_t type);
const char* loop_var_type_name(loop_var_type_t type);

/* Phase 4: Induction variable APIs */
bool loop_is_induction_modifier(uint8_t opcode, induction_var_t *var);
bool loop_is_induction_test(uint8_t opcode, induction_var_t *var);
const char *loop_induction_name(induction_var_t var);
bool loop_detect_counted(uint8_t branch_op, uint8_t prev_op, uint8_t imm,
                         loop_induction_t *induction);

/* Phase 4: Loop lookup and nesting */
loop_info_t *loop_find_by_head(disasm_context_t *ctx, uint32_t addr);
loop_info_t *loop_find_containing(disasm_context_t *ctx, uint32_t addr);
void loop_mark_inner(disasm_context_t *ctx);
const char *loop_format_label(const loop_info_t *loop, char *buf, size_t buflen);

/* call_analysis.c - Call Site Analysis */
void analyze_call_sites(disasm_context_t *ctx);
call_site_t* get_call_site(disasm_context_t *ctx, uint32_t call_addr);
void print_call_analysis(disasm_context_t *ctx, FILE *fp);
const char* param_location_name(param_location_t loc);
int generate_call_site_comment(const call_site_t *site, char *buf, size_t buf_size);

/* func_signature.c - Function Signature Inference */
void infer_function_signatures(disasm_context_t *ctx);
func_signature_t* get_func_signature(disasm_context_t *ctx, uint32_t func_addr);
void generate_func_prototype(const func_signature_t *sig, char *buf, size_t buf_size);
int generate_func_comment(const func_signature_t *sig, char *buf, size_t buf_size);
void print_func_signatures(disasm_context_t *ctx, FILE *fp);
const char* param_conv_name(param_conv_t conv);
const char* return_conv_name(return_conv_t conv);

/* Name inference (name_inference.c) — Pattern-based function naming */
size_t name_inference_run(disasm_context_t *ctx);

/* Symbol table rename with hash-correct re-bucketing (name_inference.c) */
bool symtab_rename(symbol_table_t *table, const char *old_name,
                   const char *new_name);

/* Immediate constant lookup (disasm.c) — context-aware constant naming.
 * reads_kbd: true if the containing function reads from KBD ($C000).
 * Non-universal KEY_* names (KEY_CTRL_x, KEY_letter, KEY_punctuation) are
 * only applied when reads_kbd is true, preventing false positives in
 * non-keyboard functions that use CMP for numeric comparisons. */
const char *lookup_immediate_constant(uint8_t value, mnemonic_t mnemonic,
                                       char *buf, size_t bufsize,
                                       bool reads_kbd);

/* Check if a code region starting at func_addr reads keyboard I/O.
 * Used by both equate prescan and output walker for KEY_* gating. */
bool func_reads_kbd_check(disasm_context_t *ctx, uint32_t func_addr);

/* Constant propagation (const_prop.c) */
constprop_ctx_t* constprop_create(void);
void constprop_destroy(constprop_ctx_t *ctx);
void constprop_reset(constprop_ctx_t *ctx);
void constprop_analyze(disasm_context_t *ctx);
bool constprop_is_const(const constprop_ctx_t *ctx, const_reg_t reg);
uint32_t constprop_get_value(const constprop_ctx_t *ctx, const_reg_t reg);
const_state_t constprop_get_state(const constprop_ctx_t *ctx, const_reg_t reg);
const const_val_t* constprop_get_mem(const constprop_ctx_t *ctx, uint32_t addr);
void constprop_get_stats(const constprop_ctx_t *ctx, size_t *constants,
                         size_t *loads, size_t *branches);
void constprop_print(const constprop_ctx_t *ctx, FILE *fp);

/* type_inference.c - Type Inference Engine */
const char* infer_type_name(infer_type_t type);
type_ctx_t* type_infer_create(void);
void type_infer_destroy(type_ctx_t *ctx);
void type_infer_reset(type_ctx_t *ctx);
void type_infer_analyze(type_ctx_t *ctx, const uint8_t *code, size_t size,
                        uint32_t base_addr);
infer_type_t type_infer_get(const type_ctx_t *ctx, uint32_t addr);
const type_entry_t* type_infer_get_entry(const type_ctx_t *ctx, uint32_t addr);
uint8_t type_infer_get_confidence(const type_ctx_t *ctx, uint32_t addr);
const char* type_infer_get_name(const type_ctx_t *ctx, uint32_t addr);
void type_infer_get_stats(const type_ctx_t *ctx, size_t *entries,
                          size_t *bytes, size_t *words, size_t *pointers,
                          size_t *arrays, size_t *structs);
void type_infer_print(const type_ctx_t *ctx, FILE *fp);

/* switch_case.c - Switch/Case Detection */
const char* switch_type_name(switch_type_t type);
switch_ctx_t* switch_create(void);
void switch_destroy(switch_ctx_t *ctx);
void switch_reset(switch_ctx_t *ctx);
void switch_analyze(switch_ctx_t *ctx, const uint8_t *code, size_t len,
                    uint32_t base_addr);
const switch_info_t* switch_get_at(const switch_ctx_t *ctx, uint32_t addr);
const switch_info_t* switch_get_by_addr(const switch_ctx_t *ctx, uint32_t addr);
bool switch_is_case_target(const switch_ctx_t *ctx, uint32_t addr);
void switch_get_stats(const switch_ctx_t *ctx, size_t *switches,
                      size_t *jump_tables, size_t *cmp_chains,
                      size_t *computed, size_t *total_cases);
void switch_print(const switch_ctx_t *ctx, FILE *fp);

/* xref.c - Cross-Reference Generation (disasm-specific) */
const char* disasm_xref_type_name(disasm_xref_type_t type);
disasm_xref_ctx_t* disasm_xref_create(void);
void disasm_xref_destroy(disasm_xref_ctx_t *ctx);
void disasm_xref_reset(disasm_xref_ctx_t *ctx);
bool disasm_xref_add(disasm_xref_ctx_t *ctx, uint32_t from, uint32_t to,
                     disasm_xref_type_t type, uint8_t opcode);
void disasm_xref_analyze(disasm_xref_ctx_t *ctx, const uint8_t *code,
                         size_t code_size, uint32_t base_addr);
size_t disasm_xref_get_refs_to(const disasm_xref_ctx_t *ctx, uint32_t addr,
                               disasm_xref_entry_t *out, size_t max_out);
size_t disasm_xref_get_refs_from(const disasm_xref_ctx_t *ctx, uint32_t addr,
                                 disasm_xref_entry_t *out, size_t max_out);
size_t disasm_xref_count_refs_to(const disasm_xref_ctx_t *ctx, uint32_t addr);
bool disasm_xref_has_refs_to(const disasm_xref_ctx_t *ctx, uint32_t addr);
size_t disasm_xref_get_targets(const disasm_xref_ctx_t *ctx, uint32_t *out, size_t max_out);
void disasm_xref_get_stats(const disasm_xref_ctx_t *ctx, size_t *total, size_t *calls,
                           size_t *jumps, size_t *branches, size_t *data);
void disasm_xref_sort_by_target(disasm_xref_ctx_t *ctx);
void disasm_xref_sort_by_source(disasm_xref_ctx_t *ctx);
void disasm_xref_print(disasm_xref_ctx_t *ctx, FILE *fp);
size_t disasm_xref_get_addrs_to(const disasm_xref_ctx_t *ctx, uint32_t target,
                                uint32_t *results, size_t max_results);

/* Sprint 3.5: Cross-reference export functions */
bool disasm_xref_export_json(disasm_xref_ctx_t *ctx, const char *filename,
                             const char *input_file);
bool disasm_xref_export_html(disasm_xref_ctx_t *ctx, const char *filename,
                             const char *input_file);

/* expr_simplify.c - Expression Simplification */
expr_simplify_ctx_t* expr_simplify_create(void);
void expr_simplify_destroy(expr_simplify_ctx_t *ctx);
void expr_simplify_reset(expr_simplify_ctx_t *ctx);
expr_node_t* expr_alloc(expr_simplify_ctx_t *ctx, expr_type_t type);
expr_node_t* expr_const(expr_simplify_ctx_t *ctx, uint32_t value);
expr_node_t* expr_reg(expr_simplify_ctx_t *ctx, uint8_t reg_id);
expr_node_t* expr_mem(expr_simplify_ctx_t *ctx, uint32_t addr);
expr_node_t* expr_binary(expr_simplify_ctx_t *ctx, expr_type_t op,
                         expr_node_t *left, expr_node_t *right);
expr_node_t* expr_unary(expr_simplify_ctx_t *ctx, expr_type_t op,
                        expr_node_t *operand);
bool expr_equiv(const expr_node_t *a, const expr_node_t *b);
bool expr_is_const(const expr_node_t *e, uint32_t value);
bool expr_is_const_any(const expr_node_t *e);
bool expr_is_reg(const expr_node_t *e, uint8_t reg_id);
expr_node_t* expr_simplify(expr_simplify_ctx_t *ctx, expr_node_t *expr);
void expr_simplify_get_stats(const expr_simplify_ctx_t *ctx,
                             size_t *nodes, size_t *simplifications,
                             size_t *identities, size_t *strength_reductions);
const char* expr_type_name(expr_type_t type);
void expr_simplify_print(const expr_simplify_ctx_t *ctx, FILE *fp);
int expr_format_node(const expr_node_t *node, char *buf, size_t buflen);

/* stack_depth.c - Stack Depth Tracking */
stack_depth_ctx_t* stack_depth_create(void);
void stack_depth_destroy(stack_depth_ctx_t *ctx);
void stack_depth_reset(stack_depth_ctx_t *ctx);
void stack_depth_event(stack_depth_ctx_t *ctx, uint32_t addr,
                       uint8_t opcode, int16_t change);
void stack_depth_analyze(stack_depth_ctx_t *ctx, const uint8_t *code,
                         size_t code_size, uint32_t base_addr);
int16_t stack_depth_get_current(const stack_depth_ctx_t *ctx);
int16_t stack_depth_get_min(const stack_depth_ctx_t *ctx);
int16_t stack_depth_get_max(const stack_depth_ctx_t *ctx);
bool stack_depth_is_balanced(const stack_depth_ctx_t *ctx);
int16_t stack_depth_get_locals_size(const stack_depth_ctx_t *ctx);
int16_t stack_depth_at_addr(const stack_depth_ctx_t *ctx, uint32_t addr);
void stack_depth_get_stats(const stack_depth_ctx_t *ctx,
                           size_t *events, size_t *pushes, size_t *pulls,
                           size_t *calls, size_t *returns);
void stack_depth_print(const stack_depth_ctx_t *ctx, FILE *fp);

/* data_type_infer.c - Data Type Inference (Iteration 34) */
dtype2_ctx_t* dtype2_create(void);
void dtype2_destroy(dtype2_ctx_t *ctx);
void dtype2_reset(dtype2_ctx_t *ctx);
dtype2_info_t* dtype2_get(dtype2_ctx_t *ctx, uint32_t addr);
const char* dtype2_name(data_type_t type);
void dtype2_analyze(dtype2_ctx_t *ctx, const uint8_t *code,
                    size_t code_size, uint32_t base_addr);
void dtype2_name_vars(dtype2_ctx_t *ctx);
const dtype2_info_t* dtype2_lookup(const dtype2_ctx_t *ctx, uint32_t addr);
data_type_t dtype2_get_type(const dtype2_ctx_t *ctx, uint32_t addr);
uint8_t dtype2_get_confidence(const dtype2_ctx_t *ctx, uint32_t addr);
void dtype2_get_stats(const dtype2_ctx_t *ctx,
                      size_t *entries, size_t *bytes, size_t *words,
                      size_t *pointers, size_t *arrays, size_t *structs);
void dtype2_print(const dtype2_ctx_t *ctx, FILE *fp);

/* patterns.c - Pattern Recognition */
void add_pattern(disasm_context_t *ctx, pattern_type_t type,
                 uint32_t start, uint32_t end, const char *desc);
void detect_patterns(disasm_context_t *ctx);
const char* get_hardware_name(uint32_t addr);
const char* get_toolset_name(uint8_t toolset);
const char* get_tool_function_name(uint16_t tool_num);
const char* get_gsos_call_name(uint16_t call_num);

/* dataflow.c - Data Flow Analysis */
dataflow_state_t* get_dataflow_state(disasm_context_t *ctx, uint32_t addr);
void update_dataflow(disasm_context_t *ctx, uint32_t addr,
                     uint8_t opcode, const uint8_t *operand_bytes,
                     dataflow_state_t *in_state, dataflow_state_t *out_state,
                     const cpu_state_t *cpu);
void compute_dataflow(disasm_context_t *ctx);
const char* value_source_str(value_source_t src);

/* strings.c - String Detection */
void add_string(disasm_context_t *ctx, uint32_t addr, uint16_t length,
                string_type_t type, bool high_bit);
void detect_strings(disasm_context_t *ctx);

/* dead_code.c - Dead Code Detection */
void detect_dead_code(disasm_context_t *ctx);

/* func_analysis.c - Function Analysis */
typedef enum {
    CALL_CONV_UNKNOWN,
    CALL_CONV_C,          /* C calling convention: caller cleans stack */
    CALL_CONV_PASCAL,     /* Pascal: callee cleans stack */
    CALL_CONV_REGISTER,   /* Fastcall: params in A/X/Y */
    CALL_CONV_TOOLBOX,    /* IIgs Toolbox: stack-based with result */
    CALL_CONV_INTERRUPT   /* Interrupt handler */
} call_conv_t;

/* Register usage flags returned by get_opcode_reg_usage().  Shared rather than
 * file-local since ledger DSM-10: `dataflow.c` needs the WRITE set to know
 * which registers an instruction invalidates, and duplicating the table there
 * is how the two drifted apart in the first place. */
#define REG_A_READ    0x01
#define REG_A_WRITE   0x02
#define REG_X_READ    0x04
#define REG_X_WRITE   0x08
#define REG_Y_READ    0x10
#define REG_Y_WRITE   0x20
#define REG_S_MODIFY  0x40  /* Stack modified */
#define REG_P_MODIFY  0x80  /* Status flags modified */

uint8_t get_opcode_reg_usage(uint8_t opcode);
void analyze_register_usage(disasm_context_t *ctx);
call_conv_t detect_calling_convention(disasm_context_t *ctx, uint32_t func_entry);
void analyze_calling_conventions(disasm_context_t *ctx);

/* jump_tables.c - Jump Table Resolution (types defined above) */
int resolve_jump_table(disasm_context_t *ctx, uint32_t table_addr,
                       int entry_size, int max_entries, jump_table_t *table);
int find_and_resolve_jump_tables(disasm_context_t *ctx,
                                 jump_table_t *tables, int max_tables);
void print_jump_tables(const jump_table_t *tables, int count, FILE *fp);

/* stack_analysis.c - Stack Balance Tracking */
typedef struct {
    uint32_t addr;              /* Instruction address */
    int16_t  balance;           /* Net stack balance at this point */
    int16_t  min_balance;       /* Minimum balance reached */
    int16_t  max_balance;       /* Maximum balance reached */
    bool     is_call;           /* Is this a JSR/JSL? */
    bool     is_return;         /* Is this RTS/RTL/RTI? */
    bool     balanced;          /* True if path is balanced to here */
} stack_state_t;

struct stack_analysis_s {
    uint32_t      func_addr;     /* Function entry */
    int16_t       final_balance; /* Balance at return (should be 0) */
    int16_t       max_depth;     /* Maximum stack depth used */
    bool          is_balanced;   /* True if all paths balance */
    bool          has_imbalance; /* True if any path is unbalanced */
    uint32_t      imbalance_addr; /* Address of first imbalance */
    stack_state_t states[256];   /* Per-instruction state */
    size_t        state_count;
};

int analyze_stack_balance(disasm_context_t *ctx, uint32_t func_addr,
                          stack_analysis_t *analysis);
void print_stack_analysis(const stack_analysis_t *analysis, FILE *fp);

/* Extended stack frame analysis (from Iteration 37) */
typedef struct {
    uint32_t    func_addr;          /* Function entry address */
    char        func_name[64];      /* Function name (if known) */
    int16_t     max_depth;          /* Maximum stack depth reached */
    int16_t     local_size;         /* Size of local variable area */
    int16_t     param_size;         /* Estimated parameter size */
    size_t      push_count;         /* Number of push operations */
    size_t      pull_count;         /* Number of pull operations */
    bool        has_frame;          /* Uses stack frame (PHD/TCD pattern) */
    bool        is_balanced;        /* Push/pull operations balanced */
    bool        has_underflow;      /* Potential stack underflow detected */
    bool        has_overflow;       /* Excessive stack usage detected */
    uint32_t    frame_setup_addr;   /* Address of frame setup */
    uint32_t    frame_teardown_addr;/* Address of frame teardown */
} stack_frame_info_t;

int analyze_stack_frame(disasm_context_t *ctx, uint32_t func_addr,
                        const char *func_name, stack_frame_info_t *frame_info);
void print_stack_frame_info(const stack_frame_info_t *info, FILE *fp);

/* tail_calls.c - Tail Call Detection (base types defined above) */
typedef struct {
    uint32_t    func_addr;          /* Function being analyzed */
    tail_call_t tail_calls[16];     /* Detected tail calls */
    int         tail_call_count;
    bool        has_normal_return;  /* Also has RTS/RTL */
} tail_call_analysis_t;

int detect_tail_calls(disasm_context_t *ctx, uint32_t func_addr,
                      tail_call_analysis_t *analysis);
void print_tail_call_analysis(const tail_call_analysis_t *analysis, FILE *fp);
int analyze_function_calls(disasm_context_t *ctx, uint32_t func_addr,
                           stack_analysis_t *stack_out,
                           tail_call_analysis_t *tail_out);

/* liveness.c - Register Liveness Analysis */
typedef enum {
    REG_A = 0x01,       /* Accumulator */
    REG_X = 0x02,       /* X index */
    REG_Y = 0x04,       /* Y index */
    REG_S = 0x08,       /* Stack pointer */
    REG_D = 0x10,       /* Direct page */
    REG_B = 0x20,       /* Data bank */
    REG_P = 0x40,       /* Processor status */
    REG_PC = 0x80       /* Program counter */
} reg_set_t;

#define REG_ALL (REG_A | REG_X | REG_Y | REG_S | REG_D | REG_B | REG_P)

typedef struct {
    uint32_t    addr;           /* Instruction address */
    uint8_t     uses;           /* Registers used (read) */
    uint8_t     defs;           /* Registers defined (written) */
    uint8_t     live_in;        /* Live registers at entry */
    uint8_t     live_out;       /* Live registers at exit */
} liveness_info_t;

struct liveness_result_s {
    uint32_t        func_addr;
    liveness_info_t *insts;         /* Per-instruction info */
    size_t          inst_count;
    size_t          inst_capacity;  /* Space available for insts array */
    uint8_t         params_detected; /* Registers live at entry (parameters) */
    uint8_t         returns_detected; /* Registers live at return (results) */
    uint8_t         preserved;      /* Caller-saved registers preserved */
    uint8_t         clobbered;      /* Registers modified */
    bool            is_converged;   /* Did analysis converge? */
    size_t          iteration_count; /* Iterations to converge */
    size_t          dead_store_count; /* Dead stores detected */
};
/* Note: liveness_result_t typedef is forward declared before disasm_context_s */

/* Note: liveness_free() no longer needed - caller manages inst array */
int analyze_register_liveness(disasm_context_t *ctx, uint32_t func_addr,
                              liveness_result_t *result);
void print_liveness_analysis(const liveness_result_t *result, FILE *fp);

/* Sprint 5.4: Liveness pipeline integration */
void analyze_all_liveness(disasm_context_t *ctx);
liveness_result_t* get_liveness_result(disasm_context_t *ctx, uint32_t func_addr);
int generate_liveness_comment(const liveness_result_t *result, char *buf, size_t buf_size);
void print_all_liveness(disasm_context_t *ctx, FILE *fp);

/* cfg.c - Control Flow Graph Analysis */
void add_cfg_edge(disasm_context_t *ctx, uint32_t from, uint32_t to,
                  edge_type_t type);
void add_basic_block(disasm_context_t *ctx, uint32_t start, uint32_t end,
                     bool is_entry, bool is_exit);
void detect_loops(disasm_context_t *ctx);
void build_call_graph(disasm_context_t *ctx);
size_t count_callers(disasm_context_t *ctx, uint32_t func_addr);
size_t count_callees(disasm_context_t *ctx, uint32_t caller_addr);
int find_block_index(disasm_context_t *ctx, uint32_t addr);
void compute_dominators(disasm_context_t *ctx);
bool block_dominates(disasm_context_t *ctx, size_t a, size_t b);
int get_dom_depth(disasm_context_t *ctx, int block_idx);

/* output.c - Output Formatting */

/* Phase 4: Address format options */
typedef enum {
    ADDR_FMT_24BIT,         /* $01C030 */
    ADDR_FMT_BANK_OFFSET,   /* $01/C030 */
    ADDR_FMT_16BIT,         /* $C030 (bank 0 implied) */
    ADDR_FMT_DECIMAL        /* 114736 */
} addr_format_t;

/* Phase 4: Comment style options */
typedef enum {
    COMMENT_STYLE_ASM,      /* ; comment */
    COMMENT_STYLE_C,        /* comment */
    COMMENT_STYLE_CPP,      /* // comment */
    COMMENT_STYLE_NONE      /* no comment marker */
} comment_style_t;

/* Phase 4: Operand format options */
typedef enum {
    OPERAND_FMT_HEX,        /* $C030 */
    OPERAND_FMT_SYMBOLIC,   /* SPKR */
    OPERAND_FMT_BOTH        /* SPKR ($C030) */
} operand_format_t;

/* Phase 4: annot_verbosity_t is defined in symbolic_annotate.h */
/* Include symbolic_annotate.h for annotation types */

/* Phase 4: Output configuration */
typedef struct {
    addr_format_t addr_format;
    comment_style_t comment_style;
    operand_format_t operand_format;
    annot_verbosity_t verbosity;
    bool show_bytes;
    bool show_labels;
    bool show_annotations;
    bool show_subsystem_headers;
    bool show_block_markers;
} output_config_t;

#define OUTPUT_CONFIG_DEFAULT { \
    ADDR_FMT_BANK_OFFSET, COMMENT_STYLE_ASM, OPERAND_FMT_HEX, \
    ANNOT_NORMAL, true, true, true, false, false \
}

void output_header(disasm_context_t *ctx);
void output_analysis_summary(disasm_context_t *ctx);
void output_json(disasm_context_t *ctx);
void output_dot(disasm_context_t *ctx);
void output_markdown(disasm_context_t *ctx);
void output_html(disasm_context_t *ctx);
void output_instruction(disasm_context_t *ctx, uint32_t addr, const disasm_instr_t *instr);
int disassemble_linear(disasm_context_t *ctx);
/* Ledger DSM-59.  True when a first emit pass proved nothing defines this
 * name, so a referring site must fall back to the literal value. */
bool disasm_name_suppressed(const disasm_context_t *ctx, const char *n);
/* Ledger DSM-95: the CPU state every walk enters segment `off` in. */
cpu_state_t disasm_segment_entry_state(const disasm_context_t *ctx, uint32_t off);
/* Ledger DSM-120: width decisions the emitter and DSM-70's walk share. */
bool disasm_flow_end_state(const disasm_context_t *ctx, uint32_t off,
                           cpu_state_t *st);
int disasm_scan_width(disasm_context_t *ctx, uint32_t offset, uint32_t addr,
                      const cpu_state_t *state, int len, disasm_instr_t *instr);

/* Sprint 2.3: Instruction formatting with user symbols and auto-labels */
char* format_instruction_with_symbols(const disasm_instr_t *instr, char *buf,
                                       size_t buf_size, bool uppercase,
                                       const user_symbol_db_t *user_symbols,
                                       symbol_table_t *symbols,
                                       uint32_t seg_base, uint32_t seg_end,
                                       disasm_context_t *ctx);

/* Equate pre-scan: walk all instructions to collect referenced equates */
void collect_equates_prescan(disasm_context_t *ctx);

/* Phase 4: Output formatting functions */
int output_format_address(uint32_t addr, addr_format_t fmt, char *buf, size_t len);
int output_format_comment(const char *text, comment_style_t style, char *buf, size_t len);
int output_format_subsystem_header(iigs_subsystem_t subsys, const output_config_t *config,
                                   char *buf, size_t len);
int output_format_block_start(const char *name, uint32_t addr,
                              const output_config_t *config, char *buf, size_t len);
int output_format_block_end(const output_config_t *config, char *buf, size_t len);

/* opt_hints.c - Pattern-Based Optimization Hints */
typedef enum {
    OPT_NONE            = 0,    /* No optimization possible */
    OPT_REDUNDANT_LOAD  = 1,    /* Load of already-loaded value */
    OPT_DEAD_STORE      = 2,    /* Store that is never read */
    OPT_STRENGTH_RED    = 3,    /* Strength reduction possible */
    OPT_PEEPHOLE        = 4,    /* Peephole optimization */
    OPT_LOOP_INVARIANT  = 5,    /* Loop invariant motion */
    OPT_COMMON_SUBEXPR  = 6,    /* Common subexpression */
    OPT_TAIL_CALL       = 7,    /* Can be tail call optimized */
    OPT_BRANCH_THREAD   = 8,    /* Branch threading possible */
    OPT_CONST_FOLD      = 9,    /* Constant folding */
    OPT_INLINE          = 10,   /* Small function, can inline */
    OPT_UNROLL          = 11,   /* Small loop, can unroll */
} opt_hint_type_t;

typedef enum {
    OPT_PRI_LOW         = 0,    /* Minor improvement */
    OPT_PRI_MEDIUM      = 1,    /* Moderate improvement */
    OPT_PRI_HIGH        = 2,    /* Significant improvement */
    OPT_PRI_CRITICAL    = 3,    /* Major performance gain */
} opt_priority_t;

typedef struct {
    uint32_t        addr;           /* Instruction address */
    opt_hint_type_t type;           /* Hint type */
    opt_priority_t  priority;       /* Optimization priority */
    uint32_t        savings;        /* Estimated cycles/bytes saved */
    uint32_t        related_addr;   /* Related instruction (if any) */
    char            *description;   /* Human-readable hint */
    uint16_t        flags;          /* Additional flags */
} opt_hint_t;

struct opt_ctx_s {
    opt_hint_t      *hints;         /* Array of hints */
    size_t          hint_count;     /* Number of hints */
    size_t          hint_capacity;  /* Array capacity */
    disasm_instr_t  *instrs;        /* Instruction array reference */
    size_t          instr_count;    /* Instruction count */
    uint32_t        total_savings;  /* Estimated total savings */
    uint32_t        flags;          /* Analysis flags */
};
/* opt_ctx_t is forward-declared before disasm_context_s */

opt_ctx_t *opt_create(disasm_instr_t *instrs, size_t count);
void opt_destroy(opt_ctx_t *ctx);
void opt_analyze(opt_ctx_t *ctx);
void opt_get_stats(const opt_ctx_t *ctx, size_t *hint_count,
                   uint32_t *total_savings, size_t counts[12]);
void opt_print(const opt_ctx_t *ctx, FILE *fp);

/**
 * Get optimization hint at a specific address
 * @param ctx Optimization context
 * @param addr Address to look up
 * @return Pointer to hint, or NULL if no hint at this address
 */
const opt_hint_t *opt_get_hint_at(const opt_ctx_t *ctx, uint32_t addr);

/**
 * Get optimization hint type name
 * @param type Hint type
 * @return String name of hint type
 */
const char *opt_hint_type_name(opt_hint_type_t type);

/* stack_frame.c - Stack Frame Reconstruction */

/* Phase 4: Frame type classification */
typedef enum {
    FRAME_NONE = 0,
    FRAME_DP_STANDARD,      /* PHD; TSC; SEC; SBC #n; TCS; TCD */
    FRAME_DP_SIMPLE,        /* PHD; TSC; TCD (no locals) */
    FRAME_PUSH_ONLY,        /* Just register saves */
    FRAME_CUSTOM
} frame_type_t;

/* Phase 4: Frame info for pattern detection */
struct frame_info_s {
    uint32_t func_addr;         /* Function address (Sprint 5.3) */
    frame_type_t type;
    uint16_t local_size;
    uint16_t frame_size;
    uint16_t param_size;        /* Total parameter bytes (Sprint 5.3) */
    bool saves_dp;
    bool saves_a;
    bool saves_x;
    bool saves_y;
    bool saves_b;
    bool uses_dp_relative;
    bool is_leaf;               /* No calls to other functions (Sprint 5.3) */

    /* Locals and parameters */
    struct {
        int16_t offset;
        uint16_t size;
        bool is_parameter;
        uint8_t access_count;   /* How many times accessed */
        char name[16];          /* Generated name (Sprint 5.3) */
    } locals[32];
    size_t local_count;
};
/* Note: frame_info_t typedef is forward declared before disasm_context_s */

typedef enum {
    FRAME_SLOT_UNKNOWN        = 0,    /* Unknown usage */
    FRAME_SLOT_LOCAL          = 1,    /* Local variable */
    FRAME_SLOT_PARAMETER      = 2,    /* Function parameter */
    FRAME_SLOT_SAVED_REG      = 3,    /* Saved register */
    FRAME_SLOT_RETURN_ADDR    = 4,    /* Return address */
    FRAME_SLOT_FRAME_PTR      = 5,    /* Saved frame pointer */
    FRAME_SLOT_TEMP           = 6,    /* Temporary storage */
    FRAME_SLOT_PADDING        = 7,    /* Alignment padding */
} frame_slot_type_t;

typedef struct {
    int16_t         offset;     /* Offset from stack frame base */
    uint16_t        size;       /* Size in bytes */
    frame_slot_type_t     type;       /* Slot type */
    char            *name;      /* Slot name (if known) */
    uint8_t         reg;        /* Associated register (if saved reg) */
    uint16_t        flags;      /* Additional flags */
    uint32_t        access_count;   /* Number of accesses */
    uint32_t        last_access;    /* Last access address */
} frame_slot_t;

typedef struct {
    uint32_t        func_addr;      /* Function start address */
    uint32_t        func_end;       /* Function end address */
    frame_slot_t    *slots;         /* Stack slots */
    size_t          slot_count;     /* Number of slots */
    size_t          slot_capacity;  /* Array capacity */
    int16_t         frame_size;     /* Total frame size */
    int16_t         param_size;     /* Parameter area size */
    int16_t         local_size;     /* Local variable size */
    int16_t         saved_size;     /* Saved register size */
    bool            uses_frame_ptr; /* Uses D register as frame pointer */
    bool            is_leaf;        /* No calls (leaf function) */
    bool            has_varargs;    /* Variable argument function */
    uint16_t        prologue_size;  /* Prologue instruction count */
    uint16_t        epilogue_size;  /* Epilogue instruction count */
} stack_frame_t;

typedef struct {
    stack_frame_t   *frames;        /* Array of frames */
    size_t          frame_count;    /* Number of frames */
    size_t          frame_capacity; /* Array capacity */
    disasm_instr_t  *instrs;        /* Instruction array */
    size_t          instr_count;    /* Instruction count */
    int16_t         current_sp;     /* Current SP offset */
    uint32_t        flags;          /* Analysis flags */
} frame_ctx_t;

frame_ctx_t *frame_create(disasm_instr_t *instrs, size_t count);
void frame_destroy(frame_ctx_t *ctx);
void frame_analyze(frame_ctx_t *ctx);
void frame_get_stats(const frame_ctx_t *ctx, size_t *frame_count,
                     size_t *total_locals, size_t *leaf_count);
void frame_print(const frame_ctx_t *ctx, FILE *fp);

/* Phase 4: Frame type classification and pattern detection */
const char *frame_type_name(frame_type_t type);
void frame_init(frame_info_t *info);
size_t frame_detect_setup(const uint8_t *bytes, size_t len, frame_info_t *info);
bool frame_is_dp_teardown(const uint8_t *bytes, size_t len);
bool frame_add_local(frame_info_t *info, int16_t offset, uint16_t size,
                     bool is_parameter);
const char *frame_format_summary(const frame_info_t *info, char *buf, size_t buflen);

/* Sprint 5.3: Stack frame reconstruction pipeline */
void analyze_stack_frames(disasm_context_t *ctx);
frame_info_t* get_stack_frame(disasm_context_t *ctx, uint32_t func_addr);
int generate_frame_comment(const frame_info_t *frame, char *buf, size_t buf_size);
void print_stack_frames(disasm_context_t *ctx, FILE *fp);

/* The input image allocator (disasm.c).  NULL, NULL restores malloc/free.
 * Ledger EXT-04: test_operand_at_end installs a guard-page allocator. */
typedef uint8_t *(*disasm_input_alloc_fn)(size_t size);
typedef void (*disasm_input_free_fn)(uint8_t *data);
void disasm_set_input_allocator(disasm_input_alloc_fn alloc, disasm_input_free_fn release);

#ifdef __cplusplus
}
#endif

#endif /* DISASM_INTERNAL_H */
