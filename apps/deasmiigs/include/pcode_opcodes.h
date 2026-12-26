/**
 * @file pcode_opcodes.h
 * @brief UCSD Pascal p-code opcode types and table declarations
 *
 * Shared type definitions used by pcode_opcodes.c, pcode_disasm.c,
 * and pcode_analysis.c. Centralizes enum/struct definitions that
 * were previously duplicated across three source files.
 */

#ifndef PCODE_OPCODES_H
#define PCODE_OPCODES_H

/*===========================================================================
 * Opcode Parameter Types
 *===========================================================================*/

typedef enum {
    P_NONE = 0,     /* No operand */
    P_UB,            /* Unsigned byte */
    P_SB,            /* Signed byte (jump offset) */
    P_DB,            /* Don't-care byte (0-127) */
    P_B,             /* "Big" (1 or 2 bytes) */
    P_W,             /* Word (2 bytes LE) */
    P_CSP,           /* CSP procedure index */
    P_CXP,           /* CXP: UB seg, UB proc */
    P_LSA,           /* String literal: UB len, then chars */
    P_LDC,           /* Multi-word constant block */
    P_XJP,           /* Case jump table */
    P_CMP,           /* Comparison type byte */
    P_RET,           /* Return (DB = words to return) */
} pcode_param_t;

/*===========================================================================
 * Opcode Table Entry
 *===========================================================================*/

typedef struct {
    const char *mnemonic;
    pcode_param_t p1;
    pcode_param_t p2;
    const char *description;
} pcode_opinfo_t;

/*===========================================================================
 * Global opcode table and name lookup functions
 *===========================================================================*/

extern const pcode_opinfo_t pcode_optable[256];
extern const char *pcode_csp_name(int index);
extern const char *pcode_cxp_seg0_name(int proc_num);
extern const char *pcode_cmp_type_name(int type_byte);

#endif /* PCODE_OPCODES_H */
