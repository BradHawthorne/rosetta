/**
 * @file pcode_opcodes.c
 * @brief Complete UCSD Pascal p-code opcode table (Apple Pascal II.1)
 *
 * 256 opcodes: $00-$7F = SLDC n (load small constant)
 *              $80-$FF = named instructions with optional operands
 *
 * Operand types match the Apple Pascal p-machine documentation:
 *   UB  = Unsigned byte (1 byte)
 *   SB  = Signed byte (1 byte, jump offset)
 *   DB  = Don't-care byte (1 byte, always 0-127)
 *   B   = "Big" (1 byte if 0-127, 2 bytes if bit 7 set)
 *   W   = Word (2 bytes, little-endian)
 *
 * Special operand types for complex instructions:
 *   CSP = Standard procedure index (like UB but with name lookup)
 *   CXP = External call (UB segment + UB procedure)
 *   LSA = String literal (UB length + chars)
 *   LDC = Multi-word constant (UB count + words)
 *   XJP = Case jump table (word-aligned min/max/default + entries)
 *   CMP = Comparison type byte
 *
 * Reference: Apple Pascal Operating System Reference Manual, Appendix A
 * Reference: pascal.hansotten.com opcode table (L.Boshell 1983-1996)
 * Reference: P-DECODE.TXT (Chris Wilson, 1981)
 */

#include "pcode_format.h"
#include "pcode_opcodes.h"
#include <stddef.h>

/*===========================================================================
 * The Complete Opcode Table (256 entries)
 *
 * Apple Pascal II.1 (same as II.0 for opcodes $80-$FF)
 *===========================================================================*/

const pcode_opinfo_t pcode_optable[256] = {
    /* $00-$7F: SLDC (Short Load Constant) */
    [0x00] = {"SLDC0",   P_NONE, P_NONE, "Push constant 0"},
    [0x01] = {"SLDC1",   P_NONE, P_NONE, "Push constant 1"},
    [0x02] = {"SLDC2",   P_NONE, P_NONE, "Push constant 2"},
    [0x03] = {"SLDC3",   P_NONE, P_NONE, "Push constant 3"},
    [0x04] = {"SLDC4",   P_NONE, P_NONE, "Push constant 4"},
    [0x05] = {"SLDC5",   P_NONE, P_NONE, "Push constant 5"},
    [0x06] = {"SLDC6",   P_NONE, P_NONE, "Push constant 6"},
    [0x07] = {"SLDC7",   P_NONE, P_NONE, "Push constant 7"},
    [0x08] = {"SLDC8",   P_NONE, P_NONE, "Push constant 8"},
    [0x09] = {"SLDC9",   P_NONE, P_NONE, "Push constant 9"},
    [0x0A] = {"SLDC10",  P_NONE, P_NONE, "Push constant 10"},
    [0x0B] = {"SLDC11",  P_NONE, P_NONE, "Push constant 11"},
    [0x0C] = {"SLDC12",  P_NONE, P_NONE, "Push constant 12"},
    [0x0D] = {"SLDC13",  P_NONE, P_NONE, "Push constant 13"},
    [0x0E] = {"SLDC14",  P_NONE, P_NONE, "Push constant 14"},
    [0x0F] = {"SLDC15",  P_NONE, P_NONE, "Push constant 15"},
    /* $10-$7F: SLDC 16-127 (same pattern, omitted for brevity —
     * handled generically in decoder as "SLDC n") */

    /* $80: ABI — Absolute value of integer */
    [0x80] = {"ABI",     P_NONE, P_NONE, "Absolute value of integer"},
    /* $81: ABR — Absolute value of real */
    [0x81] = {"ABR",     P_NONE, P_NONE, "Absolute value of real"},
    /* $82: ADI — Add integers */
    [0x82] = {"ADI",     P_NONE, P_NONE, "Add integers (tos-1 + tos)"},
    /* $83: ADR — Add reals */
    [0x83] = {"ADR",     P_NONE, P_NONE, "Add reals (tos-1 + tos)"},
    /* $84: LAND — Logical AND */
    [0x84] = {"LAND",    P_NONE, P_NONE, "Logical AND (tos-1 AND tos)"},
    /* $85: DIF — Set difference */
    [0x85] = {"DIF",     P_NONE, P_NONE, "Set difference (tos-1 - tos)"},
    /* $86: DVI — Divide integers */
    [0x86] = {"DVI",     P_NONE, P_NONE, "Divide integers (tos-1 DIV tos)"},
    /* $87: DVR — Divide reals */
    [0x87] = {"DVR",     P_NONE, P_NONE, "Divide reals (tos-1 / tos)"},
    /* $88: CHK — Check subrange bounds */
    [0x88] = {"CHK",     P_NONE, P_NONE, "Check tos-1 <= tos-2 <= tos"},
    /* $89: FLO — Float next-to-top (tos-1 int → real) */
    [0x89] = {"FLO",     P_NONE, P_NONE, "Float tos-1 (int to real)"},
    /* $8A: FLT — Float top (tos int → real) */
    [0x8A] = {"FLT",     P_NONE, P_NONE, "Float tos (int to real)"},
    /* $8B: INN — Set membership */
    [0x8B] = {"INN",     P_NONE, P_NONE, "Set membership (tos-1 IN tos)"},
    /* $8C: INT — Set intersection */
    [0x8C] = {"INT",     P_NONE, P_NONE, "Set intersection (tos-1 * tos)"},
    /* $8D: LOR — Logical OR */
    [0x8D] = {"LOR",     P_NONE, P_NONE, "Logical OR (tos-1 OR tos)"},
    /* $8E: MODI — Modulo integers */
    [0x8E] = {"MODI",    P_NONE, P_NONE, "Modulo integers (tos-1 MOD tos)"},
    /* $8F: MPI — Multiply integers */
    [0x8F] = {"MPI",     P_NONE, P_NONE, "Multiply integers (tos-1 * tos)"},
    /* $90: MPR — Multiply reals */
    [0x90] = {"MPR",     P_NONE, P_NONE, "Multiply reals (tos-1 * tos)"},
    /* $91: NGI — Negate integer */
    [0x91] = {"NGI",     P_NONE, P_NONE, "Negate integer (-tos)"},
    /* $92: NGR — Negate real */
    [0x92] = {"NGR",     P_NONE, P_NONE, "Negate real (-tos)"},
    /* $93: LNOT — Logical NOT */
    [0x93] = {"LNOT",    P_NONE, P_NONE, "Logical NOT (NOT tos)"},
    /* $94: SRS — Build subrange set */
    [0x94] = {"SRS",     P_NONE, P_NONE, "Build set [tos-1..tos]"},
    /* $95: SBI — Subtract integers */
    [0x95] = {"SBI",     P_NONE, P_NONE, "Subtract integers (tos-1 - tos)"},
    /* $96: SBR — Subtract reals */
    [0x96] = {"SBR",     P_NONE, P_NONE, "Subtract reals (tos-1 - tos)"},
    /* $97: SGS — Build singleton set */
    [0x97] = {"SGS",     P_NONE, P_NONE, "Build set [tos]"},
    /* $98: SQI — Square integer */
    [0x98] = {"SQI",     P_NONE, P_NONE, "Square integer (tos * tos)"},
    /* $99: SQR — Square real */
    [0x99] = {"SQR",     P_NONE, P_NONE, "Square real (tos * tos)"},
    /* $9A: STO — Store indirect word */
    [0x9A] = {"STO",     P_NONE, P_NONE, "Store tos into [tos-1]"},
    /* $9B: IXS — Index string array */
    [0x9B] = {"IXS",     P_NONE, P_NONE, "Index string (tos-1[tos])"},
    /* $9C: UNI — Set union */
    [0x9C] = {"UNI",     P_NONE, P_NONE, "Set union (tos-1 + tos)"},
    /* $9D: LDE — Load extended word (II.1) */
    [0x9D] = {"LDE",     P_UB,   P_B,    "Load extended word (seg UB, offset B)"},
    /* $9E: CSP — Call standard procedure */
    [0x9E] = {"CSP",     P_CSP,  P_NONE, "Call standard procedure"},
    /* $9F: LDCN — Load constant NIL */
    [0x9F] = {"LDCN",    P_NONE, P_NONE, "Push NIL (0)"},

    /* $A0: ADJ — Adjust set size */
    [0xA0] = {"ADJ",     P_UB,   P_NONE, "Adjust set to UB words"},
    /* $A1: FJP — False jump */
    [0xA1] = {"FJP",     P_SB,   P_NONE, "Jump if tos = FALSE"},
    /* $A2: INCR — Increment field pointer */
    [0xA2] = {"INC",     P_B,    P_NONE, "Increment pointer by B words"},
    /* $A3: IND — Static index and load */
    [0xA3] = {"IND",     P_B,    P_NONE, "Index tos by B words, load word"},
    /* $A4: IXA — Index array */
    [0xA4] = {"IXA",     P_B,    P_NONE, "Index array (tos-1 + tos * B)"},
    /* $A5: LAO — Load global address */
    [0xA5] = {"LAO",     P_B,    P_NONE, "Load address of global word B"},
    /* $A6: LSA — Load string address (II.1: was LCA in I.5) */
    [0xA6] = {"LSA",     P_LSA,  P_NONE, "Load string literal address"},
    /* $A7: LAE — Load extended address (II.1) */
    [0xA7] = {"LAE",     P_UB,   P_B,    "Load extended address (seg UB, offset B)"},
    /* $A8: MOV — Move words */
    [0xA8] = {"MOV",     P_B,    P_NONE, "Move B words from [tos] to [tos-1]"},
    /* $A9: LDO — Load global word */
    [0xA9] = {"LDO",     P_B,    P_NONE, "Load global word at offset B"},
    /* $AA: SAS — String assign */
    [0xAA] = {"SAS",     P_UB,   P_NONE, "String assign (max len UB)"},
    /* $AB: SRO — Store global word */
    [0xAB] = {"SRO",     P_B,    P_NONE, "Store tos into global word B"},
    /* $AC: XJP — Case jump */
    [0xAC] = {"XJP",     P_XJP,  P_NONE, "Case jump (indexed branch table)"},
    /* $AD: RNP — Return from non-base procedure */
    [0xAD] = {"RNP",     P_RET,  P_NONE, "Return (non-base procedure)"},
    /* $AE: CIP — Call intermediate procedure */
    [0xAE] = {"CIP",     P_UB,   P_NONE, "Call intermediate procedure UB"},
    /* $AF: CEQU — Compare equal */
    [0xAF] = {"CEQU",    P_CMP,  P_NONE, "Compare equal (type in operand)"},

    /* $B0: CGEQ — Compare greater-or-equal */
    [0xB0] = {"CGEQ",    P_CMP,  P_NONE, "Compare >= (type in operand)"},
    /* $B1: CGTR — Compare greater */
    [0xB1] = {"CGTR",    P_CMP,  P_NONE, "Compare > (type in operand)"},
    /* $B2: LDA — Load intermediate address */
    [0xB2] = {"LDA",     P_DB,   P_B,    "Load address (lex DB, offset B)"},
    /* $B3: LDC — Load multi-word constant */
    [0xB3] = {"LDC",     P_LDC,  P_NONE, "Load multi-word constant"},
    /* $B4: CLEQ — Compare less-or-equal */
    [0xB4] = {"CLEQ",    P_CMP,  P_NONE, "Compare <= (type in operand)"},
    /* $B5: CLSS — Compare less */
    [0xB5] = {"CLSS",    P_CMP,  P_NONE, "Compare < (type in operand)"},
    /* $B6: LOD — Load intermediate word */
    [0xB6] = {"LOD",     P_DB,   P_B,    "Load word (lex DB, offset B)"},
    /* $B7: CNEQ — Compare not-equal */
    [0xB7] = {"CNEQ",    P_CMP,  P_NONE, "Compare <> (type in operand)"},
    /* $B8: STR — Store intermediate word */
    [0xB8] = {"STR",     P_DB,   P_B,    "Store word (lex DB, offset B)"},
    /* $B9: UJP — Unconditional jump */
    [0xB9] = {"UJP",     P_SB,   P_NONE, "Unconditional jump"},
    /* $BA: LDP — Load packed field */
    [0xBA] = {"LDP",     P_NONE, P_NONE, "Load packed field from [tos]"},
    /* $BB: STP — Store packed field */
    [0xBB] = {"STP",     P_NONE, P_NONE, "Store tos into packed field [tos-1]"},
    /* $BC: LDM — Load multiple words */
    [0xBC] = {"LDM",     P_UB,   P_NONE, "Load UB words from [tos]"},
    /* $BD: STM — Store multiple words */
    [0xBD] = {"STM",     P_UB,   P_NONE, "Store UB words to [tos-1]"},
    /* $BE: LDB — Load byte */
    [0xBE] = {"LDB",     P_NONE, P_NONE, "Load byte (tos-1[tos])"},
    /* $BF: STB — Store byte */
    [0xBF] = {"STB",     P_NONE, P_NONE, "Store byte tos into tos-2[tos-1]"},

    /* $C0: IXP — Index packed array */
    [0xC0] = {"IXP",     P_UB,   P_UB,   "Index packed array (elems/word, field width)"},
    /* $C1: RBP — Return from base procedure */
    [0xC1] = {"RBP",     P_RET,  P_NONE, "Return (base procedure)"},
    /* $C2: CBP — Call base procedure */
    [0xC2] = {"CBP",     P_UB,   P_NONE, "Call base procedure UB"},
    /* $C3: EQUI — Integer equal */
    [0xC3] = {"EQUI",    P_NONE, P_NONE, "Integer equal (tos-1 = tos)"},
    /* $C4: GEQI — Integer greater-or-equal */
    [0xC4] = {"GEQI",    P_NONE, P_NONE, "Integer >= (tos-1 >= tos)"},
    /* $C5: GTRI — Integer greater */
    [0xC5] = {"GTRI",    P_NONE, P_NONE, "Integer > (tos-1 > tos)"},
    /* $C6: LLA — Load local address */
    [0xC6] = {"LLA",     P_B,    P_NONE, "Load address of local word B"},
    /* $C7: LDCI — Load constant integer */
    [0xC7] = {"LDCI",    P_W,    P_NONE, "Push 16-bit constant W"},
    /* $C8: LEQI — Integer less-or-equal */
    [0xC8] = {"LEQI",    P_NONE, P_NONE, "Integer <= (tos-1 <= tos)"},
    /* $C9: LESI — Integer less */
    [0xC9] = {"LESI",    P_NONE, P_NONE, "Integer < (tos-1 < tos)"},
    /* $CA: LDL — Load local word */
    [0xCA] = {"LDL",     P_B,    P_NONE, "Load local word at offset B"},
    /* $CB: NEQI — Integer not-equal */
    [0xCB] = {"NEQI",    P_NONE, P_NONE, "Integer <> (tos-1 <> tos)"},
    /* $CC: STL — Store local word */
    [0xCC] = {"STL",     P_B,    P_NONE, "Store tos into local word B"},
    /* $CD: CXP — Call external procedure */
    [0xCD] = {"CXP",     P_CXP,  P_NONE, "Call external (seg UB1, proc UB2)"},
    /* $CE: CLP — Call local procedure */
    [0xCE] = {"CLP",     P_UB,   P_NONE, "Call local procedure UB"},
    /* $CF: CGP — Call global procedure */
    [0xCF] = {"CGP",     P_UB,   P_NONE, "Call global procedure UB"},

    /* $D0: LPA — Load packed array */
    [0xD0] = {"LPA",     P_LSA,  P_NONE, "Load packed array literal"},
    /* $D1: STE — Store extended word (II.1) */
    [0xD1] = {"STE",     P_UB,   P_B,    "Store extended word (seg UB, offset B)"},
    /* $D2: (not implemented in II.1) */
    [0xD2] = {"???",     P_NONE, P_NONE, "Not implemented"},
    /* $D3: EFJ — Equal false jump */
    [0xD3] = {"EFJ",     P_SB,   P_NONE, "Jump if tos-1 <> tos (int)"},
    /* $D4: NFJ — Not-equal false jump */
    [0xD4] = {"NFJ",     P_SB,   P_NONE, "Jump if tos-1 = tos (int)"},
    /* $D5: BPT — Breakpoint */
    [0xD5] = {"BPT",     P_UB,   P_NONE, "Breakpoint"},
    /* $D6: ABORT — Abort execution */
    [0xD6] = {"ABORT",   P_NONE, P_NONE, "Abort execution"},
    /* $D7: NOP — No operation */
    [0xD7] = {"NOP",     P_NONE, P_NONE, "No operation"},

    /* $D8-$E7: SLDL 1-16 — Short load local word */
    [0xD8] = {"SLDL1",   P_NONE, P_NONE, "Short load local word 1"},
    [0xD9] = {"SLDL2",   P_NONE, P_NONE, "Short load local word 2"},
    [0xDA] = {"SLDL3",   P_NONE, P_NONE, "Short load local word 3"},
    [0xDB] = {"SLDL4",   P_NONE, P_NONE, "Short load local word 4"},
    [0xDC] = {"SLDL5",   P_NONE, P_NONE, "Short load local word 5"},
    [0xDD] = {"SLDL6",   P_NONE, P_NONE, "Short load local word 6"},
    [0xDE] = {"SLDL7",   P_NONE, P_NONE, "Short load local word 7"},
    [0xDF] = {"SLDL8",   P_NONE, P_NONE, "Short load local word 8"},
    [0xE0] = {"SLDL9",   P_NONE, P_NONE, "Short load local word 9"},
    [0xE1] = {"SLDL10",  P_NONE, P_NONE, "Short load local word 10"},
    [0xE2] = {"SLDL11",  P_NONE, P_NONE, "Short load local word 11"},
    [0xE3] = {"SLDL12",  P_NONE, P_NONE, "Short load local word 12"},
    [0xE4] = {"SLDL13",  P_NONE, P_NONE, "Short load local word 13"},
    [0xE5] = {"SLDL14",  P_NONE, P_NONE, "Short load local word 14"},
    [0xE6] = {"SLDL15",  P_NONE, P_NONE, "Short load local word 15"},
    [0xE7] = {"SLDL16",  P_NONE, P_NONE, "Short load local word 16"},

    /* $E8-$F7: SLDO 1-16 — Short load global word */
    [0xE8] = {"SLDO1",   P_NONE, P_NONE, "Short load global word 1"},
    [0xE9] = {"SLDO2",   P_NONE, P_NONE, "Short load global word 2"},
    [0xEA] = {"SLDO3",   P_NONE, P_NONE, "Short load global word 3"},
    [0xEB] = {"SLDO4",   P_NONE, P_NONE, "Short load global word 4"},
    [0xEC] = {"SLDO5",   P_NONE, P_NONE, "Short load global word 5"},
    [0xED] = {"SLDO6",   P_NONE, P_NONE, "Short load global word 6"},
    [0xEE] = {"SLDO7",   P_NONE, P_NONE, "Short load global word 7"},
    [0xEF] = {"SLDO8",   P_NONE, P_NONE, "Short load global word 8"},
    [0xF0] = {"SLDO9",   P_NONE, P_NONE, "Short load global word 9"},
    [0xF1] = {"SLDO10",  P_NONE, P_NONE, "Short load global word 10"},
    [0xF2] = {"SLDO11",  P_NONE, P_NONE, "Short load global word 11"},
    [0xF3] = {"SLDO12",  P_NONE, P_NONE, "Short load global word 12"},
    [0xF4] = {"SLDO13",  P_NONE, P_NONE, "Short load global word 13"},
    [0xF5] = {"SLDO14",  P_NONE, P_NONE, "Short load global word 14"},
    [0xF6] = {"SLDO15",  P_NONE, P_NONE, "Short load global word 15"},
    [0xF7] = {"SLDO16",  P_NONE, P_NONE, "Short load global word 16"},

    /* $F8-$FF: SIND 0-7 — Short indirect load */
    [0xF8] = {"SIND0",   P_NONE, P_NONE, "Indirect load [tos]"},
    [0xF9] = {"SIND1",   P_NONE, P_NONE, "Index+load [tos+1]"},
    [0xFA] = {"SIND2",   P_NONE, P_NONE, "Index+load [tos+2]"},
    [0xFB] = {"SIND3",   P_NONE, P_NONE, "Index+load [tos+3]"},
    [0xFC] = {"SIND4",   P_NONE, P_NONE, "Index+load [tos+4]"},
    [0xFD] = {"SIND5",   P_NONE, P_NONE, "Index+load [tos+5]"},
    [0xFE] = {"SIND6",   P_NONE, P_NONE, "Index+load [tos+6]"},
    [0xFF] = {"SIND7",   P_NONE, P_NONE, "Index+load [tos+7]"},
};

/*===========================================================================
 * CSP (Standard Procedure) Name Table
 *===========================================================================*/

static const char *csp_names[] = {
    [0]  = "IOCHECK",
    [1]  = "NEW",
    [2]  = "MOVELEFT",
    [3]  = "MOVERIGHT",
    [4]  = "EXIT",
    [5]  = "UNITREAD",
    [6]  = "UNITWRITE",
    [7]  = "IDSEARCH",
    [8]  = "TREESEARCH",
    [9]  = "TIME",
    [10] = "FILLCHAR",
    [11] = "SCAN",
    [12] = "DRAWBLOCK",      /* Apple Pascal turtle graphics */
    [14] = "SIZEOF",         /* Apple Pascal II.0 extension */
    [21] = "LOADSEG",
    [22] = "UNLOADSEG",
    [23] = "TRUNC",
    [24] = "ROUND",
    [25] = "SIN",
    [26] = "COS",
    [27] = "LOG",
    [28] = "ATAN",
    [29] = "LN",
    [30] = "EXP",
    [31] = "SQRT",
    [32] = "MARK",
    [33] = "RELEASE",
    [34] = "IORESULT",
    [35] = "UNITBUSY",
    [36] = "PWROFTEN",
    [37] = "UNITWAIT",
    [38] = "UNITCLEAR",
    [39] = "HALT",
    [40] = "MEMAVAIL",
};

#define CSP_NAME_COUNT 41

const char *pcode_csp_name(int index) {
    if (index >= 0 && index < CSP_NAME_COUNT && csp_names[index])
        return csp_names[index];
    return NULL;
}

/*===========================================================================
 * CXP Segment 0 (Operating System) Procedure Name Table
 *===========================================================================*/

static const char *cxp_seg0_names[] = {
    [2]  = "EXECERROR",
    [3]  = "BUILDFIB",
    [4]  = "FREESET",
    [5]  = "FOPEN",
    [6]  = "FCLOSE",
    [7]  = "FGET",
    [8]  = "FPUT",
    [9]  = "XSEEK",
    [10] = "EOF",
    [11] = "EOLN",
    [12] = "READINT",
    [13] = "WRITEINT",
    [14] = "READREAL",
    [15] = "WRITEREAL",
    [16] = "READCHAR",
    [17] = "WRITECHAR",
    [18] = "READSTRING",
    [19] = "WRITESTRING",
    [20] = "WRITECHARARRAY",
    [21] = "READLN",
    [22] = "WRITELN",
    [23] = "CONCAT",
    [24] = "INSERT",
    [25] = "COPY",
    [26] = "DELETE",
    [27] = "POS",
    [28] = "BLOCKIO",
    [29] = "GOTOXY",
};

#define CXP_SEG0_COUNT 30

const char *pcode_cxp_seg0_name(int proc_num) {
    if (proc_num >= 0 && proc_num < CXP_SEG0_COUNT && cxp_seg0_names[proc_num])
        return cxp_seg0_names[proc_num];
    return NULL;
}

/*===========================================================================
 * Comparison Type Names
 *===========================================================================*/

static const char *cmp_type_names[] = {
    [2]  = "real",
    [4]  = "string",
    [6]  = "boolean",
    [8]  = "set",
    [10] = "byte_array",
    [12] = "word",
};

const char *pcode_cmp_type_name(int type_byte) {
    if (type_byte >= 0 && type_byte <= 12 && (type_byte & 1) == 0
        && cmp_type_names[type_byte])
        return cmp_type_names[type_byte];
    return NULL;
}

/*===========================================================================
 * Accessor for opcode info
 *===========================================================================*/

const pcode_opinfo_t *pcode_get_opinfo(uint8_t opcode) {
    return &pcode_optable[opcode];
}
