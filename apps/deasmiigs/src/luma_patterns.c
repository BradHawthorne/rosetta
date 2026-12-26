/**
 * @file luma_patterns.c
 * @brief LUMA Pattern Database Implementation
 *
 * Comprehensive code pattern database for 65816 disassembly.
 *
 * Part of Rosetta v2 Phase 4: LUMA Database Port (Sprint 4.2)
 */

#include "luma_patterns.h"
#include <string.h>
#include <ctype.h>

/*===========================================================================
 * Category Names
 *===========================================================================*/

static const char *category_names[LPAT_CAT_COUNT] = {
    "Prologue",
    "Epilogue",
    "Stack",
    "Loop",
    "Branch",
    "Data",
    "String",
    "Memory",
    "Toolbox",
    "GS/OS",
    "Hardware",
    "Interrupt",
    "Bank",
    "Dispatch",
    "Optimize"
};

/*===========================================================================
 * Pattern Database - 65816 Opcodes Reference:
 *
 * PHD=0B  PLD=2B  PHB=8B  PLB=AB  PHK=4B
 * TSC=3B  TCS=1B  TCD=5B  TDC=7B
 * SEC=38  CLC=18  SEI=78  CLI=58
 * REP=C2  SEP=E2
 * LDA=A9(imm) A5(dp) AD(abs) AF(long)
 * STA=85(dp) 8D(abs) 8F(long)
 * LDX=A2(imm) A6(dp) AE(abs)
 * LDY=A0(imm) A4(dp) AC(abs)
 * SBC=E9(imm) E5(dp) ED(abs)
 * ADC=69(imm) 65(dp) 6D(abs)
 * JSL=22  JSR=20  RTL=6B  RTS=60  RTI=40
 * BRA=80  BRL=82  JMP=4C(abs) 5C(long) 6C(ind) 7C(ind,x) DC(ind long)
 * BEQ=F0  BNE=D0  BCS=B0  BCC=90  BMI=30  BPL=10  BVS=70  BVC=50
 * CMP=C9(imm) C5(dp) CD(abs)
 * CPX=E0(imm) E4(dp) EC(abs)
 * CPY=C0(imm) C4(dp) CC(abs)
 * INX=E8  DEX=CA  INY=C8  DEY=88  INC(A)=1A  DEC(A)=3A
 * PHA=48  PLA=68  PHX=DA  PLX=FA  PHY=5A  PLY=7A
 * TAX=AA  TXA=8A  TAY=A8  TYA=98
 * XBA=EB  XCE=FB
 * NOP=EA  BRK=00  COP=02  WDM=42
 * MVN=54  MVP=44
 *===========================================================================*/

/* Helper macro for exact opcode match */
#define OP(x) { (x), 0xFF, true, 0 }
/* Helper macro for opcode with any operand */
#define OP_ANY(x, sz) { (x), 0xFF, true, (sz) }
/* Helper macro for opcode with specific operand size */
#define OP_OP(x, sz) { (x), 0xFF, false, (sz) }
/* Wildcard - match any opcode */
#define OP_WILD { 0x00, 0x00, true, 0 }

static const luma_pattern_def_t patterns[] = {
    /*=======================================================================
     * Function Prologue Patterns
     *=======================================================================*/

    /* Standard IIgs prologue: PHD; TSC */
    {
        "prologue_phd_tsc",
        "Standard function prologue (save direct page, get stack)",
        LPAT_CAT_PROLOGUE, 2,
        { OP(0x0B), OP(0x3B) },  /* PHD; TSC */
        95, "void func() {"
    },

    /* Extended prologue: PHB; PHD; TSC */
    {
        "prologue_phb_phd_tsc",
        "Extended prologue (save data bank, direct page, get stack)",
        LPAT_CAT_PROLOGUE, 3,
        { OP(0x8B), OP(0x0B), OP(0x3B) },  /* PHB; PHD; TSC */
        98, "void func() {"
    },

    /* Full prologue: PHB; PHK; PLB; PHD; TSC */
    {
        "prologue_full",
        "Full prologue (set data bank = program bank)",
        LPAT_CAT_PROLOGUE, 5,
        { OP(0x8B), OP(0x4B), OP(0xAB), OP(0x0B), OP(0x3B) },
        99, "void func() {"
    },

    /* Stack frame allocation: TSC; SEC; SBC #size; TCS; TCD */
    {
        "prologue_frame_alloc",
        "Stack frame allocation",
        LPAT_CAT_PROLOGUE, 5,
        { OP(0x3B), OP(0x38), OP_OP(0xE9, 2), OP(0x1B), OP(0x5B) },
        95, "{ /* local vars */"
    },

    /* ORCA/C style prologue: TSC; PHD; TCD */
    {
        "prologue_orca_c",
        "ORCA/C style prologue",
        LPAT_CAT_PROLOGUE, 3,
        { OP(0x3B), OP(0x0B), OP(0x5B) },
        90, "void func() {"
    },

    /* Native mode setup: CLC; XCE */
    {
        "prologue_native",
        "Switch to native mode",
        LPAT_CAT_PROLOGUE, 2,
        { OP(0x18), OP(0xFB) },  /* CLC; XCE */
        100, "/* native mode */"
    },

    /* 16-bit mode setup: REP #$30 */
    {
        "prologue_16bit",
        "Set 16-bit accumulator and index",
        LPAT_CAT_PROLOGUE, 1,
        { OP_OP(0xC2, 1) },  /* REP #$30 */
        85, "/* 16-bit A,X,Y */"
    },

    /*=======================================================================
     * Function Epilogue Patterns
     *=======================================================================*/

    /* Standard epilogue: PLD; RTL */
    {
        "epilogue_pld_rtl",
        "Standard long return (restore direct page)",
        LPAT_CAT_EPILOGUE, 2,
        { OP(0x2B), OP(0x6B) },  /* PLD; RTL */
        95, "return; }"
    },

    /* Extended epilogue: PLD; PLB; RTL */
    {
        "epilogue_pld_plb_rtl",
        "Extended long return (restore DP and data bank)",
        LPAT_CAT_EPILOGUE, 3,
        { OP(0x2B), OP(0xAB), OP(0x6B) },  /* PLD; PLB; RTL */
        98, "return; }"
    },

    /* Stack frame dealloc: TDC; CLC; ADC #size; TCS; PLD; RTL */
    {
        "epilogue_frame_dealloc",
        "Stack frame deallocation with long return",
        LPAT_CAT_EPILOGUE, 6,
        { OP(0x7B), OP(0x18), OP_OP(0x69, 2), OP(0x1B), OP(0x2B), OP(0x6B) },
        95, "return; }"
    },

    /* Simple short return: RTS */
    {
        "epilogue_rts",
        "Simple subroutine return",
        LPAT_CAT_EPILOGUE, 1,
        { OP(0x60) },  /* RTS */
        70, "return;"
    },

    /* Interrupt return: RTI */
    {
        "epilogue_rti",
        "Return from interrupt",
        LPAT_CAT_EPILOGUE, 1,
        { OP(0x40) },  /* RTI */
        100, "/* ISR return */"
    },

    /* Emulation mode return: SEC; XCE; RTS */
    {
        "epilogue_emulation",
        "Return to emulation mode",
        LPAT_CAT_EPILOGUE, 3,
        { OP(0x38), OP(0xFB), OP(0x60) },  /* SEC; XCE; RTS */
        95, "/* emu mode return */"
    },

    /*=======================================================================
     * Stack Manipulation Patterns
     *=======================================================================*/

    /* Push 16-bit value: PEA #imm */
    {
        "stack_push_imm16",
        "Push 16-bit immediate to stack",
        LPAT_CAT_STACK, 1,
        { OP_OP(0xF4, 2) },  /* PEA #imm16 */
        85, "push(value)"
    },

    /* Push direct page address: PEI (dp) */
    {
        "stack_push_dp",
        "Push direct page indirect to stack",
        LPAT_CAT_STACK, 1,
        { OP_OP(0xD4, 1) },  /* PEI (dp) */
        90, "push(*ptr)"
    },

    /* Push effective address: PER label */
    {
        "stack_push_rel",
        "Push PC-relative address to stack",
        LPAT_CAT_STACK, 1,
        { OP_OP(0x62, 2) },  /* PER label */
        90, "push(&label)"
    },

    /* Save all registers: PHA; PHX; PHY */
    {
        "stack_save_regs",
        "Save all registers",
        LPAT_CAT_STACK, 3,
        { OP(0x48), OP(0xDA), OP(0x5A) },  /* PHA; PHX; PHY */
        90, "/* save regs */"
    },

    /* Restore all registers: PLY; PLX; PLA */
    {
        "stack_restore_regs",
        "Restore all registers",
        LPAT_CAT_STACK, 3,
        { OP(0x7A), OP(0xFA), OP(0x68) },  /* PLY; PLX; PLA */
        90, "/* restore regs */"
    },

    /*=======================================================================
     * Loop Patterns
     *=======================================================================*/

    /* Counted loop setup: LDX #count */
    {
        "loop_count_setup",
        "Counted loop initialization",
        LPAT_CAT_LOOP, 1,
        { OP_OP(0xA2, 2) },  /* LDX #imm16 */
        60, "for (x = n; ...)"
    },

    /* Loop decrement and branch: DEX; BNE */
    {
        "loop_dex_bne",
        "Counted loop (decrement X, branch if not zero)",
        LPAT_CAT_LOOP, 2,
        { OP(0xCA), OP_OP(0xD0, 1) },  /* DEX; BNE rel */
        95, "} while (--x)"
    },

    /* Loop decrement and branch: DEY; BNE */
    {
        "loop_dey_bne",
        "Counted loop (decrement Y, branch if not zero)",
        LPAT_CAT_LOOP, 2,
        { OP(0x88), OP_OP(0xD0, 1) },  /* DEY; BNE rel */
        95, "} while (--y)"
    },

    /* Loop increment and compare: INX; CPX #limit; BNE */
    {
        "loop_inx_cpx_bne",
        "Counted loop (increment X, compare, branch)",
        LPAT_CAT_LOOP, 3,
        { OP(0xE8), OP_OP(0xE0, 2), OP_OP(0xD0, 1) },
        95, "while (++x < limit)"
    },

    /* Loop increment and compare: INY; CPY #limit; BNE */
    {
        "loop_iny_cpy_bne",
        "Counted loop (increment Y, compare, branch)",
        LPAT_CAT_LOOP, 3,
        { OP(0xC8), OP_OP(0xC0, 2), OP_OP(0xD0, 1) },
        95, "while (++y < limit)"
    },

    /* Memory block loop: LDA (ptr),Y; STA (ptr2),Y; INY; BNE */
    {
        "loop_memcpy_byte",
        "Byte-by-byte memory copy loop",
        LPAT_CAT_LOOP, 4,
        { OP_OP(0xB1, 1), OP_OP(0x91, 1), OP(0xC8), OP_OP(0xD0, 1) },
        90, "while (n--) *dst++ = *src++"
    },

    /*=======================================================================
     * Branch and Comparison Patterns
     *=======================================================================*/

    /* Null pointer check: LDA ptr; BEQ error */
    {
        "branch_null_check",
        "Null pointer check",
        LPAT_CAT_BRANCH, 2,
        { OP_OP(0xA5, 1), OP_OP(0xF0, 1) },  /* LDA dp; BEQ */
        80, "if (ptr == NULL)"
    },

    /* Zero check: CMP #0; BEQ */
    {
        "branch_zero_cmp",
        "Compare with zero and branch",
        LPAT_CAT_BRANCH, 2,
        { OP_OP(0xC9, 2), OP_OP(0xF0, 1) },  /* CMP #0; BEQ */
        85, "if (a == 0)"
    },

    /* Signed comparison: CMP; BMI */
    {
        "branch_signed_less",
        "Signed less-than comparison",
        LPAT_CAT_BRANCH, 2,
        { OP_OP(0xC9, 2), OP_OP(0x30, 1) },  /* CMP #; BMI */
        75, "if ((signed)a < value)"
    },

    /* Unsigned comparison: CMP; BCC */
    {
        "branch_unsigned_less",
        "Unsigned less-than comparison",
        LPAT_CAT_BRANCH, 2,
        { OP_OP(0xC9, 2), OP_OP(0x90, 1) },  /* CMP #; BCC */
        75, "if (a < value)"
    },

    /*=======================================================================
     * Data Access Patterns
     *=======================================================================*/

    /* Direct page pointer load: LDA [dp] */
    {
        "data_dp_long_load",
        "Load via direct page long pointer",
        LPAT_CAT_DATA, 1,
        { OP_OP(0xA7, 1) },  /* LDA [dp] */
        85, "*ptr"
    },

    /* Indexed array access: LDA addr,X */
    {
        "data_array_x",
        "X-indexed array access",
        LPAT_CAT_DATA, 1,
        { OP_OP(0xBD, 2) },  /* LDA abs,X */
        80, "array[x]"
    },

    /* Indexed array access: LDA addr,Y */
    {
        "data_array_y",
        "Y-indexed array access",
        LPAT_CAT_DATA, 1,
        { OP_OP(0xB9, 2) },  /* LDA abs,Y */
        80, "array[y]"
    },

    /* Pointer dereference with offset: LDA (dp),Y */
    {
        "data_ptr_offset",
        "Pointer dereference with Y offset",
        LPAT_CAT_DATA, 1,
        { OP_OP(0xB1, 1) },  /* LDA (dp),Y */
        85, "ptr[y]"
    },

    /* Long pointer dereference: LDA [dp],Y */
    {
        "data_long_ptr_offset",
        "Long pointer dereference with Y offset",
        LPAT_CAT_DATA, 1,
        { OP_OP(0xB7, 1) },  /* LDA [dp],Y */
        85, "(*longptr)[y]"
    },

    /*=======================================================================
     * Memory Operations
     *=======================================================================*/

    /* Block move negative: MVN src,dst */
    {
        "mem_block_mvn",
        "Block move (ascending addresses)",
        LPAT_CAT_MEMORY, 1,
        { OP_OP(0x54, 2) },  /* MVN src,dst */
        100, "memmove(dst, src, n)"
    },

    /* Block move positive: MVP src,dst */
    {
        "mem_block_mvp",
        "Block move (descending addresses)",
        LPAT_CAT_MEMORY, 1,
        { OP_OP(0x44, 2) },  /* MVP src,dst */
        100, "memmove(dst, src, n)"
    },

    /* Memory fill pattern: LDA #value; STA addr; STA addr+1; ... */
    {
        "mem_fill_immediate",
        "Immediate memory fill",
        LPAT_CAT_MEMORY, 3,
        { OP_OP(0xA9, 2), OP_OP(0x8D, 2), OP_OP(0x8D, 2) },
        75, "memset pattern"
    },

    /*=======================================================================
     * Toolbox Call Patterns
     *=======================================================================*/

    /* Standard toolbox call: LDX #toolnum; JSL $E10000 */
    {
        "toolbox_call",
        "IIgs Toolbox call",
        LPAT_CAT_TOOLBOX, 2,
        { OP_OP(0xA2, 2), OP_OP(0x22, 3) },  /* LDX #imm16; JSL */
        95, "_ToolCall()"
    },

    /* Toolbox with PEA params: PEA; PEA; LDX #tool; JSL */
    {
        "toolbox_call_params",
        "Toolbox call with pushed parameters",
        LPAT_CAT_TOOLBOX, 4,
        { OP_OP(0xF4, 2), OP_OP(0xF4, 2), OP_OP(0xA2, 2), OP_OP(0x22, 3) },
        90, "_ToolCall(a, b)"
    },

    /* Check tool error: BCS error */
    {
        "toolbox_error_check",
        "Toolbox error check (carry set = error)",
        LPAT_CAT_TOOLBOX, 1,
        { OP_OP(0xB0, 1) },  /* BCS rel */
        50, "if (error)"
    },

    /*=======================================================================
     * GS/OS Call Patterns
     *=======================================================================*/

    /* Inline GS/OS call: JSL $E100A8; DW callnum; DL pBlock */
    {
        "gsos_inline_call",
        "Inline GS/OS system call",
        LPAT_CAT_GSOS, 1,
        { OP_OP(0x22, 3) },  /* JSL $E100A8 (followed by call# and pBlock) */
        85, "_GSOSCall()"
    },

    /* Stack GS/OS call: JSL $E100B0 */
    {
        "gsos_stack_call",
        "Stack-based GS/OS system call",
        LPAT_CAT_GSOS, 1,
        { OP_OP(0x22, 3) },  /* JSL $E100B0 */
        85, "_GSOSStack()"
    },

    /*=======================================================================
     * Hardware Access Patterns
     *=======================================================================*/

    /* Softswitch toggle: STA $C0xx */
    {
        "hw_softswitch",
        "Apple II softswitch access",
        LPAT_CAT_HARDWARE, 1,
        { OP_OP(0x8D, 2) },  /* STA abs (check if $C0xx) */
        60, "/* softswitch */"
    },

    /* Keyboard read: LDA $C000 */
    {
        "hw_keyboard_read",
        "Read keyboard",
        LPAT_CAT_HARDWARE, 1,
        { OP_OP(0xAD, 2) },  /* LDA abs (check if $C000) */
        70, "key = *KBD"
    },

    /* Sound register access: STA $E1C03C-$E1C03F */
    {
        "hw_doc_access",
        "DOC sound chip access",
        LPAT_CAT_HARDWARE, 1,
        { OP_OP(0x8F, 3) },  /* STA long */
        70, "/* DOC sound */"
    },

    /* VBL wait: LDA $C019; BPL/BMI */
    {
        "hw_vbl_wait",
        "Wait for vertical blank",
        LPAT_CAT_HARDWARE, 2,
        { OP_OP(0xAD, 2), OP_OP(0x10, 1) },  /* LDA $C019; BPL */
        80, "while (!VBL)"
    },

    /*=======================================================================
     * Interrupt Patterns
     *=======================================================================*/

    /* Interrupt disable: SEI */
    {
        "int_disable",
        "Disable interrupts",
        LPAT_CAT_INTERRUPT, 1,
        { OP(0x78) },  /* SEI */
        90, "cli() / IRQ_OFF"
    },

    /* Interrupt enable: CLI */
    {
        "int_enable",
        "Enable interrupts",
        LPAT_CAT_INTERRUPT, 1,
        { OP(0x58) },  /* CLI */
        90, "sti() / IRQ_ON"
    },

    /* COP software interrupt: COP #sig */
    {
        "int_cop",
        "COP software interrupt",
        LPAT_CAT_INTERRUPT, 1,
        { OP_OP(0x02, 1) },  /* COP #sig */
        100, "COP(sig)"
    },

    /* Break instruction: BRK #sig */
    {
        "int_brk",
        "BRK software interrupt",
        LPAT_CAT_INTERRUPT, 1,
        { OP_OP(0x00, 1) },  /* BRK #sig */
        100, "BRK(sig)"
    },

    /*=======================================================================
     * Bank Switching Patterns
     *=======================================================================*/

    /* Set data bank: PHK; PLB */
    {
        "bank_set_program",
        "Set data bank = program bank",
        LPAT_CAT_BANK, 2,
        { OP(0x4B), OP(0xAB) },  /* PHK; PLB */
        95, "DB = PB"
    },

    /* Save and set data bank: PHB; PHK; PLB */
    {
        "bank_save_set",
        "Save data bank, set to program bank",
        LPAT_CAT_BANK, 3,
        { OP(0x8B), OP(0x4B), OP(0xAB) },
        98, "{ save DB; DB = PB"
    },

    /* Restore data bank: PLB */
    {
        "bank_restore",
        "Restore data bank",
        LPAT_CAT_BANK, 1,
        { OP(0xAB) },  /* PLB */
        70, "restore DB"
    },

    /* Set direct page: TCS; PHD */
    {
        "bank_set_dp",
        "Set direct page from accumulator",
        LPAT_CAT_BANK, 1,
        { OP(0x5B) },  /* TCD */
        85, "DP = A"
    },

    /*=======================================================================
     * Dispatch/Jump Table Patterns
     *=======================================================================*/

    /* Jump table dispatch: ASL; TAX; JMP (addr,X) */
    {
        "dispatch_word_table",
        "Word jump table dispatch",
        LPAT_CAT_DISPATCH, 3,
        { OP(0x0A), OP(0xAA), OP_OP(0x7C, 2) },  /* ASL; TAX; JMP (abs,X) */
        95, "switch (a)"
    },

    /* Long jump table: JSR (addr,X) */
    {
        "dispatch_jsr_table",
        "JSR to table entry",
        LPAT_CAT_DISPATCH, 1,
        { OP_OP(0xFC, 2) },  /* JSR (abs,X) */
        85, "table[x]()"
    },

    /* Direct long jump table: JML [addr] */
    {
        "dispatch_jml_indirect",
        "Long indirect jump",
        LPAT_CAT_DISPATCH, 1,
        { OP_OP(0xDC, 2) },  /* JML [abs] */
        90, "goto *ptr"
    },

    /*=======================================================================
     * Optimization Opportunity Patterns
     *=======================================================================*/

    /* Unnecessary register save/restore: PHA; ... ; PLA (A unchanged) */
    {
        "opt_dead_push",
        "Potentially unnecessary push/pull",
        LPAT_CAT_OPTIMIZE, 2,
        { OP(0x48), OP(0x68) },  /* PHA; PLA (consecutive) */
        30, "/* redundant */"
    },

    /* Redundant load: LDA; LDA */
    {
        "opt_redundant_load",
        "Redundant consecutive loads",
        LPAT_CAT_OPTIMIZE, 2,
        { OP_OP(0xA9, 2), OP_OP(0xA9, 2) },  /* LDA #; LDA # */
        80, "/* second LDA unused */"
    },

    /* Byte swap: XBA */
    {
        "opt_swap_bytes",
        "Byte swap (A high <-> A low)",
        LPAT_CAT_OPTIMIZE, 1,
        { OP(0xEB) },  /* XBA */
        100, "a = (a >> 8) | (a << 8)"
    },

    /* End marker */
    { NULL, NULL, 0, 0, {{0}}, 0, NULL }
};

/*===========================================================================
 * Static State
 *===========================================================================*/

static bool luma_patterns_initialized = false;
static size_t total_pattern_count = 0;

/*===========================================================================
 * Helper Functions
 *===========================================================================*/

static int strcasecmp_local(const char *s1, const char *s2) {
    while (*s1 && *s2) {
        int c1 = tolower((unsigned char)*s1);
        int c2 = tolower((unsigned char)*s2);
        if (c1 != c2) return c1 - c2;
        s1++;
        s2++;
    }
    return tolower((unsigned char)*s1) - tolower((unsigned char)*s2);
}

/*===========================================================================
 * Initialization
 *===========================================================================*/

void luma_patterns_init(void) {
    if (!luma_patterns_initialized) {
        /* Count total patterns */
        total_pattern_count = 0;
        for (size_t i = 0; patterns[i].name != NULL; i++) {
            total_pattern_count++;
        }
        luma_patterns_initialized = true;
    }
}

void luma_patterns_shutdown(void) {
    luma_patterns_initialized = false;
    total_pattern_count = 0;
}

/*===========================================================================
 * Pattern Matching
 *===========================================================================*/

/**
 * Try to match a single pattern at the current position
 */
static bool match_single_pattern(const luma_pattern_def_t *pat,
                                  const uint8_t *data, size_t size,
                                  luma_pattern_match_t *result) {
    size_t offset = 0;

    for (size_t i = 0; i < pat->length; i++) {
        if (offset >= size) return false;

        const luma_opcode_match_t *op = &pat->opcodes[i];

        /* Check opcode match */
        if (op->mask != 0x00) {  /* Not a wildcard */
            if ((data[offset] & op->mask) != (op->opcode & op->mask)) {
                return false;
            }
        }

        /* Store operand value if present */
        if (result && op->operand_size > 0 && !op->any_operand) {
            uint32_t operand = 0;
            if (offset + 1 + op->operand_size <= size) {
                for (uint8_t j = 0; j < op->operand_size; j++) {
                    operand |= (uint32_t)data[offset + 1 + j] << (j * 8);
                }
            }
            result->operand_values[i] = operand;
        }

        /* Advance past opcode and operand */
        offset += 1 + op->operand_size;
    }

    if (result) {
        result->pattern = pat;
        result->byte_length = offset;
        result->confidence = pat->confidence;
    }

    return true;
}

bool luma_pattern_match(const uint8_t *data, size_t size, uint32_t address,
                        luma_pattern_match_t *result) {
    if (!data || size == 0) return false;

    /* Try each pattern */
    for (size_t i = 0; patterns[i].name != NULL; i++) {
        luma_pattern_match_t temp = {0};
        if (match_single_pattern(&patterns[i], data, size, &temp)) {
            if (result) {
                *result = temp;
                result->address = address;
            }
            return true;
        }
    }

    return false;
}

bool luma_pattern_match_category(luma_pattern_category_t category,
                                  const uint8_t *data, size_t size,
                                  uint32_t address,
                                  luma_pattern_match_t *result) {
    if (!data || size == 0) return false;

    for (size_t i = 0; patterns[i].name != NULL; i++) {
        if (patterns[i].category != category) continue;

        luma_pattern_match_t temp = {0};
        if (match_single_pattern(&patterns[i], data, size, &temp)) {
            if (result) {
                *result = temp;
                result->address = address;
            }
            return true;
        }
    }

    return false;
}

size_t luma_pattern_find_all(const uint8_t *data, size_t size,
                              uint32_t base_address,
                              luma_pattern_match_t *results,
                              size_t max_results) {
    if (!data || size == 0 || !results || max_results == 0) return 0;

    size_t count = 0;
    size_t offset = 0;

    while (offset < size && count < max_results) {
        luma_pattern_match_t match = {0};
        if (luma_pattern_match(data + offset, size - offset,
                                base_address + (uint32_t)offset, &match)) {
            results[count++] = match;
            offset += match.byte_length;
        } else {
            offset++;
        }
    }

    return count;
}

/*===========================================================================
 * Pattern Lookup
 *===========================================================================*/

const luma_pattern_def_t *luma_pattern_by_name(const char *name) {
    if (!name) return NULL;

    for (size_t i = 0; patterns[i].name != NULL; i++) {
        if (strcasecmp_local(patterns[i].name, name) == 0) {
            return &patterns[i];
        }
    }
    return NULL;
}

const luma_pattern_def_t *luma_patterns_by_category(luma_pattern_category_t category,
                                                     size_t *count) {
    const luma_pattern_def_t *first = NULL;
    size_t cat_count = 0;

    for (size_t i = 0; patterns[i].name != NULL; i++) {
        if (patterns[i].category == category) {
            if (!first) first = &patterns[i];
            cat_count++;
        }
    }

    if (count) *count = cat_count;
    return first;
}

/*===========================================================================
 * Category Functions
 *===========================================================================*/

const char *luma_pattern_category_name(luma_pattern_category_t category) {
    if (category >= 0 && category < LPAT_CAT_COUNT) {
        return category_names[category];
    }
    return "Unknown";
}

/*===========================================================================
 * Iteration Functions
 *===========================================================================*/

void luma_patterns_foreach(luma_pattern_callback_t callback, void *context) {
    if (!callback) return;

    for (size_t i = 0; patterns[i].name != NULL; i++) {
        callback(&patterns[i], context);
    }
}

void luma_patterns_foreach_category(luma_pattern_category_t category,
                                     luma_pattern_callback_t callback,
                                     void *context) {
    if (!callback) return;

    for (size_t i = 0; patterns[i].name != NULL; i++) {
        if (patterns[i].category == category) {
            callback(&patterns[i], context);
        }
    }
}

/*===========================================================================
 * Statistics
 *===========================================================================*/

size_t luma_patterns_count(void) {
    if (!luma_patterns_initialized) {
        luma_patterns_init();
    }
    return total_pattern_count;
}

void luma_patterns_category_counts(size_t counts[LPAT_CAT_COUNT]) {
    if (!counts) return;

    for (int i = 0; i < LPAT_CAT_COUNT; i++) {
        counts[i] = 0;
    }

    for (size_t i = 0; patterns[i].name != NULL; i++) {
        if (patterns[i].category < LPAT_CAT_COUNT) {
            counts[patterns[i].category]++;
        }
    }
}

/*===========================================================================
 * Pattern Analysis Helpers
 *===========================================================================*/

int luma_is_function_entry(const uint8_t *data, size_t size) {
    if (!data || size < 2) return 0;

    luma_pattern_match_t match;
    if (luma_pattern_match_category(LPAT_CAT_PROLOGUE, data, size, 0, &match)) {
        return match.confidence;
    }

    /* Check for common entry point opcodes */
    switch (data[0]) {
        case 0x0B: return 70;  /* PHD */
        case 0x8B: return 60;  /* PHB */
        case 0xC2: return 50;  /* REP */
        case 0x18: return 40;  /* CLC (native mode setup) */
        case 0xDA: return 30;  /* PHX */
        case 0x5A: return 30;  /* PHY */
    }

    return 0;
}

int luma_is_function_exit(const uint8_t *data, size_t size) {
    if (!data || size < 1) return 0;

    luma_pattern_match_t match;
    if (luma_pattern_match_category(LPAT_CAT_EPILOGUE, data, size, 0, &match)) {
        return match.confidence;
    }

    /* Check for return opcodes */
    switch (data[0]) {
        case 0x60: return 80;  /* RTS */
        case 0x6B: return 90;  /* RTL */
        case 0x40: return 95;  /* RTI */
        case 0x2B: return 50;  /* PLD (often before return) */
    }

    return 0;
}

int luma_is_loop_pattern(const uint8_t *data, size_t size, const char **loop_type) {
    if (!data || size < 2) return 0;

    luma_pattern_match_t match;
    if (luma_pattern_match_category(LPAT_CAT_LOOP, data, size, 0, &match)) {
        if (loop_type && match.pattern) {
            *loop_type = match.pattern->name;
        }
        return match.confidence;
    }

    return 0;
}

uint16_t luma_estimate_frame_size(const uint8_t *data, size_t size) {
    if (!data || size < 5) return 0;

    /* Look for TSC; SEC; SBC #size pattern */
    if (data[0] == 0x3B && data[1] == 0x38 && data[2] == 0xE9) {
        /* SBC #imm16 - operand is frame size */
        if (size >= 5) {
            return data[3] | (data[4] << 8);
        }
    }

    return 0;
}
