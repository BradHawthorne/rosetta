/**
 * @file opcodes.c
 * @brief 65816 Opcode Tables - SINGLE SOURCE OF TRUTH
 *
 * This file contains the complete 65816 opcode table used by all
 * Project Rosetta tools. It combines the best features from:
 * - Encoding support (for assembler)
 * - Decoding support (for disassembler)
 * - Control flow flags (for analysis)
 *
 * IMPORTANT: This is the ONLY opcode table in the project.
 * All tools link against lib65816 to access this table.
 */

#include "lib65816_opcodes.h"
#include "lib65816_cpu.h"
#include "lib65816_util.h"
#include "platform_compat.h"
#include <string.h>
#include <ctype.h>

/*===========================================================================
 * Opcode Lookup Matrix (Iteration 49)
 * O(1) lookup by [mnemonic][addr_mode] instead of O(256) linear search
 *===========================================================================*/

static const opcode_info_t* opcode_matrix[I_COUNT][AM_COUNT];
static bool opcode_matrix_initialized = false;

/*===========================================================================
 * Mnemonic-to-Opcodes Index (Iteration 54)
 * Pre-computed list of all opcodes for each mnemonic
 * Avoids O(256) scan in lib65816_get_opcodes_for_mnemonic()
 *===========================================================================*/

#define MAX_OPCODES_PER_MNEMONIC 24  /* LDA has the most: ~14 modes */

typedef struct {
    const opcode_info_t *opcodes[MAX_OPCODES_PER_MNEMONIC];
    int count;
} mnemonic_opcodes_t;

static mnemonic_opcodes_t mnemonic_opcode_index[I_COUNT];

/*===========================================================================
 * Mnemonic Hash Table (Iteration 49)
 * O(1) mnemonic parsing instead of O(I_COUNT) linear search
 *===========================================================================*/

#define MNEMONIC_HASH_SIZE 127

typedef struct mnemonic_hash_entry {
    struct mnemonic_hash_entry *next;
    mnemonic_t mnemonic;
    const char *name;
} mnemonic_hash_entry_t;

static mnemonic_hash_entry_t* mnemonic_hash_table[MNEMONIC_HASH_SIZE];
/* Aliases: BLT→BCC, BGE→BCS, CPA→CMP (MPW IIgs pseudo-ops and common typos) */
#define MNEMONIC_ALIAS_COUNT 7
static mnemonic_hash_entry_t mnemonic_hash_entries[I_COUNT + MNEMONIC_ALIAS_COUNT];
static bool mnemonic_hash_initialized = false;

/*===========================================================================
 * Iteration 58: Uppercase Lookup Table for Fast Case Conversion
 *===========================================================================*/
static const uint8_t g_opcode_toupper[256] = {
    0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
    32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,
    64,'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O',
    'P','Q','R','S','T','U','V','W','X','Y','Z',91,92,93,94,95,
    96,'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O',
    'P','Q','R','S','T','U','V','W','X','Y','Z',123,124,125,126,127,
    128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,
    144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,
    160,161,162,163,164,165,166,167,168,169,170,171,172,173,174,175,
    176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,
    192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,
    208,209,210,211,212,213,214,215,216,217,218,219,220,221,222,223,
    224,225,226,227,228,229,230,231,232,233,234,235,236,237,238,239,
    240,241,242,243,244,245,246,247,248,249,250,251,252,253,254,255
};

#define OPCODE_TOUPPER(c) (g_opcode_toupper[(uint8_t)(c)])

/* djb2 hash for 3-char mnemonics (case insensitive) - Iteration 58: lookup */
static unsigned int mnemonic_hash(const char *str) {
    unsigned int hash = 5381;
    for (int i = 0; str[i] && i < 4; i++) {
        hash = ((hash << 5) + hash) + OPCODE_TOUPPER(str[i]);
    }
    return hash % MNEMONIC_HASH_SIZE;
}

/*===========================================================================
 * Mnemonic String Table
 *===========================================================================*/

static const char* mnemonic_names[I_COUNT] = {
    [I_ADC] = "ADC", [I_SBC] = "SBC",
    [I_AND] = "AND", [I_ORA] = "ORA", [I_EOR] = "EOR",
    [I_ASL] = "ASL", [I_LSR] = "LSR", [I_ROL] = "ROL", [I_ROR] = "ROR",
    [I_CMP] = "CMP", [I_CPX] = "CPX", [I_CPY] = "CPY", [I_BIT] = "BIT",
    [I_INC] = "INC", [I_INX] = "INX", [I_INY] = "INY",
    [I_DEC] = "DEC", [I_DEX] = "DEX", [I_DEY] = "DEY",
    [I_LDA] = "LDA", [I_LDX] = "LDX", [I_LDY] = "LDY",
    [I_STA] = "STA", [I_STX] = "STX", [I_STY] = "STY", [I_STZ] = "STZ",
    [I_TAX] = "TAX", [I_TAY] = "TAY", [I_TXA] = "TXA", [I_TYA] = "TYA",
    [I_TSX] = "TSX", [I_TXS] = "TXS", [I_TXY] = "TXY", [I_TYX] = "TYX",
    [I_TCD] = "TCD", [I_TDC] = "TDC", [I_TCS] = "TCS", [I_TSC] = "TSC",
    [I_PHA] = "PHA", [I_PHX] = "PHX", [I_PHY] = "PHY",
    [I_PLA] = "PLA", [I_PLX] = "PLX", [I_PLY] = "PLY",
    [I_PHB] = "PHB", [I_PHD] = "PHD", [I_PHK] = "PHK", [I_PHP] = "PHP",
    [I_PLB] = "PLB", [I_PLD] = "PLD", [I_PLP] = "PLP",
    [I_PEA] = "PEA", [I_PEI] = "PEI", [I_PER] = "PER",
    [I_BCC] = "BCC", [I_BCS] = "BCS", [I_BEQ] = "BEQ", [I_BMI] = "BMI",
    [I_BNE] = "BNE", [I_BPL] = "BPL", [I_BRA] = "BRA", [I_BRL] = "BRL",
    [I_BVC] = "BVC", [I_BVS] = "BVS",
    [I_JMP] = "JMP", [I_JML] = "JML", [I_JSR] = "JSR", [I_JSL] = "JSL",
    [I_RTS] = "RTS", [I_RTL] = "RTL", [I_RTI] = "RTI",
    [I_CLC] = "CLC", [I_CLD] = "CLD", [I_CLI] = "CLI", [I_CLV] = "CLV",
    [I_SEC] = "SEC", [I_SED] = "SED", [I_SEI] = "SEI",
    [I_REP] = "REP", [I_SEP] = "SEP", [I_XCE] = "XCE",
    [I_TSB] = "TSB", [I_TRB] = "TRB",
    [I_MVN] = "MVN", [I_MVP] = "MVP",
    [I_NOP] = "NOP", [I_WDM] = "WDM",
    [I_BRK] = "BRK", [I_COP] = "COP",
    [I_STP] = "STP", [I_WAI] = "WAI",
    [I_XBA] = "XBA",
    /* Long branch pseudo-ops (MPW IIgs) */
    [I_JEQ] = "JEQ", [I_JNE] = "JNE", [I_JCC] = "JCC", [I_JCS] = "JCS",
    [I_JMI] = "JMI", [I_JPL] = "JPL", [I_JVC] = "JVC", [I_JVS] = "JVS",
    /* Smart branch pseudo-op (Rosetta v2.1.0) */
    [I_BRAS] = "BRAS",
    /* ext32 Extensions */
    [I_MUL] = "MUL", [I_MULS] = "MULS", [I_DIV] = "DIV", [I_DIVS] = "DIVS",
    [I_MOD] = "MOD", [I_MODS] = "MODS",
    [I_SHL] = "SHL", [I_SHR] = "SHR", [I_ASR] = "ASR",
    [I_ROTL] = "ROTL", [I_ROTR] = "ROTR",
    [I_ADD] = "ADD", [I_SUB] = "SUB", [I_FFB] = "FFB",
    [I_SAVR] = "SAVR", [I_RESR] = "RESR", [I_CFRC] = "CFRC",
    [I_ENM] = "ENM", [I_EXM] = "EXM",
    [I_TAR] = "TAR", [I_TRA] = "TRA", [I_TXR] = "TXR",
    [I_TRX] = "TRX", [I_TYR] = "TYR", [I_TRY] = "TRY",
    [I_HAL] = "HAL",
    [I_BLE] = "BLE", [I_BGT] = "BGT", [I_BHI] = "BHI", [I_BLO] = "BLO",
    [I_BHS] = "BHS", [I_BLS] = "BLS", [I_BGE] = "BGE", [I_BLT] = "BLT",
};

/*===========================================================================
 * Addressing Mode String Table
 *===========================================================================*/

static const char* addr_mode_names[AM_COUNT] = {
    [AM_IMPLIED]                = "Implied",
    [AM_ACCUMULATOR]            = "Accumulator",
    [AM_IMMEDIATE]              = "Immediate",
    [AM_IMMEDIATE_M]            = "Immediate (M)",
    [AM_IMMEDIATE_X]            = "Immediate (X)",
    [AM_ABSOLUTE]               = "Absolute",
    [AM_ABSOLUTE_LONG]          = "Absolute Long",
    [AM_ABSOLUTE_X]             = "Absolute,X",
    [AM_ABSOLUTE_X_LONG]        = "Absolute Long,X",
    [AM_ABSOLUTE_Y_LONG]        = "Absolute Long,Y",
    [AM_ABSOLUTE_Y]             = "Absolute,Y",
    [AM_DIRECT_PAGE]            = "Direct Page",
    [AM_DP_X]                   = "Direct Page,X",
    [AM_DP_Y]                   = "Direct Page,Y",
    [AM_DP_INDIRECT]            = "DP Indirect",
    [AM_DP_INDIRECT_LONG]       = "DP Indirect Long",
    [AM_DP_INDIRECT_X]          = "DP Indexed Indirect",
    [AM_DP_INDIRECT_Y]          = "DP Indirect Indexed",
    [AM_DP_INDIRECT_LONG_Y]     = "DP Indirect Long,Y",
    [AM_STACK_RELATIVE]         = "Stack Relative",
    [AM_SR_INDIRECT_Y]          = "Stack Relative Indirect,Y",
    [AM_RELATIVE]               = "Relative",
    [AM_RELATIVE_LONG]          = "Relative Long",
    [AM_BLOCK_MOVE]             = "Block Move",
    [AM_ABSOLUTE_INDIRECT]      = "Absolute Indirect",
    [AM_ABSOLUTE_INDIRECT_LONG] = "Absolute Indirect Long",
    [AM_ABSOLUTE_X_INDIRECT]    = "Absolute Indexed Indirect",
};

/*===========================================================================
 * Complete Opcode Table (256 entries)
 *===========================================================================*/

static const opcode_info_t opcode_table[256] = {
    /* 0x00-0x0F */
    {0x00, I_BRK, AM_IMMEDIATE,       2, 7, F_STOP,   CPU_ALL, "BRK"},
    {0x01, I_ORA, AM_DP_INDIRECT_X,   2, 6, F_NONE,   CPU_ALL, "ORA"},
    {0x02, I_COP, AM_IMMEDIATE,       2, 7, F_STOP,   CPU_16BIT, "COP"},
    {0x03, I_ORA, AM_STACK_RELATIVE,  2, 4, F_NONE,   CPU_16BIT, "ORA"},
    {0x04, I_TSB, AM_DIRECT_PAGE,     2, 5, F_NONE,   CPU_CMOS, "TSB"},
    {0x05, I_ORA, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "ORA"},
    {0x06, I_ASL, AM_DIRECT_PAGE,     2, 5, F_NONE,   CPU_ALL, "ASL"},
    {0x07, I_ORA, AM_DP_INDIRECT_LONG,2, 6, F_NONE,   CPU_16BIT, "ORA"},
    {0x08, I_PHP, AM_IMPLIED,         1, 3, F_NONE,   CPU_ALL, "PHP"},
    {0x09, I_ORA, AM_IMMEDIATE_M,     2, 2, F_NONE,   CPU_ALL, "ORA"},
    {0x0A, I_ASL, AM_ACCUMULATOR,     1, 2, F_NONE,   CPU_ALL, "ASL"},
    {0x0B, I_PHD, AM_IMPLIED,         1, 4, F_NONE,   CPU_16BIT, "PHD"},
    {0x0C, I_TSB, AM_ABSOLUTE,        3, 6, F_NONE,   CPU_CMOS, "TSB"},
    {0x0D, I_ORA, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "ORA"},
    {0x0E, I_ASL, AM_ABSOLUTE,        3, 6, F_NONE,   CPU_ALL, "ASL"},
    {0x0F, I_ORA, AM_ABSOLUTE_LONG,   4, 5, F_NONE,   CPU_16BIT, "ORA"},

    /* 0x10-0x1F */
    {0x10, I_BPL, AM_RELATIVE,        2, 2, F_BRANCH, CPU_ALL, "BPL"},
    {0x11, I_ORA, AM_DP_INDIRECT_Y,   2, 5, F_NONE,   CPU_ALL, "ORA"},
    {0x12, I_ORA, AM_DP_INDIRECT,     2, 5, F_NONE,   CPU_CMOS, "ORA"},
    {0x13, I_ORA, AM_SR_INDIRECT_Y,   2, 7, F_NONE,   CPU_16BIT, "ORA"},
    {0x14, I_TRB, AM_DIRECT_PAGE,     2, 5, F_NONE,   CPU_CMOS, "TRB"},
    {0x15, I_ORA, AM_DP_X,            2, 4, F_NONE,   CPU_ALL, "ORA"},
    {0x16, I_ASL, AM_DP_X,            2, 6, F_NONE,   CPU_ALL, "ASL"},
    {0x17, I_ORA, AM_DP_INDIRECT_LONG_Y, 2, 6, F_NONE, CPU_16BIT, "ORA"},
    {0x18, I_CLC, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "CLC"},
    {0x19, I_ORA, AM_ABSOLUTE_Y,      3, 4, F_NONE,   CPU_ALL, "ORA"},
    {0x1A, I_INC, AM_ACCUMULATOR,     1, 2, F_NONE,   CPU_CMOS, "INC"},
    {0x1B, I_TCS, AM_IMPLIED,         1, 2, F_NONE,   CPU_16BIT, "TCS"},
    {0x1C, I_TRB, AM_ABSOLUTE,        3, 6, F_NONE,   CPU_CMOS, "TRB"},
    {0x1D, I_ORA, AM_ABSOLUTE_X,      3, 4, F_NONE,   CPU_ALL, "ORA"},
    {0x1E, I_ASL, AM_ABSOLUTE_X,      3, 7, F_NONE,   CPU_ALL, "ASL"},
    {0x1F, I_ORA, AM_ABSOLUTE_X_LONG, 4, 5, F_NONE,   CPU_16BIT, "ORA"},

    /* 0x20-0x2F */
    {0x20, I_JSR, AM_ABSOLUTE,        3, 6, F_CALL,   CPU_ALL, "JSR"},
    {0x21, I_AND, AM_DP_INDIRECT_X,   2, 6, F_NONE,   CPU_ALL, "AND"},
    {0x22, I_JSL, AM_ABSOLUTE_LONG,   4, 8, F_CALL,   CPU_16BIT, "JSL"},
    {0x23, I_AND, AM_STACK_RELATIVE,  2, 4, F_NONE,   CPU_16BIT, "AND"},
    {0x24, I_BIT, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "BIT"},
    {0x25, I_AND, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "AND"},
    {0x26, I_ROL, AM_DIRECT_PAGE,     2, 5, F_NONE,   CPU_ALL, "ROL"},
    {0x27, I_AND, AM_DP_INDIRECT_LONG,2, 6, F_NONE,   CPU_16BIT, "AND"},
    {0x28, I_PLP, AM_IMPLIED,         1, 4, F_MODE,   CPU_ALL, "PLP"},
    {0x29, I_AND, AM_IMMEDIATE_M,     2, 2, F_NONE,   CPU_ALL, "AND"},
    {0x2A, I_ROL, AM_ACCUMULATOR,     1, 2, F_NONE,   CPU_ALL, "ROL"},
    {0x2B, I_PLD, AM_IMPLIED,         1, 5, F_NONE,   CPU_16BIT, "PLD"},
    {0x2C, I_BIT, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "BIT"},
    {0x2D, I_AND, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "AND"},
    {0x2E, I_ROL, AM_ABSOLUTE,        3, 6, F_NONE,   CPU_ALL, "ROL"},
    {0x2F, I_AND, AM_ABSOLUTE_LONG,   4, 5, F_NONE,   CPU_16BIT, "AND"},

    /* 0x30-0x3F */
    {0x30, I_BMI, AM_RELATIVE,        2, 2, F_BRANCH, CPU_ALL, "BMI"},
    {0x31, I_AND, AM_DP_INDIRECT_Y,   2, 5, F_NONE,   CPU_ALL, "AND"},
    {0x32, I_AND, AM_DP_INDIRECT,     2, 5, F_NONE,   CPU_CMOS, "AND"},
    {0x33, I_AND, AM_SR_INDIRECT_Y,   2, 7, F_NONE,   CPU_16BIT, "AND"},
    {0x34, I_BIT, AM_DP_X,            2, 4, F_NONE,   CPU_CMOS, "BIT"},
    {0x35, I_AND, AM_DP_X,            2, 4, F_NONE,   CPU_ALL, "AND"},
    {0x36, I_ROL, AM_DP_X,            2, 6, F_NONE,   CPU_ALL, "ROL"},
    {0x37, I_AND, AM_DP_INDIRECT_LONG_Y, 2, 6, F_NONE, CPU_16BIT, "AND"},
    {0x38, I_SEC, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "SEC"},
    {0x39, I_AND, AM_ABSOLUTE_Y,      3, 4, F_NONE,   CPU_ALL, "AND"},
    {0x3A, I_DEC, AM_ACCUMULATOR,     1, 2, F_NONE,   CPU_CMOS, "DEC"},
    {0x3B, I_TSC, AM_IMPLIED,         1, 2, F_NONE,   CPU_16BIT, "TSC"},
    {0x3C, I_BIT, AM_ABSOLUTE_X,      3, 4, F_NONE,   CPU_CMOS, "BIT"},
    {0x3D, I_AND, AM_ABSOLUTE_X,      3, 4, F_NONE,   CPU_ALL, "AND"},
    {0x3E, I_ROL, AM_ABSOLUTE_X,      3, 7, F_NONE,   CPU_ALL, "ROL"},
    {0x3F, I_AND, AM_ABSOLUTE_X_LONG, 4, 5, F_NONE,   CPU_16BIT, "AND"},

    /* 0x40-0x4F */
    {0x40, I_RTI, AM_IMPLIED,         1, 6, F_RETURN, CPU_ALL, "RTI"},
    {0x41, I_EOR, AM_DP_INDIRECT_X,   2, 6, F_NONE,   CPU_ALL, "EOR"},
    {0x42, I_WDM, AM_IMMEDIATE,       2, 2, F_MODE,   CPU_16BIT, "WDM"},
    {0x43, I_EOR, AM_STACK_RELATIVE,  2, 4, F_NONE,   CPU_16BIT, "EOR"},
    {0x44, I_MVP, AM_BLOCK_MOVE,      3, 7, F_NONE,   CPU_16BIT, "MVP"},
    {0x45, I_EOR, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "EOR"},
    {0x46, I_LSR, AM_DIRECT_PAGE,     2, 5, F_NONE,   CPU_ALL, "LSR"},
    {0x47, I_EOR, AM_DP_INDIRECT_LONG,2, 6, F_NONE,   CPU_16BIT, "EOR"},
    {0x48, I_PHA, AM_IMPLIED,         1, 3, F_NONE,   CPU_ALL, "PHA"},
    {0x49, I_EOR, AM_IMMEDIATE_M,     2, 2, F_NONE,   CPU_ALL, "EOR"},
    {0x4A, I_LSR, AM_ACCUMULATOR,     1, 2, F_NONE,   CPU_ALL, "LSR"},
    {0x4B, I_PHK, AM_IMPLIED,         1, 3, F_NONE,   CPU_16BIT, "PHK"},
    {0x4C, I_JMP, AM_ABSOLUTE,        3, 3, F_JUMP,   CPU_ALL, "JMP"},
    {0x4D, I_EOR, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "EOR"},
    {0x4E, I_LSR, AM_ABSOLUTE,        3, 6, F_NONE,   CPU_ALL, "LSR"},
    {0x4F, I_EOR, AM_ABSOLUTE_LONG,   4, 5, F_NONE,   CPU_16BIT, "EOR"},

    /* 0x50-0x5F */
    {0x50, I_BVC, AM_RELATIVE,        2, 2, F_BRANCH, CPU_ALL, "BVC"},
    {0x51, I_EOR, AM_DP_INDIRECT_Y,   2, 5, F_NONE,   CPU_ALL, "EOR"},
    {0x52, I_EOR, AM_DP_INDIRECT,     2, 5, F_NONE,   CPU_CMOS, "EOR"},
    {0x53, I_EOR, AM_SR_INDIRECT_Y,   2, 7, F_NONE,   CPU_16BIT, "EOR"},
    {0x54, I_MVN, AM_BLOCK_MOVE,      3, 7, F_NONE,   CPU_16BIT, "MVN"},
    {0x55, I_EOR, AM_DP_X,            2, 4, F_NONE,   CPU_ALL, "EOR"},
    {0x56, I_LSR, AM_DP_X,            2, 6, F_NONE,   CPU_ALL, "LSR"},
    {0x57, I_EOR, AM_DP_INDIRECT_LONG_Y, 2, 6, F_NONE, CPU_16BIT, "EOR"},
    {0x58, I_CLI, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "CLI"},
    {0x59, I_EOR, AM_ABSOLUTE_Y,      3, 4, F_NONE,   CPU_ALL, "EOR"},
    {0x5A, I_PHY, AM_IMPLIED,         1, 3, F_NONE,   CPU_CMOS, "PHY"},
    {0x5B, I_TCD, AM_IMPLIED,         1, 2, F_NONE,   CPU_16BIT, "TCD"},
    {0x5C, I_JML, AM_ABSOLUTE_LONG,   4, 4, F_JUMP,   CPU_16BIT, "JML"},
    {0x5D, I_EOR, AM_ABSOLUTE_X,      3, 4, F_NONE,   CPU_ALL, "EOR"},
    {0x5E, I_LSR, AM_ABSOLUTE_X,      3, 7, F_NONE,   CPU_ALL, "LSR"},
    {0x5F, I_EOR, AM_ABSOLUTE_X_LONG, 4, 5, F_NONE,   CPU_16BIT, "EOR"},

    /* 0x60-0x6F */
    {0x60, I_RTS, AM_IMPLIED,         1, 6, F_RETURN, CPU_ALL, "RTS"},
    {0x61, I_ADC, AM_DP_INDIRECT_X,   2, 6, F_NONE,   CPU_ALL, "ADC"},
    {0x62, I_PER, AM_RELATIVE_LONG,   3, 6, F_NONE,   CPU_16BIT, "PER"},
    {0x63, I_ADC, AM_STACK_RELATIVE,  2, 4, F_NONE,   CPU_16BIT, "ADC"},
    {0x64, I_STZ, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_CMOS, "STZ"},
    {0x65, I_ADC, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "ADC"},
    {0x66, I_ROR, AM_DIRECT_PAGE,     2, 5, F_NONE,   CPU_ALL, "ROR"},
    {0x67, I_ADC, AM_DP_INDIRECT_LONG,2, 6, F_NONE,   CPU_16BIT, "ADC"},
    {0x68, I_PLA, AM_IMPLIED,         1, 4, F_NONE,   CPU_ALL, "PLA"},
    {0x69, I_ADC, AM_IMMEDIATE_M,     2, 2, F_NONE,   CPU_ALL, "ADC"},
    {0x6A, I_ROR, AM_ACCUMULATOR,     1, 2, F_NONE,   CPU_ALL, "ROR"},
    {0x6B, I_RTL, AM_IMPLIED,         1, 6, F_RETURN, CPU_16BIT, "RTL"},
    {0x6C, I_JMP, AM_ABSOLUTE_INDIRECT, 3, 5, F_JUMP|F_INDIRECT, CPU_ALL, "JMP"},
    {0x6D, I_ADC, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "ADC"},
    {0x6E, I_ROR, AM_ABSOLUTE,        3, 6, F_NONE,   CPU_ALL, "ROR"},
    {0x6F, I_ADC, AM_ABSOLUTE_LONG,   4, 5, F_NONE,   CPU_16BIT, "ADC"},

    /* 0x70-0x7F */
    {0x70, I_BVS, AM_RELATIVE,        2, 2, F_BRANCH, CPU_ALL, "BVS"},
    {0x71, I_ADC, AM_DP_INDIRECT_Y,   2, 5, F_NONE,   CPU_ALL, "ADC"},
    {0x72, I_ADC, AM_DP_INDIRECT,     2, 5, F_NONE,   CPU_CMOS, "ADC"},
    {0x73, I_ADC, AM_SR_INDIRECT_Y,   2, 7, F_NONE,   CPU_16BIT, "ADC"},
    {0x74, I_STZ, AM_DP_X,            2, 4, F_NONE,   CPU_CMOS, "STZ"},
    {0x75, I_ADC, AM_DP_X,            2, 4, F_NONE,   CPU_ALL, "ADC"},
    {0x76, I_ROR, AM_DP_X,            2, 6, F_NONE,   CPU_ALL, "ROR"},
    {0x77, I_ADC, AM_DP_INDIRECT_LONG_Y, 2, 6, F_NONE, CPU_16BIT, "ADC"},
    {0x78, I_SEI, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "SEI"},
    {0x79, I_ADC, AM_ABSOLUTE_Y,      3, 4, F_NONE,   CPU_ALL, "ADC"},
    {0x7A, I_PLY, AM_IMPLIED,         1, 4, F_NONE,   CPU_CMOS, "PLY"},
    {0x7B, I_TDC, AM_IMPLIED,         1, 2, F_NONE,   CPU_16BIT, "TDC"},
    {0x7C, I_JMP, AM_ABSOLUTE_X_INDIRECT, 3, 6, F_JUMP|F_INDIRECT, CPU_CMOS, "JMP"},
    {0x7D, I_ADC, AM_ABSOLUTE_X,      3, 4, F_NONE,   CPU_ALL, "ADC"},
    {0x7E, I_ROR, AM_ABSOLUTE_X,      3, 7, F_NONE,   CPU_ALL, "ROR"},
    {0x7F, I_ADC, AM_ABSOLUTE_X_LONG, 4, 5, F_NONE,   CPU_16BIT, "ADC"},

    /* 0x80-0x8F */
    {0x80, I_BRA, AM_RELATIVE,        2, 3, F_JUMP,   CPU_CMOS, "BRA"},
    {0x81, I_STA, AM_DP_INDIRECT_X,   2, 6, F_NONE,   CPU_ALL, "STA"},
    {0x82, I_BRL, AM_RELATIVE_LONG,   3, 4, F_JUMP,   CPU_16BIT, "BRL"},
    {0x83, I_STA, AM_STACK_RELATIVE,  2, 4, F_NONE,   CPU_16BIT, "STA"},
    {0x84, I_STY, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "STY"},
    {0x85, I_STA, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "STA"},
    {0x86, I_STX, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "STX"},
    {0x87, I_STA, AM_DP_INDIRECT_LONG,2, 6, F_NONE,   CPU_16BIT, "STA"},
    {0x88, I_DEY, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "DEY"},
    {0x89, I_BIT, AM_IMMEDIATE_M,     2, 2, F_NONE,   CPU_CMOS, "BIT"},
    {0x8A, I_TXA, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "TXA"},
    {0x8B, I_PHB, AM_IMPLIED,         1, 3, F_NONE,   CPU_16BIT, "PHB"},
    {0x8C, I_STY, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "STY"},
    {0x8D, I_STA, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "STA"},
    {0x8E, I_STX, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "STX"},
    {0x8F, I_STA, AM_ABSOLUTE_LONG,   4, 5, F_NONE,   CPU_16BIT, "STA"},

    /* 0x90-0x9F */
    {0x90, I_BCC, AM_RELATIVE,        2, 2, F_BRANCH, CPU_ALL, "BCC"},
    {0x91, I_STA, AM_DP_INDIRECT_Y,   2, 6, F_NONE,   CPU_ALL, "STA"},
    {0x92, I_STA, AM_DP_INDIRECT,     2, 5, F_NONE,   CPU_CMOS, "STA"},
    {0x93, I_STA, AM_SR_INDIRECT_Y,   2, 7, F_NONE,   CPU_16BIT, "STA"},
    {0x94, I_STY, AM_DP_X,            2, 4, F_NONE,   CPU_ALL, "STY"},
    {0x95, I_STA, AM_DP_X,            2, 4, F_NONE,   CPU_ALL, "STA"},
    {0x96, I_STX, AM_DP_Y,            2, 4, F_NONE,   CPU_ALL, "STX"},
    {0x97, I_STA, AM_DP_INDIRECT_LONG_Y, 2, 6, F_NONE, CPU_16BIT, "STA"},
    {0x98, I_TYA, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "TYA"},
    {0x99, I_STA, AM_ABSOLUTE_Y,      3, 5, F_NONE,   CPU_ALL, "STA"},
    {0x9A, I_TXS, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "TXS"},
    {0x9B, I_TXY, AM_IMPLIED,         1, 2, F_NONE,   CPU_16BIT, "TXY"},
    {0x9C, I_STZ, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_CMOS, "STZ"},
    {0x9D, I_STA, AM_ABSOLUTE_X,      3, 5, F_NONE,   CPU_ALL, "STA"},
    {0x9E, I_STZ, AM_ABSOLUTE_X,      3, 5, F_NONE,   CPU_CMOS, "STZ"},
    {0x9F, I_STA, AM_ABSOLUTE_X_LONG, 4, 5, F_NONE,   CPU_16BIT, "STA"},

    /* 0xA0-0xAF */
    {0xA0, I_LDY, AM_IMMEDIATE_X,     2, 2, F_NONE,   CPU_ALL, "LDY"},
    {0xA1, I_LDA, AM_DP_INDIRECT_X,   2, 6, F_NONE,   CPU_ALL, "LDA"},
    {0xA2, I_LDX, AM_IMMEDIATE_X,     2, 2, F_NONE,   CPU_ALL, "LDX"},
    {0xA3, I_LDA, AM_STACK_RELATIVE,  2, 4, F_NONE,   CPU_16BIT, "LDA"},
    {0xA4, I_LDY, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "LDY"},
    {0xA5, I_LDA, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "LDA"},
    {0xA6, I_LDX, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "LDX"},
    {0xA7, I_LDA, AM_DP_INDIRECT_LONG,2, 6, F_NONE,   CPU_16BIT, "LDA"},
    {0xA8, I_TAY, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "TAY"},
    {0xA9, I_LDA, AM_IMMEDIATE_M,     2, 2, F_NONE,   CPU_ALL, "LDA"},
    {0xAA, I_TAX, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "TAX"},
    {0xAB, I_PLB, AM_IMPLIED,         1, 4, F_NONE,   CPU_16BIT, "PLB"},
    {0xAC, I_LDY, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "LDY"},
    {0xAD, I_LDA, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "LDA"},
    {0xAE, I_LDX, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "LDX"},
    {0xAF, I_LDA, AM_ABSOLUTE_LONG,   4, 5, F_NONE,   CPU_16BIT, "LDA"},

    /* 0xB0-0xBF */
    {0xB0, I_BCS, AM_RELATIVE,        2, 2, F_BRANCH, CPU_ALL, "BCS"},
    {0xB1, I_LDA, AM_DP_INDIRECT_Y,   2, 5, F_NONE,   CPU_ALL, "LDA"},
    {0xB2, I_LDA, AM_DP_INDIRECT,     2, 5, F_NONE,   CPU_CMOS, "LDA"},
    {0xB3, I_LDA, AM_SR_INDIRECT_Y,   2, 7, F_NONE,   CPU_16BIT, "LDA"},
    {0xB4, I_LDY, AM_DP_X,            2, 4, F_NONE,   CPU_ALL, "LDY"},
    {0xB5, I_LDA, AM_DP_X,            2, 4, F_NONE,   CPU_ALL, "LDA"},
    {0xB6, I_LDX, AM_DP_Y,            2, 4, F_NONE,   CPU_ALL, "LDX"},
    {0xB7, I_LDA, AM_DP_INDIRECT_LONG_Y, 2, 6, F_NONE, CPU_16BIT, "LDA"},
    {0xB8, I_CLV, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "CLV"},
    {0xB9, I_LDA, AM_ABSOLUTE_Y,      3, 4, F_NONE,   CPU_ALL, "LDA"},
    {0xBA, I_TSX, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "TSX"},
    {0xBB, I_TYX, AM_IMPLIED,         1, 2, F_NONE,   CPU_16BIT, "TYX"},
    {0xBC, I_LDY, AM_ABSOLUTE_X,      3, 4, F_NONE,   CPU_ALL, "LDY"},
    {0xBD, I_LDA, AM_ABSOLUTE_X,      3, 4, F_NONE,   CPU_ALL, "LDA"},
    {0xBE, I_LDX, AM_ABSOLUTE_Y,      3, 4, F_NONE,   CPU_ALL, "LDX"},
    {0xBF, I_LDA, AM_ABSOLUTE_X_LONG, 4, 5, F_NONE,   CPU_16BIT, "LDA"},

    /* 0xC0-0xCF */
    {0xC0, I_CPY, AM_IMMEDIATE_X,     2, 2, F_NONE,   CPU_ALL, "CPY"},
    {0xC1, I_CMP, AM_DP_INDIRECT_X,   2, 6, F_NONE,   CPU_ALL, "CMP"},
    {0xC2, I_REP, AM_IMMEDIATE,       2, 3, F_MODE,   CPU_16BIT, "REP"},
    {0xC3, I_CMP, AM_STACK_RELATIVE,  2, 4, F_NONE,   CPU_16BIT, "CMP"},
    {0xC4, I_CPY, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "CPY"},
    {0xC5, I_CMP, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "CMP"},
    {0xC6, I_DEC, AM_DIRECT_PAGE,     2, 5, F_NONE,   CPU_ALL, "DEC"},
    {0xC7, I_CMP, AM_DP_INDIRECT_LONG,2, 6, F_NONE,   CPU_16BIT, "CMP"},
    {0xC8, I_INY, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "INY"},
    {0xC9, I_CMP, AM_IMMEDIATE_M,     2, 2, F_NONE,   CPU_ALL, "CMP"},
    {0xCA, I_DEX, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "DEX"},
    {0xCB, I_WAI, AM_IMPLIED,         1, 3, F_STOP,   CPU_16BIT, "WAI"},
    {0xCC, I_CPY, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "CPY"},
    {0xCD, I_CMP, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "CMP"},
    {0xCE, I_DEC, AM_ABSOLUTE,        3, 6, F_NONE,   CPU_ALL, "DEC"},
    {0xCF, I_CMP, AM_ABSOLUTE_LONG,   4, 5, F_NONE,   CPU_16BIT, "CMP"},

    /* 0xD0-0xDF */
    {0xD0, I_BNE, AM_RELATIVE,        2, 2, F_BRANCH, CPU_ALL, "BNE"},
    {0xD1, I_CMP, AM_DP_INDIRECT_Y,   2, 5, F_NONE,   CPU_ALL, "CMP"},
    {0xD2, I_CMP, AM_DP_INDIRECT,     2, 5, F_NONE,   CPU_CMOS, "CMP"},
    {0xD3, I_CMP, AM_SR_INDIRECT_Y,   2, 7, F_NONE,   CPU_16BIT, "CMP"},
    {0xD4, I_PEI, AM_DP_INDIRECT,     2, 6, F_NONE,   CPU_16BIT, "PEI"},
    {0xD5, I_CMP, AM_DP_X,            2, 4, F_NONE,   CPU_ALL, "CMP"},
    {0xD6, I_DEC, AM_DP_X,            2, 6, F_NONE,   CPU_ALL, "DEC"},
    {0xD7, I_CMP, AM_DP_INDIRECT_LONG_Y, 2, 6, F_NONE, CPU_16BIT, "CMP"},
    {0xD8, I_CLD, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "CLD"},
    {0xD9, I_CMP, AM_ABSOLUTE_Y,      3, 4, F_NONE,   CPU_ALL, "CMP"},
    {0xDA, I_PHX, AM_IMPLIED,         1, 3, F_NONE,   CPU_CMOS, "PHX"},
    {0xDB, I_STP, AM_IMPLIED,         1, 3, F_STOP,   CPU_16BIT, "STP"},
    {0xDC, I_JML, AM_ABSOLUTE_INDIRECT_LONG, 3, 6, F_JUMP|F_INDIRECT, CPU_16BIT, "JML"},
    {0xDD, I_CMP, AM_ABSOLUTE_X,      3, 4, F_NONE,   CPU_ALL, "CMP"},
    {0xDE, I_DEC, AM_ABSOLUTE_X,      3, 7, F_NONE,   CPU_ALL, "DEC"},
    {0xDF, I_CMP, AM_ABSOLUTE_X_LONG, 4, 5, F_NONE,   CPU_16BIT, "CMP"},

    /* 0xE0-0xEF */
    {0xE0, I_CPX, AM_IMMEDIATE_X,     2, 2, F_NONE,   CPU_ALL, "CPX"},
    {0xE1, I_SBC, AM_DP_INDIRECT_X,   2, 6, F_NONE,   CPU_ALL, "SBC"},
    {0xE2, I_SEP, AM_IMMEDIATE,       2, 3, F_MODE,   CPU_16BIT, "SEP"},
    {0xE3, I_SBC, AM_STACK_RELATIVE,  2, 4, F_NONE,   CPU_16BIT, "SBC"},
    {0xE4, I_CPX, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "CPX"},
    {0xE5, I_SBC, AM_DIRECT_PAGE,     2, 3, F_NONE,   CPU_ALL, "SBC"},
    {0xE6, I_INC, AM_DIRECT_PAGE,     2, 5, F_NONE,   CPU_ALL, "INC"},
    {0xE7, I_SBC, AM_DP_INDIRECT_LONG,2, 6, F_NONE,   CPU_16BIT, "SBC"},
    {0xE8, I_INX, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "INX"},
    {0xE9, I_SBC, AM_IMMEDIATE_M,     2, 2, F_NONE,   CPU_ALL, "SBC"},
    {0xEA, I_NOP, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "NOP"},
    {0xEB, I_XBA, AM_IMPLIED,         1, 3, F_NONE,   CPU_16BIT, "XBA"},
    {0xEC, I_CPX, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "CPX"},
    {0xED, I_SBC, AM_ABSOLUTE,        3, 4, F_NONE,   CPU_ALL, "SBC"},
    {0xEE, I_INC, AM_ABSOLUTE,        3, 6, F_NONE,   CPU_ALL, "INC"},
    {0xEF, I_SBC, AM_ABSOLUTE_LONG,   4, 5, F_NONE,   CPU_16BIT, "SBC"},

    /* 0xF0-0xFF */
    {0xF0, I_BEQ, AM_RELATIVE,        2, 2, F_BRANCH, CPU_ALL, "BEQ"},
    {0xF1, I_SBC, AM_DP_INDIRECT_Y,   2, 5, F_NONE,   CPU_ALL, "SBC"},
    {0xF2, I_SBC, AM_DP_INDIRECT,     2, 5, F_NONE,   CPU_CMOS, "SBC"},
    {0xF3, I_SBC, AM_SR_INDIRECT_Y,   2, 7, F_NONE,   CPU_16BIT, "SBC"},
    {0xF4, I_PEA, AM_ABSOLUTE,        3, 5, F_NONE,   CPU_16BIT, "PEA"},
    {0xF5, I_SBC, AM_DP_X,            2, 4, F_NONE,   CPU_ALL, "SBC"},
    {0xF6, I_INC, AM_DP_X,            2, 6, F_NONE,   CPU_ALL, "INC"},
    {0xF7, I_SBC, AM_DP_INDIRECT_LONG_Y, 2, 6, F_NONE, CPU_16BIT, "SBC"},
    {0xF8, I_SED, AM_IMPLIED,         1, 2, F_NONE,   CPU_ALL, "SED"},
    {0xF9, I_SBC, AM_ABSOLUTE_Y,      3, 4, F_NONE,   CPU_ALL, "SBC"},
    {0xFA, I_PLX, AM_IMPLIED,         1, 4, F_NONE,   CPU_CMOS, "PLX"},
    {0xFB, I_XCE, AM_IMPLIED,         1, 2, F_MODE,   CPU_16BIT, "XCE"},
    {0xFC, I_JSR, AM_ABSOLUTE_X_INDIRECT, 3, 8, F_CALL|F_INDIRECT, CPU_16BIT, "JSR"},
    {0xFD, I_SBC, AM_ABSOLUTE_X,      3, 4, F_NONE,   CPU_ALL, "SBC"},
    {0xFE, I_INC, AM_ABSOLUTE_X,      3, 7, F_NONE,   CPU_ALL, "INC"},
    {0xFF, I_SBC, AM_ABSOLUTE_X_LONG, 4, 5, F_NONE,   CPU_16BIT, "SBC"},
};

/*===========================================================================
 * ext32 WDM Extension Table
 *
 * These are NOT real 65816 opcodes — they use the WDM ($42) prefix.
 * The 'opcode' field stores the WDM extension byte (or base byte for
 * AM_IMMEDIATE variants where the operand folds into the extension byte).
 * The encoder in codegen.c handles the $42 prefix emission.
 *===========================================================================*/

#define GS832_EXT_COUNT 26

static const opcode_info_t gs832_ext_table[GS832_EXT_COUNT] = {
    /* Math (AM_IMPLIED) */
    {0x70, I_MUL,  AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "MUL"},
    {0x71, I_MULS, AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "MULS"},
    {0x72, I_DIV,  AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "DIV"},
    {0x73, I_DIVS, AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "DIVS"},
    {0x74, I_MOD,  AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "MOD"},
    {0x75, I_MODS, AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "MODS"},
    /* Barrel Shifter (AM_IMPLIED) */
    {0x76, I_SHL,  AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "SHL"},
    {0x77, I_SHR,  AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "SHR"},
    {0x78, I_ASR,  AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "ASR"},
    {0x79, I_ROTL, AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "ROTL"},
    {0x7A, I_ROTR, AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "ROTR"},
    /* Arithmetic (AM_IMPLIED) */
    {0x7C, I_ADD,  AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "ADD"},
    {0x7D, I_SUB,  AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "SUB"},
    /* Bit Operations (AM_IMPLIED) */
    {0x7E, I_FFB,  AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "FFB"},
    /* Register Save/Restore (AM_IMPLIED) */
    {0x7F, I_SAVR, AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "SAVR"},
    {0x90, I_RESR, AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "RESR"},
    {0x91, I_CFRC, AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "CFRC"},
    /* ISA Mode (AM_IMPLIED) */
    {0x80, I_ENM,  AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "ENM"},
    {0x81, I_EXM,  AM_IMPLIED,   2, 2, F_GS832_EXT, CPU_EXT32, "EXM"},
    /* GPR Transfers (AM_IMMEDIATE — operand 0-7 folds into extension byte) */
    {0x40, I_TAR,  AM_IMMEDIATE, 2, 2, F_GS832_EXT, CPU_EXT32, "TAR"},
    {0x48, I_TRA,  AM_IMMEDIATE, 2, 2, F_GS832_EXT, CPU_EXT32, "TRA"},
    {0x50, I_TXR,  AM_IMMEDIATE, 2, 2, F_GS832_EXT, CPU_EXT32, "TXR"},
    {0x58, I_TRX,  AM_IMMEDIATE, 2, 2, F_GS832_EXT, CPU_EXT32, "TRX"},
    {0x60, I_TYR,  AM_IMMEDIATE, 2, 2, F_GS832_EXT, CPU_EXT32, "TYR"},
    {0x68, I_TRY,  AM_IMMEDIATE, 2, 2, F_GS832_EXT, CPU_EXT32, "TRY"},
    /* HAL Traps (AM_IMMEDIATE — operand 0-15 folds into extension byte) */
    {0xA0, I_HAL,  AM_IMMEDIATE, 2, 2, F_GS832_EXT, CPU_EXT32, "HAL"},
};

/*===========================================================================
 * Opcode Lookup Initialization (Iteration 49)
 *===========================================================================*/

static void init_opcode_matrix(void) {
    if (opcode_matrix_initialized) return;

    /* Clear matrix and mnemonic index */
    memset((void *)opcode_matrix, 0, sizeof(opcode_matrix));
    memset(mnemonic_opcode_index, 0, sizeof(mnemonic_opcode_index));  /* Iteration 54 */

    /* Populate from opcode table */
    for (int i = 0; i < 256; i++) {
        mnemonic_t m = opcode_table[i].mnemonic;
        addr_mode_t a = opcode_table[i].addr_mode;
        if (m >= 0 && m < I_COUNT && a >= 0 && a < AM_COUNT) {
            opcode_matrix[m][a] = &opcode_table[i];

            /* Iteration 54: Also populate mnemonic-to-opcodes index */
            mnemonic_opcodes_t *idx = &mnemonic_opcode_index[m];
            if (idx->count < MAX_OPCODES_PER_MNEMONIC) {
                idx->opcodes[idx->count++] = &opcode_table[i];
            }
        }
    }

    /* Populate from ext32 extension table */
    for (int i = 0; i < GS832_EXT_COUNT; i++) {
        mnemonic_t m = gs832_ext_table[i].mnemonic;
        addr_mode_t a = gs832_ext_table[i].addr_mode;
        if (m >= 0 && m < I_COUNT && a >= 0 && a < AM_COUNT) {
            opcode_matrix[m][a] = &gs832_ext_table[i];

            mnemonic_opcodes_t *idx = &mnemonic_opcode_index[m];
            if (idx->count < MAX_OPCODES_PER_MNEMONIC) {
                idx->opcodes[idx->count++] = &gs832_ext_table[i];
            }
        }
    }

    opcode_matrix_initialized = true;
}

static void init_mnemonic_hash(void) {
    if (mnemonic_hash_initialized) return;

    /* Clear hash table */
    memset(mnemonic_hash_table, 0, sizeof(mnemonic_hash_table));

    /* Add all mnemonics */
    int entry_idx = 0;
    for (int m = 0; m < I_COUNT; m++) {
        if (mnemonic_names[m]) {
            unsigned int bucket = mnemonic_hash(mnemonic_names[m]);
            mnemonic_hash_entry_t *entry = &mnemonic_hash_entries[entry_idx++];
            entry->mnemonic = (mnemonic_t)m;
            entry->name = mnemonic_names[m];
            entry->next = mnemonic_hash_table[bucket];
            mnemonic_hash_table[bucket] = entry;
        }
    }

    /* Add MPW IIgs pseudo-op aliases: BLT→BCC, BGE→BCS */
    {
        /* BLT (Branch if Less Than) → BCC */
        unsigned int bucket = mnemonic_hash("BLT");
        mnemonic_hash_entry_t *entry = &mnemonic_hash_entries[entry_idx++];
        entry->mnemonic = I_BCC;
        entry->name = "BLT";
        entry->next = mnemonic_hash_table[bucket];
        mnemonic_hash_table[bucket] = entry;
    }
    {
        /* BGE (Branch if Greater or Equal) → BCS */
        unsigned int bucket = mnemonic_hash("BGE");
        mnemonic_hash_entry_t *entry = &mnemonic_hash_entries[entry_idx++];
        entry->mnemonic = I_BCS;
        entry->name = "BGE";
        entry->next = mnemonic_hash_table[bucket];
        mnemonic_hash_table[bucket] = entry;
    }
    {
        /* INA (Increment Accumulator) → INC */
        unsigned int bucket = mnemonic_hash("INA");
        mnemonic_hash_entry_t *entry = &mnemonic_hash_entries[entry_idx++];
        entry->mnemonic = I_INC;
        entry->name = "INA";
        entry->next = mnemonic_hash_table[bucket];
        mnemonic_hash_table[bucket] = entry;
    }
    {
        /* DEA (Decrement Accumulator) → DEC */
        unsigned int bucket = mnemonic_hash("DEA");
        mnemonic_hash_entry_t *entry = &mnemonic_hash_entries[entry_idx++];
        entry->mnemonic = I_DEC;
        entry->name = "DEA";
        entry->next = mnemonic_hash_table[bucket];
        mnemonic_hash_table[bucket] = entry;
    }
    {
        /* JGE (Jump if Greater or Equal) -> I_JCS */
        unsigned int bucket = mnemonic_hash("JGE");
        mnemonic_hash_entry_t *entry = &mnemonic_hash_entries[entry_idx++];
        entry->mnemonic = I_JCS;
        entry->name = "JGE";
        entry->next = mnemonic_hash_table[bucket];
        mnemonic_hash_table[bucket] = entry;
    }
    {
        /* JLT (Jump if Less Than) -> I_JCC */
        unsigned int bucket = mnemonic_hash("JLT");
        mnemonic_hash_entry_t *entry = &mnemonic_hash_entries[entry_idx++];
        entry->mnemonic = I_JCC;
        entry->name = "JLT";
        entry->next = mnemonic_hash_table[bucket];
        mnemonic_hash_table[bucket] = entry;
    }

    {
        /* CPA (Compare Accumulator) -> CMP - common typo in Apple sources */
        unsigned int bucket = mnemonic_hash("CPA");
        mnemonic_hash_entry_t *entry = &mnemonic_hash_entries[entry_idx++];
        entry->mnemonic = I_CMP;
        entry->name = "CPA";
        entry->next = mnemonic_hash_table[bucket];
        mnemonic_hash_table[bucket] = entry;
    }

    mnemonic_hash_initialized = true;
}

/*===========================================================================
 * Opcode Lookup Functions
 *===========================================================================*/

const opcode_info_t* lib65816_get_opcode(uint8_t opcode) {
    return &opcode_table[opcode];
}

const opcode_info_t* lib65816_find_opcode(mnemonic_t mnemonic, addr_mode_t mode) {
    /* Initialize matrix on first use (Iteration 49) */
    if (!opcode_matrix_initialized) {
        init_opcode_matrix();
    }

    /* O(1) matrix lookup instead of O(256) linear search */
    if (mnemonic >= 0 && mnemonic < I_COUNT && mode >= 0 && mode < AM_COUNT) {
        return opcode_matrix[mnemonic][mode];
    }
    return NULL;
}

int lib65816_get_opcodes_for_mnemonic(mnemonic_t mnemonic,
                                       const opcode_info_t **out_opcodes,
                                       int max_count) {
    /* Initialize on first use (Iteration 54) */
    if (!opcode_matrix_initialized) {
        init_opcode_matrix();
    }

    /* O(1) lookup using pre-computed index instead of O(256) scan */
    if (mnemonic < 0 || mnemonic >= I_COUNT) {
        return 0;
    }

    const mnemonic_opcodes_t *idx = &mnemonic_opcode_index[mnemonic];
    int count = (idx->count < max_count) ? idx->count : max_count;

    for (int i = 0; i < count; i++) {
        out_opcodes[i] = idx->opcodes[i];
    }

    return count;
}

/*===========================================================================
 * Mnemonic String Functions
 *===========================================================================*/

mnemonic_t lib65816_parse_mnemonic(const char *str) {
    if (!str) return I_INVALID;

    /* Initialize hash table on first use (Iteration 49) */
    if (!mnemonic_hash_initialized) {
        init_mnemonic_hash();
    }

    /* Convert to uppercase for hash lookup - Iteration 58: lookup table */
    char upper[8];
    int i;
    for (i = 0; i < 7 && str[i]; i++) {
        upper[i] = OPCODE_TOUPPER(str[i]);
    }
    upper[i] = '\0';

    /* O(1) hash lookup instead of O(I_COUNT) linear search */
    unsigned int bucket = mnemonic_hash(upper);
    mnemonic_hash_entry_t *entry = mnemonic_hash_table[bucket];

    while (entry) {
        if (strcmp(upper, entry->name) == 0) {
            return entry->mnemonic;
        }
        entry = entry->next;
    }

    /* MPW L-suffix long branch mnemonics: BEQL->JEQ, BNEL->JNE, etc. */
    if (upper[0] == 'B' && upper[3] == 'L' && upper[4] == '\0') {
        if (upper[1] == 'E' && upper[2] == 'Q') return I_JEQ;  /* BEQL */
        if (upper[1] == 'N' && upper[2] == 'E') return I_JNE;  /* BNEL */
        if (upper[1] == 'C' && upper[2] == 'C') return I_JCC;  /* BCCL */
        if (upper[1] == 'C' && upper[2] == 'S') return I_JCS;  /* BCSL */
        if (upper[1] == 'M' && upper[2] == 'I') return I_JMI;  /* BMIL */
        if (upper[1] == 'P' && upper[2] == 'L') return I_JPL;  /* BPLL */
        if (upper[1] == 'V' && upper[2] == 'C') return I_JVC;  /* BVCL */
        if (upper[1] == 'V' && upper[2] == 'S') return I_JVS;  /* BVSL */
    }

    /* MPW aliases: TAS=TCS, TSA=TSC */
    if (upper[0] == 'T' && upper[3] == '\0') {
        if (upper[1] == 'A' && upper[2] == 'S') return I_TCS;  /* TAS -> TCS */
        if (upper[1] == 'S' && upper[2] == 'A') return I_TSC;  /* TSA -> TSC */
    }

    /* MPW alias: BREAK = BRK (with optional signature-byte operand).
     * GSToolbox/TextEdit/debug.aii uses "break1 Break $61" for GSBug
     * debug break stops; same byte encoding as BRK $61 (opcode 00 61). */
    if (strcmp(upper, "BREAK") == 0) return I_BRK;

    return I_INVALID;
}

const char* lib65816_mnemonic_str(mnemonic_t mnemonic) {
    if (mnemonic >= 0 && mnemonic < I_COUNT && mnemonic_names[mnemonic]) {
        return mnemonic_names[mnemonic];
    }
    return "???";
}

/*===========================================================================
 * Addressing Mode Functions
 *===========================================================================*/

const char* lib65816_addr_mode_str(addr_mode_t mode) {
    if (mode >= 0 && mode < AM_COUNT) {
        return addr_mode_names[mode];
    }
    return "Unknown";
}

int lib65816_get_operand_size(addr_mode_t mode, bool m_flag, bool x_flag, bool e32_flag) {
    switch (mode) {
        case AM_IMPLIED:
        case AM_ACCUMULATOR:
            return 0;

        case AM_IMMEDIATE:
        case AM_DIRECT_PAGE:
        case AM_DP_X:
        case AM_DP_Y:
        case AM_DP_INDIRECT:
        case AM_DP_INDIRECT_LONG:
        case AM_DP_INDIRECT_X:
        case AM_DP_INDIRECT_Y:
        case AM_DP_INDIRECT_LONG_Y:
        case AM_STACK_RELATIVE:
        case AM_SR_INDIRECT_Y:
        case AM_RELATIVE:
            return 1;

        case AM_IMMEDIATE_M:
            /* ext32 32-bit mode: 4 bytes; else 16-bit (M=0): 2 bytes; else 8-bit: 1 byte */
            if (e32_flag) return 4;
            return m_flag ? 1 : 2;

        case AM_IMMEDIATE_X:
            /* ext32 32-bit mode: 4 bytes; else 16-bit (X=0): 2 bytes; else 8-bit: 1 byte */
            if (e32_flag) return 4;
            return x_flag ? 1 : 2;

        case AM_ABSOLUTE:
        case AM_ABSOLUTE_X:
        case AM_ABSOLUTE_Y:
        case AM_ABSOLUTE_INDIRECT:
        case AM_ABSOLUTE_X_INDIRECT:
        case AM_RELATIVE_LONG:
            return 2;

        case AM_ABSOLUTE_INDIRECT_LONG:
            /* JML [$xxxx]: 2-byte pointer address; ext32 32-bit: 4-byte pointer address */
            return e32_flag ? 4 : 2;

        case AM_BLOCK_MOVE:
            return 2;  /* Two single-byte operands */

        case AM_ABSOLUTE_LONG:
        case AM_ABSOLUTE_X_LONG:
        case AM_ABSOLUTE_Y_LONG:
            /* ext32 32-bit mode: 4 bytes; else 24-bit: 3 bytes */
            return e32_flag ? 4 : 3;

        default:
            return 0;
    }
}

int lib65816_get_instruction_size(uint8_t opcode, bool m_flag, bool x_flag, bool e32_flag) {
    const opcode_info_t *info = &opcode_table[opcode];
    int operand_size = lib65816_get_operand_size(info->addr_mode, m_flag, x_flag, e32_flag);
    return 1 + operand_size;  /* Opcode byte + operand */
}

/*===========================================================================
 * Instruction Encoding
 *===========================================================================*/

int lib65816_encode(mnemonic_t mnemonic, addr_mode_t mode, uint32_t operand,
                    bool m_flag, bool x_flag, bool e32_flag,
                    uint8_t *out_bytes, int *out_size) {
    if (!out_bytes || !out_size) {
        return -1;
    }

    /* ext32: Handle AM_ABSOLUTE_Y_LONG specially (WDM prefix encoding) */
    if (mode == AM_ABSOLUTE_Y_LONG) {
        /* Find the absolute,Y opcode for this mnemonic */
        const opcode_info_t *abs_y_info = lib65816_find_opcode(mnemonic, AM_ABSOLUTE_Y);
        if (!abs_y_info) {
            set_error("No absolute,Y mode for this mnemonic");
            return -1;
        }
        int op_size = lib65816_get_operand_size(mode, m_flag, x_flag, e32_flag);
        *out_size = 2 + op_size;  /* WDM + base opcode + address */
        out_bytes[0] = 0x42;       /* WDM prefix */
        out_bytes[1] = abs_y_info->opcode;  /* Base absolute,Y opcode */
        if (op_size == 3) {
            write_u24_le(out_bytes + 2, operand & 0xFFFFFF);
        } else {
            write_u32_le(out_bytes + 2, operand);
        }
        return 0;
    }

    const opcode_info_t *info = lib65816_find_opcode(mnemonic, mode);
    if (!info) {
        set_error("Invalid mnemonic/addressing mode combination");
        return -1;
    }

    int op_size = lib65816_get_operand_size(mode, m_flag, x_flag, e32_flag);
    *out_size = 1 + op_size;

    out_bytes[0] = info->opcode;

    switch (op_size) {
        case 0:
            break;
        case 1:
            out_bytes[1] = (uint8_t)(operand & 0xFF);
            break;
        case 2:
            write_u16_le(out_bytes + 1, (uint16_t)(operand & 0xFFFF));
            break;
        case 3:
            write_u24_le(out_bytes + 1, operand & 0xFFFFFF);
            break;
        case 4:
            /* ext32 32-bit immediate */
            write_u32_le(out_bytes + 1, operand);
            break;
    }

    return 0;
}

/*===========================================================================
 * Instruction Decoding
 *===========================================================================*/

int lib65816_decode(const uint8_t *bytes, size_t max_len,
                    bool m_flag, bool x_flag, bool e32_flag,
                    cpu_target_t cpu_target,
                    mnemonic_t *out_mnemonic, addr_mode_t *out_mode,
                    uint32_t *out_operand) {
    if (!bytes || max_len < 1) {
        return -1;
    }

    /* ext32: Check for WDM-prefixed encodings */
    if (cpu_target == CPU_EXT32 && bytes[0] == 0x42 && max_len >= 2) {
        uint8_t second = bytes[1];
        const opcode_info_t *abs_y_info = &opcode_table[second];

        /* Check if second byte is an absolute,Y opcode (long,Y encoding) */
        if (abs_y_info->addr_mode == AM_ABSOLUTE_Y) {
            /* This is a long,Y instruction */
            int op_size = lib65816_get_operand_size(AM_ABSOLUTE_Y_LONG, m_flag, x_flag, e32_flag);
            int total_size = 2 + op_size;  /* WDM + opcode + address */

            if ((size_t)total_size > max_len) {
                return -1;  /* Not enough bytes */
            }

            if (out_mnemonic) *out_mnemonic = abs_y_info->mnemonic;
            if (out_mode) *out_mode = AM_ABSOLUTE_Y_LONG;

            if (out_operand) {
                if (op_size == 3) {
                    *out_operand = read_u24_le(bytes + 2);
                } else {
                    *out_operand = read_u32_le(bytes + 2);
                }
            }

            return total_size;
        }

        /* Check for ext32 named extension instructions */
        for (int i = 0; i < GS832_EXT_COUNT; i++) {
            if (gs832_ext_table[i].flags & F_GS832_EXT) {
                if (gs832_ext_table[i].addr_mode == AM_IMPLIED &&
                    gs832_ext_table[i].opcode == second) {
                    /* Exact match — implied extension (MUL, DIV, etc.) */
                    if (out_mnemonic) *out_mnemonic = gs832_ext_table[i].mnemonic;
                    if (out_mode) *out_mode = AM_IMPLIED;
                    if (out_operand) *out_operand = 0;
                    return 2;
                }
                if (gs832_ext_table[i].addr_mode == AM_IMMEDIATE) {
                    /* Range match — base + register (TAR, TRA, HAL, etc.) */
                    uint8_t base = gs832_ext_table[i].opcode;
                    uint8_t max_off = (gs832_ext_table[i].mnemonic == I_HAL) ? 15 : 7;
                    if (second >= base && second <= base + max_off) {
                        if (out_mnemonic) *out_mnemonic = gs832_ext_table[i].mnemonic;
                        if (out_mode) *out_mode = AM_IMMEDIATE;
                        if (out_operand) *out_operand = second - base;
                        return 2;
                    }
                }
            }
        }
    }

    const opcode_info_t *info = &opcode_table[bytes[0]];
    int op_size = lib65816_get_operand_size(info->addr_mode, m_flag, x_flag, e32_flag);
    int total_size = 1 + op_size;

    if ((size_t)total_size > max_len) {
        return -1;  /* Not enough bytes */
    }

    if (out_mnemonic) *out_mnemonic = info->mnemonic;
    if (out_mode) *out_mode = info->addr_mode;

    if (out_operand) {
        switch (op_size) {
            case 0:
                *out_operand = 0;
                break;
            case 1:
                *out_operand = bytes[1];
                break;
            case 2:
                *out_operand = read_u16_le(bytes + 1);
                break;
            case 3:
                *out_operand = read_u24_le(bytes + 1);
                break;
            case 4:
                /* ext32 32-bit immediate */
                *out_operand = read_u32_le(bytes + 1);
                break;
        }
    }

    return total_size;
}

/*===========================================================================
 * CPU Target Functions
 *===========================================================================*/

/**
 * CPU compatibility lookup table
 * Each entry indicates which CPUs support that opcode
 * Bit 0 = 6502, Bit 1 = 65C02, Bit 2 = 65816, Bit 3 = ext32
 */
static const uint8_t opcode_cpu_compat[256] = {
    /* 0x0x */ 0x0F, 0x0F, 0x0C, 0x0C, 0x0E, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0E, 0x0F, 0x0F, 0x0C,
    /* 0x1x */ 0x0F, 0x0F, 0x0E, 0x0C, 0x0E, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0E, 0x0C, 0x0E, 0x0F, 0x0F, 0x0C,
    /* 0x2x */ 0x0F, 0x0F, 0x0C, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C,
    /* 0x3x */ 0x0F, 0x0F, 0x0E, 0x0C, 0x0E, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0E, 0x0C, 0x0E, 0x0F, 0x0F, 0x0C,
    /* 0x4x */ 0x0F, 0x0F, 0x0C, 0x0C, 0x0C, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C,
    /* 0x5x */ 0x0F, 0x0F, 0x0E, 0x0C, 0x0C, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0E, 0x0C, 0x0C, 0x0F, 0x0F, 0x0C,
    /* 0x6x */ 0x0F, 0x0F, 0x0C, 0x0C, 0x0E, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C,
    /* 0x7x */ 0x0F, 0x0F, 0x0E, 0x0C, 0x0E, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0E, 0x0C, 0x0E, 0x0F, 0x0F, 0x0C,  /* 0x7C: JMP (abs,X) is 65C02, not 65816-only */
    /* 0x8x */ 0x0E, 0x0F, 0x0C, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0E, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C,
    /* 0x9x */ 0x0F, 0x0F, 0x0E, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0E, 0x0F, 0x0E, 0x0C,
    /* 0xAx */ 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C,
    /* 0xBx */ 0x0F, 0x0F, 0x0E, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C,
    /* 0xCx */ 0x0F, 0x0F, 0x0C, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C,
    /* 0xDx */ 0x0F, 0x0F, 0x0E, 0x0C, 0x0C, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0E, 0x0C, 0x0C, 0x0F, 0x0F, 0x0C,
    /* 0xEx */ 0x0F, 0x0F, 0x0C, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0F, 0x0C,
    /* 0xFx */ 0x0F, 0x0F, 0x0E, 0x0C, 0x0C, 0x0F, 0x0F, 0x0C, 0x0F, 0x0F, 0x0E, 0x0C, 0x0C, 0x0F, 0x0F, 0x0C,
};

bool lib65816_validate_opcode_for_cpu(uint8_t opcode, cpu_target_t target) {
    return (opcode_cpu_compat[opcode] & target) != 0;
}

const char* lib65816_cpu_name(cpu_target_t target) {
    switch (target) {
        case CPU_6502:    return "6502";
        case CPU_65C02:   return "65C02";
        case CPU_65816:   return "65816";
        case CPU_EXT32: return "EXT32";
        default:          return "Unknown";
    }
}

cpu_target_t lib65816_parse_cpu(const char *str) {
    if (!str) return 0;

    /* Skip optional M or m prefix (MPW style: m6502, M65816, etc.) */
    if (str[0] == 'm' || str[0] == 'M') str++;
    /* Case-insensitive comparison (using portable strcasecmp) */
    if (strcasecmp(str, "6502") == 0) return CPU_6502;
    if (strcasecmp(str, "65C02") == 0) return CPU_65C02;
    if (strcasecmp(str, "65816") == 0) return CPU_65816;
    if (strcasecmp(str, "65C816") == 0) return CPU_65816;  /* Alias */
    if (strcasecmp(str, "EXT32") == 0) return CPU_EXT32;
    if (strcasecmp(str, "E32") == 0) return CPU_EXT32;  /* Alias */

    return 0;  /* Unknown */
}
