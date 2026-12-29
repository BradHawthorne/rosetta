/**
 * @file gen.c
 * @brief P-code to 65816 code generation
 *
 * Translates the p-code IR into 65816 assembly text.
 * This is a minimal first implementation handling the core opcodes
 * needed for basic C programs (loads, stores, arithmetic, control flow, calls).
 *
 * Stack frame layout (65816 native mode):
 *
 *   High addresses
 *   +-------------------+
 *   | Return address    |  (3 bytes, pushed by JSL)
 *   +-------------------+
 *   | Parameters        |  (pushed by caller before JSL)
 *   +-------------------+  <-- original SP
 *   | Saved DP          |  (PHD)
 *   +-------------------+
 *   | Local variables   |  (allocated by SEC/SBC #n/TCS)
 *   +-------------------+  <-- new SP = new DP (via TCD)
 *   Low addresses
 *
 * Local access: LDA offset (direct page, offset from DP)
 * Param access: LDA param_offset,S (stack relative, above saved DP + ret addr)
 */

#include "libcg.h"
#include "libcg_ir.h"
#include "libcg_emit.h"
#include "libcg_codegen.h"
#include <ctype.h>
#include <stdlib.h>
#ifdef _MSC_VER
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#else
#include <strings.h>
#endif
#include <string.h>
#include <stdio.h>

/*===========================================================================
 * Compile-time conversion: IEEE 754 double → SANE Extended (80-bit)
 *
 * SANE Extended format (little-endian on 65816):
 *   Bytes 0-7: 64-bit mantissa (explicit integer bit at bit 63)
 *   Bytes 8-9: sign (bit 15) + 15-bit exponent (bias 16383)
 *
 * Returns 5 uint16_t words in little-endian order:
 *   words[0] = mantissa bits 15-0 (lowest)
 *   words[4] = sign + exponent (highest)
 *===========================================================================*/
/* ---------------------------------------------------------------------------
 * Local labels for the fixed control-flow idioms.  Ledger CG-02.
 *
 * These idioms -- sign extension, every comparison, `&&`, `||`, `!` -- used to
 * branch with `*+N`, i.e. a hard-coded BYTE DISTANCE.  That made instruction
 * lengths load-bearing, and the native peephole runs on the emitted text with
 * no knowledge of the windows.  `opt_lda_pha_to_pea` merging `LDA #imm` + `PHA`
 * (4 bytes) into `PEA #imm` (3) is correct in isolation and fatal here: the
 * `PHA` it removes was the SHARED push both arms of the branch fell into, so
 * `*+5` landed one instruction late and the p-code stack desynchronised.  A
 * 48-case battery scored 44/48 at -O0 and 0/48 at -O2.
 *
 * With real labels the assembler computes the distances, instruction lengths
 * stop mattering, and the peephole is free to do its job.  The naming follows
 * the `_ABL%d` / `_XJT%d` idiom already in this file.
 * ------------------------------------------------------------------------- */
static int cg_lbl_id = 0;

static void cg_emit_branch_lbl(cg_emitter_t *e, const char *mnem,
                               const char *tag, int id)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "        %s _%s%d", mnem, tag, id);
    cg_emit_raw(e, buf);
}

static void cg_emit_lbl(cg_emitter_t *e, const char *tag, int id)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "_%s%d", tag, id);
    cg_emit_raw(e, buf);
}

/* `BCC` over a 3-byte fix-up instruction -- the sign-extension shape. */
static void cg_emit_bcc_over(cg_emitter_t *e, int id)
{
    cg_emit_branch_lbl(e, "BCC", "SX", id);
}

static void double_to_extended_words(double val, uint16_t words[5]) {
    uint64_t bits;
    memcpy(&bits, &val, 8);

    uint16_t sign = (uint16_t)((bits >> 63) & 1);
    int32_t  exp_dbl = (int32_t)((bits >> 52) & 0x7FF);
    uint64_t mant_dbl = bits & 0x000FFFFFFFFFFFFFULL;  /* 52-bit mantissa */

    uint16_t exp_ext;
    uint64_t mant_ext;

    if (exp_dbl == 0 && mant_dbl == 0) {
        /* +/- Zero */
        exp_ext = 0;
        mant_ext = 0;
    } else if (exp_dbl == 0x7FF) {
        /* Infinity or NaN */
        exp_ext = 0x7FFF;
        mant_ext = (mant_dbl == 0)
            ? 0x8000000000000000ULL                          /* Infinity */
            : (0xC000000000000000ULL | (mant_dbl << 11));    /* NaN */
    } else {
        /* Normal number: rebias exponent, add explicit integer bit */
        exp_ext = (uint16_t)(exp_dbl - 1023 + 16383);
        mant_ext = (mant_dbl << 11) | 0x8000000000000000ULL;
    }

    uint16_t exp_sign_word = (uint16_t)((sign << 15) | (exp_ext & 0x7FFF));

    /* Little-endian: words[0] = lowest mantissa, words[4] = sign+exponent */
    words[0] = (uint16_t)(mant_ext & 0xFFFF);
    words[1] = (uint16_t)((mant_ext >> 16) & 0xFFFF);
    words[2] = (uint16_t)((mant_ext >> 32) & 0xFFFF);
    words[3] = (uint16_t)((mant_ext >> 48) & 0xFFFF);
    words[4] = exp_sign_word;
}

/*===========================================================================
 * Internal: Access builder internals
 * (These match the struct defined in ir.c)
 *===========================================================================*/

/* Forward declarations matching ir.c internal structures */
typedef struct {
    const char *data;
    int length;
    int after_global;       /* globals declared before it (CG-mpw-data) */
} gen_string_entry_t;

typedef struct {
    const char *name;
    int type;   /* cg_type_t */
    int size;
    bool has_init;
    int32_t init_value;
    int32_t *init_values;   /* Aggregate initializer data */
    int init_count;         /* Number of elements */
    bool init_is_string_ref; /* True if init_value is a string table ID */
    cg_data_reloc_t *relocs; /* Address constants (mirrors ir.c's global_entry_t) */
    int reloc_count;
    int align;              /* Required start alignment (0/1 = none) */
    bool aggregate;         /* an array, struct or union (CG-mpw-data) */
} gen_global_entry_t;

typedef struct {
    const char *name;
    const char *entry_alias;
    int local_size;
    int param_size;
    cg_ir_node_t *ir_head;
    cg_ir_node_t *ir_tail;
    int node_count;
    cg_volatile_set_t vol;
    bool is_private;        /* PC-private (mirrors ir.c's func_record_t) */
    cg_local_set_t locals;  /* declared automatic objects (CG-acc-2) */
} gen_func_record_t;

/* Hand the native peephole the function's volatile operands (TST-21):
 * its volatile globals by name, and its volatile locals and parameters as
 * the direct-page bytes gen addresses them at (a local at q, a parameter at
 * local_size + 4 + q).  A frame too large for direct page is addressed
 * otherwise, so there every load is kept, as when the front end could not
 * name the object. */
static void set_peephole_volatile(const gen_func_record_t *f) {
    const cg_volatile_set_t *vs = &f->vol;
    if (vs->all ||
        ((vs->nlocals || vs->nparams) && f->local_size + f->param_size + 6 > 255)) {
        cg_peephole_set_volatile(true);
        return;
    }
    int lo[2 * CG_VOLATILE_MAX], hi[2 * CG_VOLATILE_MAX], n = 0;
    for (int k = 0; k < vs->nlocals; k++) {
        lo[n] = vs->local_off[k];
        hi[n++] = vs->local_off[k] + vs->local_size[k];
    }
    for (int k = 0; k < vs->nparams; k++) {
        lo[n] = f->local_size + 4 + vs->param_off[k];
        hi[n] = lo[n] + vs->param_size[k];  /* n++ in the subscript read n - 1 unsequenced */
        n++;
    }
    cg_peephole_set_volatile_operands(vs->globals, vs->nglobals, lo, hi, n);
}

/* Builder access - we need to read the internals for code generation.
 * This struct layout must match ir.c exactly. */
typedef struct {
    cg_config_t config;
    void *strings;      /* string_pool_t - opaque */
    void *nodes;        /* node_pool_t - opaque */
    gen_string_entry_t string_table[CG_MAX_STRINGS];
    int string_count;
    gen_global_entry_t globals[CG_MAX_GLOBALS];
    int global_count;
    const char *externs[CG_MAX_EXTERNS];
    int extern_count;
    gen_func_record_t functions[CG_MAX_FUNCTIONS];
    int func_count;
    int current_func;
    int next_label;
    int total_nodes;
} gen_builder_view_t;

/* Ledger CG-mpw-data: a string literal's label.  `_Sn` by default; `S~n`
 * under the MPW shape, whose literals follow the code in SEG '~arrays':
 * asmiigs scopes a label that starts with `_` to its PROC, so a function's
 * forward reference to `_S0` there was taken as external.  `S~n` is no C
 * name and no local label, and needs no EXPORT. */
static const char *str_prefix = "_S";

/*===========================================================================
 * Code Generation: Function
 *===========================================================================*/

/* Emit a word-sized load/store from/to a local at the given DP offset.
   Picks direct-page addressing (LDA offset) if offset fits in a byte,
   otherwise indirect-indexed through the frame self-pointer at
   DP $0C-$0D (set up in PC_ENT).  Large-frame support per Iteration 3
   of the debug roadmap. */
static void emit_local_load_word(cg_emitter_t *e, int offset) {
    if (offset <= 255) {
        cg_emit_direct(e, "LDA", offset);
    } else {
        char buf[64];
        snprintf(buf, sizeof(buf), "        LDY #$%04X", offset);
        cg_emit_raw(e, buf);
        /* DP-indirect-LONG-indexed so the access resolves in bank 0 (the
         * frame/stack bank) regardless of DBR. */
        snprintf(buf, sizeof(buf), "        LDA [$%02X],Y", CG_DP_FP);
        cg_emit_raw(e, buf);
    }
}

static void emit_local_store_word(cg_emitter_t *e, int offset) {
    if (offset <= 255) {
        cg_emit_direct(e, "STA", offset);
    } else {
        char buf[64];
        snprintf(buf, sizeof(buf), "        LDY #$%04X", offset);
        cg_emit_raw(e, buf);
        /* DP-indirect-LONG-indexed (bank 0) — see emit_local_load_word. */
        snprintf(buf, sizeof(buf), "        STA [$%02X],Y", CG_DP_FP);
        cg_emit_raw(e, buf);
    }
}

/* Push one local word. A direct-page slot is PEI: 2 bytes and 6 cycles,
 * against LDA dp / PHA at 3 bytes and 8 cycles with M=0. Offsets past
 * 255 stay on the indirect-long path. */
static void emit_push_local_word(cg_emitter_t *e, int offset) {
    if (offset <= 255) {
        cg_emit_direct(e, "PEI", offset);
    } else {
        emit_local_load_word(e, offset);
        cg_emit_implied(e, "PHA");
    }
}

/* Byte-width local load/store. A 1-byte scalar (char/bool-as-byte) occupies a
 * single frame slot; a 16-bit LDA/STA would read/clobber the adjacent slot, so
 * we read/write exactly one byte under SEP #$20 and re-widen to 16-bit. The
 * load masks the high byte (which SEP/REP leaves as stale B) to keep the value
 * usable in subsequent 16-bit arithmetic/comparison. Mirrors PC_IND's byte path. */
static void emit_local_load_byte(cg_emitter_t *e, int offset) {
    cg_emit_raw(e, "        SEP #$20");
    if (offset <= 255) {
        cg_emit_direct(e, "LDA", offset);
    } else {
        char buf[64];
        snprintf(buf, sizeof(buf), "        LDY #$%04X", offset);
        cg_emit_raw(e, buf);
        snprintf(buf, sizeof(buf), "        LDA [$%02X],Y", CG_DP_FP);
        cg_emit_raw(e, buf);
    }
    cg_emit_raw(e, "        REP #$20");
    cg_emit_immediate(e, "AND", 0x00FF);
}

static void emit_local_store_byte(cg_emitter_t *e, int offset) {
    cg_emit_raw(e, "        SEP #$20");
    if (offset <= 255) {
        cg_emit_direct(e, "STA", offset);
    } else {
        char buf[64];
        snprintf(buf, sizeof(buf), "        LDY #$%04X", offset);
        cg_emit_raw(e, buf);
        snprintf(buf, sizeof(buf), "        STA [$%02X],Y", CG_DP_FP);
        cg_emit_raw(e, buf);
    }
    cg_emit_raw(e, "        REP #$20");
}

/* Shift the word at 1,S by a constant. ~SHL16, ~LSHR16 and ~ASHR16
 * mask the count with #$000F, so 16 shifts as 0 and the word is
 * already the result. One ASL/LSR is 1 byte and 2 cycles. An
 * arithmetic step is CMP #$8000 / ROR A, the same carry rule as
 * ~ASHR16. The call site was a pushed count plus a JSL. */
static void emit_const_word_shift(cg_emitter_t *e, int count, pcode_t op) {
    count &= 15;
    if (count == 0)
        return;
    cg_emit_stack_rel(e, "LDA", 1);
    for (int i = 0; i < count; i++) {
        if (op == PC_SHL) {
            cg_emit_implied(e, "ASL A");
        } else if (op == PC_SHR) {
            cg_emit_implied(e, "LSR A");
        } else {
            cg_emit_immediate(e, "CMP", 0x8000);
            cg_emit_implied(e, "ROR A");
        }
    }
    cg_emit_stack_rel(e, "STA", 1);
}

/* 16-bit multiply by a one-bit constant is that shift. ~MUL16 and
 * ~UMUL16 both wrap at 16 bits, and ASL A wraps the same way.
 * Returns the shift count, or -1 when the word is not one bit.
 * Count 0 is multiply by 1: the word already on the stack is the
 * product. */
static int word_one_bit_shift(unsigned imm) {
    imm &= 0xFFFFu;
    if (imm == 0 || (imm & (imm - 1u)) != 0)
        return -1;
    int n = 0;
    while (imm > 1u) {
        imm >>= 1;
        n++;
    }
    return n;
}

/* Signed divide by 2^count, toward zero. An arithmetic shift rounds
 * toward -inf: -5 >> 1 is -3, and -5 / 2 is -2. Adding (2^count - 1)
 * when the dividend is negative makes that shift match. Count 0 is
 * divide by 1: the word already on the stack is the quotient. The
 * largest positive power in a signed word is 2^14. */
static void emit_const_word_sdiv(cg_emitter_t *e, int count) {
    count &= 15;
    if (count == 0)
        return;
    int id = cg_lbl_id++;
    cg_emit_stack_rel(e, "LDA", 1);
    cg_emit_branch_lbl(e, "BPL", "SDV", id);
    cg_emit_implied(e, "CLC");
    cg_emit_immediate(e, "ADC", (1 << count) - 1);
    cg_emit_lbl(e, "SDV", id);
    for (int i = 0; i < count; i++) {
        cg_emit_immediate(e, "CMP", 0x8000);
        cg_emit_implied(e, "ROR A");
    }
    cg_emit_stack_rel(e, "STA", 1);
}

/* 32-bit power-of-two shift count, or -1 when imm is not a single bit. */
static int long_one_bit_shift(uint32_t imm) {
    if (imm == 0u || (imm & (imm - 1u)) != 0u)
        return -1;
    int n = 0;
    while (imm > 1u) {
        imm >>= 1;
        n++;
    }
    return n;
}

/* Arithmetic right shift of A by r bits. */
static void emit_sar_a(cg_emitter_t *e, int r) {
    if (r <= 2) {
        for (int i = 0; i < r; i++) {
            cg_emit_immediate(e, "CMP", 0x8000);
            cg_emit_implied(e, "ROR A");
        }
        return;
    }
    int id = cg_lbl_id++;
    cg_emit_immediate(e, "LDY", r);
    cg_emit_lbl(e, "LSAR", id);
    cg_emit_immediate(e, "CMP", 0x8000);
    cg_emit_implied(e, "ROR A");
    cg_emit_implied(e, "DEY");
    cg_emit_branch_lbl(e, "BNE", "LSAR", id);
}

/* Shift the 32-bit value at 1,S (low) and 3,S (high) by constant count & 31. */
static void emit_const_long_shift(cg_emitter_t *e, int count, pcode_t op) {
    int k = count & 31;
    if (k == 0)
        return;

    if (op == PC_SLL) {
        if (k == 16) {
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_stack_rel(e, "STA", 3);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_stack_rel(e, "STA", 1);
            return;
        }
        if (k == 24) {
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_implied(e, "XBA");
            cg_emit_immediate(e, "AND", 0xFF00);
            cg_emit_stack_rel(e, "STA", 3);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_stack_rel(e, "STA", 1);
            return;
        }
        if (k > 24) {
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_implied(e, "XBA");
            cg_emit_immediate(e, "AND", 0xFF00);
            for (int i = 0; i < k - 24; i++) cg_emit_implied(e, "ASL A");
            cg_emit_stack_rel(e, "STA", 3);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_stack_rel(e, "STA", 1);
            return;
        }
        if (k > 16) {
            cg_emit_stack_rel(e, "LDA", 1);
            for (int i = 0; i < k - 16; i++) cg_emit_implied(e, "ASL A");
            cg_emit_stack_rel(e, "STA", 3);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_stack_rel(e, "STA", 1);
            return;
        }
        if (k == 8) {
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_implied(e, "XBA");
            cg_emit_implied(e, "TAY");
            cg_emit_immediate(e, "AND", 0x00FF);
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_stack_rel(e, "LDA", 3);
            cg_emit_implied(e, "XBA");
            cg_emit_immediate(e, "AND", 0xFF00);
            cg_emit_stack_rel(e, "ORA", 1);
            cg_emit_stack_rel(e, "STA", 3);
            cg_emit_implied(e, "TYA");
            cg_emit_immediate(e, "AND", 0xFF00);
            cg_emit_stack_rel(e, "STA", 1);
            return;
        }
        if (k == 1) {
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_implied(e, "ASL A");
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_stack_rel(e, "LDA", 3);
            cg_emit_implied(e, "ROL A");
            cg_emit_stack_rel(e, "STA", 3);
            return;
        }
        {
            int id = cg_lbl_id++;
            cg_emit_immediate(e, "LDX", k);
            cg_emit_lbl(e, "LSH", id);
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_implied(e, "ASL A");
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_stack_rel(e, "LDA", 3);
            cg_emit_implied(e, "ROL A");
            cg_emit_stack_rel(e, "STA", 3);
            cg_emit_implied(e, "DEX");
            cg_emit_branch_lbl(e, "BNE", "LSH", id);
            return;
        }
    }

    if (op == PC_SLR) {
        if (k == 16) {
            cg_emit_stack_rel(e, "LDA", 3);
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_stack_rel(e, "STA", 3);
            return;
        }
        if (k == 24) {
            cg_emit_stack_rel(e, "LDA", 3);
            cg_emit_implied(e, "XBA");
            cg_emit_immediate(e, "AND", 0x00FF);
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_stack_rel(e, "STA", 3);
            return;
        }
        if (k > 24) {
            cg_emit_stack_rel(e, "LDA", 3);
            cg_emit_implied(e, "XBA");
            cg_emit_immediate(e, "AND", 0x00FF);
            for (int i = 0; i < k - 24; i++) cg_emit_implied(e, "LSR A");
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_stack_rel(e, "STA", 3);
            return;
        }
        if (k > 16) {
            cg_emit_stack_rel(e, "LDA", 3);
            for (int i = 0; i < k - 16; i++) cg_emit_implied(e, "LSR A");
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_stack_rel(e, "STA", 3);
            return;
        }
        if (k == 8) {
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_implied(e, "XBA");
            cg_emit_immediate(e, "AND", 0x00FF);
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_stack_rel(e, "LDA", 3);
            cg_emit_implied(e, "XBA");
            cg_emit_implied(e, "TAY");
            cg_emit_immediate(e, "AND", 0x00FF);
            cg_emit_stack_rel(e, "STA", 3);
            cg_emit_implied(e, "TYA");
            cg_emit_immediate(e, "AND", 0xFF00);
            cg_emit_stack_rel(e, "ORA", 1);
            cg_emit_stack_rel(e, "STA", 1);
            return;
        }
        if (k == 1) {
            cg_emit_stack_rel(e, "LDA", 3);
            cg_emit_implied(e, "LSR A");
            cg_emit_stack_rel(e, "STA", 3);
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_implied(e, "ROR A");
            cg_emit_stack_rel(e, "STA", 1);
            return;
        }
        {
            int id = cg_lbl_id++;
            cg_emit_immediate(e, "LDX", k);
            cg_emit_lbl(e, "LSR", id);
            cg_emit_stack_rel(e, "LDA", 3);
            cg_emit_implied(e, "LSR A");
            cg_emit_stack_rel(e, "STA", 3);
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_implied(e, "ROR A");
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_implied(e, "DEX");
            cg_emit_branch_lbl(e, "BNE", "LSR", id);
            return;
        }
    }

    /* PC_SAR */
    if (k == 16) {
        int id = cg_lbl_id++;
        cg_emit_stack_rel(e, "LDA", 3);
        cg_emit_stack_rel(e, "STA", 1);
        cg_emit_immediate(e, "LDX", 0);
        cg_emit_implied(e, "TAY");
        cg_emit_branch_lbl(e, "BPL", "LSAR", id);
        cg_emit_implied(e, "DEX");
        cg_emit_lbl(e, "LSAR", id);
        cg_emit_implied(e, "TXA");
        cg_emit_stack_rel(e, "STA", 3);
        return;
    }
    if (k == 31) {
        int id = cg_lbl_id++;
        cg_emit_stack_rel(e, "LDA", 3);
        cg_emit_immediate(e, "LDX", 0);
        cg_emit_implied(e, "TAY");
        cg_emit_branch_lbl(e, "BPL", "LSAR", id);
        cg_emit_implied(e, "DEX");
        cg_emit_lbl(e, "LSAR", id);
        cg_emit_implied(e, "TXA");
        cg_emit_stack_rel(e, "STA", 1);
        cg_emit_stack_rel(e, "STA", 3);
        return;
    }
    if (k >= 24) {
        int id = cg_lbl_id++;
        cg_emit_stack_rel(e, "LDA", 3);
        cg_emit_implied(e, "XBA");
        cg_emit_immediate(e, "AND", 0x00FF);
        cg_emit_immediate(e, "LDX", 0);
        cg_emit_immediate(e, "BIT", 0x0080);
        cg_emit_branch_lbl(e, "BEQ", "LSAR", id);
        cg_emit_immediate(e, "ORA", 0xFF00);
        cg_emit_implied(e, "DEX");
        cg_emit_lbl(e, "LSAR", id);
        emit_sar_a(e, k - 24);
        cg_emit_stack_rel(e, "STA", 1);
        cg_emit_implied(e, "TXA");
        cg_emit_stack_rel(e, "STA", 3);
        return;
    }
    if (k > 16) {
        int id = cg_lbl_id++;
        cg_emit_stack_rel(e, "LDA", 3);
        emit_sar_a(e, k - 16);
        cg_emit_stack_rel(e, "STA", 1);
        cg_emit_immediate(e, "LDX", 0);
        cg_emit_implied(e, "TAY");
        cg_emit_branch_lbl(e, "BPL", "LSAR", id);
        cg_emit_implied(e, "DEX");
        cg_emit_lbl(e, "LSAR", id);
        cg_emit_implied(e, "TXA");
        cg_emit_stack_rel(e, "STA", 3);
        return;
    }
    if (k == 8) {
        int id = cg_lbl_id++;
        cg_emit_stack_rel(e, "LDA", 1);
        cg_emit_implied(e, "XBA");
        cg_emit_immediate(e, "AND", 0x00FF);
        cg_emit_stack_rel(e, "STA", 1);
        cg_emit_stack_rel(e, "LDA", 3);
        cg_emit_implied(e, "XBA");
        cg_emit_implied(e, "TAY");
        cg_emit_immediate(e, "AND", 0x00FF);
        cg_emit_immediate(e, "BIT", 0x0080);
        cg_emit_branch_lbl(e, "BEQ", "LSAR", id);
        cg_emit_immediate(e, "ORA", 0xFF00);
        cg_emit_lbl(e, "LSAR", id);
        cg_emit_stack_rel(e, "STA", 3);
        cg_emit_implied(e, "TYA");
        cg_emit_immediate(e, "AND", 0xFF00);
        cg_emit_stack_rel(e, "ORA", 1);
        cg_emit_stack_rel(e, "STA", 1);
        return;
    }
    if (k == 1) {
        cg_emit_stack_rel(e, "LDA", 3);
        cg_emit_immediate(e, "CMP", 0x8000);
        cg_emit_implied(e, "ROR A");
        cg_emit_stack_rel(e, "STA", 3);
        cg_emit_stack_rel(e, "LDA", 1);
        cg_emit_implied(e, "ROR A");
        cg_emit_stack_rel(e, "STA", 1);
        return;
    }
    {
        int id = cg_lbl_id++;
        cg_emit_immediate(e, "LDX", k);
        cg_emit_lbl(e, "LSAR", id);
        cg_emit_stack_rel(e, "LDA", 3);
        cg_emit_immediate(e, "CMP", 0x8000);
        cg_emit_implied(e, "ROR A");
        cg_emit_stack_rel(e, "STA", 3);
        cg_emit_stack_rel(e, "LDA", 1);
        cg_emit_implied(e, "ROR A");
        cg_emit_stack_rel(e, "STA", 1);
        cg_emit_implied(e, "DEX");
        cg_emit_branch_lbl(e, "BNE", "LSAR", id);
    }
}

/* Mask the 32-bit value at 1,S (low) and 3,S (high) in place. */
static void emit_const_long_mask(cg_emitter_t *e, uint32_t mask) {
    uint16_t lo = (uint16_t)(mask & 0xFFFFu);
    uint16_t hi = (uint16_t)(mask >> 16);
    if (lo == 0u) {
        cg_emit_immediate(e, "LDA", 0);
        cg_emit_stack_rel(e, "STA", 1);
    } else if (lo != 0xFFFFu) {
        cg_emit_stack_rel(e, "LDA", 1);
        cg_emit_immediate(e, "AND", (int32_t)lo);
        cg_emit_stack_rel(e, "STA", 1);
    }
    if (hi == 0u) {
        cg_emit_immediate(e, "LDA", 0);
        cg_emit_stack_rel(e, "STA", 3);
    } else if (hi != 0xFFFFu) {
        cg_emit_stack_rel(e, "LDA", 3);
        cg_emit_immediate(e, "AND", (int32_t)hi);
        cg_emit_stack_rel(e, "STA", 3);
    }
}

static void emit_cmp_bool(cg_emitter_t *e, pcode_t op, bool is_unsigned,
                          bool runtime_cmp, bool push);
static void emit_cmp_branch(cg_emitter_t *e, pcode_t op, bool is_unsigned,
                            bool when_true, int lab);

/* Finish an inline 32-bit or 64-bit comparison whose flags are live: fuse
 * with a following PC_FJP/PC_TJP when present, otherwise materialize 0/1.
 * When n_only is true, N alone carries signed < / >= (V is undefined). */
static void emit_wide_cmp_finish(cg_emitter_t *e, pcode_t eff_op, bool is_unsigned,
                                 bool n_only, cg_ir_node_t *cmp_node,
                                 cg_ir_node_t **end_node) {
    if (cmp_node->next &&
        (cmp_node->next->opcode == PC_FJP || cmp_node->next->opcode == PC_TJP)) {
        bool when_true = (cmp_node->next->opcode == PC_TJP);
        if (n_only) {
            const char *br = (eff_op == PC_LES)
                ? (when_true ? "BMI" : "BPL")
                : (when_true ? "BPL" : "BMI");
            cg_emit_branch_local(e, br, cmp_node->next->q);
        } else {
            emit_cmp_branch(e, eff_op, is_unsigned, when_true, cmp_node->next->q);
        }
        *end_node = cmp_node->next;
    } else {
        emit_cmp_bool(e, eff_op, is_unsigned, n_only, true);
        *end_node = cmp_node;
    }
}

/* The store that consumes addr as the destination of a direct assignment,
 * or NULL when the address may escape as a pointer. */
static const cg_ir_node_t *stack_direct_assignment(cg_ir_node_t *addr) {
    if (addr->lowered_store) return addr->lowered_store;
    return cg_local_store_of(addr);
}

/* Fuse c_num-style (x % 10); x /= 10; in the stack generator.
 * Caller already pushed x from load_node (PC_LOD or PC_LOP of a 32-bit slot).
 * If the same basic block later computes x = x / c (c == 10 or 3) without any
 * intervening read/write/call/branch/label touching x, emit ~UDIVMOD10_32 (or 3),
 * store the quotient directly into x, push the remainder from Y, and NOP the
 * later x /= c nodes. */
static bool try_fuse_stack_divmod_const(cg_emitter_t *e, cg_ir_node_t *load_node,
                                        uint32_t uval, cg_ir_node_t *ulm_node,
                                        int local_size, cg_ir_node_t *ir_head) {
    if (!load_node || !ulm_node || ulm_node->opcode != PC_ULM) return false;
    if (!cg_const_special32_allowed()) return false;
    if (uval != 10u && uval != 3u && uval != 5u && uval != 60u) return false;
    if (load_node->opcode != PC_LOD && load_node->opcode != PC_LOP) return false;
    if (!cg_type_is_long_sized(load_node->optype)) return false;
    bool is_param = (load_node->opcode == PC_LOP);
    int slot = load_node->q;
    int dp_chk = is_param ? (local_size + 4 + slot) : slot;
    if (dp_chk < 0 || dp_chk + 2 > 255) return false;
    pcode_t addr_op = is_param ? PC_LAP : PC_LLA;
    pcode_t store_op = PC_STR;

    /* Ledger CG-stack-divfuse-alias.  A pointer to the dividend, taken
     * anywhere in the function, can read or replace it between the remainder
     * and the later division.  Decline the fusion unless every overlapping
     * address node is only the destination of a direct assignment to the
     * whole slot, such as a local's initialization or the quotient itself. */
    for (cg_ir_node_t *q = ir_head; q; q = q->next) {
        if (q->opcode == addr_op && q->q > slot - 4 && q->q < slot + 4) {
            if (q->q != slot) return false;
            const cg_ir_node_t *st = stack_direct_assignment(q);
            if (!st || !cg_type_is_long_sized(st->optype)) return false;
        }
    }

    for (cg_ir_node_t *p = ulm_node->next; p; p = p->next) {
        if (p->opcode == DC_LAB || p->opcode == PC_UJP || p->opcode == PC_FJP ||
            p->opcode == PC_TJP || p->opcode == PC_CUP || p->opcode == PC_CUI ||
            p->opcode == PC_TBOX || p->opcode == PC_GSOS || p->opcode == PC_RET ||
            p->opcode == PC_ASM)
            return false;
        /* An assignment whose destination address was pushed before the
         * remainder can still store after it: x = x % 10; x /= 10; */
        if (p->opcode == PC_STO || p->opcode == PC_STR) {
            for (cg_ir_node_t *q = ir_head; q && q != ulm_node; q = q->next) {
                if (q->opcode == addr_op && q->q == slot &&
                    stack_direct_assignment(q) == p)
                    return false;
            }
        }
        if (p->opcode == addr_op && p->q == slot) {
            cg_ir_node_t *n1 = p->next;
            cg_ir_node_t *n2 = n1 ? n1->next : NULL;
            cg_ir_node_t *n3 = n2 ? n2->next : NULL;
            cg_ir_node_t *n4 = n3 ? n3->next : NULL;
            if (n1 && n1->opcode == load_node->opcode && n1->q == slot &&
                cg_type_is_long_sized(n1->optype) &&
                n2 && n2->opcode == PC_LDC && cg_type_is_long_sized(n2->optype) &&
                (uint32_t)n2->operand.long_val == uval &&
                n3 && n3->opcode == PC_UDL &&
                n4 && n4->opcode == PC_STO && cg_type_is_long_sized(n4->optype)) {
                cg_emit_jsl(e, uval == 10u ? "~UDIVMOD10_32" : uval == 3u ? "~UDIVMOD3_32" : uval == 5u ? "~UDIVMOD5_32" : "~UDIVMOD60_32");
                int dp_off = is_param ? (local_size + 4 + slot) : slot;
                cg_emit_implied(e, "PLA");
                cg_emit_direct(e, "STA", dp_off);
                cg_emit_implied(e, "PLA");
                cg_emit_direct(e, "STA", dp_off + 2);
                cg_emit_pea_value(e, 0);
                cg_emit_implied(e, "PHY");
                p->opcode = PC_NOP;
                n1->opcode = PC_NOP;
                n2->opcode = PC_NOP;
                n3->opcode = PC_NOP;
                n4->opcode = PC_NOP;
                return true;
            }
            return false;
        }
        if (p->opcode == load_node->opcode && p->q == slot) {
            cg_ir_node_t *n1 = p->next;
            cg_ir_node_t *n2 = n1 ? n1->next : NULL;
            cg_ir_node_t *n3 = n2 ? n2->next : NULL;
            if (n1 && n1->opcode == PC_LDC && cg_type_is_long_sized(n1->optype) &&
                (uint32_t)n1->operand.long_val == uval &&
                n2 && n2->opcode == PC_UDL &&
                !is_param && n3 && n3->opcode == store_op && n3->q == slot &&
                cg_type_is_long_sized(n3->optype)) {
                cg_emit_jsl(e, uval == 10u ? "~UDIVMOD10_32" : uval == 3u ? "~UDIVMOD3_32" : uval == 5u ? "~UDIVMOD5_32" : "~UDIVMOD60_32");
                int dp_off = is_param ? (local_size + 4 + slot) : slot;
                cg_emit_implied(e, "PLA");
                cg_emit_direct(e, "STA", dp_off);
                cg_emit_implied(e, "PLA");
                cg_emit_direct(e, "STA", dp_off + 2);
                cg_emit_pea_value(e, 0);
                cg_emit_implied(e, "PHY");
                p->opcode = PC_NOP;
                n1->opcode = PC_NOP;
                n2->opcode = PC_NOP;
                n3->opcode = PC_NOP;
                return true;
            }
            return false;
        }
        if (!is_param && p->opcode == store_op && p->q == slot) return false;
    }
    return false;
}

typedef struct {
    int tz;
    int d1, sub1;
    int d2, sub2;
    bool neg;
} stack_mul32_plan_t;

static bool stack_odd_2term(uint32_t odd, int *out_d, int *out_sub) {
    static const int ds[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
    for (int i = 0; i < (int)(sizeof(ds) / sizeof(ds[0])); i++) {
        int d = ds[i];
        uint32_t p = 1u << d;
        if (odd == p + 1u) { *out_d = d; *out_sub = 0; return true; }
        if (odd == p - 1u) { *out_d = d; *out_sub = 1; return true; }
    }
    return false;
}

static bool stack_mul32_plan_pos(uint32_t v, bool allow_2step, stack_mul32_plan_t *p) {
    if (v <= 1u) return false;
    int tz = 0;
    while ((v & 1u) == 0u) { v >>= 1; tz++; }
    if (v == 1u) {
        p->tz = tz; p->d1 = 0; p->sub1 = 0; p->d2 = 0; p->sub2 = 0; p->neg = false;
        return true;
    }
    int d1 = 0, sub1 = 0;
    if (stack_odd_2term(v, &d1, &sub1)) {
        p->tz = tz; p->d1 = d1; p->sub1 = sub1; p->d2 = 0; p->sub2 = 0; p->neg = false;
        return true;
    }
    if (allow_2step) {
        static const struct { uint32_t f; int d; int sub; } fs[] = {
            { 3u, 1, 0 }, { 5u, 2, 0 }, { 7u, 3, 1 }, { 9u, 3, 0 }
        };
        for (int i = 0; i < 4; i++) {
            if (v % fs[i].f == 0u) {
                uint32_t q = v / fs[i].f;
                for (int j = i; j < 4; j++) {
                    if (q == fs[j].f) {
                        p->tz = tz;
                        p->d1 = fs[i].d; p->sub1 = fs[i].sub;
                        p->d2 = fs[j].d; p->sub2 = fs[j].sub;
                        p->neg = false;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

static bool stack_mul32_plan(uint32_t v, stack_mul32_plan_t *p) {
    if (v == 0xFFFFFFFFu) {
        p->tz = 0; p->d1 = 0; p->sub1 = 0; p->d2 = 0; p->sub2 = 0; p->neg = true;
        return true;
    }
    if (stack_mul32_plan_pos(v, true, p)) return true;
    if ((v & 0x80000000u) != 0u) {
        uint32_t mag = 0u - v;
        if (stack_mul32_plan_pos(mag, false, p)) {
            p->neg = true;
            return true;
        }
    }
    return false;
}

static void emit_const_long_mul_step(cg_emitter_t *e, int d, int sub) {
    cg_emit_stack_rel(e, "LDA", 1);
    cg_emit_direct(e, "STA", 4);
    cg_emit_stack_rel(e, "LDA", 3);
    cg_emit_direct(e, "STA", 6);
    emit_const_long_shift(e, d, PC_SLL);
    cg_emit_stack_rel(e, "LDA", 1);
    cg_emit_implied(e, sub ? "SEC" : "CLC");
    cg_emit_direct(e, sub ? "SBC" : "ADC", 4);
    cg_emit_stack_rel(e, "STA", 1);
    cg_emit_stack_rel(e, "LDA", 3);
    cg_emit_direct(e, sub ? "SBC" : "ADC", 6);
    cg_emit_stack_rel(e, "STA", 3);
}



/* Bytes of a compact shift-add multiply plan, excluding operand load.
 * Compared with the call it replaces when -finline-const-mul is size or auto. */
static int stack_word_plan_bytes(const stack_mul32_plan_t *mp, bool neg) {
    int bytes = 2; /* LDA 1,S */
    if (mp->d1 > 0) {
        bytes += 2; /* STA 4 */
        if (mp->d1 == 8) bytes += 4; /* XBA, AND */
        else bytes += mp->d1;
        bytes += 1 + 2; /* CLC/SEC, ADC/SBC 4 */
    }
    if (mp->d2 > 0) {
        bytes += 2;
        bytes += mp->d2;
        bytes += 1 + 2;
    }
    if (mp->tz >= 8) bytes += 4 + (mp->tz - 8);
    else bytes += mp->tz;
    if (neg) bytes += 4;
    bytes += 2; /* STA 1,S */
    return bytes;
}
static int stack_long_shift_bytes(int k) {
    k &= 31;
    if (k == 0) return 0;
    if (k == 1) return 10;
    if (k == 8) return 22;
    if (k == 16) return 11;
    if (k > 16) return 14;
    return 16;
}
static int stack_long_plan_bytes(const stack_mul32_plan_t *mp) {
    int bytes = 0;
    if (mp->d1 > 0) bytes += 21 + stack_long_shift_bytes(mp->d1);
    if (mp->d2 > 0) bytes += 21 + stack_long_shift_bytes(mp->d2);
    if (mp->tz > 0) bytes += stack_long_shift_bytes(mp->tz);
    if (mp->neg) bytes += 20;
    return bytes;
}

static int stack_binary_word_mul_bytes(uint16_t u16) {
    int top = 15, bytes = 6;
    while (top > 0 && ((u16 >> top) & 1u) == 0u) top--;
    for (int b = top - 1; b >= 0; b--) {
        bytes += 1;
        if ((u16 >> b) & 1u) bytes += 3;
    }
    return bytes;
}
static int stack_binary_long_mul_bytes(uint32_t c) {
    int top = 31, bytes = 8;
    while (top > 0 && ((c >> top) & 1u) == 0u) top--;
    for (int b = top - 1; b >= 0; b--) {
        bytes += 10;
        if ((c >> b) & 1u) bytes += 13;
    }
    return bytes;
}
static void emit_const_word_mul_binary(cg_emitter_t *e, uint16_t u16) {
    int top = 15;
    while (top > 0 && ((u16 >> top) & 1u) == 0u) top--;
    cg_emit_stack_rel(e, "LDA", 1);
    cg_emit_direct(e, "STA", 4);
    for (int b = top - 1; b >= 0; b--) {
        cg_emit_implied(e, "ASL A");
        if ((u16 >> b) & 1u) {
            cg_emit_implied(e, "CLC");
            cg_emit_direct(e, "ADC", 4);
        }
    }
    cg_emit_stack_rel(e, "STA", 1);
}

static bool emit_const_word_mul_plan(cg_emitter_t *e, uint16_t u16) {
    if (u16 == 0u) {
        cg_emit_immediate(e, "LDA", 0);
        cg_emit_stack_rel(e, "STA", 1);
        return true;
    }
    if (u16 == 1u) return true;
    int ones = word_one_bit_shift(u16);
    if (ones >= 0) {
        emit_const_word_shift(e, ones, PC_SHL);
        return true;
    }
    bool neg = false;
    uint16_t v = u16;
    if (v == 0xFFFFu) {
        cg_emit_stack_rel(e, "LDA", 1);
        cg_emit_immediate(e, "EOR", 0xFFFF);
        cg_emit_implied(e, "INC A");
        cg_emit_stack_rel(e, "STA", 1);
        return true;
    }
    stack_mul32_plan_t mp;
    if (!stack_mul32_plan_pos((uint32_t)v, true, &mp)) {
        if ((v & 0x8000u) != 0u) {
            uint16_t mag = (uint16_t)(0u - v);
            if (!stack_mul32_plan_pos((uint32_t)mag, false, &mp)) {
                if (!cg_const_inline_allowed(stack_binary_word_mul_bytes(u16), 7)) return false;
                emit_const_word_mul_binary(e, u16);
                return true;
            }
            neg = true;
        } else {
            if (!cg_const_inline_allowed(stack_binary_word_mul_bytes(u16), 7)) return false;
            emit_const_word_mul_binary(e, u16);
            return true;
        }
    }
    if (mp.d1 == 16 || mp.d2 == 16) return false;
    if (!cg_const_inline_allowed(stack_word_plan_bytes(&mp, neg), 7)) return false;
    cg_emit_stack_rel(e, "LDA", 1);
    if (mp.d1 > 0) {
        cg_emit_direct(e, "STA", 4);
        if (mp.d1 == 8) {
            cg_emit_implied(e, "XBA");
            cg_emit_immediate(e, "AND", 0xFF00);
        } else {
            for (int i = 0; i < mp.d1; i++) cg_emit_implied(e, "ASL A");
        }
        cg_emit_implied(e, mp.sub1 ? "SEC" : "CLC");
        cg_emit_direct(e, mp.sub1 ? "SBC" : "ADC", 4);
    }
    if (mp.d2 > 0) {
        cg_emit_direct(e, "STA", 4);
        for (int i = 0; i < mp.d2; i++) cg_emit_implied(e, "ASL A");
        cg_emit_implied(e, mp.sub2 ? "SEC" : "CLC");
        cg_emit_direct(e, mp.sub2 ? "SBC" : "ADC", 4);
    }
    if (mp.tz >= 8) {
        cg_emit_implied(e, "XBA");
        cg_emit_immediate(e, "AND", 0xFF00);
        for (int i = 0; i < mp.tz - 8; i++) cg_emit_implied(e, "ASL A");
    } else {
        for (int i = 0; i < mp.tz; i++) cg_emit_implied(e, "ASL A");
    }
    if (neg) {
        cg_emit_immediate(e, "EOR", 0xFFFF);
        cg_emit_implied(e, "INC A");
    }
    cg_emit_stack_rel(e, "STA", 1);
    return true;
}

static void emit_const_word_alu(cg_emitter_t *e, int imm, pcode_t op);
static bool emit_const_word_udivmod(cg_emitter_t *e, uint16_t u16, pcode_t op) {
    if (u16 == 0u) return false;
    int ones = word_one_bit_shift(u16);
    if (ones >= 0) {
        if (op == PC_UDI) emit_const_word_shift(e, ones, PC_SHR);
        else emit_const_word_alu(e, (int)((u16 - 1u) & 0xFFFFu), PC_BAD);
        return true;
    }
    if (op == PC_UDI) {
        if (u16 == 10u) { cg_emit_jsl(e, "~UDIVMOD10_16"); return true; }
        if (u16 == 100u && cg_const_inline_allowed(8, 7)) { cg_emit_jsl(e, "~UDIVMOD10_16"); cg_emit_jsl(e, "~UDIVMOD10_16"); return true; }
        if (u16 == 1000u && cg_const_inline_allowed(12, 7)) { cg_emit_jsl(e, "~UDIVMOD10_16"); cg_emit_jsl(e, "~UDIVMOD10_16"); cg_emit_jsl(e, "~UDIVMOD10_16"); return true; }
        if (u16 == 3u) { cg_emit_jsl(e, "~UDIVMOD3_16"); return true; }
        if (u16 == 5u) { cg_emit_jsl(e, "~UDIVMOD5_16"); return true; }
        if (u16 == 60u) { cg_emit_jsl(e, "~UDIVMOD60_16"); return true; }
        int tz = 0;
        uint16_t odd = u16;
        while ((odd & 1u) == 0u) { odd >>= 1; tz++; }
        if (tz > 0 && (odd == 5u || odd == 3u)) {
            int sh = (odd == 5u) ? (tz - 1) : tz;
            if (sh > 0 && !cg_const_inline_allowed(12, 7)) return false;
            if (sh > 0) emit_const_word_shift(e, sh, PC_SHR);
            cg_emit_jsl(e, odd == 5u ? "~UDIVMOD10_16" : "~UDIVMOD3_16");
            return true;
        }
    } else {
        if (u16 == 10u) { cg_emit_jsl(e, "~UMOD10_16"); return true; }
        if (u16 == 3u)  { cg_emit_jsl(e, "~UMOD3_16"); return true; }
        if (u16 == 5u)  { cg_emit_jsl(e, "~UMOD5_16"); return true; }
        if (u16 == 60u) { cg_emit_jsl(e, "~UMOD60_16"); return true; }
    }
    {
        const char *hlp = NULL;
        if (op == PC_UDI) {
            if (u16 == 7u) hlp = "~UDIVMOD7_16";
            else if (u16 == 12u) hlp = "~UDIVMOD12_16";
            else if (u16 == 24u) hlp = "~UDIVMOD24_16";
            else if (u16 == 48u) hlp = "~UDIVMOD48_16";
            else if (u16 == 80u) hlp = "~UDIVMOD80_16";
            else if (u16 == 13u) hlp = "~UDIVMOD13_16";
        } else {
            if (u16 == 7u) hlp = "~UMOD7_16";
            else if (u16 == 12u) hlp = "~UMOD12_16";
            else if (u16 == 24u) hlp = "~UMOD24_16";
            else if (u16 == 48u) hlp = "~UMOD48_16";
            else if (u16 == 80u) hlp = "~UMOD80_16";
            else if (u16 == 13u) hlp = "~UMOD13_16";
        }
        if (hlp && (cg_const_special32_allowed() || (u16 != 7u && u16 != 13u))) { cg_emit_jsl(e, hlp); return true; }
    }
    return false;
}

static bool emit_const_word_sdivmod(cg_emitter_t *e, int16_t s16, pcode_t op) {
    if (s16 <= 0) return false;
    if (op == PC_DVI) {
        if (s16 == 10)   { cg_emit_jsl(e, "~SDIVMOD10_16"); return true; }
        if (s16 == 100 && cg_const_inline_allowed(8, 7))  { cg_emit_jsl(e, "~SDIVMOD10_16"); cg_emit_jsl(e, "~SDIVMOD10_16"); return true; }
        if (s16 == 1000 && cg_const_inline_allowed(12, 7)) { cg_emit_jsl(e, "~SDIVMOD10_16"); cg_emit_jsl(e, "~SDIVMOD10_16"); cg_emit_jsl(e, "~SDIVMOD10_16"); return true; }
        if (s16 == 3)    { cg_emit_jsl(e, "~SDIVMOD3_16"); return true; }
        if (s16 == 5)    { cg_emit_jsl(e, "~SDIVMOD5_16"); return true; }
    } else {
        if (s16 == 10)   { cg_emit_jsl(e, "~SMOD10_16"); return true; }
        if (s16 == 3)    { cg_emit_jsl(e, "~SMOD3_16"); return true; }
        if ((s16 & (s16 - 1)) == 0) {
            if (!cg_const_inline_allowed(20, 7)) return false;
            int id = cg_lbl_id++;
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_branch_lbl(e, "BPL", "WSM", id);
            cg_emit_immediate(e, "EOR", 0xFFFF);
            cg_emit_implied(e, "INC A");
            cg_emit_immediate(e, "AND", (int)(s16 - 1));
            cg_emit_immediate(e, "EOR", 0xFFFF);
            cg_emit_implied(e, "INC A");
            cg_emit_branch_lbl(e, "BRA", "WSME", id);
            cg_emit_lbl(e, "WSM", id);
            cg_emit_immediate(e, "AND", (int)(s16 - 1));
            cg_emit_lbl(e, "WSME", id);
            cg_emit_stack_rel(e, "STA", 1);
            return true;
        }
    }
    return false;
}

/* A long operator whose right operand is the constant uval, done in place
 * on the long at 1,S.  False: not one of these. */
static void emit_const_long_mul_binary(cg_emitter_t *e, uint32_t c) {
    int top = 31;
    while (top > 0 && ((c >> top) & 1u) == 0u) top--;
    cg_emit_stack_rel(e, "LDA", 1);
    cg_emit_direct(e, "STA", 4);
    cg_emit_stack_rel(e, "LDA", 3);
    cg_emit_direct(e, "STA", 6);
    for (int b = top - 1; b >= 0; b--) {
        /* ASL/ROL have no stack-relative mode: shift through A. */
        cg_emit_stack_rel(e, "LDA", 1);
        cg_emit_implied(e, "ASL A");
        cg_emit_stack_rel(e, "STA", 1);
        cg_emit_stack_rel(e, "LDA", 3);
        cg_emit_implied(e, "ROL A");
        cg_emit_stack_rel(e, "STA", 3);
        if ((c >> b) & 1u) {
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_implied(e, "CLC");
            cg_emit_direct(e, "ADC", 4);
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_stack_rel(e, "LDA", 3);
            cg_emit_direct(e, "ADC", 6);
            cg_emit_stack_rel(e, "STA", 3);
        }
    }
}

static bool emit_const_long_op(cg_emitter_t *e, uint32_t uval, cg_ir_node_t *use,
                               cg_ir_node_t **end_node) {
    if (!use) return false;
    int lshift = long_one_bit_shift(uval);
    switch (use->opcode) {
    case PC_SLL: case PC_SLR: case PC_SAR:
        if (use->opcode == PC_SLR && use->next && use->next->opcode == PC_BNL &&
            use->next->next && use->next->next->opcode == PC_LDC) {
            /* not reached: mask constant is pushed before BNL */
        }
        if (use->opcode == PC_SLR && use->next && use->next->opcode == PC_CNV &&
            ((cg_type_t)use->next->r == CG_TYPE_BYTE ||
             (cg_type_t)use->next->r == CG_TYPE_UBYTE)) {
            /* (uint8_t)(v >> 8k): select the byte directly. */
            int k = (int)(uval & 31u);
            if (k == 8 || k == 16 || k == 24) {
                if (k == 8) {
                    cg_emit_stack_rel(e, "LDA", 1);
                    cg_emit_implied(e, "XBA");
                    cg_emit_immediate(e, "AND", 0x00FF);
                    cg_emit_stack_rel(e, "STA", 1);
                } else if (k == 16) {
                    cg_emit_stack_rel(e, "LDA", 3);
                    cg_emit_immediate(e, "AND", 0x00FF);
                    cg_emit_stack_rel(e, "STA", 1);
                } else {
                    cg_emit_stack_rel(e, "LDA", 3);
                    cg_emit_implied(e, "XBA");
                    cg_emit_immediate(e, "AND", 0x00FF);
                    cg_emit_stack_rel(e, "STA", 1);
                }
                cg_emit_immediate(e, "LDA", 0);
                cg_emit_stack_rel(e, "STA", 3);
                /* The skipped conversion to byte also narrowed the 32-bit
                 * stack slot to a word (PLA/PLX/PHA).  Drop the high word
                 * here, or later arguments and the return address are
                 * displaced by two bytes. */
                cg_emit_implied(e, "PLA");
                cg_emit_implied(e, "PLX");
                if ((cg_type_t)use->next->r == CG_TYPE_BYTE) {
                    cg_emit_immediate(e, "CMP", 0x0080);
                    { int sx = cg_lbl_id++;
                      cg_emit_bcc_over(e, sx);
                      cg_emit_immediate(e, "ORA", 0xFF00);
                      cg_emit_lbl(e, "SX", sx); }
                }
                cg_emit_implied(e, "PHA");
                *end_node = use->next;
                return true;
            }
        }
        if (use->opcode == PC_SLR) {
            cg_ir_node_t *m = use->next;
            while (m && m->opcode == PC_CNV) m = m->next;
            if (m && m->opcode == PC_LDC) {
                cg_ir_node_t *bn = m->next;
                /* An explicit signed-byte conversion may turn $FF into -1.
                 * Let normal code generation apply such conversions. */
                while (bn && bn->opcode == PC_CNV) {
                    if ((cg_type_t)bn->q == CG_TYPE_BYTE ||
                        (cg_type_t)bn->r == CG_TYPE_BYTE)
                        break;
                    bn = bn->next;
                }
                if (bn && bn->opcode == PC_BNL) {
                /* A wider mask may retain bits in the high word. */
                uint32_t mask = cg_type_is_long_sized(m->optype)
                    ? (uint32_t)m->operand.long_val
                    : (uint32_t)m->operand.word_val & 0xFFFFu;
                int k = (int)(uval & 31u);
                if (mask == 0xFFu && (k == 8 || k == 16 || k == 24)) {
                    if (k == 8) {
                        cg_emit_stack_rel(e, "LDA", 1);
                        cg_emit_implied(e, "XBA");
                        cg_emit_immediate(e, "AND", 0x00FF);
                        cg_emit_stack_rel(e, "STA", 1);
                    } else if (k == 16) {
                        cg_emit_stack_rel(e, "LDA", 3);
                        cg_emit_immediate(e, "AND", 0x00FF);
                        cg_emit_stack_rel(e, "STA", 1);
                    } else {
                        cg_emit_stack_rel(e, "LDA", 3);
                        cg_emit_implied(e, "XBA");
                        cg_emit_immediate(e, "AND", 0x00FF);
                        cg_emit_stack_rel(e, "STA", 1);
                    }
                    cg_emit_immediate(e, "LDA", 0);
                    cg_emit_stack_rel(e, "STA", 3);
                    *end_node = bn;
                    return true;
                }
                if (mask == 0x0Fu && (k % 4) == 0) {
                    if (k >= 16) cg_emit_stack_rel(e, "LDA", 3);
                    else cg_emit_stack_rel(e, "LDA", 1);
                    if ((k & 8) != 0) cg_emit_implied(e, "XBA");
                    int sh = k & 7;
                    if ((k & 8) != 0) sh = k & 7; /* after XBA, high byte is low */
                    /* bit offset within byte is k & 7 */
                    sh = k & 7;
                    for (int i = 0; i < sh; i++) cg_emit_implied(e, "LSR A");
                    cg_emit_immediate(e, "AND", 0x000F);
                    cg_emit_stack_rel(e, "STA", 1);
                    cg_emit_immediate(e, "LDA", 0);
                    cg_emit_stack_rel(e, "STA", 3);
                    *end_node = bn;
                    return true;
                }
                }
            }
        }
        emit_const_long_shift(e, (int)(uval & 31u), use->opcode);
        *end_node = use;
        return true;
    case PC_MPL: case PC_UML: {
        if (uval == 0u) {
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_stack_rel(e, "STA", 3);
            *end_node = use;
            return true;
        }
        if (uval == 1u) {
            *end_node = use;
            return true;
        }
        if (lshift >= 0) {
            /* Function bytes of the inline shift against the 34-byte call,
             * the same comparison for x * 2^k and 2^k * x. */
            int ib;
            if (lshift == 1) ib = 34;
            else if (lshift == 8) ib = 49;
            else if (lshift < 16) ib = 40;
            else if (lshift <= 23) ib = 33 + (lshift - 16);
            else ib = 37 + (lshift - 24);
            if (!cg_const_inline_allowed(ib, 34)) return false;
            emit_const_long_shift(e, lshift, PC_SLL);
            *end_node = use;
            return true;
        }
        stack_mul32_plan_t mp;
        if (!stack_mul32_plan(uval, &mp)) {
            if (!cg_const_inline_allowed(stack_binary_long_mul_bytes(uval), 10)) return false;
            emit_const_long_mul_binary(e, uval);
            *end_node = use;
            return true;
        }
        if (!cg_const_inline_allowed(stack_long_plan_bytes(&mp), 10)) return false;
        if (mp.d1 > 0) emit_const_long_mul_step(e, mp.d1, mp.sub1);
        if (mp.d2 > 0) emit_const_long_mul_step(e, mp.d2, mp.sub2);
        if (mp.tz > 0) emit_const_long_shift(e, mp.tz, PC_SLL);
        if (mp.neg) {
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_immediate(e, "EOR", 0xFFFF);
            cg_emit_implied(e, "CLC");
            cg_emit_immediate(e, "ADC", 1);
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_stack_rel(e, "LDA", 3);
            cg_emit_immediate(e, "EOR", 0xFFFF);
            cg_emit_immediate(e, "ADC", 0);
            cg_emit_stack_rel(e, "STA", 3);
        }
        *end_node = use;
        return true;
    }
    case PC_UDL:
        if (lshift >= 0) {
            emit_const_long_shift(e, lshift, PC_SLR);
            *end_node = use;
            return true;
        }
        if (uval == 10u && cg_const_special32_allowed()) {
            cg_emit_jsl(e, "~UDIVMOD10_32");
            *end_node = use;
            return true;
        }
        if (uval == 100u && cg_const_special32_allowed()) {
            cg_emit_jsl(e, "~UDIVMOD10_32");
            cg_emit_jsl(e, "~UDIVMOD10_32");
            *end_node = use;
            return true;
        }
        if (uval == 1000u && cg_const_special32_allowed() && cg_const_inline_allowed(12, 10)) {
            cg_emit_jsl(e, "~UDIVMOD10_32");
            cg_emit_jsl(e, "~UDIVMOD10_32");
            cg_emit_jsl(e, "~UDIVMOD10_32");
            *end_node = use;
            return true;
        }
        if (uval == 3u && cg_const_special32_allowed())     { cg_emit_jsl(e, "~UDIVMOD3_32"); *end_node = use; return true; }
        if (uval == 5u && cg_const_special32_allowed())     { cg_emit_jsl(e, "~UDIVMOD5_32"); *end_node = use; return true; }
        if (uval == 60u && cg_const_special32_allowed())    { cg_emit_jsl(e, "~UDIVMOD60_32"); *end_node = use; return true; }
        if (uval == 3600u && cg_const_special32_allowed())  { cg_emit_jsl(e, "~UDIVMOD60_32"); cg_emit_jsl(e, "~UDIVMOD60_32"); *end_node = use; return true; }
        if (uval == 86400u && cg_const_special32_allowed() && cg_const_inline_allowed(30, 10)) { cg_emit_jsl(e, "~UDIVMOD60_32"); cg_emit_jsl(e, "~UDIVMOD60_32"); emit_const_long_shift(e, 3, PC_SLR); cg_emit_jsl(e, "~UDIVMOD3_32"); *end_node = use; return true; }
        if (uval != 0u) {
            int tz = 0;
            uint32_t odd = uval;
            while ((odd & 1u) == 0u) { odd >>= 1; tz++; }
            if (tz > 0 && (odd == 5u || odd == 3u) && cg_const_special32_allowed()) {
                int sh = (odd == 5u) ? (tz - 1) : tz;
                if (sh > 0 && !cg_const_inline_allowed(18, 10)) return false;
                if (sh > 0) emit_const_long_shift(e, sh, PC_SLR);
                cg_emit_jsl(e, odd == 5u ? "~UDIVMOD10_32" : "~UDIVMOD3_32");
                *end_node = use;
                return true;
            }
        }
        return false;
    case PC_ULM:
        if (lshift >= 0) {
            emit_const_long_mask(e, uval - 1u);
            *end_node = use;
            return true;
        }
        if (uval == 10u && cg_const_special32_allowed())  { cg_emit_jsl(e, "~UMOD10_32"); *end_node = use; return true; }
        if (uval == 3u && cg_const_special32_allowed())   { cg_emit_jsl(e, "~UMOD3_32"); *end_node = use; return true; }
        if (uval == 5u && cg_const_special32_allowed())   { cg_emit_jsl(e, "~UMOD5_32"); *end_node = use; return true; }
        if (uval == 60u && cg_const_special32_allowed())  { cg_emit_jsl(e, "~UMOD60_32"); *end_node = use; return true; }
        if (uval == 100u && cg_const_special32_allowed()) { cg_emit_jsl(e, "~UMOD100_32"); *end_node = use; return true; }
        return false;
    case PC_DVL: {
        int32_t s32 = (int32_t)uval;
        if (s32 <= 0) return false;
        if (s32 == 10 && cg_const_special32_allowed())   { cg_emit_jsl(e, "~SDIVMOD10_32"); *end_node = use; return true; }
        if (s32 == 100 && cg_const_special32_allowed())  { cg_emit_jsl(e, "~SDIVMOD10_32"); cg_emit_jsl(e, "~SDIVMOD10_32"); *end_node = use; return true; }
        if (s32 == 1000 && cg_const_special32_allowed() && cg_const_inline_allowed(12, 10)) { cg_emit_jsl(e, "~SDIVMOD10_32"); cg_emit_jsl(e, "~SDIVMOD10_32"); cg_emit_jsl(e, "~SDIVMOD10_32"); *end_node = use; return true; }
        if (s32 == 3 && cg_const_special32_allowed())    { cg_emit_jsl(e, "~SDIVMOD3_32"); *end_node = use; return true; }
        if (lshift >= 0 && lshift <= 30 && cg_const_inline_allowed(28, 10)) {
            if (lshift > 0) {
                int id = cg_lbl_id++;
                uint32_t bias = uval - 1u;
                cg_emit_stack_rel(e, "LDA", 3);
                cg_emit_branch_lbl(e, "BPL", "LSD", id);
                cg_emit_stack_rel(e, "LDA", 1);
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", (int)(bias & 0xFFFFu));
                cg_emit_stack_rel(e, "STA", 1);
                cg_emit_stack_rel(e, "LDA", 3);
                cg_emit_immediate(e, "ADC", (int)(bias >> 16));
                cg_emit_stack_rel(e, "STA", 3);
                cg_emit_lbl(e, "LSD", id);
                emit_const_long_shift(e, lshift, PC_SAR);
            }
            *end_node = use;
            return true;
        }
        return false;
    }
    case PC_MDL: {
        int32_t s32 = (int32_t)uval;
        if (s32 <= 0) return false;
        if (s32 == 10 && cg_const_special32_allowed()) { cg_emit_jsl(e, "~SMOD10_32"); *end_node = use; return true; }
        if (s32 == 3 && cg_const_special32_allowed())  { cg_emit_jsl(e, "~SMOD3_32"); *end_node = use; return true; }
        if (lshift >= 0 && lshift <= 30 && cg_const_inline_allowed(36, 10)) {
            int id = cg_lbl_id++;
            uint32_t mask = uval - 1u;
            cg_emit_stack_rel(e, "LDA", 3);
            cg_emit_branch_lbl(e, "BPL", "LSM", id);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_implied(e, "SEC");
            cg_emit_stack_rel(e, "SBC", 1);
            cg_emit_immediate(e, "AND", (int)(mask & 0xFFFFu));
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_stack_rel(e, "SBC", 3);
            cg_emit_immediate(e, "AND", (int)(mask >> 16));
            cg_emit_stack_rel(e, "STA", 3);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_implied(e, "SEC");
            cg_emit_stack_rel(e, "SBC", 1);
            cg_emit_stack_rel(e, "STA", 1);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_stack_rel(e, "SBC", 3);
            cg_emit_stack_rel(e, "STA", 3);
            cg_emit_branch_lbl(e, "BRA", "LSME", id);
            cg_emit_lbl(e, "LSM", id);
            emit_const_long_mask(e, mask);
            cg_emit_lbl(e, "LSME", id);
            *end_node = use;
            return true;
        }
        return false;
    }
    case PC_EQU: case PC_NEQ:
    case PC_LES: case PC_GEQ:
    case PC_GRT: case PC_LEQ: {
        if (!cg_type_is_long_sized(use->optype)) return false;
        uint16_t lo = (uint16_t)(uval & 0xFFFFu);
        uint16_t hi = (uint16_t)(uval >> 16);
        bool is_unsigned = cg_type_is_unsigned(use->optype);
        if (use->opcode == PC_EQU || use->opcode == PC_NEQ) {
            cg_emit_implied(e, "PLA");
            if (lo) cg_emit_immediate(e, "EOR", (int32_t)lo);
            cg_emit_direct(e, "STA", 4);
            cg_emit_implied(e, "PLA");
            if (hi) cg_emit_immediate(e, "EOR", (int32_t)hi);
            cg_emit_direct(e, "ORA", 4);
            emit_wide_cmp_finish(e, use->opcode, is_unsigned, false, use, end_node);
        } else if (use->opcode == PC_LES || use->opcode == PC_GEQ) {
            if (uval == 0u && !is_unsigned) {
                cg_emit_implied(e, "PLA");
                cg_emit_implied(e, "PLA");
                emit_wide_cmp_finish(e, use->opcode, false, true, use, end_node);
            } else {
                cg_emit_implied(e, "PLA");
                cg_emit_implied(e, "SEC");
                cg_emit_immediate(e, "SBC", (int32_t)lo);
                cg_emit_implied(e, "PLA");
                cg_emit_immediate(e, "SBC", (int32_t)hi);
                emit_wide_cmp_finish(e, use->opcode, is_unsigned, false, use, end_node);
            }
        } else {
            pcode_t eff_op = (use->opcode == PC_GRT) ? PC_LES : PC_GEQ;
            cg_emit_implied(e, "PLA");
            cg_emit_direct(e, "STA", 4);
            cg_emit_implied(e, "PLA");
            cg_emit_direct(e, "STA", 6);
            cg_emit_immediate(e, "LDA", (int32_t)lo);
            cg_emit_implied(e, "SEC");
            cg_emit_direct(e, "SBC", 4);
            cg_emit_immediate(e, "LDA", (int32_t)hi);
            cg_emit_direct(e, "SBC", 6);
            emit_wide_cmp_finish(e, eff_op, is_unsigned, false, use, end_node);
        }
        return true;
    }
    default:
        return false;
    }
}

/* Wave 4d: arbitrary 64-bit constant shift (0..63) in place at 1,S..7,S.
 * Decomposes k = 8*B + b (byte shift via stack-relative word moves + XBA,
 * then 0..7 single-bit shifts over only the live words). */
static void emit_const_quad_shift(cg_emitter_t *e, int k, pcode_t op) {
    k &= 63;
    if (k == 0) return;
    int B = k >> 3;   /* 0..7 bytes */
    int b = k & 7;    /* 0..7 bits */

    if (op == PC_SLQ) {
        if (B > 0) {
            if ((B & 1) == 0) {
                /* Even byte shift (16, 32, 48) */
                int w = B >> 1;
                for (int dst = 3; dst >= w; dst--) {
                    cg_emit_stack_rel(e, "LDA", 1 + (dst - w) * 2);
                    cg_emit_stack_rel(e, "STA", 1 + dst * 2);
                }
                cg_emit_immediate(e, "LDA", 0);
                for (int dst = w - 1; dst >= 0; dst--)
                    cg_emit_stack_rel(e, "STA", 1 + dst * 2);
            } else {
                /* Odd byte shift (8, 24, 40, 56): descending word copies at odd offsets */
                int low_w = B >> 1; /* lowest word that receives byte 0 in its high byte */
                for (int dst = 3; dst > low_w; dst--) {
                    int src_byte = dst * 2 - B;
                    cg_emit_stack_rel(e, "LDA", 1 + src_byte);
                    cg_emit_stack_rel(e, "STA", 1 + dst * 2);
                }
                cg_emit_stack_rel(e, "LDA", 1);
                cg_emit_implied(e, "XBA");
                cg_emit_immediate(e, "AND", 0xFF00);
                cg_emit_stack_rel(e, "STA", 1 + low_w * 2);
                if (low_w > 0) {
                    cg_emit_immediate(e, "LDA", 0);
                    for (int dst = low_w - 1; dst >= 0; dst--)
                        cg_emit_stack_rel(e, "STA", 1 + dst * 2);
                }
            }
        }
        if (b > 0) {
            int first_w = B >> 1;
            int id = 0;
            if (b > 1) {
                id = cg_lbl_id++;
                cg_emit_immediate(e, "LDX", b);
                cg_emit_lbl(e, "QSL", id);
            }
            cg_emit_stack_rel(e, "LDA", 1 + first_w * 2);
            cg_emit_implied(e, "ASL A");
            cg_emit_stack_rel(e, "STA", 1 + first_w * 2);
            for (int w = first_w + 1; w <= 3; w++) {
                cg_emit_stack_rel(e, "LDA", 1 + w * 2);
                cg_emit_implied(e, "ROL A");
                cg_emit_stack_rel(e, "STA", 1 + w * 2);
            }
            if (b > 1) {
                cg_emit_implied(e, "DEX");
                cg_emit_branch_lbl(e, "BNE", "QSL", id);
            }
        }
        return;
    }

    /* Right shifts: PC_SRQ (logical) and PC_SAQ (arithmetic). */
    bool is_arith = (op == PC_SAQ);
    if (B > 0) {
        if ((B & 1) == 0) {
            int w = B >> 1;
            for (int dst = 0; dst <= 3 - w; dst++) {
                cg_emit_stack_rel(e, "LDA", 1 + (dst + w) * 2);
                cg_emit_stack_rel(e, "STA", 1 + dst * 2);
            }
            if (!is_arith) {
                cg_emit_immediate(e, "LDA", 0);
            } else {
                int id = cg_lbl_id++;
                cg_emit_immediate(e, "LDX", 0);
                cg_emit_stack_rel(e, "LDA", 7);
                cg_emit_branch_lbl(e, "BPL", "QSAS", id);
                cg_emit_implied(e, "DEX");
                cg_emit_lbl(e, "QSAS", id);
                cg_emit_implied(e, "TXA");
            }
            for (int dst = 4 - w; dst <= 3; dst++)
                cg_emit_stack_rel(e, "STA", 1 + dst * 2);
        } else {
            /* Odd byte right shift (8, 24, 40, 56): ascending word copies, then high byte */
            int hi_w = (7 - B) >> 1; /* word that receives byte 7 in its low byte */
            for (int dst = 0; dst < hi_w; dst++) {
                cg_emit_stack_rel(e, "LDA", 1 + B + dst * 2);
                cg_emit_stack_rel(e, "STA", 1 + dst * 2);
            }
            if (!is_arith) {
                cg_emit_stack_rel(e, "LDA", 7);
                cg_emit_implied(e, "XBA");
                cg_emit_immediate(e, "AND", 0x00FF);
                cg_emit_stack_rel(e, "STA", 1 + hi_w * 2);
                if (hi_w < 3) {
                    cg_emit_immediate(e, "LDA", 0);
                    for (int dst = hi_w + 1; dst <= 3; dst++)
                        cg_emit_stack_rel(e, "STA", 1 + dst * 2);
                }
            } else {
                int id = cg_lbl_id++;
                cg_emit_immediate(e, "LDX", 0);
                cg_emit_stack_rel(e, "LDA", 7);
                cg_emit_branch_lbl(e, "BPL", "QSAP", id);
                cg_emit_implied(e, "DEX");
                cg_emit_implied(e, "XBA");
                cg_emit_immediate(e, "ORA", 0xFF00);
                cg_emit_branch_lbl(e, "BRA", "QSAD", id);
                cg_emit_lbl(e, "QSAP", id);
                cg_emit_implied(e, "XBA");
                cg_emit_immediate(e, "AND", 0x00FF);
                cg_emit_lbl(e, "QSAD", id);
                cg_emit_stack_rel(e, "STA", 1 + hi_w * 2);
                if (hi_w < 3) {
                    cg_emit_implied(e, "TXA");
                    for (int dst = hi_w + 1; dst <= 3; dst++)
                        cg_emit_stack_rel(e, "STA", 1 + dst * 2);
                }
            }
        }
    }
    if (b > 0) {
        int top_w = (7 - B) >> 1;
        int id = 0;
        if (b > 1) {
            id = cg_lbl_id++;
            cg_emit_immediate(e, "LDX", b);
            cg_emit_lbl(e, "QSR", id);
        }
        cg_emit_stack_rel(e, "LDA", 1 + top_w * 2);
        if (is_arith) {
            cg_emit_immediate(e, "CMP", 0x8000);
            cg_emit_implied(e, "ROR A");
        } else {
            cg_emit_implied(e, "LSR A");
        }
        cg_emit_stack_rel(e, "STA", 1 + top_w * 2);
        for (int w = top_w - 1; w >= 0; w--) {
            cg_emit_stack_rel(e, "LDA", 1 + w * 2);
            cg_emit_implied(e, "ROR A");
            cg_emit_stack_rel(e, "STA", 1 + w * 2);
        }
        if (b > 1) {
            cg_emit_implied(e, "DEX");
            cg_emit_branch_lbl(e, "BNE", "QSR", id);
        }
    }
}

/* Inline 64-bit constant bitwise op (AND/OR/XOR) in place at 1,S..7,S. */
static void emit_const_quad_bitwise(cg_emitter_t *e, uint64_t uval, pcode_t op) {
    uint16_t w[4] = {
        (uint16_t)(uval & 0xFFFFu),
        (uint16_t)((uval >> 16) & 0xFFFFu),
        (uint16_t)((uval >> 32) & 0xFFFFu),
        (uint16_t)((uval >> 48) & 0xFFFFu),
    };
    bool has_zero = false, has_ones = false;
    for (int i = 0; i < 4; i++) {
        if (op == PC_BNQ) {
            if (w[i] == 0xFFFFu) continue;
            if (w[i] == 0u) { has_zero = true; continue; }
            cg_emit_stack_rel(e, "LDA", 1 + i * 2);
            cg_emit_immediate(e, "AND", (int32_t)w[i]);
            cg_emit_stack_rel(e, "STA", 1 + i * 2);
        } else if (op == PC_BOQ) {
            if (w[i] == 0u) continue;
            if (w[i] == 0xFFFFu) { has_ones = true; continue; }
            cg_emit_stack_rel(e, "LDA", 1 + i * 2);
            cg_emit_immediate(e, "ORA", (int32_t)w[i]);
            cg_emit_stack_rel(e, "STA", 1 + i * 2);
        } else {
            if (w[i] == 0u) continue;
            cg_emit_stack_rel(e, "LDA", 1 + i * 2);
            cg_emit_immediate(e, "EOR", (int32_t)w[i]);
            cg_emit_stack_rel(e, "STA", 1 + i * 2);
        }
    }
    if (has_zero) {
        cg_emit_immediate(e, "LDA", 0);
        for (int i = 0; i < 4; i++)
            if (w[i] == 0u) cg_emit_stack_rel(e, "STA", 1 + i * 2);
    }
    if (has_ones) {
        cg_emit_immediate(e, "LDA", 0xFFFF);
        for (int i = 0; i < 4; i++)
            if (w[i] == 0xFFFFu) cg_emit_stack_rel(e, "STA", 1 + i * 2);
    }
}

/* Wave 4d: 64-bit constant shift (0..63), bitwise, small add/sub,
 * unsigned div/mod by power-of-2 or 10/100, and compare-to-zero. */
static bool emit_const_quad_op(cg_emitter_t *e, uint64_t uval, cg_ir_node_t *use,
                               cg_ir_node_t **end_node) {
    if (!use) return false;
    switch (use->opcode) {
    case PC_SLQ:
    case PC_SRQ:
    case PC_SAQ:
        emit_const_quad_shift(e, (int)(uval & 63ULL), use->opcode);
        *end_node = use;
        return true;
    case PC_BNQ:
    case PC_BOQ:
    case PC_BXQ:
        emit_const_quad_bitwise(e, uval, use->opcode);
        *end_node = use;
        return true;
    case PC_ADQ:
    case PC_SBQ: {
        if (uval == 0ULL) { *end_node = use; return true; }
        if ((uval >> 16) != 0ULL) return false;
        int id = cg_lbl_id++;
        bool is_add = (use->opcode == PC_ADQ);
        cg_emit_stack_rel(e, "LDA", 1);
        cg_emit_implied(e, is_add ? "CLC" : "SEC");
        cg_emit_immediate(e, is_add ? "ADC" : "SBC", (int32_t)(uval & 0xFFFFu));
        cg_emit_stack_rel(e, "STA", 1);
        cg_emit_branch_lbl(e, is_add ? "BCC" : "BCS", "QAD", id);
        for (int w = 1; w <= 3; w++) {
            cg_emit_stack_rel(e, "LDA", 1 + w * 2);
            cg_emit_immediate(e, is_add ? "ADC" : "SBC", 0);
            cg_emit_stack_rel(e, "STA", 1 + w * 2);
            if (w < 3) cg_emit_branch_lbl(e, is_add ? "BCC" : "BCS", "QAD", id);
        }
        cg_emit_lbl(e, "QAD", id);
        *end_node = use;
        return true;
    }
    case PC_UDQ: {
        if (uval == 0ULL) return false;
        if ((uval & (uval - 1ULL)) == 0ULL) {
            int sh = 0;
            uint64_t t = uval;
            while (t > 1ULL) { t >>= 1; sh++; }
            emit_const_quad_shift(e, sh, PC_SRQ);
            *end_node = use;
            return true;
        }
        if (uval == 10ULL) {
            cg_emit_jsl(e, "~UDIVMOD10_64");
            *end_node = use;
            return true;
        }
        if (uval == 100ULL) {
            cg_emit_jsl(e, "~UDIVMOD10_64");
            cg_emit_jsl(e, "~UDIVMOD10_64");
            *end_node = use;
            return true;
        }
        return false;
    }
    case PC_UQM: {
        if (uval == 0ULL) return false;
        if ((uval & (uval - 1ULL)) == 0ULL) {
            emit_const_quad_bitwise(e, uval - 1ULL, PC_BNQ);
            *end_node = use;
            return true;
        }
        if (uval == 10ULL) {
            cg_emit_jsl(e, "~UMOD10_64");
            *end_node = use;
            return true;
        }
        return false;
    }
    case PC_EQU: case PC_NEQ:
        if (uval != 0ULL || !cg_type_is_quad_sized(use->optype)) return false;
        cg_emit_implied(e, "PLA");
        cg_emit_direct(e, "STA", 4);
        cg_emit_implied(e, "PLA");
        cg_emit_direct(e, "ORA", 4);
        cg_emit_direct(e, "STA", 4);
        cg_emit_implied(e, "PLA");
        cg_emit_direct(e, "ORA", 4);
        cg_emit_direct(e, "STA", 4);
        cg_emit_implied(e, "PLA");
        cg_emit_direct(e, "ORA", 4);
        emit_wide_cmp_finish(e, use->opcode, cg_type_is_unsigned(use->optype), false, use, end_node);
        return true;
    case PC_LES: case PC_GEQ:
        if (uval != 0ULL || !cg_type_is_quad_sized(use->optype)) return false;
        cg_emit_implied(e, "PLA");
        cg_emit_implied(e, "PLA");
        cg_emit_implied(e, "PLA");
        cg_emit_implied(e, "PLA");
        if (cg_type_is_unsigned(use->optype)) {
            /* unsigned x < 0 is always 0; unsigned x >= 0 is always 1. */
            cg_emit_immediate(e, "LDA", use->opcode == PC_GEQ ? 1 : 0);
            cg_emit_implied(e, "PHA");
            *end_node = use;
            return true;
        }
        emit_wide_cmp_finish(e, use->opcode, false, true, use, end_node);
        return true;
    case PC_GRT: case PC_LEQ: {
        if (uval != 0ULL || !cg_type_is_quad_sized(use->optype)) return false;
        bool is_u = cg_type_is_unsigned(use->optype);
        cg_emit_implied(e, "PLA");
        cg_emit_direct(e, "STA", 4);
        cg_emit_implied(e, "PLA");
        cg_emit_direct(e, "ORA", 4);
        cg_emit_direct(e, "STA", 4);
        cg_emit_implied(e, "PLA");
        cg_emit_direct(e, "ORA", 4);
        cg_emit_direct(e, "STA", 4);
        cg_emit_implied(e, "PLA");
        if (is_u) {
            cg_emit_direct(e, "ORA", 4);
            emit_wide_cmp_finish(e, use->opcode == PC_GRT ? PC_NEQ : PC_EQU, true, false, use, end_node);
        } else {
            int id = cg_lbl_id++;
            cg_emit_branch_lbl(e, "BPL", "QZP", id);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_branch_lbl(e, "BRA", "QZF", id);
            cg_emit_lbl(e, "QZP", id);
            cg_emit_direct(e, "ORA", 4);
            cg_emit_lbl(e, "QZF", id);
            emit_wide_cmp_finish(e, use->opcode == PC_GRT ? PC_NEQ : PC_EQU, false, false, use, end_node);
        }
        return true;
    }
    default:
        return false;
    }
}

/* The word under a constant is at 1,S. Add, subtract, and the
 * bitwise ops take the constant as an immediate, so it is never
 * pushed. Subtract keeps the left word in A: SBC is not
 * commutative. Eight bytes for add and subtract (LDA 1,S, the
 * carry op, a 3-byte immediate, STA 1,S). The bitwise ops are
 * seven. A pushed constant plus a pop was two bytes more, and
 * subtract was three more because that constant stayed on the stack. */
static void emit_const_word_alu(cg_emitter_t *e, int imm, pcode_t op) {
    cg_emit_stack_rel(e, "LDA", 1);
    if (op == PC_ADI) {
        cg_emit_implied(e, "CLC");
        cg_emit_immediate(e, "ADC", imm);
    } else if (op == PC_SBI) {
        cg_emit_implied(e, "SEC");
        cg_emit_immediate(e, "SBC", imm);
    } else if (op == PC_BAD) {
        cg_emit_immediate(e, "AND", imm);
    } else if (op == PC_BIO) {
        cg_emit_immediate(e, "ORA", imm);
    } else {
        cg_emit_immediate(e, "EOR", imm);
    }
    cg_emit_stack_rel(e, "STA", 1);
}

/* Negate or complement of a word constant is the wrapped bits.
 * 0x8000 stays 0x8000, the same result as EOR #$FFFF / INA.
 * A run of those ops is still one constant. */
static unsigned fold_word_unary(unsigned imm, pcode_t op) {
    imm &= 0xFFFFu;
    if (op == PC_BNT)
        return imm ^ 0xFFFFu;
    return (0u - imm) & 0xFFFFu;
}

/* Fold negate, complement, and logical NOT the same way the word
 * constant arm does, so a store sees the value that will be written.
 * *last_unary is the last folded node, which the emitter loop must
 * step from; the list has no back pointer. */
static unsigned fold_word_const_run(unsigned imm, cg_ir_node_t **use,
                                     cg_ir_node_t **last_unary) {
    if (last_unary)
        *last_unary = NULL;
    while (*use && ((*use)->opcode == PC_NGI ||
                    (*use)->opcode == PC_BNT ||
                    (*use)->opcode == PC_NOT)) {
        if ((*use)->opcode == PC_NOT)
            imm = imm ? 0u : 1u;
        else
            imm = fold_word_unary(imm, (*use)->opcode);
        if (last_unary)
            *last_unary = *use;
        *use = (*use)->next;
    }
    return imm;
}

/* LLA/LAO followed by a word constant and a two-byte indirect store.
 * The address node is the destination, so the constant is never
 * pushed and the pointer is never built. A byte store stays
 * indirect: STA of a full word would clobber the next slot. */
static cg_ir_node_t *const_word_indirect_store(cg_ir_node_t *next,
                                                unsigned *imm_out) {
    if (!next || next->opcode != PC_LDC || !cg_type_is_word_sized(next->optype))
        return NULL;
    unsigned imm = (unsigned)next->operand.word_val & 0xFFFFu;
    cg_ir_node_t *use = next->next;
    imm = fold_word_const_run(imm, &use, NULL);
    if (!use || use->opcode != PC_STO || cg_type_size(use->optype) != 2)
        return NULL;
    *imm_out = imm;
    return use;
}

static void emit_named_word_store(cg_emitter_t *e, unsigned imm,
                                   int far, const char *name) {
    cg_emit_immediate(e, "LDA", (int)imm);
    if (far)
        cg_emit_absolute_far(e, "STA", name);
    else
        cg_emit_absolute(e, "STA", name);
}

/* Address, load of that same cell, +1 or -1, store through the
 * address. The cell is INC or DEC. A 16-bit INC of a byte would
 * carry into the next local, so a byte narrows M for the one
 * instruction. INC has no long form and no direct-page offset
 * past 255, and a step other than one is not INC. Returns the
 * store node when the sequence matches. */
static cg_ir_node_t *direct_cell_rmw(const cg_ir_node_t *addr, int local_size,
                                     int *offset_out, const char **name_out,
                                     const char **op_out, int *width_out) {
    const cg_ir_node_t *lod = addr->next;
    const cg_ir_node_t *opn = lod ? lod->next : NULL;
    const cg_ir_node_t *sto = opn ? opn->next : NULL;
    if (!lod || !opn || !sto || sto->opcode != PC_STO)
        return NULL;
    if ((opn->opcode != PC_INC && opn->opcode != PC_DEC) || opn->q != 1)
        return NULL;
    int width = cg_type_size(lod->optype);
    if ((width != 1 && width != 2) ||
        cg_type_size(opn->optype) != width ||
        cg_type_size(sto->optype) != width)
        return NULL;

    if (addr->opcode == PC_LLA) {
        if (lod->opcode != PC_LOD || lod->q != addr->q)
            return NULL;
        if (addr->q < 0 || addr->q > 255)
            return NULL;
        *offset_out = addr->q;
        *name_out = NULL;
    } else if (addr->opcode == PC_LAP) {
        if (lod->opcode != PC_LOP || lod->q != addr->q)
            return NULL;
        int off = local_size + 4 + addr->q;
        if (off < 0 || off > 255)
            return NULL;
        *offset_out = off;
        *name_out = NULL;
    } else if (addr->opcode == PC_LAO) {
        if (addr->s || !addr->str)
            return NULL;
        if (lod->opcode != PC_LDO || lod->s || !lod->str)
            return NULL;
        if (strcmp(lod->str, addr->str) != 0)
            return NULL;
        *offset_out = 0;
        *name_out = addr->str;
    } else {
        return NULL;
    }
    *op_out = (opn->opcode == PC_INC) ? "INC" : "DEC";
    *width_out = width;
    return (cg_ir_node_t *)sto;
}

static void emit_direct_rmw(cg_emitter_t *e, const char *op, int offset,
                            const char *name, int width) {
    if (width == 1)
        cg_emit_raw(e, "        SEP #$20");
    if (name)
        cg_emit_absolute(e, op, name);
    else
        cg_emit_direct(e, op, offset);
    if (width == 1)
        cg_emit_raw(e, "        REP #$20");
}

/* The same cell, then a word constant, then add, subtract, or a
 * bitwise op, then the store. The constant is the immediate.
 * Adding or subtracting one is INC or DEC, including adding
 * $FFFF and subtracting $FFFF. A direct-page offset past 255
 * has no INC, so that one uses the indexed add. A byte, a long,
 * and a far address stay the address sequence. */
static cg_ir_node_t *direct_cell_alu(const cg_ir_node_t *addr, int local_size,
                                     int *offset_out, const char **name_out,
                                     unsigned *imm_out, pcode_t *op_out) {
    const cg_ir_node_t *lod = addr->next;
    const cg_ir_node_t *ldc = lod ? lod->next : NULL;
    if (!lod || !ldc || ldc->opcode != PC_LDC ||
        !cg_type_is_word_sized(ldc->optype))
        return NULL;
    if (cg_type_size(lod->optype) != 2)
        return NULL;
    unsigned imm = (unsigned)ldc->operand.word_val & 0xFFFFu;
    cg_ir_node_t *use = (cg_ir_node_t *)ldc->next;
    imm = fold_word_const_run(imm, &use, NULL);
    if (!use)
        return NULL;
    pcode_t op = use->opcode;
    if (op != PC_ADI && op != PC_SBI && op != PC_BAD &&
        op != PC_BIO && op != PC_BXR)
        return NULL;
    if (cg_type_size(use->optype) != 2)
        return NULL;
    cg_ir_node_t *sto = use->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;

    if (addr->opcode == PC_LLA) {
        if (lod->opcode != PC_LOD || lod->q != addr->q)
            return NULL;
        if (addr->q < 0)
            return NULL;
        *offset_out = addr->q;
        *name_out = NULL;
    } else if (addr->opcode == PC_LAP) {
        if (lod->opcode != PC_LOP || lod->q != addr->q)
            return NULL;
        int off = local_size + 4 + addr->q;
        if (off < 0)
            return NULL;
        *offset_out = off;
        *name_out = NULL;
    } else if (addr->opcode == PC_LAO) {
        if (addr->s || !addr->str)
            return NULL;
        if (lod->opcode != PC_LDO || lod->s || !lod->str)
            return NULL;
        if (strcmp(lod->str, addr->str) != 0)
            return NULL;
        *offset_out = 0;
        *name_out = addr->str;
    } else {
        return NULL;
    }
    *imm_out = imm;
    *op_out = op;
    return sto;
}

static void emit_cell_const(cg_emitter_t *e, const char *name, int offset,
                            unsigned imm, pcode_t op) {
    bool inc = (op == PC_ADI && imm == 1u) || (op == PC_SBI && imm == 0xFFFFu);
    bool dec = (op == PC_SBI && imm == 1u) || (op == PC_ADI && imm == 0xFFFFu);
    bool mem = name != NULL || offset <= 255;
    if ((inc || dec) && mem) {
        const char *mnem = inc ? "INC" : "DEC";
        if (name)
            cg_emit_absolute(e, mnem, name);
        else
            cg_emit_direct(e, mnem, offset);
        return;
    }
    if (name)
        cg_emit_absolute(e, "LDA", name);
    else
        emit_local_load_word(e, offset);
    if (op == PC_ADI) {
        cg_emit_implied(e, "CLC");
        cg_emit_immediate(e, "ADC", (int)imm);
    } else if (op == PC_SBI) {
        cg_emit_implied(e, "SEC");
        cg_emit_immediate(e, "SBC", (int)imm);
    } else if (op == PC_BAD) {
        cg_emit_immediate(e, "AND", (int)imm);
    } else if (op == PC_BIO) {
        cg_emit_immediate(e, "ORA", (int)imm);
    } else {
        cg_emit_immediate(e, "EOR", (int)imm);
    }
    if (name)
        cg_emit_absolute(e, "STA", name);
    else
        emit_local_store_word(e, offset);
}

static int direct_word_cell(const cg_ir_node_t *n, int local_size, int is_addr,
                            int *offset_out, const char **name_out, int *far_out);
static void emit_cell_word(cg_emitter_t *e, const char *mnem, const char *name,
                           int offset, int far);

/* A direct word, a word constant, a word shift, and a store to a
 * direct cell. The count is the low four bits, matching ~SHL16.
 * The source and the destination may differ: LDA the source,
 * shift A, STA the destination. One logical shift of the same
 * near cell is ASL or LSR of that cell, one read and one write.
 * A longer count, a different cell, a far cell, and every
 * arithmetic shift use A and store once. Repeating ASL on the
 * cell would write it once per bit, and ASL of the source would
 * change a cell the shift does not own. A far cell has no memory
 * shift. A word-to-word convert of the count changes no bits.
 * A byte, a long, a variable count, and a constant on the left
 * stay the address sequence. */
static cg_ir_node_t *direct_cell_shift(const cg_ir_node_t *addr, int local_size,
                                       int *dst_off, const char **dst_name, int *dst_far,
                                       int *src_off, const char **src_name, int *src_far,
                                       unsigned *imm_out, pcode_t *op_out) {
    const cg_ir_node_t *lod = addr->next;
    const cg_ir_node_t *ldc = lod ? lod->next : NULL;
    if (!lod || !ldc || ldc->opcode != PC_LDC ||
        !cg_type_is_word_sized(ldc->optype))
        return NULL;
    unsigned imm = (unsigned)ldc->operand.word_val & 0xFFFFu;
    cg_ir_node_t *use = (cg_ir_node_t *)ldc->next;
    imm = fold_word_const_run(imm, &use, NULL);
    while (use && use->opcode == PC_CNV &&
           cg_type_size((cg_type_t)use->q) == 2 &&
           cg_type_size((cg_type_t)use->r) == 2)
        use = use->next;
    if (!use)
        return NULL;
    pcode_t op = use->opcode;
    if (op != PC_SHL && op != PC_SHR && op != PC_ASR)
        return NULL;
    if (cg_type_size(use->optype) != 2)
        return NULL;
    cg_ir_node_t *sto = use->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    if (!direct_word_cell(addr, local_size, 1, dst_off, dst_name, dst_far))
        return NULL;
    if (!direct_word_cell(lod, local_size, 0, src_off, src_name, src_far))
        return NULL;
    *imm_out = imm;
    *op_out = op;
    return sto;
}

static int cell_same(const char *a_name, int a_off, int a_far,
                      const char *b_name, int b_off, int b_far) {
    if (a_far != b_far)
        return 0;
    if (a_name || b_name)
        return a_name && b_name && strcmp(a_name, b_name) == 0;
    return a_off == b_off;
}

/* ASL and LSR absolute are not long. A far name, and a frame
 * slot past 255, have no one-instruction memory shift. */
static int cell_mem_shift(const char *name, int offset, int far) {
    if (far)
        return 0;
    return name != NULL || offset <= 255;
}

static void emit_cell_shift(cg_emitter_t *e, pcode_t op, unsigned imm,
                           const char *dst_name, int dst_off, int dst_far,
                           const char *src_name, int src_off, int src_far) {
    int count = (int)(imm & 15u);
    int same = cell_same(dst_name, dst_off, dst_far, src_name, src_off, src_far);
    if (count == 1 && same && cell_mem_shift(dst_name, dst_off, dst_far) &&
        (op == PC_SHL || op == PC_SHR)) {
        const char *mnem = (op == PC_SHL) ? "ASL" : "LSR";
        if (dst_name)
            cg_emit_absolute(e, mnem, dst_name);
        else
            cg_emit_direct(e, mnem, dst_off);
        return;
    }
    emit_cell_word(e, "LDA", src_name, src_off, src_far);
    for (int i = 0; i < count; i++) {
        if (op == PC_SHL)
            cg_emit_implied(e, "ASL A");
        else if (op == PC_SHR)
            cg_emit_implied(e, "LSR A");
        else {
            cg_emit_immediate(e, "CMP", 0x8000);
            cg_emit_implied(e, "ROR A");
        }
    }
    emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
}

/* Signed divide by 2^count, toward zero, from a direct cell into
 * a direct cell. An arithmetic shift rounds toward -inf. Adding
 * (2^count - 1) when the dividend is negative makes that shift
 * match. Count 0 is divide by 1: the source word is the quotient.
 * The largest positive power in a signed word is 2^14. */
static void emit_cell_sdiv(cg_emitter_t *e, int count,
                           const char *dst_name, int dst_off, int dst_far,
                           const char *src_name, int src_off, int src_far) {
    emit_cell_word(e, "LDA", src_name, src_off, src_far);
    if (count == 0) {
        emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
        return;
    }
    int id = cg_lbl_id++;
    cg_emit_branch_lbl(e, "BPL", "SDV", id);
    cg_emit_implied(e, "CLC");
    cg_emit_immediate(e, "ADC", (1 << count) - 1);
    cg_emit_lbl(e, "SDV", id);
    for (int i = 0; i < count; i++) {
        cg_emit_immediate(e, "CMP", 0x8000);
        cg_emit_implied(e, "ROR A");
    }
    emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
}

/* A direct word scaled by a one-bit constant and stored to a
 * direct cell. Multiply is the left shift. Unsigned divide is
 * the logical right shift. Unsigned remainder keeps the bits
 * below that one bit. Signed divide rounds toward zero. The
 * constant is on the right. Zero is not one bit, so the call
 * that records divide-by-zero stays. 0x8000 is not a positive
 * power of two. A signed remainder is not this mask. */
static cg_ir_node_t *direct_cell_scale(const cg_ir_node_t *addr, int local_size,
                                       int *dst_off, const char **dst_name, int *dst_far,
                                       int *src_off, const char **src_name, int *src_far,
                                       unsigned *imm_out, pcode_t *op_out) {
    const cg_ir_node_t *lod = addr->next;
    const cg_ir_node_t *ldc = lod ? lod->next : NULL;
    if (!lod || !ldc || ldc->opcode != PC_LDC ||
        !cg_type_is_word_sized(ldc->optype))
        return NULL;
    unsigned imm = (unsigned)ldc->operand.word_val & 0xFFFFu;
    cg_ir_node_t *use = (cg_ir_node_t *)ldc->next;
    imm = fold_word_const_run(imm, &use, NULL);
    while (use && use->opcode == PC_CNV &&
           cg_type_size((cg_type_t)use->q) == 2 &&
           cg_type_size((cg_type_t)use->r) == 2)
        use = use->next;
    if (!use)
        return NULL;
    pcode_t op = use->opcode;
    if (op != PC_MPI && op != PC_UMI && op != PC_UDI &&
        op != PC_DVI && op != PC_UIM)
        return NULL;
    if (cg_type_size(use->optype) != 2)
        return NULL;
    if (word_one_bit_shift(imm) < 0)
        return NULL;
    if (op == PC_DVI && (imm & 0x8000u) != 0)
        return NULL;
    cg_ir_node_t *sto = use->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    if (!direct_word_cell(addr, local_size, 1, dst_off, dst_name, dst_far))
        return NULL;
    if (!direct_word_cell(lod, local_size, 0, src_off, src_name, src_far))
        return NULL;
    *imm_out = imm;
    *op_out = op;
    return sto;
}

static void emit_cell_scale(cg_emitter_t *e, pcode_t op, unsigned imm,
                           const char *dst_name, int dst_off, int dst_far,
                           const char *src_name, int src_off, int src_far) {
    int bits = word_one_bit_shift(imm);
    if (op == PC_MPI || op == PC_UMI) {
        emit_cell_shift(e, PC_SHL, (unsigned)bits,
                        dst_name, dst_off, dst_far,
                        src_name, src_off, src_far);
    } else if (op == PC_UDI) {
        emit_cell_shift(e, PC_SHR, (unsigned)bits,
                        dst_name, dst_off, dst_far,
                        src_name, src_off, src_far);
    } else if (op == PC_DVI) {
        emit_cell_sdiv(e, bits,
                       dst_name, dst_off, dst_far,
                       src_name, src_off, src_far);
    } else {
        emit_cell_word(e, "LDA", src_name, src_off, src_far);
        cg_emit_immediate(e, "AND", (int)((imm - 1u) & 0xFFFFu));
        emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
    }
}

/* Multiply is commutative. A one-bit constant on the left is the
 * same shift as that constant on the right. Divide and remainder
 * are not, and a multi-bit constant stays the call. A multiply
 * that is not stored to a direct cell stays the call. */
static cg_ir_node_t *direct_cell_mleft(const cg_ir_node_t *addr, int local_size,
                                       int *dst_off, const char **dst_name, int *dst_far,
                                       int *src_off, const char **src_name, int *src_far,
                                       unsigned *imm_out, pcode_t *op_out) {
    const cg_ir_node_t *ldc = addr->next;
    const cg_ir_node_t *lod = ldc ? ldc->next : NULL;
    if (!ldc || !lod || ldc->opcode != PC_LDC ||
        !cg_type_is_word_sized(ldc->optype))
        return NULL;
    unsigned imm = (unsigned)ldc->operand.word_val & 0xFFFFu;
    cg_ir_node_t *use = (cg_ir_node_t *)lod->next;
    while (use && use->opcode == PC_CNV &&
           cg_type_size((cg_type_t)use->q) == 2 &&
           cg_type_size((cg_type_t)use->r) == 2)
        use = use->next;
    if (!use)
        return NULL;
    pcode_t op = use->opcode;
    if (op != PC_MPI && op != PC_UMI)
        return NULL;
    if (cg_type_size(use->optype) != 2)
        return NULL;
    if (word_one_bit_shift(imm) < 0)
        return NULL;
    cg_ir_node_t *sto = use->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    if (!direct_word_cell(addr, local_size, 1, dst_off, dst_name, dst_far))
        return NULL;
    if (!direct_word_cell(lod, local_size, 0, src_off, src_name, src_far))
        return NULL;
    *imm_out = imm;
    *op_out = op;
    return sto;
}

/* Address of a direct cell, then a load of a word cell, then the
 * store. The copy is LDA and STA. One read and one write. A far
 * cell uses the long absolute form. A byte, a long, a pointer,
 * and anything between the load and the store stay the address
 * sequence. */
static int direct_word_cell(const cg_ir_node_t *n, int local_size, int is_addr,
                            int *offset_out, const char **name_out, int *far_out) {
    if (!n)
        return 0;
    if (!is_addr && cg_type_size(n->optype) != 2)
        return 0;
    if (n->opcode == (is_addr ? PC_LLA : PC_LOD)) {
        if (n->q < 0)
            return 0;
        *offset_out = n->q;
        *name_out = NULL;
        *far_out = 0;
        return 1;
    }
    if (n->opcode == (is_addr ? PC_LAP : PC_LOP)) {
        int off = local_size + 4 + n->q;
        if (off < 0)
            return 0;
        *offset_out = off;
        *name_out = NULL;
        *far_out = 0;
        return 1;
    }
    if (n->opcode == (is_addr ? PC_LAO : PC_LDO)) {
        if (!n->str)
            return 0;
        *offset_out = 0;
        *name_out = n->str;
        *far_out = n->s ? 1 : 0;
        return 1;
    }
    return 0;
}

/* Set when the word return value is already in Y. The epilogue
 * clobbers A and leaves Y alone, and the return moves Y back
 * to A. The load that set this must be the node before that
 * return. */
static int word_ret_in_y;
/* Set when a long return is already in Y (low) and X (high). */
static int long_ret_ready;
/* Ledger CC-78: the DP slot holding a long long function's result pointer
 * (set from its PC_ENT), 0 in any other function. */
static int quad_ret_slot;

/* A direct word whose next node is the word return. LDA / TAY
 * replaces the push and the pop. A byte or a long stays the
 * push, and so does a return of any other width. */
static int direct_word_return(const cg_ir_node_t *lod, int local_size,
                              int *off, const char **name, int *far) {
    const cg_ir_node_t *ret = lod ? lod->next : NULL;
    if (!lod || !ret || ret->opcode != PC_RET)
        return 0;
    if (cg_type_size(lod->optype) != 2 || cg_type_size(ret->optype) != 2)
        return 0;
    return direct_word_cell(lod, local_size, 0, off, name, far);
}

static int emit_word_return_cell(cg_emitter_t *e, const cg_ir_node_t *lod,
                                 int local_size) {
    int off = 0;
    int far = 0;
    const char *name = NULL;
    if (!direct_word_return(lod, local_size, &off, &name, &far))
        return 0;
    emit_cell_word(e, "LDA", name, off, far);
    cg_emit_implied(e, "TAY");
    word_ret_in_y = 1;
    return 1;
}

/* Negate flips the sign of the running value. Complement is
 * that negation minus one. The value stays (sign * cell) + add. */
static void fold_cell_unary(int *neg, int *add, pcode_t op) {
    *add = -*add;
    *neg ^= 1;
    if (op == PC_BNT)
        *add -= 1;
}

/* A direct word, a run of negate or complement, and a store to
 * a direct cell. One load and one store. Two of the same op
 * cancel. Negate then complement is one less. Complement then
 * negate is one more. Logical not is 0 or 1, so it stays the
 * address sequence. A byte and a long do too. */
static cg_ir_node_t *direct_cell_unary(const cg_ir_node_t *addr, int local_size,
                                       int *dst_off, const char **dst_name, int *dst_far,
                                       int *src_off, const char **src_name, int *src_far,
                                       int *neg_out, int *add_out) {
    const cg_ir_node_t *lod = addr->next;
    if (!lod)
        return NULL;
    cg_ir_node_t *use = (cg_ir_node_t *)lod->next;
    int neg = 0;
    int add = 0;
    int saw = 0;
    while (use && ((use->opcode == PC_NGI || use->opcode == PC_BNT) ||
                   (use->opcode == PC_CNV &&
                    cg_type_size((cg_type_t)use->q) == 2 &&
                    cg_type_size((cg_type_t)use->r) == 2))) {
        if (use->opcode != PC_CNV) {
            fold_cell_unary(&neg, &add, use->opcode);
            saw = 1;
        }
        use = use->next;
    }
    if (!saw || !use || use->opcode != PC_STO || cg_type_size(use->optype) != 2)
        return NULL;
    if (!direct_word_cell(addr, local_size, 1, dst_off, dst_name, dst_far))
        return NULL;
    if (!direct_word_cell(lod, local_size, 0, src_off, src_name, src_far))
        return NULL;
    *neg_out = neg;
    *add_out = add;
    return use;
}

static void emit_cell_unary(cg_emitter_t *e, int neg, int add,
                           const char *dst_name, int dst_off, int dst_far,
                           const char *src_name, int src_off, int src_far) {
    unsigned bias = (unsigned)add & 0xFFFFu;
    emit_cell_word(e, "LDA", src_name, src_off, src_far);
    if (neg && bias == 0) {
        cg_emit_immediate(e, "EOR", 0xFFFF);
        cg_emit_implied(e, "INA");
    } else if (neg && bias == 0xFFFFu) {
        cg_emit_immediate(e, "EOR", 0xFFFF);
    } else if (!neg && bias == 0) {
        /* The run cancelled. The load is the result. */
    } else if (!neg && bias == 1) {
        cg_emit_implied(e, "INA");
    } else if (!neg && bias == 0xFFFFu) {
        cg_emit_implied(e, "DEA");
    } else {
        if (neg) {
            cg_emit_immediate(e, "EOR", 0xFFFF);
            cg_emit_implied(e, "INA");
        }
        cg_emit_implied(e, "CLC");
        cg_emit_immediate(e, "ADC", (int)bias);
    }
    emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
}

static cg_ir_node_t *direct_cell_copy(const cg_ir_node_t *addr, int local_size,
                                      int *dst_off, const char **dst_name, int *dst_far,
                                      int *src_off, const char **src_name, int *src_far) {
    const cg_ir_node_t *lod = addr->next;
    const cg_ir_node_t *sto = lod ? lod->next : NULL;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    if (!direct_word_cell(addr, local_size, 1, dst_off, dst_name, dst_far))
        return NULL;
    if (!direct_word_cell(lod, local_size, 0, src_off, src_name, src_far))
        return NULL;
    return (cg_ir_node_t *)sto;
}

static void emit_cell_word(cg_emitter_t *e, const char *mnem, const char *name,
                           int offset, int far) {
    if (name) {
        if (far)
            cg_emit_absolute_far(e, mnem, name);
        else
            cg_emit_absolute(e, mnem, name);
    } else if (strcmp(mnem, "LDA") == 0) {
        emit_local_load_word(e, offset);
    } else {
        emit_local_store_word(e, offset);
    }
}

static void emit_cell_copy(cg_emitter_t *e, const char *dst_name, int dst_off, int dst_far,
                           const char *src_name, int src_off, int src_far) {
    emit_cell_word(e, "LDA", src_name, src_off, src_far);
    emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
}

/* Two direct word cells, added, subtracted, or combined bitwise,
 * then stored to a direct cell. The left cell stays in A, so
 * subtract does not swap. A word-to-word convert of the right
 * cell changes no bits. A constant operand is not a cell. A
 * byte store and a long stay the address sequence. */
static cg_ir_node_t *direct_cell_binop(const cg_ir_node_t *addr, int local_size,
                                       int *dst_off, const char **dst_name, int *dst_far,
                                       int *lhs_off, const char **lhs_name, int *lhs_far,
                                       int *rhs_off, const char **rhs_name, int *rhs_far,
                                       pcode_t *op_out) {
    const cg_ir_node_t *lhs = addr->next;
    const cg_ir_node_t *rhs = lhs ? lhs->next : NULL;
    if (!lhs || !rhs)
        return NULL;
    cg_ir_node_t *use = (cg_ir_node_t *)rhs->next;
    while (use && use->opcode == PC_CNV &&
           cg_type_size((cg_type_t)use->q) == 2 &&
           cg_type_size((cg_type_t)use->r) == 2)
        use = use->next;
    if (!use)
        return NULL;
    pcode_t op = use->opcode;
    if (op != PC_ADI && op != PC_SBI && op != PC_BAD &&
        op != PC_BIO && op != PC_BXR)
        return NULL;
    if (cg_type_size(use->optype) != 2)
        return NULL;
    cg_ir_node_t *sto = use->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    if (!direct_word_cell(addr, local_size, 1, dst_off, dst_name, dst_far))
        return NULL;
    if (!direct_word_cell(lhs, local_size, 0, lhs_off, lhs_name, lhs_far))
        return NULL;
    if (!direct_word_cell(rhs, local_size, 0, rhs_off, rhs_name, rhs_far))
        return NULL;
    *op_out = op;
    return sto;
}

static void emit_cell_alu_mem(cg_emitter_t *e, const char *mnem, const char *name,
                              int offset, int far) {
    if (name) {
        if (far)
            cg_emit_absolute_far(e, mnem, name);
        else
            cg_emit_absolute(e, mnem, name);
        return;
    }
    if (offset <= 255) {
        cg_emit_direct(e, mnem, offset);
        return;
    }
    char buf[64];
    snprintf(buf, sizeof(buf), "        LDY #$%04X", offset);
    cg_emit_raw(e, buf);
    snprintf(buf, sizeof(buf), "        %s [$%02X],Y", mnem, CG_DP_FP);
    cg_emit_raw(e, buf);
}

static void emit_cell_binop(cg_emitter_t *e, pcode_t op,
                            const char *dst_name, int dst_off, int dst_far,
                            const char *lhs_name, int lhs_off, int lhs_far,
                            const char *rhs_name, int rhs_off, int rhs_far) {
    const char *mnem = "EOR";
    emit_cell_word(e, "LDA", lhs_name, lhs_off, lhs_far);
    if (op == PC_ADI) {
        cg_emit_implied(e, "CLC");
        mnem = "ADC";
    } else if (op == PC_SBI) {
        cg_emit_implied(e, "SEC");
        mnem = "SBC";
    } else if (op == PC_BAD) {
        mnem = "AND";
    } else if (op == PC_BIO) {
        mnem = "ORA";
    }
    emit_cell_alu_mem(e, mnem, rhs_name, rhs_off, rhs_far);
    emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
}

/* A direct word, a constant on the right, then add, subtract, or
 * a bitwise op, stored to a direct cell. The constant is the
 * immediate. The same cell updated by one is INC or DEC, and that
 * arm runs first. A constant on the left is not this pattern.
 * A byte and a long stay the address sequence. */
static cg_ir_node_t *direct_cell_kbin(const cg_ir_node_t *addr, int local_size,
                                      int *dst_off, const char **dst_name, int *dst_far,
                                      int *lhs_off, const char **lhs_name, int *lhs_far,
                                      unsigned *imm_out, pcode_t *op_out) {
    const cg_ir_node_t *lhs = addr->next;
    const cg_ir_node_t *ldc = lhs ? lhs->next : NULL;
    if (!lhs || !ldc || ldc->opcode != PC_LDC ||
        !cg_type_is_word_sized(ldc->optype))
        return NULL;
    unsigned imm = (unsigned)ldc->operand.word_val & 0xFFFFu;
    cg_ir_node_t *use = (cg_ir_node_t *)ldc->next;
    imm = fold_word_const_run(imm, &use, NULL);
    while (use && use->opcode == PC_CNV &&
           cg_type_size((cg_type_t)use->q) == 2 &&
           cg_type_size((cg_type_t)use->r) == 2)
        use = use->next;
    if (!use)
        return NULL;
    pcode_t op = use->opcode;
    if (op != PC_ADI && op != PC_SBI && op != PC_BAD &&
        op != PC_BIO && op != PC_BXR)
        return NULL;
    if (cg_type_size(use->optype) != 2)
        return NULL;
    cg_ir_node_t *sto = use->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    if (!direct_word_cell(addr, local_size, 1, dst_off, dst_name, dst_far))
        return NULL;
    if (!direct_word_cell(lhs, local_size, 0, lhs_off, lhs_name, lhs_far))
        return NULL;
    *imm_out = imm;
    *op_out = op;
    return sto;
}

static void emit_cell_kbin(cg_emitter_t *e, pcode_t op, unsigned imm,
                           const char *dst_name, int dst_off, int dst_far,
                           const char *lhs_name, int lhs_off, int lhs_far) {
    emit_cell_word(e, "LDA", lhs_name, lhs_off, lhs_far);
    if (op == PC_ADI) {
        cg_emit_implied(e, "CLC");
        cg_emit_immediate(e, "ADC", (int)imm);
    } else if (op == PC_SBI) {
        cg_emit_implied(e, "SEC");
        cg_emit_immediate(e, "SBC", (int)imm);
    } else if (op == PC_BAD) {
        cg_emit_immediate(e, "AND", (int)imm);
    } else if (op == PC_BIO) {
        cg_emit_immediate(e, "ORA", (int)imm);
    } else {
        cg_emit_immediate(e, "EOR", (int)imm);
    }
    emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
}

/* Add, and, or, and xor commute. A constant on the left of a
 * direct word is that immediate. The same near cell plus or
 * minus one is INC or DEC. Subtract does not commute. A byte,
 * a long, and an add that is not stored stay the address
 * sequence. */
static cg_ir_node_t *direct_cell_lad(const cg_ir_node_t *addr, int local_size,
                                     int *dst_off, const char **dst_name, int *dst_far,
                                     int *src_off, const char **src_name, int *src_far,
                                     unsigned *imm_out, pcode_t *op_out) {
    const cg_ir_node_t *ldc = addr->next;
    if (!ldc || ldc->opcode != PC_LDC || !cg_type_is_word_sized(ldc->optype))
        return NULL;
    unsigned imm = (unsigned)ldc->operand.word_val & 0xFFFFu;
    cg_ir_node_t *use = ldc->next;
    imm = fold_word_const_run(imm, &use, NULL);
    const cg_ir_node_t *lod = use;
    if (!lod)
        return NULL;
    use = lod->next;
    while (use && use->opcode == PC_CNV &&
           cg_type_size((cg_type_t)use->q) == 2 &&
           cg_type_size((cg_type_t)use->r) == 2)
        use = use->next;
    if (!use)
        return NULL;
    pcode_t op = use->opcode;
    if (op != PC_ADI && op != PC_BAD && op != PC_BIO && op != PC_BXR)
        return NULL;
    if (cg_type_size(use->optype) != 2)
        return NULL;
    cg_ir_node_t *sto = use->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    if (!direct_word_cell(addr, local_size, 1, dst_off, dst_name, dst_far))
        return NULL;
    if (!direct_word_cell(lod, local_size, 0, src_off, src_name, src_far))
        return NULL;
    *imm_out = imm;
    *op_out = op;
    return sto;
}

static void emit_cell_lad(cg_emitter_t *e, pcode_t op, unsigned imm,
                          const char *dst_name, int dst_off, int dst_far,
                          const char *src_name, int src_off, int src_far) {
    int same = dst_far == src_far && dst_off == src_off &&
               ((dst_name == NULL && src_name == NULL) ||
                (dst_name && src_name && strcmp(dst_name, src_name) == 0));
    if (same && !dst_far)
        emit_cell_const(e, dst_name, dst_off, imm, op);
    else
        emit_cell_kbin(e, op, imm, dst_name, dst_off, dst_far,
                       src_name, src_off, src_far);
}

/* 5 - a is the negation of a - 5. Subtract does not commute,
 * and the negation restores it. A byte, a long, and a subtract
 * that is not stored stay the address sequence. */
static cg_ir_node_t *direct_cell_sleft(const cg_ir_node_t *addr, int local_size,
                                       int *dst_off, const char **dst_name, int *dst_far,
                                       int *src_off, const char **src_name, int *src_far,
                                       unsigned *imm_out) {
    const cg_ir_node_t *ldc = addr->next;
    if (!ldc || ldc->opcode != PC_LDC || !cg_type_is_word_sized(ldc->optype))
        return NULL;
    unsigned imm = (unsigned)ldc->operand.word_val & 0xFFFFu;
    cg_ir_node_t *use = ldc->next;
    imm = fold_word_const_run(imm, &use, NULL);
    const cg_ir_node_t *lod = use;
    if (!lod)
        return NULL;
    use = lod->next;
    while (use && use->opcode == PC_CNV &&
           cg_type_size((cg_type_t)use->q) == 2 &&
           cg_type_size((cg_type_t)use->r) == 2)
        use = use->next;
    if (!use || use->opcode != PC_SBI || cg_type_size(use->optype) != 2)
        return NULL;
    cg_ir_node_t *sto = use->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    if (!direct_word_cell(addr, local_size, 1, dst_off, dst_name, dst_far))
        return NULL;
    if (!direct_word_cell(lod, local_size, 0, src_off, src_name, src_far))
        return NULL;
    *imm_out = imm;
    return sto;
}

static void emit_cell_sleft(cg_emitter_t *e, unsigned imm,
                            const char *dst_name, int dst_off, int dst_far,
                            const char *src_name, int src_off, int src_far) {
    emit_cell_word(e, "LDA", src_name, src_off, src_far);
    cg_emit_implied(e, "SEC");
    cg_emit_immediate(e, "SBC", (int)imm);
    cg_emit_immediate(e, "EOR", 0xFFFF);
    cg_emit_implied(e, "INA");
    emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
}

/* A word constant stored through a pointer that already lives in
 * the direct page. STA [dp] reads the three bytes at that slot,
 * so the bank is the pointer's bank. Copying those bytes to $02
 * is the same long indirect after two pushes. A direct-page
 * offset whose third byte would wrap the page is not this form.
 * A global pointer is not a direct-page slot. */
static int dp_pointer_slot(const cg_ir_node_t *lod, int local_size, int *off_out) {
    if (!lod || lod->optype != CG_TYPE_POINTER)
        return 0;
    int off;
    if (lod->opcode == PC_LOD) {
        if (lod->q < 0)
            return 0;
        off = lod->q;
    } else if (lod->opcode == PC_LOP) {
        off = local_size + 4 + lod->q;
        if (off < 0)
            return 0;
    } else {
        return 0;
    }
    if (off > 253)
        return 0;
    *off_out = off;
    return 1;
}

/* A pointer past direct-page 253. [dp] would wrap the page, so
 * the two words are loaded through the frame self-pointer at
 * $0C and parked in the $02 scratch. The prologue installs $0C
 * only when the frame can exceed 255. */
static int wide_pointer_slot(const cg_ir_node_t *lod, int local_size,
                             int param_size, int *off_out) {
    if (!lod || lod->optype != CG_TYPE_POINTER)
        return 0;
    int off;
    if (lod->opcode == PC_LOD) {
        if (lod->q < 0)
            return 0;
        off = lod->q;
    } else if (lod->opcode == PC_LOP) {
        off = local_size + 4 + lod->q;
        if (off < 0)
            return 0;
    } else {
        return 0;
    }
    if (off <= 253 || off > 65533)
        return 0;
    if (local_size + param_size + 6 <= 255)
        return 0;
    *off_out = off;
    return 1;
}

static void emit_named_half(cg_emitter_t *e, const char *mnem, const char *name,
                            int offset, int far, int plus);
static void emit_low_byte_in_a(cg_emitter_t *e, const cg_ir_node_t *val,
                               int local_size);

static void materialize_global_ptr(cg_emitter_t *e, const char *name, int far) {
    emit_named_half(e, "LDA", name, 0, far, 0);
    cg_emit_direct(e, "STA", 2);
    emit_named_half(e, "LDA", name, 0, far, 2);
    cg_emit_direct(e, "STA", 4);
}

/* *gp. The global is not a direct-page slot, so its two words are
 * parked in the $02 scratch and the indirect uses that. A field
 * offset and an index stay the stack add. */
static cg_ir_node_t *emit_global_indirect(cg_emitter_t *e, const cg_ir_node_t *n,
                                         int local_size) {
    if (!n || n->opcode != PC_LDO || n->optype != CG_TYPE_POINTER || !n->str)
        return NULL;
    int far = n->s ? 1 : 0;
    const cg_ir_node_t *ind = n->next;
    if (!ind)
        return NULL;
    if (ind->opcode == PC_IND && ind->q == 0) {
        const cg_ir_node_t *ret = ind->next;
        int width = cg_type_size(ind->optype);
        if (ret && ret->opcode == PC_RET && cg_type_is_long_sized(ind->optype) &&
            cg_type_is_long_sized(ret->optype)) {
            materialize_global_ptr(e, n->str, far);
            cg_emit_raw(e, "        LDY #$0002");
            cg_emit_raw(e, "        LDA [$02],Y");
            cg_emit_implied(e, "TAX");
            cg_emit_raw(e, "        LDA [$02]");
            cg_emit_implied(e, "TAY");
            long_ret_ready = 1;
            return (cg_ir_node_t *)ind;
        }
        if (ret && ret->opcode == PC_RET && width == 2 &&
            cg_type_size(ret->optype) == 2) {
            materialize_global_ptr(e, n->str, far);
            cg_emit_raw(e, "        LDA [$02]");
            cg_emit_implied(e, "TAY");
            word_ret_in_y = 1;
            return (cg_ir_node_t *)ind;
        }
        if (ret && ret->opcode == PC_RET && width == 1 &&
            !cg_type_is_long_sized(ret->optype) &&
            !cg_type_is_quad_sized(ret->optype) &&
            ret->optype != CG_TYPE_VOID) {
            materialize_global_ptr(e, n->str, far);
            cg_emit_raw(e, "        SEP #$20");
            cg_emit_raw(e, "        LDA [$02]");
            cg_emit_raw(e, "        REP #$20");
            cg_emit_immediate(e, "AND", 0x00FF);
            cg_emit_implied(e, "TAY");
            word_ret_in_y = 1;
            return (cg_ir_node_t *)ind;
        }
        if (width == 2) {
            materialize_global_ptr(e, n->str, far);
            cg_emit_raw(e, "        LDA [$02]");
            cg_emit_implied(e, "PHA");
            return (cg_ir_node_t *)ind;
        }
        if (width == 1) {
            materialize_global_ptr(e, n->str, far);
            cg_emit_raw(e, "        SEP #$20");
            cg_emit_raw(e, "        LDA [$02]");
            cg_emit_raw(e, "        REP #$20");
            cg_emit_immediate(e, "AND", 0x00FF);
            cg_emit_implied(e, "PHA");
            return (cg_ir_node_t *)ind;
        }
        if (cg_type_is_long_sized(ind->optype)) {
            materialize_global_ptr(e, n->str, far);
            cg_emit_raw(e, "        LDY #$0002");
            cg_emit_raw(e, "        LDA [$02],Y");
            cg_emit_implied(e, "PHA");
            cg_emit_raw(e, "        LDA [$02]");
            cg_emit_implied(e, "PHA");
            return (cg_ir_node_t *)ind;
        }
        return NULL;
    }
    const cg_ir_node_t *val = ind;
    cg_ir_node_t *sto = NULL;
    unsigned imm = 0;
    int is_const = 0;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    int byte = 0;
    if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
        imm = (unsigned)val->operand.word_val & 0xFFFFu;
        cg_ir_node_t *use = val->next;
        imm = fold_word_const_run(imm, &use, NULL);
        sto = use;
        is_const = 1;
    } else if (direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far)) {
        sto = val->next;
    } else if (cg_type_size(val->optype) == 1 &&
               (val->opcode == PC_LOD || val->opcode == PC_LOP ||
                val->opcode == PC_LDO)) {
        sto = val->next;
        byte = 1;
    } else {
        return NULL;
    }
    if (sto && sto->opcode == PC_CNV &&
        cg_type_size((cg_type_t)sto->r) == (byte ? 1 : 2))
        sto = sto->next;
    if (!sto || sto->opcode != PC_STO)
        return NULL;
    if (cg_type_size(sto->optype) != 1 && cg_type_size(sto->optype) != 2)
        return NULL;
    materialize_global_ptr(e, n->str, far);
    if (is_const)
        cg_emit_immediate(e, "LDA", (int)imm);
    else if (byte || cg_type_size(val->optype) == 1)
        emit_low_byte_in_a(e, val, local_size);
    else
        emit_cell_word(e, "LDA", src_name, src_off, src_far);
    if (cg_type_size(sto->optype) == 1)
        cg_emit_raw(e, "        SEP #$20");
    cg_emit_raw(e, "        STA [$02]");
    if (cg_type_size(sto->optype) == 1)
        cg_emit_raw(e, "        REP #$20");
    return sto;
}

/* What PC_CNV computes for a word constant between word types: a byte
 * target keeps the low 8 bits and a signed one extends bit 7; a signed
 * byte source extends bit 7; every other word-to-word convert changes no
 * bits. */
static unsigned fold_word_cnv(unsigned v, cg_type_t from, cg_type_t to) {
    if ((to == CG_TYPE_BYTE || to == CG_TYPE_UBYTE) && from != to) {
        v &= 0xFFu;
        if (to == CG_TYPE_BYTE && (v & 0x80u))
            v |= 0xFF00u;
    } else if (from == CG_TYPE_BYTE) {
        v &= 0xFFu;
        if (v & 0x80u)
            v |= 0xFF00u;
    }
    return v & 0xFFFFu;
}

static int word_cnv_keeps_bits(cg_type_t from, cg_type_t to) {
    return !(((to == CG_TYPE_BYTE || to == CG_TYPE_UBYTE) && from != to) ||
             from == CG_TYPE_BYTE);
}

/* A constant used as an address: a long LDC, or a word LDC (after its
 * unary run) widened by a word-to-pointer convert, then any long-to-long
 * converts, which emit nothing. The widening is the run-time one: a
 * signed source extends, so (char *)-16384 is $FFC000, and an unsigned
 * one does not. Returns the first node after the address; *addr is the
 * 24-bit address [$02] would have used. */
static const cg_ir_node_t *const_address(const cg_ir_node_t *n, uint32_t *addr) {
    uint32_t v;
    const cg_ir_node_t *p;
    if (!n || n->opcode != PC_LDC)
        return NULL;
    if (cg_type_is_long_sized(n->optype)) {
        v = (uint32_t)n->operand.long_val;
        p = n->next;
    } else if (cg_type_is_word_sized(n->optype)) {
        cg_ir_node_t *use = n->next;
        unsigned imm = fold_word_const_run((unsigned)n->operand.word_val & 0xFFFFu,
                                           &use, NULL);
        if (!use || use->opcode != PC_CNV ||
            !cg_type_is_word_sized((cg_type_t)use->q) ||
            !cg_type_is_long_sized((cg_type_t)use->r))
            return NULL;
        cg_type_t from = (cg_type_t)use->q;
        if (from == CG_TYPE_BYTE) {
            imm &= 0xFFu;
            if (imm & 0x80u)
                imm |= 0xFF00u;
        }
        v = imm;
        if ((from == CG_TYPE_WORD || from == CG_TYPE_BYTE) && (imm & 0x8000u))
            v |= 0xFFFF0000u;
        p = use->next;
    } else {
        return NULL;
    }
    while (p && p->opcode == PC_CNV && cg_type_is_long_sized((cg_type_t)p->q) &&
           cg_type_is_long_sized((cg_type_t)p->r))
        p = p->next;
    *addr = v & 0xFFFFFFu;
    return p;
}

/* *(T *)CONST, loaded or stored (ledger CG-03). The address is known, so
 * each word is one long-absolute access, `LDA >$00C000` / `STA >$00C030`,
 * instead of a pointer built in the $02 scratch for `[$02]`. Long
 * addressing does not depend on DBR or D, and carries into the next bank
 * as `[$02],Y` does. The accesses are the generic path's, in its order and
 * at its width: one per word, high word first for a load and low word
 * first for a store, a byte inside SEP/REP. ORCA/C 2.2 has no such case;
 * it parks the address in dworkLoc for `STA [dworkLoc]` (Gen.pas
 * GenStoCpi, GetPointer). Other values fall back to the generic path. */
static cg_ir_node_t *emit_const_addr_access(cg_emitter_t *e, const cg_ir_node_t *n,
                                            int local_size) {
    uint32_t a = 0;
    const cg_ir_node_t *p = const_address(n, &a);
    if (!p)
        return NULL;
    if (p->opcode == PC_IND) {
        const cg_ir_node_t *ret = p->next;
        int width = cg_type_size(p->optype);
        a = (a + (uint32_t)p->q) & 0xFFFFFFu;
        if (width == 1) {
            cg_emit_raw(e, "        SEP #$20");
            cg_emit_long_num(e, "LDA", a);
            cg_emit_raw(e, "        REP #$20");
            cg_emit_immediate(e, "AND", 0x00FF);
            if (ret && ret->opcode == PC_RET && !cg_type_is_long_sized(ret->optype) &&
                !cg_type_is_quad_sized(ret->optype) && ret->optype != CG_TYPE_VOID) {
                cg_emit_implied(e, "TAY");
                word_ret_in_y = 1;
            } else {
                cg_emit_implied(e, "PHA");
            }
            return (cg_ir_node_t *)p;
        }
        if (width == 2 && ret && ret->opcode == PC_RET && cg_type_size(ret->optype) == 2) {
            cg_emit_long_num(e, "LDA", a);
            cg_emit_implied(e, "TAY");
            word_ret_in_y = 1;
            return (cg_ir_node_t *)p;
        }
        if (cg_type_is_long_sized(p->optype) && ret && ret->opcode == PC_RET &&
            cg_type_is_long_sized(ret->optype)) {
            cg_emit_long_num(e, "LDA", (a + 2) & 0xFFFFFFu);
            cg_emit_implied(e, "TAX");
            cg_emit_long_num(e, "LDA", a);
            cg_emit_implied(e, "TAY");
            long_ret_ready = 1;
            return (cg_ir_node_t *)p;
        }
        if (width < 2 || (width & 1))
            return NULL;
        for (int off = width - 2; off >= 0; off -= 2) {
            cg_emit_long_num(e, "LDA", (a + (uint32_t)off) & 0xFFFFFFu);
            cg_emit_implied(e, "PHA");
        }
        return (cg_ir_node_t *)p;
    }

    const cg_ir_node_t *val = p;
    cg_ir_node_t *sto = NULL;
    unsigned imm = 0;
    if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
        cg_ir_node_t *use = val->next;
        imm = fold_word_const_run((unsigned)val->operand.word_val & 0xFFFFu, &use, NULL);
        if (use && use->opcode == PC_CNV && cg_type_is_word_sized((cg_type_t)use->q) &&
            cg_type_is_word_sized((cg_type_t)use->r)) {
            imm = fold_word_cnv(imm, (cg_type_t)use->q, (cg_type_t)use->r);
            use = use->next;
        }
        if (!use || use->opcode != PC_STO ||
            (cg_type_size(use->optype) != 1 && cg_type_size(use->optype) != 2))
            return NULL;
        sto = use;
        cg_emit_immediate(e, "LDA", (int)imm);
    } else if (val->opcode == PC_LDC && cg_type_is_long_sized(val->optype)) {
        sto = val->next;
        if (!sto || sto->opcode != PC_STO || !cg_type_is_long_sized(sto->optype))
            return NULL;
        uint32_t v = (uint32_t)val->operand.long_val;
        cg_emit_immediate(e, "LDA", (int)(v & 0xFFFFu));
        cg_emit_long_num(e, "STA", a);
        cg_emit_immediate(e, "LDA", (int)(v >> 16));
        cg_emit_long_num(e, "STA", (a + 2) & 0xFFFFFFu);
        return sto;
    } else {
        int src_off = 0, src_far = 0;
        const char *src_name = NULL;
        int byte = cg_type_size(val->optype) == 1;
        if (byte ? !(val->opcode == PC_LOD || val->opcode == PC_LOP ||
                     (val->opcode == PC_LDO && val->str))
                 : !direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far))
            return NULL;
        sto = val->next;
        /* A convert between word types keeps the low byte, which is all a
         * byte store writes. A word store keeps only a convert that emits
         * nothing. */
        if (sto && sto->opcode == PC_CNV && cg_type_is_word_sized((cg_type_t)sto->q) &&
            cg_type_is_word_sized((cg_type_t)sto->r)) {
            cg_ir_node_t *after = sto->next;
            if (!after || after->opcode != PC_STO)
                return NULL;
            if (cg_type_size(after->optype) != 1 &&
                !word_cnv_keeps_bits((cg_type_t)sto->q, (cg_type_t)sto->r))
                return NULL;
            sto = after;
        }
        if (!sto || sto->opcode != PC_STO)
            return NULL;
        if (cg_type_size(sto->optype) != 1 && (byte || cg_type_size(sto->optype) != 2))
            return NULL;
        if (byte)
            emit_low_byte_in_a(e, val, local_size);
        else
            emit_cell_word(e, "LDA", src_name, src_off, src_far);
    }
    if (cg_type_size(sto->optype) == 1)
        cg_emit_raw(e, "        SEP #$20");
    cg_emit_long_num(e, "STA", a);
    if (cg_type_size(sto->optype) == 1)
        cg_emit_raw(e, "        REP #$20");
    return sto;
}

static void materialize_wide_ptr(cg_emitter_t *e, int off) {
    emit_local_load_word(e, off);
    cg_emit_direct(e, "STA", 2);
    emit_local_load_word(e, off + 2);
    cg_emit_direct(e, "STA", 4);
}

static cg_ir_node_t *emit_wide_ptr(cg_emitter_t *e, const cg_ir_node_t *lod,
                                  int local_size, int param_size) {
    int off = 0;
    if (!wide_pointer_slot(lod, local_size, param_size, &off))
        return NULL;
    const cg_ir_node_t *ind = lod->next;
    if (!ind)
        return NULL;
    if (ind->opcode == PC_IND && ind->q == 0) {
        const cg_ir_node_t *ret = ind->next;
        if (ret && ret->opcode == PC_RET && cg_type_is_long_sized(ind->optype) &&
            cg_type_is_long_sized(ret->optype)) {
            materialize_wide_ptr(e, off);
            cg_emit_raw(e, "        LDY #$0002");
            cg_emit_raw(e, "        LDA [$02],Y");
            cg_emit_implied(e, "TAX");
            cg_emit_raw(e, "        LDA [$02]");
            cg_emit_implied(e, "TAY");
            long_ret_ready = 1;
            return (cg_ir_node_t *)ind;
        }
        if (ret && ret->opcode == PC_RET && cg_type_size(ind->optype) == 1 &&
            !cg_type_is_long_sized(ret->optype) &&
            !cg_type_is_quad_sized(ret->optype) &&
            ret->optype != CG_TYPE_VOID) {
            materialize_wide_ptr(e, off);
            cg_emit_raw(e, "        SEP #$20");
            cg_emit_raw(e, "        LDA [$02]");
            cg_emit_raw(e, "        REP #$20");
            cg_emit_immediate(e, "AND", 0x00FF);
            cg_emit_implied(e, "TAY");
            word_ret_in_y = 1;
            return (cg_ir_node_t *)ind;
        }
        if (ret && ret->opcode == PC_RET && cg_type_size(ind->optype) == 2 &&
            cg_type_size(ret->optype) == 2) {
            materialize_wide_ptr(e, off);
            cg_emit_raw(e, "        LDA [$02]");
            cg_emit_implied(e, "TAY");
            word_ret_in_y = 1;
            return (cg_ir_node_t *)ind;
        }
    }
    const cg_ir_node_t *val = ind;
    cg_ir_node_t *sto = NULL;
    unsigned imm = 0;
    int is_const = 0;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
        imm = (unsigned)val->operand.word_val & 0xFFFFu;
        cg_ir_node_t *use = val->next;
        imm = fold_word_const_run(imm, &use, NULL);
        sto = use;
        is_const = 1;
    } else if (direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far)) {
        sto = val->next;
    } else {
        return NULL;
    }
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    materialize_wide_ptr(e, off);
    if (is_const)
        cg_emit_immediate(e, "LDA", (int)imm);
    else
        emit_cell_word(e, "LDA", src_name, src_off, src_far);
    cg_emit_raw(e, "        STA [$02]");
    return sto;
}

/* p[i] when the pointer and the index are direct-page words.
 * Unsigned scale 1 is LDY / LDA|STA [dp],Y: Y is the whole offset.
 * Any other scale, and every signed index, adds a 24-bit offset
 * into the $02 scratch. Y alone would treat a negative index as
 * a large unsigned one. p[-k] negates k before that add.
 * p - k scales k first, then subtracts that 24-bit offset.
 * A long index is added from its own slot, high word included. */
static int index_match(const cg_ir_node_t *lod, int local_size, int *ptr,
                       int *idx_off, const char **idx_name, int *idx_far,
                       int *scale, int *unsig, int *neg, int *sub,
                       const cg_ir_node_t **after) {
    if (!dp_pointer_slot(lod, local_size, ptr) || *ptr < 8)
        return 0;
    const cg_ir_node_t *ix = lod->next;
    if (!direct_word_cell(ix, local_size, 0, idx_off, idx_name, idx_far))
        return 0;
    if (!*idx_name && *idx_off < 8)
        return 0;
    const cg_ir_node_t *cnv = ix->next;
    *neg = 0;
    if (cnv && cnv->opcode == PC_NGI) {
        *neg = 1;
        cnv = cnv->next;
    }
    if (!cnv || cnv->opcode != PC_CNV)
        return 0;
    cg_type_t from = (cg_type_t)cnv->q;
    cg_type_t to = (cg_type_t)cnv->r;
    if (!cg_type_is_word_sized(from))
        return 0;
    if (to != CG_TYPE_LONG && to != CG_TYPE_ULONG)
        return 0;
    const cg_ir_node_t *pxa = cnv->next;
    if (!pxa || pxa->opcode != PC_PXA || (pxa->r != 0 && pxa->r != 1))
        return 0;
    if (pxa->q != 1 && pxa->q != 2 && pxa->q != 4 && pxa->q != 8)
        return 0;
    *scale = pxa->q;
    *unsig = (to == CG_TYPE_ULONG);
    *sub = pxa->r ? 1 : 0;
    *after = pxa->next;
    return 1;
}

static int index_fits_y(int unsig, int scale, int idx_off, const char *idx_name) {
    return unsig && scale == 1 && !idx_name && idx_off <= 255;
}

static void emit_scaled_addr(cg_emitter_t *e, int ptr, int idx_off,
                             const char *idx_name, int idx_far, int scale,
                             int unsig, int neg, int sub) {
    emit_cell_word(e, "LDA", idx_name, idx_off, idx_far);
    if (neg) {
        cg_emit_immediate(e, "EOR", 0xFFFF);
        cg_emit_implied(e, "INA");
    }
    cg_emit_implied(e, "TAX");
    if (!unsig) {
        int sx = cg_lbl_id++;
        cg_emit_immediate(e, "LDA", 0);
        cg_emit_raw(e, "        CPX #$8000");
        cg_emit_bcc_over(e, sx);
        cg_emit_immediate(e, "LDA", 0xFFFF);
        cg_emit_lbl(e, "SX", sx);
    } else {
        cg_emit_immediate(e, "LDA", 0);
    }
    cg_emit_direct(e, "STA", 6);
    cg_emit_implied(e, "TXA");
    {
        int shift = 0;
        while (shift < 16 && (1 << shift) < scale)
            shift++;
        int i;
        for (i = 0; i < shift; i++) {
            cg_emit_implied(e, "ASL A");
            cg_emit_direct(e, "ROL", 6);
        }
    }
    /* Subtract scales first, then negates the 24-bit offset.
     * Negating the index before the scale disagrees when the
     * product does not fit the way a 16-bit negate does. */
    if (sub) {
        cg_emit_immediate(e, "EOR", 0xFFFF);
        cg_emit_implied(e, "SEC");
        cg_emit_immediate(e, "ADC", 0);
        cg_emit_implied(e, "TAX");
        cg_emit_direct(e, "LDA", 6);
        cg_emit_immediate(e, "EOR", 0xFFFF);
        cg_emit_immediate(e, "ADC", 0);
        cg_emit_direct(e, "STA", 6);
        cg_emit_implied(e, "TXA");
    }
    cg_emit_implied(e, "CLC");
    cg_emit_direct(e, "ADC", ptr);
    cg_emit_direct(e, "STA", 2);
    cg_emit_direct(e, "LDA", ptr + 2);
    cg_emit_direct(e, "ADC", 6);
    cg_emit_direct(e, "STA", 4);
}

/* gp[i]. The global pointer is parked in $02. A non-negative
 * scaled constant is Y. Anything else is added into that scratch
 * so a negative index carries into the bank. */
static int global_const_index(const cg_ir_node_t *n, int32_t *off,
                              const cg_ir_node_t **after) {
    if (!n || n->opcode != PC_LDC || !cg_type_is_word_sized(n->optype))
        return 0;
    unsigned imm = (unsigned)n->operand.word_val & 0xFFFFu;
    cg_ir_node_t *use = n->next;
    imm = fold_word_const_run(imm, &use, NULL);
    if (!use || use->opcode != PC_CNV)
        return 0;
    cg_type_t to = (cg_type_t)use->r;
    if (to != CG_TYPE_LONG && to != CG_TYPE_ULONG)
        return 0;
    const cg_ir_node_t *pxa = use->next;
    if (!pxa || pxa->opcode != PC_PXA || (pxa->r != 0 && pxa->r != 1))
        return 0;
    if (pxa->q != 1 && pxa->q != 2 && pxa->q != 4 && pxa->q != 8)
        return 0;
    int32_t base = (to == CG_TYPE_ULONG) ? (int32_t)imm : (int32_t)(int16_t)imm;
    int32_t scaled = base * (int32_t)pxa->q;
    *off = pxa->r ? -scaled : scaled;
    *after = pxa->next;
    return 1;
}

/* p[k] when k is already a long constant. The scaled offset is
 * the same Y or scratch add as a word constant. An offset that
 * does not fit in 32 bits stays the stack add. */
static int long_const_index(const cg_ir_node_t *n, int32_t *off,
                            const cg_ir_node_t **after) {
    if (!n || n->opcode != PC_LDC)
        return 0;
    if (n->optype != CG_TYPE_LONG && n->optype != CG_TYPE_ULONG)
        return 0;
    const cg_ir_node_t *pxa = n->next;
    if (!pxa || pxa->opcode != PC_PXA || (pxa->r != 0 && pxa->r != 1))
        return 0;
    if (pxa->q != 1 && pxa->q != 2 && pxa->q != 4 && pxa->q != 8)
        return 0;
    uint32_t bits = (uint32_t)n->operand.long_val;
    int64_t base = (n->optype == CG_TYPE_ULONG)
                       ? (int64_t)bits
                       : (int64_t)(int32_t)bits;
    int64_t scaled = base * (int64_t)pxa->q;
    if (pxa->r)
        scaled = -scaled;
    if (scaled > 2147483647LL || scaled < -2147483648LL)
        return 0;
    *off = (int32_t)scaled;
    *after = pxa->next;
    return 1;
}

static void adjust_scratch(cg_emitter_t *e, int32_t off) {
    cg_emit_immediate(e, "LDA", (int)(off & 0xFFFF));
    cg_emit_implied(e, "CLC");
    cg_emit_direct(e, "ADC", 2);
    cg_emit_direct(e, "STA", 2);
    cg_emit_immediate(e, "LDA", (int)((off >> 16) & 0xFFFF));
    cg_emit_direct(e, "ADC", 4);
    cg_emit_direct(e, "STA", 4);
}

static int long_index_match(const cg_ir_node_t *ix, int local_size,
                            int *idx_off, const char **idx_name, int *idx_far,
                            int *scale, int *sub, const cg_ir_node_t **after);
static void emit_long_scaled_addr(cg_emitter_t *e, int ptr, int idx_off,
                                  const char *idx_name, int idx_far,
                                  int scale, int sub);
static cg_ir_node_t *emit_dp_long_index(cg_emitter_t *e, const cg_ir_node_t *lod,
                                       int local_size);

static cg_ir_node_t *emit_global_index(cg_emitter_t *e, const cg_ir_node_t *n,
                                      int local_size) {
    if (!n || n->opcode != PC_LDO || n->optype != CG_TYPE_POINTER || !n->str)
        return NULL;
    int far = n->s ? 1 : 0;
    int32_t coff = 0;
    const cg_ir_node_t *at = NULL;
    int idx_off = 0;
    int idx_far = 0;
    int scale = 1;
    int unsig = 0;
    int gneg = 0;
    int gsub = 0;
    const char *idx_name = NULL;
    int which = 0; /* 1 const-y, 2 const-add, 3 variable-y, 4 variable-add */
    int longix = 0;
    if (global_const_index(n->next, &coff, &at) ||
        long_const_index(n->next, &coff, &at))
        which = (coff >= 0 && coff <= 65535) ? 1 : 2;
    else if (n->next &&
             (n->next->optype == CG_TYPE_LONG || n->next->optype == CG_TYPE_ULONG) &&
             long_index_match(n->next, local_size, &idx_off, &idx_name, &idx_far,
                              &scale, &gsub, &at)) {
        which = 4;
        longix = 1;
    } else if (direct_word_cell(n->next, local_size, 0, &idx_off, &idx_name, &idx_far)) {
        const cg_ir_node_t *cnv = n->next->next;
        if (cnv && cnv->opcode == PC_NGI) {
            gneg = 1;
            cnv = cnv->next;
        }
        if (!cnv || cnv->opcode != PC_CNV)
            return NULL;
        cg_type_t to = (cg_type_t)cnv->r;
        if (to != CG_TYPE_LONG && to != CG_TYPE_ULONG)
            return NULL;
        const cg_ir_node_t *pxa = cnv->next;
        if (!pxa || pxa->opcode != PC_PXA || (pxa->r != 0 && pxa->r != 1))
            return NULL;
        if (pxa->q != 1 && pxa->q != 2 && pxa->q != 4 && pxa->q != 8)
            return NULL;
        scale = pxa->q;
        unsig = (to == CG_TYPE_ULONG);
        gsub = pxa->r ? 1 : 0;
        at = pxa->next;
        which = (!gneg && !gsub && index_fits_y(unsig, scale, idx_off, idx_name)) ? 3 : 4;
    } else {
        return NULL;
    }
    if (!at)
        return NULL;
    int yform = (which == 1 || which == 3);
    const cg_ir_node_t *ind = at;
    if (ind->opcode == PC_IND && ind->q == 0 &&
        (cg_type_size(ind->optype) == 1 || cg_type_size(ind->optype) == 2) &&
        ind->next && ind->next->opcode == PC_RET &&
        !cg_type_is_long_sized(ind->next->optype) &&
        !cg_type_is_quad_sized(ind->next->optype) &&
        ind->next->optype != CG_TYPE_VOID) {
        materialize_global_ptr(e, n->str, far);
        if (which == 1)
            cg_emit_immediate(e, "LDY", (int)coff);
        else if (which == 2)
            adjust_scratch(e, coff);
        else if (which == 3)
            cg_emit_direct(e, "LDY", idx_off);
        else
            if (longix)
                emit_long_scaled_addr(e, 2, idx_off, idx_name, idx_far, scale, gsub);
            else
                emit_scaled_addr(e, 2, idx_off, idx_name, idx_far, scale, unsig, gneg, gsub);
        if (cg_type_size(ind->optype) == 1) {
            cg_emit_raw(e, "        SEP #$20");
            cg_emit_raw(e, yform ? "        LDA [$02],Y" : "        LDA [$02]");
            cg_emit_raw(e, "        REP #$20");
            cg_emit_immediate(e, "AND", 0x00FF);
        } else {
            cg_emit_raw(e, yform ? "        LDA [$02],Y" : "        LDA [$02]");
        }
        cg_emit_implied(e, "TAY");
        word_ret_in_y = 1;
        return (cg_ir_node_t *)ind;
    }
    const cg_ir_node_t *val = at;
    if (ind->opcode == PC_IND)
        return NULL;
    cg_ir_node_t *sto = NULL;
    unsigned imm = 0;
    int is_const = 0;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
        imm = (unsigned)val->operand.word_val & 0xFFFFu;
        cg_ir_node_t *use = val->next;
        imm = fold_word_const_run(imm, &use, NULL);
        sto = use;
        is_const = 1;
    } else if (direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far)) {
        sto = val->next;
    } else {
        return NULL;
    }
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    materialize_global_ptr(e, n->str, far);
    if (which == 2)
        adjust_scratch(e, coff);
    else if (which == 4) {
        if (longix)
            emit_long_scaled_addr(e, 2, idx_off, idx_name, idx_far, scale, gsub);
        else
            emit_scaled_addr(e, 2, idx_off, idx_name, idx_far, scale, unsig, gneg, gsub);
    }
    if (is_const)
        cg_emit_immediate(e, "LDA", (int)imm);
    else
        emit_cell_word(e, "LDA", src_name, src_off, src_far);
    if (which == 1)
        cg_emit_immediate(e, "LDY", (int)coff);
    else if (which == 3)
        cg_emit_direct(e, "LDY", idx_off);
    cg_emit_raw(e, yform ? "        STA [$02],Y" : "        STA [$02]");
    return sto;
}

/* A non-negative scaled constant fits in Y and leaves the pointer
 * in its slot. A negative constant is added into the $02 scratch
 * so the borrow reaches the bank. Y alone would treat it as a
 * large unsigned offset. */
static void emit_dp_const_base(cg_emitter_t *e, int ptr, int32_t coff) {
    cg_emit_direct(e, "LDA", ptr);
    cg_emit_direct(e, "STA", 2);
    cg_emit_direct(e, "LDA", ptr + 2);
    cg_emit_direct(e, "STA", 4);
    adjust_scratch(e, coff);
}

static void emit_indexed_mem(cg_emitter_t *e, const char *mnem, int ptr, int yform) {
    char buf[40];
    if (yform)
        snprintf(buf, sizeof(buf), "        %s [%d],Y", mnem, ptr);
    else
        snprintf(buf, sizeof(buf), "        %s [$02]", mnem);
    cg_emit_raw(e, buf);
}

static cg_ir_node_t *emit_dp_const_index(cg_emitter_t *e, int ptr, int32_t coff,
                                        const cg_ir_node_t *at, int local_size) {
    if (!at)
        return NULL;
    int yform = coff >= 0 && coff <= 65535;
    if (at->opcode == PC_IND && at->q == 0 &&
        (cg_type_size(at->optype) == 1 || cg_type_size(at->optype) == 2) &&
        at->next && at->next->opcode == PC_RET &&
        !cg_type_is_long_sized(at->next->optype) &&
        !cg_type_is_quad_sized(at->next->optype) &&
        at->next->optype != CG_TYPE_VOID) {
        int width = cg_type_size(at->optype);
        if (yform)
            cg_emit_immediate(e, "LDY", (int)coff);
        else
            emit_dp_const_base(e, ptr, coff);
        if (width == 1) {
            cg_emit_raw(e, "        SEP #$20");
            emit_indexed_mem(e, "LDA", ptr, yform);
            cg_emit_raw(e, "        REP #$20");
            cg_emit_immediate(e, "AND", 0x00FF);
        } else {
            emit_indexed_mem(e, "LDA", ptr, yform);
        }
        cg_emit_implied(e, "TAY");
        word_ret_in_y = 1;
        return (cg_ir_node_t *)at;
    }
    /* A store is the scaled address, then the word, then STO.
     * IND between them is the other shape. A byte store stays
     * the stack add. */
    const cg_ir_node_t *val = at;
    if (at->opcode == PC_IND) {
        if (at->q != 0 || cg_type_size(at->optype) != 2)
            return NULL;
        val = at->next;
    }
    if (!val)
        return NULL;
    cg_ir_node_t *sto = NULL;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    unsigned imm = 0;
    int is_const = 0;
    if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
        imm = (unsigned)val->operand.word_val & 0xFFFFu;
        cg_ir_node_t *use = val->next;
        imm = fold_word_const_run(imm, &use, NULL);
        sto = use;
        is_const = 1;
    } else if (direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far)) {
        sto = val->next;
    } else {
        return NULL;
    }
    if (sto && sto->opcode == PC_CNV && cg_type_size((cg_type_t)sto->r) == 2)
        sto = sto->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    if (!yform)
        emit_dp_const_base(e, ptr, coff);
    if (is_const)
        cg_emit_immediate(e, "LDA", (int)imm);
    else
        emit_cell_word(e, "LDA", src_name, src_off, src_far);
    if (yform)
        cg_emit_immediate(e, "LDY", (int)coff);
    emit_indexed_mem(e, "STA", ptr, yform);
    return sto;
}

static cg_ir_node_t *emit_dp_index(cg_emitter_t *e, const cg_ir_node_t *lod,
                                  int local_size) {
    {
        int pslot = 0;
        int32_t coff = 0;
        const cg_ir_node_t *at = NULL;
        if (dp_pointer_slot(lod, local_size, &pslot) && pslot >= 8 &&
            (global_const_index(lod->next, &coff, &at) ||
             long_const_index(lod->next, &coff, &at))) {
            cg_ir_node_t *done = emit_dp_const_index(e, pslot, coff, at, local_size);
            if (done)
                return done;
        }
    }
    {
        cg_ir_node_t *li = emit_dp_long_index(e, lod, local_size);
        if (li)
            return li;
    }
    int ptr = 0;
    int idx_off = 0;
    int idx_far = 0;
    int scale = 1;
    int unsig = 0;
    int neg = 0;
    int sub = 0;
    const char *idx_name = NULL;
    const cg_ir_node_t *ind = NULL;
    if (!index_match(lod, local_size, &ptr, &idx_off, &idx_name, &idx_far,
                     &scale, &unsig, &neg, &sub, &ind) || !ind)
        return NULL;
    int yform = !neg && !sub && index_fits_y(unsig, scale, idx_off, idx_name);
    /* A load is PXA then IND. A store is PXA, the value, then STO:
     * the indexed address is already the PXA result. */
    if (ind->opcode != PC_IND) {
        const cg_ir_node_t *val = ind;
        cg_ir_node_t *sto = NULL;
        int src_off = 0;
        int src_far = 0;
        const char *src_name = NULL;
        unsigned imm = 0;
        int is_const = 0;
        int width;
        if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
            imm = (unsigned)val->operand.word_val & 0xFFFFu;
            cg_ir_node_t *use = val->next;
            imm = fold_word_const_run(imm, &use, NULL);
            sto = use;
            is_const = 1;
        } else if (direct_word_cell(val, local_size, 0, &src_off, &src_name,
                                    &src_far)) {
            sto = val->next;
        } else {
            return NULL;
        }
        if (sto && sto->opcode == PC_CNV)
            sto = sto->next;
        if (!sto || sto->opcode != PC_STO)
            return NULL;
        width = cg_type_size(sto->optype);
        if (width != 1 && width != 2)
            return NULL;
        if (!yform)
            emit_scaled_addr(e, ptr, idx_off, idx_name, idx_far, scale, unsig, neg, sub);
        if (is_const)
            cg_emit_immediate(e, "LDA", (int)imm);
        else
            emit_cell_word(e, "LDA", src_name, src_off, src_far);
        if (yform)
            cg_emit_direct(e, "LDY", idx_off);
        if (width == 1)
            cg_emit_raw(e, "        SEP #$20");
        {
            char buf[40];
            if (yform)
                snprintf(buf, sizeof(buf), "        STA [%d],Y", ptr);
            else
                snprintf(buf, sizeof(buf), "        STA [$02]");
            cg_emit_raw(e, buf);
        }
        if (width == 1)
            cg_emit_raw(e, "        REP #$20");
        return sto;
    }
    if (ind->q != 0)
        return NULL;
    int width = cg_type_size(ind->optype);
    if (width != 1 && width != 2)
        return NULL;
    const cg_ir_node_t *next = ind->next;
    if (next && next->opcode == PC_RET &&
        !cg_type_is_long_sized(next->optype) &&
        !cg_type_is_quad_sized(next->optype) &&
        next->optype != CG_TYPE_VOID) {
        if (yform)
            cg_emit_direct(e, "LDY", idx_off);
        else
            emit_scaled_addr(e, ptr, idx_off, idx_name, idx_far, scale, unsig, neg, sub);
        char buf[40];
        if (width == 1) {
            cg_emit_raw(e, "        SEP #$20");
            if (yform)
                snprintf(buf, sizeof(buf), "        LDA [%d],Y", ptr);
            else
                snprintf(buf, sizeof(buf), "        LDA [$02]");
            cg_emit_raw(e, buf);
            cg_emit_raw(e, "        REP #$20");
            cg_emit_immediate(e, "AND", 0x00FF);
        } else if (yform) {
            snprintf(buf, sizeof(buf), "        LDA [%d],Y", ptr);
            cg_emit_raw(e, buf);
        } else {
            cg_emit_raw(e, "        LDA [$02]");
        }
        cg_emit_implied(e, "TAY");
        word_ret_in_y = 1;
        return (cg_ir_node_t *)ind;
    }
    const cg_ir_node_t *val = next;
    if (!val)
        return NULL;
    cg_ir_node_t *sto = NULL;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    unsigned imm = 0;
    int is_const = 0;
    if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
        imm = (unsigned)val->operand.word_val & 0xFFFFu;
        cg_ir_node_t *use = val->next;
        imm = fold_word_const_run(imm, &use, NULL);
        sto = use;
        is_const = 1;
    } else if (direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far)) {
        sto = val->next;
    } else {
        return NULL;
    }
    if (sto && sto->opcode == PC_CNV && cg_type_size((cg_type_t)sto->r) == width)
        sto = sto->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != width)
        return NULL;
    if (!yform)
        emit_scaled_addr(e, ptr, idx_off, idx_name, idx_far, scale, unsig, neg, sub);
    if (is_const)
        cg_emit_immediate(e, "LDA", (int)imm);
    else
        emit_cell_word(e, "LDA", src_name, src_off, src_far);
    if (yform)
        cg_emit_direct(e, "LDY", idx_off);
    if (width == 1)
        cg_emit_raw(e, "        SEP #$20");
    {
        char buf[40];
        if (yform)
            snprintf(buf, sizeof(buf), "        STA [%d],Y", ptr);
        else
            snprintf(buf, sizeof(buf), "        STA [$02]");
        cg_emit_raw(e, buf);
    }
    if (width == 1)
        cg_emit_raw(e, "        REP #$20");
    return sto;
}

/* A word loaded through that pointer and returned. LDA [dp]
 * then TAY leaves the word in Y. The loop still visits the
 * return, so the epilogue runs and moves Y back to A. A byte
 * return and a long return are the functions below. A non-zero
 * offset, a pointer past the page, and a global pointer stay
 * the copy. */
static cg_ir_node_t *emit_dp_ptr_word_return(cg_emitter_t *e,
                                            const cg_ir_node_t *lod,
                                            int local_size) {
    int off = 0;
    if (!dp_pointer_slot(lod, local_size, &off))
        return NULL;
    const cg_ir_node_t *ind = lod->next;
    if (!ind || ind->opcode != PC_IND || ind->q != 0)
        return NULL;
    if (cg_type_size(ind->optype) != 2)
        return NULL;
    const cg_ir_node_t *ret = ind->next;
    if (!ret || ret->opcode != PC_RET || cg_type_size(ret->optype) != 2)
        return NULL;
    char buf[40];
    snprintf(buf, sizeof(buf), "        LDA [%d]", off);
    cg_emit_raw(e, buf);
    cg_emit_implied(e, "TAY");
    word_ret_in_y = 1;
    return (cg_ir_node_t *)ind;
}

/* A byte loaded through that pointer and returned. The indirect
 * already widens with AND #$00FF, so the word in Y matches the
 * stack form. A pointer past the page and a global pointer stay
 * the copy. */
static cg_ir_node_t *emit_dp_ptr_byte_return(cg_emitter_t *e,
                                             const cg_ir_node_t *lod,
                                             int local_size) {
    int off = 0;
    if (!dp_pointer_slot(lod, local_size, &off))
        return NULL;
    const cg_ir_node_t *ind = lod->next;
    if (!ind || ind->opcode != PC_IND || ind->q != 0 ||
        cg_type_size(ind->optype) != 1)
        return NULL;
    const cg_ir_node_t *ret = ind->next;
    if (ret && ret->opcode == PC_CNV && cg_type_size((cg_type_t)ret->r) == 2)
        ret = ret->next;
    if (!ret || ret->opcode != PC_RET || cg_type_is_long_sized(ret->optype) ||
        cg_type_is_quad_sized(ret->optype) || ret->optype == CG_TYPE_VOID)
        return NULL;
    cg_emit_raw(e, "        SEP #$20");
    char buf[40];
    snprintf(buf, sizeof(buf), "        LDA [%d]", off);
    cg_emit_raw(e, buf);
    cg_emit_raw(e, "        REP #$20");
    cg_emit_immediate(e, "AND", 0x00FF);
    cg_emit_implied(e, "TAY");
    word_ret_in_y = 1;
    return (cg_ir_node_t *)(ret == ind->next ? ind : ind->next);
}

/* A long loaded through that pointer and returned. The high word
 * is read first into X, then the low word into Y. The epilogue
 * keeps both. A pointer past the page and a global pointer stay
 * the copy. */
static cg_ir_node_t *emit_dp_ptr_long_return(cg_emitter_t *e,
                                             const cg_ir_node_t *lod,
                                             int local_size) {
    int off = 0;
    if (!dp_pointer_slot(lod, local_size, &off))
        return NULL;
    const cg_ir_node_t *ind = lod->next;
    if (!ind || ind->opcode != PC_IND || ind->q != 0 ||
        !cg_type_is_long_sized(ind->optype))
        return NULL;
    const cg_ir_node_t *ret = ind->next;
    if (!ret || ret->opcode != PC_RET || !cg_type_is_long_sized(ret->optype))
        return NULL;
    cg_emit_raw(e, "        LDY #$0002");
    char buf[40];
    snprintf(buf, sizeof(buf), "        LDA [%d],Y", off);
    cg_emit_raw(e, buf);
    cg_emit_implied(e, "TAX");
    snprintf(buf, sizeof(buf), "        LDA [%d]", off);
    cg_emit_raw(e, buf);
    cg_emit_implied(e, "TAY");
    long_ret_ready = 1;
    return (cg_ir_node_t *)ind;
}

/* `p->field` is a direct-page pointer plus a word constant, then a
 * word load or store at offset 0. The add rewrites only the low
 * word of a stack copy, so a pointer whose low half is within the
 * offset of $FFFF reads the wrong bank. Y is added to the 24-bit
 * address by LDA/STA [dp],Y, and the pointer stays in its slot.
 * A zero offset, an offset that does not fit in Y, a long add, a
 * pointer past the page, and a global pointer stay the copy. */
static int const_word_add(const cg_ir_node_t *node, unsigned *imm_out,
                          const cg_ir_node_t **after) {
    if (!node || node->opcode != PC_LDC || !cg_type_is_word_sized(node->optype))
        return 0;
    unsigned imm = (unsigned)node->operand.word_val & 0xFFFFu;
    cg_ir_node_t *use = node->next;
    imm = fold_word_const_run(imm, &use, NULL);
    if (!use || use->opcode != PC_ADI ||
        (cg_type_size(use->optype) != 2 && cg_type_size(use->optype) != 4))
        return 0;
    if (imm == 0 || imm > 0xFFFFu)
        return 0;
    *imm_out = imm;
    *after = use->next;
    return 1;
}

static int field_word_offset(const cg_ir_node_t *lod, int local_size,
                             int *ptr_off, unsigned *imm_out,
                             const cg_ir_node_t **after) {
    if (!dp_pointer_slot(lod, local_size, ptr_off))
        return 0;
    return const_word_add(lod->next, imm_out, after);
}

/* The address of a local or parameter, plus a word constant, is a
 * frame slot. `s.b` does not need a pointer. A global address and
 * an offset that wraps the 16-bit frame stay the stack add. */
static int frame_field_slot(const cg_ir_node_t *n, int local_size, int *slot,
                            const cg_ir_node_t **after) {
    int base;
    unsigned imm = 0;
    if (!n)
        return 0;
    if (n->opcode == PC_LLA) {
        if (n->q < 0)
            return 0;
        base = n->q;
    } else if (n->opcode == PC_LAP) {
        base = local_size + 4 + n->q;
        if (base < 0)
            return 0;
    } else {
        return 0;
    }
    if (!const_word_add(n->next, &imm, after))
        return 0;
    if ((unsigned)base + imm > 0xFFFFu)
        return 0;
    *slot = base + (int)imm;
    return 1;
}

static void emit_field_y(cg_emitter_t *e, int ptr_off, unsigned imm, int store) {
    cg_emit_immediate(e, "LDY", (int)imm);
    char buf[40];
    snprintf(buf, sizeof(buf), "        %s [%d],Y", store ? "STA" : "LDA", ptr_off);
    cg_emit_raw(e, buf);
}

static cg_ir_node_t *emit_dp_field_word_return(cg_emitter_t *e,
                                               const cg_ir_node_t *lod,
                                               int local_size) {
    int ptr_off = 0;
    unsigned imm = 0;
    const cg_ir_node_t *next = NULL;
    if (!field_word_offset(lod, local_size, &ptr_off, &imm, &next))
        return NULL;
    if (!next || next->opcode != PC_IND || next->q != 0 ||
        cg_type_size(next->optype) != 2)
        return NULL;
    const cg_ir_node_t *ret = next->next;
    if (!ret || ret->opcode != PC_RET || cg_type_size(ret->optype) != 2)
        return NULL;
    emit_field_y(e, ptr_off, imm, 0);
    cg_emit_implied(e, "TAY");
    word_ret_in_y = 1;
    return (cg_ir_node_t *)next;
}

static cg_ir_node_t *emit_dp_field_word_store(cg_emitter_t *e,
                                              const cg_ir_node_t *lod,
                                              int local_size) {
    int ptr_off = 0;
    unsigned imm = 0;
    const cg_ir_node_t *val = NULL;
    if (!field_word_offset(lod, local_size, &ptr_off, &imm, &val) || !val)
        return NULL;
    if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
        unsigned bits = (unsigned)val->operand.word_val & 0xFFFFu;
        cg_ir_node_t *use = val->next;
        bits = fold_word_const_run(bits, &use, NULL);
        if (!use || use->opcode != PC_STO || cg_type_size(use->optype) != 2)
            return NULL;
        cg_emit_immediate(e, "LDA", (int)bits);
        emit_field_y(e, ptr_off, imm, 1);
        return use;
    }
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    if (!direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far))
        return NULL;
    cg_ir_node_t *sto = val->next;
    while (sto && sto->opcode == PC_CNV &&
           cg_type_size((cg_type_t)sto->q) == 2 &&
           cg_type_size((cg_type_t)sto->r) == 2)
        sto = sto->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    /* A wide cell load spends Y. The field index is set after it. */
    emit_cell_word(e, "LDA", src_name, src_off, src_far);
    emit_field_y(e, ptr_off, imm, 1);
    return sto;
}

static cg_ir_node_t *skip_to_byte_store(cg_ir_node_t *n) {
    while (n && n->opcode == PC_CNV &&
           (cg_type_size((cg_type_t)n->r) == 1 ||
            cg_type_size((cg_type_t)n->r) == 2))
        n = n->next;
    if (!n || n->opcode != PC_STO || cg_type_size(n->optype) != 1)
        return NULL;
    return n;
}

static cg_ir_node_t *emit_dp_field_byte_return(cg_emitter_t *e,
                                               const cg_ir_node_t *lod,
                                               int local_size) {
    int ptr_off = 0;
    unsigned imm = 0;
    const cg_ir_node_t *next = NULL;
    if (!field_word_offset(lod, local_size, &ptr_off, &imm, &next))
        return NULL;
    if (!next || next->opcode != PC_IND || next->q != 0 ||
        cg_type_size(next->optype) != 1)
        return NULL;
    const cg_ir_node_t *ret = next->next;
    if (ret && ret->opcode == PC_CNV && cg_type_size((cg_type_t)ret->r) == 2)
        ret = ret->next;
    if (!ret || ret->opcode != PC_RET)
        return NULL;
    if (cg_type_is_long_sized(ret->optype) || cg_type_is_quad_sized(ret->optype) ||
        ret->optype == CG_TYPE_VOID)
        return NULL;
    cg_emit_immediate(e, "LDY", (int)imm);
    cg_emit_raw(e, "        SEP #$20");
    char buf[40];
    snprintf(buf, sizeof(buf), "        LDA [%d],Y", ptr_off);
    cg_emit_raw(e, buf);
    cg_emit_raw(e, "        REP #$20");
    cg_emit_immediate(e, "AND", 0x00FF);
    cg_emit_implied(e, "TAY");
    word_ret_in_y = 1;
    return (cg_ir_node_t *)(ret == next->next ? next : next->next);
}

static void emit_low_byte_in_a(cg_emitter_t *e, const cg_ir_node_t *val,
                               int local_size) {
    if (cg_type_size(val->optype) == 1 &&
        (val->opcode == PC_LOD || val->opcode == PC_LOP)) {
        int off = val->opcode == PC_LOD ? val->q : local_size + 4 + val->q;
        emit_local_load_byte(e, off);
        return;
    }
    if (cg_type_size(val->optype) == 1 && val->opcode == PC_LDO && val->str) {
        cg_emit_raw(e, "        SEP #$20");
        if (val->s)
            cg_emit_absolute_far(e, "LDA", val->str);
        else
            cg_emit_absolute(e, "LDA", val->str);
        cg_emit_raw(e, "        REP #$20");
        cg_emit_immediate(e, "AND", 0x00FF);
        return;
    }
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    if (direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far))
        emit_cell_word(e, "LDA", src_name, src_off, src_far);
}

static cg_ir_node_t *emit_dp_field_byte_store(cg_emitter_t *e,
                                              const cg_ir_node_t *lod,
                                              int local_size) {
    int ptr_off = 0;
    unsigned imm = 0;
    const cg_ir_node_t *val = NULL;
    if (!field_word_offset(lod, local_size, &ptr_off, &imm, &val) || !val)
        return NULL;
    cg_ir_node_t *sto;
    if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
        unsigned bits = (unsigned)val->operand.word_val & 0xFFFFu;
        cg_ir_node_t *use = val->next;
        bits = fold_word_const_run(bits, &use, NULL);
        sto = skip_to_byte_store(use);
        if (!sto)
            return NULL;
        cg_emit_immediate(e, "LDA", (int)(bits & 0xFF));
    } else {
        cg_ir_node_t *use = val->next;
        sto = skip_to_byte_store(use);
        if (!sto)
            return NULL;
        if (cg_type_size(val->optype) != 1 && cg_type_size(val->optype) != 2)
            return NULL;
        if (val->opcode != PC_LOD && val->opcode != PC_LOP &&
            val->opcode != PC_LDO)
            return NULL;
        emit_low_byte_in_a(e, val, local_size);
    }
    cg_emit_immediate(e, "LDY", (int)imm);
    cg_emit_raw(e, "        SEP #$20");
    char buf[40];
    snprintf(buf, sizeof(buf), "        STA [%d],Y", ptr_off);
    cg_emit_raw(e, buf);
    cg_emit_raw(e, "        REP #$20");
    return sto;
}

static cg_ir_node_t *emit_frame_field_return(cg_emitter_t *e,
                                             const cg_ir_node_t *addr,
                                             int local_size) {
    int slot = 0;
    const cg_ir_node_t *next = NULL;
    if (!frame_field_slot(addr, local_size, &slot, &next))
        return NULL;
    if (!next || next->opcode != PC_IND || next->q != 0 ||
        cg_type_size(next->optype) != 2)
        return NULL;
    const cg_ir_node_t *ret = next->next;
    if (!ret || ret->opcode != PC_RET || cg_type_size(ret->optype) != 2)
        return NULL;
    emit_local_load_word(e, slot);
    cg_emit_implied(e, "TAY");
    word_ret_in_y = 1;
    return (cg_ir_node_t *)next;
}

static cg_ir_node_t *emit_frame_field_store(cg_emitter_t *e,
                                            const cg_ir_node_t *addr,
                                            int local_size) {
    int slot = 0;
    const cg_ir_node_t *val = NULL;
    if (!frame_field_slot(addr, local_size, &slot, &val) || !val)
        return NULL;
    if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
        unsigned bits = (unsigned)val->operand.word_val & 0xFFFFu;
        cg_ir_node_t *use = val->next;
        bits = fold_word_const_run(bits, &use, NULL);
        if (!use || use->opcode != PC_STO || cg_type_size(use->optype) != 2)
            return NULL;
        cg_emit_immediate(e, "LDA", (int)bits);
        emit_local_store_word(e, slot);
        return use;
    }
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    if (!direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far))
        return NULL;
    cg_ir_node_t *sto = val->next;
    while (sto && sto->opcode == PC_CNV &&
           cg_type_size((cg_type_t)sto->q) == 2 &&
           cg_type_size((cg_type_t)sto->r) == 2)
        sto = sto->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    emit_cell_word(e, "LDA", src_name, src_off, src_far);
    emit_local_store_word(e, slot);
    return sto;
}

static int long_slot(const cg_ir_node_t *n, int local_size, int *off,
                     const char **name, int *far) {
    if (!n || !cg_type_is_long_sized(n->optype))
        return 0;
    if (n->opcode == PC_LOD) {
        if (n->q < 0 || n->q > 253)
            return 0;
        *off = n->q;
        *name = NULL;
        *far = 0;
        return 1;
    }
    if (n->opcode == PC_LOP) {
        int o = local_size + 4 + n->q;
        if (o < 0 || o > 253)
            return 0;
        *off = o;
        *name = NULL;
        *far = 0;
        return 1;
    }
    if (n->opcode == PC_LDO && n->str) {
        *off = 0;
        *name = n->str;
        *far = n->s ? 1 : 0;
        return 1;
    }
    return 0;
}

/* A long index already holds its high word. Scale that pair, then
 * add it to the pointer. A subtract negates the scaled pair first.
 * The low word is parked in X before the high word is written to
 * $06, so an index that lives at $06 is still intact. */
static int long_index_match(const cg_ir_node_t *ix, int local_size,
                            int *idx_off, const char **idx_name, int *idx_far,
                            int *scale, int *sub, const cg_ir_node_t **after) {
    if (!ix || (ix->optype != CG_TYPE_LONG && ix->optype != CG_TYPE_ULONG))
        return 0;
    if (!long_slot(ix, local_size, idx_off, idx_name, idx_far))
        return 0;
    if (!*idx_name && *idx_off < 8)
        return 0;
    const cg_ir_node_t *pxa = ix->next;
    if (!pxa || pxa->opcode != PC_PXA || (pxa->r != 0 && pxa->r != 1))
        return 0;
    if (pxa->q != 1 && pxa->q != 2 && pxa->q != 4 && pxa->q != 8)
        return 0;
    *scale = pxa->q;
    *sub = pxa->r ? 1 : 0;
    *after = pxa->next;
    return 1;
}

static void emit_long_scaled_addr(cg_emitter_t *e, int ptr, int idx_off,
                                  const char *idx_name, int idx_far,
                                  int scale, int sub) {
    emit_named_half(e, "LDA", idx_name, idx_off, idx_far, 0);
    cg_emit_implied(e, "TAX");
    emit_named_half(e, "LDA", idx_name, idx_off, idx_far, 2);
    cg_emit_direct(e, "STA", 6);
    cg_emit_implied(e, "TXA");
    {
        int shift = 0;
        int i;
        while (shift < 16 && (1 << shift) < scale)
            shift++;
        for (i = 0; i < shift; i++) {
            cg_emit_implied(e, "ASL A");
            cg_emit_direct(e, "ROL", 6);
        }
    }
    if (sub) {
        cg_emit_immediate(e, "EOR", 0xFFFF);
        cg_emit_implied(e, "SEC");
        cg_emit_immediate(e, "ADC", 0);
        cg_emit_implied(e, "TAX");
        cg_emit_direct(e, "LDA", 6);
        cg_emit_immediate(e, "EOR", 0xFFFF);
        cg_emit_immediate(e, "ADC", 0);
        cg_emit_direct(e, "STA", 6);
        cg_emit_implied(e, "TXA");
    }
    cg_emit_implied(e, "CLC");
    cg_emit_direct(e, "ADC", ptr);
    cg_emit_direct(e, "STA", 2);
    cg_emit_direct(e, "LDA", ptr + 2);
    cg_emit_direct(e, "ADC", 6);
    cg_emit_direct(e, "STA", 4);
}

static cg_ir_node_t *emit_dp_long_index(cg_emitter_t *e, const cg_ir_node_t *lod,
                                       int local_size) {
    int ptr = 0;
    int idx_off = 0;
    int idx_far = 0;
    int scale = 1;
    int sub = 0;
    const char *idx_name = NULL;
    const cg_ir_node_t *at = NULL;
    if (!dp_pointer_slot(lod, local_size, &ptr) || ptr < 8)
        return NULL;
    if (!lod->next ||
        (lod->next->optype != CG_TYPE_LONG && lod->next->optype != CG_TYPE_ULONG))
        return NULL;
    if (!long_index_match(lod->next, local_size, &idx_off, &idx_name, &idx_far,
                          &scale, &sub, &at) || !at)
        return NULL;
    if (at->opcode == PC_IND && at->q == 0 &&
        (cg_type_size(at->optype) == 1 || cg_type_size(at->optype) == 2) &&
        at->next && at->next->opcode == PC_RET &&
        !cg_type_is_long_sized(at->next->optype) &&
        !cg_type_is_quad_sized(at->next->optype) &&
        at->next->optype != CG_TYPE_VOID) {
        emit_long_scaled_addr(e, ptr, idx_off, idx_name, idx_far, scale, sub);
        if (cg_type_size(at->optype) == 1) {
            cg_emit_raw(e, "        SEP #$20");
            cg_emit_raw(e, "        LDA [$02]");
            cg_emit_raw(e, "        REP #$20");
            cg_emit_immediate(e, "AND", 0x00FF);
        } else {
            cg_emit_raw(e, "        LDA [$02]");
        }
        cg_emit_implied(e, "TAY");
        word_ret_in_y = 1;
        return (cg_ir_node_t *)at;
    }
    const cg_ir_node_t *val = at;
    if (at->opcode == PC_IND) {
        if (at->q != 0 || cg_type_size(at->optype) != 2)
            return NULL;
        val = at->next;
    }
    if (!val)
        return NULL;
    cg_ir_node_t *sto = NULL;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    unsigned imm = 0;
    int is_const = 0;
    if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
        imm = (unsigned)val->operand.word_val & 0xFFFFu;
        cg_ir_node_t *use = val->next;
        imm = fold_word_const_run(imm, &use, NULL);
        sto = use;
        is_const = 1;
    } else if (direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far)) {
        if (!src_name && src_off < 8)
            return NULL;
        sto = val->next;
    } else {
        return NULL;
    }
    if (sto && sto->opcode == PC_CNV && cg_type_size((cg_type_t)sto->r) == 2)
        sto = sto->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    emit_long_scaled_addr(e, ptr, idx_off, idx_name, idx_far, scale, sub);
    if (is_const)
        cg_emit_immediate(e, "LDA", (int)imm);
    else
        emit_cell_word(e, "LDA", src_name, src_off, src_far);
    cg_emit_raw(e, "        STA [$02]");
    return sto;
}

static void emit_named_half(cg_emitter_t *e, const char *mnem, const char *name,
                            int offset, int far, int plus) {
    if (name) {
        char label[256];
        if (plus)
            snprintf(label, sizeof(label), "%s+%d", name, plus);
        else
            snprintf(label, sizeof(label), "%s", name);
        if (far)
            cg_emit_absolute_far(e, mnem, label);
        else
            cg_emit_absolute(e, mnem, label);
    } else if (strcmp(mnem, "LDA") == 0) {
        emit_local_load_word(e, offset + plus);
    } else {
        emit_local_store_word(e, offset + plus);
    }
}

static void emit_indexed_half(cg_emitter_t *e, int ptr, unsigned disp, int store) {
    cg_emit_immediate(e, "LDY", (int)disp);
    char buf[40];
    snprintf(buf, sizeof(buf), "        %s [%d],Y", store ? "STA" : "LDA", ptr);
    cg_emit_raw(e, buf);
}

static int field_long_disp(unsigned imm) {
    return imm <= 0xFFFEu;
}

/* *s.p and *b->p. The pointer field is a frame slot, or a Y index
 * on a direct-page pointer. Those four bytes are parked in $02 and
 * the word or byte is read or written there. Adding the field
 * offset to the low word of a stack copy drops a carry into the bank. */
static cg_ir_node_t *emit_ptr_field_deref(cg_emitter_t *e, const cg_ir_node_t *base,
                                         int local_size, int param_size) {
    int frame = 0;
    int ptr = 0;
    unsigned disp = 0;
    const cg_ir_node_t *loaded = NULL;
    int use_frame = 0;
    if (frame_field_slot(base, local_size, &frame, &loaded)) {
        if (frame > 65533)
            return NULL;
        if (frame > 255 && local_size + param_size + 6 <= 255)
            return NULL;
        use_frame = 1;
    } else if (field_word_offset(base, local_size, &ptr, &disp, &loaded)) {
        if (!field_long_disp(disp))
            return NULL;
    } else {
        return NULL;
    }
    if (!loaded || loaded->opcode != PC_IND || loaded->q != 0 ||
        !cg_type_is_long_sized(loaded->optype))
        return NULL;
    const cg_ir_node_t *use = loaded->next;
    if (!use)
        return NULL;

    int is_ret = 0;
    int width = 0;
    cg_ir_node_t *end = NULL;
    int is_const = 0;
    unsigned imm = 0;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    if (use->opcode == PC_IND && use->q == 0 &&
        (cg_type_size(use->optype) == 1 || cg_type_size(use->optype) == 2)) {
        const cg_ir_node_t *ret = use->next;
        if (ret && ret->opcode == PC_CNV && cg_type_size((cg_type_t)ret->r) == 2)
            ret = ret->next;
        if (!ret || ret->opcode != PC_RET ||
            cg_type_is_long_sized(ret->optype) ||
            cg_type_is_quad_sized(ret->optype) ||
            ret->optype == CG_TYPE_VOID)
            return NULL;
        is_ret = 1;
        width = cg_type_size(use->optype);
        end = (cg_ir_node_t *)use;
    } else {
        const cg_ir_node_t *val = use;
        cg_ir_node_t *sto = NULL;
        if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
            imm = (unsigned)val->operand.word_val & 0xFFFFu;
            cg_ir_node_t *folded = val->next;
            imm = fold_word_const_run(imm, &folded, NULL);
            sto = folded;
            is_const = 1;
        } else if (direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far)) {
            if (!src_name && src_off < 8)
                return NULL;
            sto = val->next;
        } else {
            return NULL;
        }
        if (sto && sto->opcode == PC_CNV && cg_type_size((cg_type_t)sto->r) == 2)
            sto = sto->next;
        if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
            return NULL;
        width = 2;
        end = sto;
    }

    if (use_frame) {
        emit_local_load_word(e, frame + 2);
        cg_emit_implied(e, "TAX");
        emit_local_load_word(e, frame);
        cg_emit_direct(e, "STA", 2);
        cg_emit_implied(e, "TXA");
        cg_emit_direct(e, "STA", 4);
    } else {
        emit_indexed_half(e, ptr, disp + 2, 0);
        cg_emit_direct(e, "STA", 4);
        emit_indexed_half(e, ptr, disp, 0);
        cg_emit_direct(e, "STA", 2);
    }

    if (is_ret) {
        if (width == 1) {
            cg_emit_raw(e, "        SEP #$20");
            cg_emit_raw(e, "        LDA [$02]");
            cg_emit_raw(e, "        REP #$20");
            cg_emit_immediate(e, "AND", 0x00FF);
        } else {
            cg_emit_raw(e, "        LDA [$02]");
        }
        cg_emit_implied(e, "TAY");
        word_ret_in_y = 1;
        return end;
    }
    if (is_const)
        cg_emit_immediate(e, "LDA", (int)imm);
    else
        emit_cell_word(e, "LDA", src_name, src_off, src_far);
    cg_emit_raw(e, "        STA [$02]");
    (void)width;
    return end;
}

static cg_ir_node_t *emit_dp_field_long_return(cg_emitter_t *e,
                                               const cg_ir_node_t *lod,
                                               int local_size) {
    int ptr_off = 0;
    unsigned imm = 0;
    const cg_ir_node_t *next = NULL;
    if (!field_word_offset(lod, local_size, &ptr_off, &imm, &next))
        return NULL;
    if (!field_long_disp(imm))
        return NULL;
    if (!next || next->opcode != PC_IND || next->q != 0 ||
        !cg_type_is_long_sized(next->optype))
        return NULL;
    const cg_ir_node_t *ret = next->next;
    if (!ret || ret->opcode != PC_RET || !cg_type_is_long_sized(ret->optype))
        return NULL;
    emit_indexed_half(e, ptr_off, imm + 2, 0);
    cg_emit_implied(e, "TAX");
    emit_indexed_half(e, ptr_off, imm, 0);
    cg_emit_implied(e, "TAY");
    long_ret_ready = 1;
    return (cg_ir_node_t *)next;
}

static cg_ir_node_t *emit_dp_field_long_store(cg_emitter_t *e,
                                              const cg_ir_node_t *lod,
                                              int local_size) {
    int ptr_off = 0;
    unsigned imm = 0;
    const cg_ir_node_t *val = NULL;
    if (!field_word_offset(lod, local_size, &ptr_off, &imm, &val) || !val)
        return NULL;
    if (!field_long_disp(imm))
        return NULL;
    if (val->opcode == PC_LDC && cg_type_is_long_sized(val->optype)) {
        cg_ir_node_t *sto = val->next;
        if (!sto || sto->opcode != PC_STO || !cg_type_is_long_sized(sto->optype))
            return NULL;
        uint32_t bits = (uint32_t)val->operand.long_val;
        cg_emit_immediate(e, "LDA", (int)(bits & 0xFFFF));
        emit_indexed_half(e, ptr_off, imm, 1);
        cg_emit_immediate(e, "LDA", (int)((bits >> 16) & 0xFFFF));
        emit_indexed_half(e, ptr_off, imm + 2, 1);
        return sto;
    }
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    if (!long_slot(val, local_size, &src_off, &src_name, &src_far))
        return NULL;
    cg_ir_node_t *sto = val->next;
    if (!sto || sto->opcode != PC_STO || !cg_type_is_long_sized(sto->optype))
        return NULL;
    if (!src_name && src_off < ptr_off + 4 && ptr_off < src_off + 4)
        return NULL;
    emit_named_half(e, "LDA", src_name, src_off, src_far, 0);
    emit_indexed_half(e, ptr_off, imm, 1);
    emit_named_half(e, "LDA", src_name, src_off, src_far, 2);
    emit_indexed_half(e, ptr_off, imm + 2, 1);
    return sto;
}

static cg_ir_node_t *emit_frame_field_long_return(cg_emitter_t *e,
                                                  const cg_ir_node_t *addr,
                                                  int local_size) {
    int slot = 0;
    const cg_ir_node_t *next = NULL;
    if (!frame_field_slot(addr, local_size, &slot, &next))
        return NULL;
    if (slot > 65533)
        return NULL;
    if (!next || next->opcode != PC_IND || next->q != 0 ||
        !cg_type_is_long_sized(next->optype))
        return NULL;
    const cg_ir_node_t *ret = next->next;
    if (!ret || ret->opcode != PC_RET || !cg_type_is_long_sized(ret->optype))
        return NULL;
    emit_local_load_word(e, slot + 2);
    cg_emit_implied(e, "TAX");
    emit_local_load_word(e, slot);
    cg_emit_implied(e, "TAY");
    long_ret_ready = 1;
    return (cg_ir_node_t *)next;
}

static cg_ir_node_t *emit_frame_field_long_store(cg_emitter_t *e,
                                                 const cg_ir_node_t *addr,
                                                 int local_size) {
    int slot = 0;
    const cg_ir_node_t *val = NULL;
    if (!frame_field_slot(addr, local_size, &slot, &val) || !val)
        return NULL;
    if (slot > 65533)
        return NULL;
    if (val->opcode == PC_LDC && cg_type_is_long_sized(val->optype)) {
        cg_ir_node_t *sto = val->next;
        if (!sto || sto->opcode != PC_STO || !cg_type_is_long_sized(sto->optype))
            return NULL;
        uint32_t bits = (uint32_t)val->operand.long_val;
        cg_emit_immediate(e, "LDA", (int)(bits & 0xFFFF));
        emit_local_store_word(e, slot);
        cg_emit_immediate(e, "LDA", (int)((bits >> 16) & 0xFFFF));
        emit_local_store_word(e, slot + 2);
        return sto;
    }
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    if (!long_slot(val, local_size, &src_off, &src_name, &src_far))
        return NULL;
    cg_ir_node_t *sto = val->next;
    if (!sto || sto->opcode != PC_STO || !cg_type_is_long_sized(sto->optype))
        return NULL;
    if (!src_name && src_off < slot + 4 && slot < src_off + 4)
        return NULL;
    emit_named_half(e, "LDA", src_name, src_off, src_far, 0);
    emit_local_store_word(e, slot);
    emit_named_half(e, "LDA", src_name, src_off, src_far, 2);
    emit_local_store_word(e, slot + 2);
    return sto;
}

static int field_quad_disp(unsigned imm) {
    return imm <= 0xFFF9u;
}

static int quad_slot(const cg_ir_node_t *n, int local_size, int *off,
                     const char **name, int *far) {
    if (!n || !cg_type_is_quad_sized(n->optype))
        return 0;
    if (n->opcode == PC_LOD) {
        if (n->q < 0 || n->q > 65535 - 6)
            return 0;
        *off = n->q;
        *name = NULL;
        *far = 0;
        return 1;
    }
    if (n->opcode == PC_LOP) {
        int o = local_size + 4 + n->q;
        if (o < 0 || o > 65535 - 6)
            return 0;
        *off = o;
        *name = NULL;
        *far = 0;
        return 1;
    }
    if (n->opcode == PC_LDO && n->str) {
        *off = 0;
        *name = n->str;
        *far = n->s ? 1 : 0;
        return 1;
    }
    return 0;
}

static void emit_quad_words(cg_emitter_t *e, uint64_t bits, int frame, int ptr,
                            unsigned disp) {
    int i;
    for (i = 0; i < 4; i++) {
        cg_emit_immediate(e, "LDA", (int)((bits >> (16 * i)) & 0xFFFF));
        if (frame)
            emit_local_store_word(e, frame + 2 * i);
        else
            emit_indexed_half(e, ptr, disp + (unsigned)(2 * i), 1);
    }
}

static cg_ir_node_t *emit_dp_field_quad_store(cg_emitter_t *e,
                                              const cg_ir_node_t *lod,
                                              int local_size) {
    int ptr_off = 0;
    unsigned imm = 0;
    const cg_ir_node_t *val = NULL;
    int i;
    if (!field_word_offset(lod, local_size, &ptr_off, &imm, &val) || !val)
        return NULL;
    if (!field_quad_disp(imm))
        return NULL;
    if (val->opcode == PC_LDC && cg_type_is_quad_sized(val->optype)) {
        cg_ir_node_t *sto = val->next;
        if (!sto || sto->opcode != PC_STO || !cg_type_is_quad_sized(sto->optype))
            return NULL;
        emit_quad_words(e, (uint64_t)val->operand.quad_val, 0, ptr_off, imm);
        return sto;
    }
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    if (!quad_slot(val, local_size, &src_off, &src_name, &src_far))
        return NULL;
    cg_ir_node_t *sto = val->next;
    if (!sto || sto->opcode != PC_STO || !cg_type_is_quad_sized(sto->optype))
        return NULL;
    if (!src_name && src_off < ptr_off + 4 && ptr_off < src_off + 8)
        return NULL;
    for (i = 0; i < 4; i++) {
        emit_named_half(e, "LDA", src_name, src_off, src_far, 2 * i);
        emit_indexed_half(e, ptr_off, imm + (unsigned)(2 * i), 1);
    }
    return sto;
}

static cg_ir_node_t *emit_frame_field_quad_store(cg_emitter_t *e,
                                                 const cg_ir_node_t *addr,
                                                 int local_size) {
    int slot = 0;
    const cg_ir_node_t *val = NULL;
    int i;
    if (!frame_field_slot(addr, local_size, &slot, &val) || !val)
        return NULL;
    if (slot > 65535 - 6)
        return NULL;
    if (val->opcode == PC_LDC && cg_type_is_quad_sized(val->optype)) {
        cg_ir_node_t *sto = val->next;
        if (!sto || sto->opcode != PC_STO || !cg_type_is_quad_sized(sto->optype))
            return NULL;
        emit_quad_words(e, (uint64_t)val->operand.quad_val, slot, 0, 0);
        return sto;
    }
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    if (!quad_slot(val, local_size, &src_off, &src_name, &src_far))
        return NULL;
    cg_ir_node_t *sto = val->next;
    if (!sto || sto->opcode != PC_STO || !cg_type_is_quad_sized(sto->optype))
        return NULL;
    if (!src_name && src_off < slot + 8 && slot < src_off + 8)
        return NULL;
    for (i = 0; i < 4; i++) {
        emit_named_half(e, "LDA", src_name, src_off, src_far, 2 * i);
        emit_local_store_word(e, slot + 2 * i);
    }
    return sto;
}

/* *d = p->field. Both pointers already live in the direct page.
 * Each word is loaded with the field index, then stored with the
 * destination index. */
static cg_ir_node_t *emit_dp_field_quad_copy(cg_emitter_t *e,
                                             const cg_ir_node_t *dst,
                                             int local_size) {
    int dst_off = 0;
    int src_off = 0;
    unsigned imm = 0;
    const cg_ir_node_t *ind = NULL;
    int i;
    if (!dp_pointer_slot(dst, local_size, &dst_off))
        return NULL;
    const cg_ir_node_t *src = dst->next;
    if (!dp_pointer_slot(src, local_size, &src_off))
        return NULL;
    if (!const_word_add(src->next, &imm, &ind) || !field_quad_disp(imm))
        return NULL;
    if (!ind || ind->opcode != PC_IND || ind->q != 0 ||
        !cg_type_is_quad_sized(ind->optype))
        return NULL;
    cg_ir_node_t *sto = ind->next;
    if (!sto || sto->opcode != PC_STO || !cg_type_is_quad_sized(sto->optype))
        return NULL;
    for (i = 0; i < 4; i++) {
        emit_indexed_half(e, src_off, imm + (unsigned)(2 * i), 0);
        emit_indexed_half(e, dst_off, (unsigned)(2 * i), 1);
    }
    return sto;
}

static int widen_low(cg_type_t from, unsigned bits, unsigned *low, unsigned *high) {
    bits &= 0xFFFFu;
    if (from == CG_TYPE_BYTE || from == CG_TYPE_UBYTE)
        bits &= 0xFFu;
    if (from == CG_TYPE_BYTE && (bits & 0x80u))
        bits |= 0xFF00u;
    *low = bits;
    if ((from == CG_TYPE_WORD || from == CG_TYPE_BYTE) && (bits & 0x8000u))
        *high = 0xFFFFu;
    else
        *high = 0;
    return 1;
}

static void emit_byte_to_word(cg_emitter_t *e) {
    int sx = cg_lbl_id++;
    cg_emit_immediate(e, "AND", 0x00FF);
    cg_emit_immediate(e, "CMP", 0x0080);
    cg_emit_bcc_over(e, sx);
    cg_emit_immediate(e, "ORA", 0xFF00);
    cg_emit_lbl(e, "SX", sx);
}

static void emit_runtime_quad_high(cg_emitter_t *e, cg_type_t from) {
    if (from == CG_TYPE_WORD || from == CG_TYPE_BYTE) {
        int sx = cg_lbl_id++;
        cg_emit_implied(e, "TAX");
        cg_emit_immediate(e, "LDA", 0);
        cg_emit_raw(e, "        CPX #$8000");
        cg_emit_bcc_over(e, sx);
        cg_emit_immediate(e, "LDA", 0xFFFF);
        cg_emit_lbl(e, "SX", sx);
    } else {
        cg_emit_immediate(e, "LDA", 0);
    }
}

static void store_one_word(cg_emitter_t *e, int frame, int ptr, unsigned disp) {
    if (frame >= 0)
        emit_local_store_word(e, frame);
    else
        emit_indexed_half(e, ptr, disp, 1);
}

/* A word or byte widened to a quad and stored into a field. The
 * four words are written in place. A constant's sign is known, so
 * the high words are 0 or $FFFF with no test. A variable keeps one
 * sign test. */
static cg_ir_node_t *emit_widened_quad(cg_emitter_t *e, const cg_ir_node_t *val,
                                       int local_size, int frame, int ptr,
                                       unsigned disp) {
    cg_type_t from = CG_TYPE_VOID;
    unsigned low = 0;
    unsigned high = 0;
    int i;
    cg_ir_node_t *sto = NULL;
    if (val && val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
        unsigned bits = (unsigned)val->operand.word_val & 0xFFFFu;
        cg_ir_node_t *use = val->next;
        bits = fold_word_const_run(bits, &use, NULL);
        if (!use || use->opcode != PC_CNV)
            return NULL;
        from = (cg_type_t)use->q;
        if (!cg_type_is_word_sized(from) || !cg_type_is_quad_sized((cg_type_t)use->r))
            return NULL;
        sto = use->next;
        if (!sto || sto->opcode != PC_STO || !cg_type_is_quad_sized(sto->optype))
            return NULL;
        widen_low(from, bits, &low, &high);
        cg_emit_immediate(e, "LDA", (int)low);
        store_one_word(e, frame, ptr, disp);
        cg_emit_immediate(e, "LDA", (int)high);
        for (i = 1; i < 4; i++)
            store_one_word(e, frame < 0 ? -1 : frame + 2 * i, ptr,
                           disp + (unsigned)(2 * i));
        return sto;
    }
    if (!val || (val->opcode != PC_LOD && val->opcode != PC_LOP &&
                 val->opcode != PC_LDO))
        return NULL;
    if (!cg_type_is_word_sized(val->optype))
        return NULL;
    {
        cg_ir_node_t *cnv = val->next;
        if (!cnv || cnv->opcode != PC_CNV)
            return NULL;
        from = (cg_type_t)cnv->q;
        if (!cg_type_is_word_sized(from) || !cg_type_is_quad_sized((cg_type_t)cnv->r))
            return NULL;
        sto = cnv->next;
        if (!sto || sto->opcode != PC_STO || !cg_type_is_quad_sized(sto->optype))
            return NULL;
    }
    if (cg_type_size(val->optype) == 1)
        emit_low_byte_in_a(e, val, local_size);
    else {
        int src_off = 0;
        int src_far = 0;
        const char *src_name = NULL;
        if (!direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far))
            return NULL;
        emit_cell_word(e, "LDA", src_name, src_off, src_far);
    }
    if (from == CG_TYPE_BYTE)
        emit_byte_to_word(e);
    store_one_word(e, frame, ptr, disp);
    emit_runtime_quad_high(e, from);
    for (i = 1; i < 4; i++)
        store_one_word(e, frame < 0 ? -1 : frame + 2 * i, ptr,
                       disp + (unsigned)(2 * i));
    return sto;
}

static cg_ir_node_t *emit_dp_field_widen(cg_emitter_t *e, const cg_ir_node_t *lod,
                                         int local_size) {
    int ptr_off = 0;
    unsigned imm = 0;
    const cg_ir_node_t *val = NULL;
    if (!field_word_offset(lod, local_size, &ptr_off, &imm, &val))
        return NULL;
    if (!field_quad_disp(imm))
        return NULL;
    return emit_widened_quad(e, val, local_size, -1, ptr_off, imm);
}

static cg_ir_node_t *emit_frame_field_widen(cg_emitter_t *e, const cg_ir_node_t *addr,
                                            int local_size) {
    int slot = 0;
    const cg_ir_node_t *val = NULL;
    if (!frame_field_slot(addr, local_size, &slot, &val))
        return NULL;
    if (slot > 65535 - 6)
        return NULL;
    return emit_widened_quad(e, val, local_size, slot, 0, 0);
}

static int global_field(const cg_ir_node_t *n, const char **name, int *far,
                        unsigned *disp, const cg_ir_node_t **after);

/* p->f = q->f for a float or a double. The load widens to
 * extended and the store narrows back, which is a copy of the
 * stored words. Those words move directly. A real conversion
 * between single and double keeps both tool calls and stores
 * the result from the cell. */
static int field_addr(const cg_ir_node_t *n, int local_size, int *kind,
                      int *ptr, unsigned *disp, const char **name, int *far,
                      const cg_ir_node_t **after) {
    if (frame_field_slot(n, local_size, ptr, after)) {
        *kind = 0;
        *disp = 0;
        *name = NULL;
        *far = 0;
        return 1;
    }
    {
        unsigned imm = 0;
        if (field_word_offset(n, local_size, ptr, &imm, after)) {
            *kind = 1;
            *disp = imm;
            *name = NULL;
            *far = 0;
            return 1;
        }
    }
    if (global_field(n, name, far, disp, after)) {
        *kind = 2;
        *ptr = 0;
        return 1;
    }
    return 0;
}

static void xfer_field_word(cg_emitter_t *e, int sk, int sptr, unsigned sdisp,
                            const char *sname, int sfar, int dk, int dptr,
                            unsigned ddisp, const char *dname, int dfar,
                            int plus) {
    if (sk == 0)
        emit_local_load_word(e, sptr + plus);
    else if (sk == 1)
        emit_indexed_half(e, sptr, sdisp + (unsigned)plus, 0);
    else
        emit_named_half(e, "LDA", sname, 0, sfar, (int)sdisp + plus);
    if (dk == 0)
        emit_local_store_word(e, dptr + plus);
    else if (dk == 1)
        emit_indexed_half(e, dptr, ddisp + (unsigned)plus, 1);
    else
        emit_named_half(e, "STA", dname, 0, dfar, (int)ddisp + plus);
}

static cg_ir_node_t *emit_float_field_copy(cg_emitter_t *e, const cg_ir_node_t *n,
                                          int local_size) {
    int dk = 0;
    int sk = 0;
    int dptr = 0;
    int sptr = 0;
    unsigned ddisp = 0;
    unsigned sdisp = 0;
    int dfar = 0;
    int sfar = 0;
    const char *dname = NULL;
    const char *sname = NULL;
    const cg_ir_node_t *src = NULL;
    const cg_ir_node_t *ind = NULL;
    if (!field_addr(n, local_size, &dk, &dptr, &ddisp, &dname, &dfar, &src))
        return NULL;
    if (!field_addr(src, local_size, &sk, &sptr, &sdisp, &sname, &sfar, &ind))
        return NULL;
    if (!ind || ind->opcode != PC_IND || ind->q != 0)
        return NULL;
    if (ind->optype != CG_TYPE_REAL && ind->optype != CG_TYPE_DOUBLE)
        return NULL;
    const cg_ir_node_t *a = ind->next;
    const cg_ir_node_t *b = a ? a->next : NULL;
    const cg_ir_node_t *sto = NULL;
    if (a && b && a->opcode == PC_CNV && b->opcode == PC_CNV &&
        (cg_type_t)a->q == ind->optype &&
        (cg_type_t)a->r == CG_TYPE_EXTENDED &&
        (cg_type_t)b->q == CG_TYPE_EXTENDED &&
        (cg_type_t)b->r == ind->optype)
        sto = b->next;
    else if (a && a->opcode == PC_STO)
        sto = a;
    else
        return NULL;
    if (!sto || sto->opcode != PC_STO || sto->optype != ind->optype)
        return NULL;
    int words = cg_type_size(ind->optype) / 2;
    if ((dk != 0 && ddisp + (unsigned)(2 * (words - 1)) > 65535u) ||
        (sk != 0 && sdisp + (unsigned)(2 * (words - 1)) > 65535u))
        return NULL;
    int i;
    for (i = words - 1; i >= 0; i--)
        xfer_field_word(e, sk, sptr, sdisp, sname, sfar, dk, dptr, ddisp, dname,
                        dfar, 2 * i);
    return (cg_ir_node_t *)sto;
}

/* A float or double field stored from an extended value. The
 * parameter or literal is still narrowed with ~X2S or ~X2D. The
 * resulting words are written to the field. The address is not
 * rebuilt on the stack. */
static int extended_slot(const cg_ir_node_t *n, int local_size, int *off,
                         const char **name, int *far) {
    if (!n || n->optype != CG_TYPE_EXTENDED)
        return 0;
    if (n->opcode == PC_LOD) {
        if (n->q < 0 || n->q > 65535 - 8)
            return 0;
        *off = n->q;
        *name = NULL;
        *far = 0;
        return 1;
    }
    if (n->opcode == PC_LOP) {
        int o = local_size + 4 + n->q;
        if (o < 0 || o > 65535 - 8)
            return 0;
        *off = o;
        *name = NULL;
        *far = 0;
        return 1;
    }
    if (n->opcode == PC_LDO && n->str) {
        *off = 0;
        *name = n->str;
        *far = n->s ? 1 : 0;
        return 1;
    }
    return 0;
}

static cg_ir_node_t *emit_float_narrow_store(cg_emitter_t *e, const cg_ir_node_t *n,
                                            int local_size, const cg_config_t *cfg) {
    int kind = 0;
    int ptr = 0;
    unsigned disp = 0;
    int far = 0;
    const char *name = NULL;
    const cg_ir_node_t *val = NULL;
    if (!field_addr(n, local_size, &kind, &ptr, &disp, &name, &far, &val) || !val)
        return NULL;
    const cg_ir_node_t *cnv = NULL;
    int from_const = 0;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    if (val->opcode == PC_LDC && cg_type_is_float(val->optype)) {
        if (cfg && cfg->fixed_point)
            return NULL;
        from_const = 1;
        cnv = val->next;
    } else if (extended_slot(val, local_size, &src_off, &src_name, &src_far)) {
        cnv = val->next;
    } else {
        return NULL;
    }
    if (!cnv || cnv->opcode != PC_CNV || (cg_type_t)cnv->q != CG_TYPE_EXTENDED)
        return NULL;
    cg_type_t to = (cg_type_t)cnv->r;
    if (to != CG_TYPE_REAL && to != CG_TYPE_DOUBLE)
        return NULL;
    cg_ir_node_t *sto = cnv->next;
    if (!sto || sto->opcode != PC_STO || sto->optype != to)
        return NULL;
    int words = cg_type_size(to) / 2;
    if (kind != 0 && disp + (unsigned)(2 * (words - 1)) > 65535u)
        return NULL;
    if (from_const) {
        uint16_t ext[5];
        double_to_extended_words(val->operand.real_val, ext);
        int i;
        for (i = 4; i >= 0; i--)
            cg_emit_pea_value(e, ext[i]);
    } else {
        int i;
        for (i = 8; i >= 0; i -= 2) {
            emit_named_half(e, "LDA", src_name, src_off, src_far, i);
            cg_emit_implied(e, "PHA");
        }
    }
    if (to == CG_TYPE_REAL) {
        cg_emit_comment(e, "extended to single (calls ~X2S)");
        cg_emit_jsl(e, "~X2S");
    } else {
        cg_emit_comment(e, "extended to double (calls ~X2D)");
        cg_emit_jsl(e, "~X2D");
    }
    {
        int i;
        for (i = 0; i < words; i++) {
            cg_emit_implied(e, "PLA");
            if (kind == 0)
                emit_local_store_word(e, ptr + 2 * i);
            else if (kind == 1)
                emit_indexed_half(e, ptr, disp + (unsigned)(2 * i), 1);
            else
                emit_named_half(e, "STA", name, 0, far, (int)disp + 2 * i);
        }
    }
    return sto;
}

/* A stored single assigned to a stored double, or the reverse.
 * cciigs emits storage->extended and then extended->storage.
 * Both helpers run. The source words are pushed before any
 * store, so a destination that covers the source still converts
 * the original bits. A cell in $02-$07 stays the stack path.
 * A float or double parameter is already extended and is not
 * this shape. */
static int storage_float_cell(const cg_ir_node_t *n, int local_size, int *off,
                              const char **name, int *far) {
    int size;
    if (!n || (n->optype != CG_TYPE_REAL && n->optype != CG_TYPE_DOUBLE))
        return 0;
    size = cg_type_size(n->optype);
    if (n->opcode == PC_LOD) {
        if (n->q < 0 || n->q > 65536 - size)
            return 0;
        *off = n->q;
        *name = NULL;
        *far = 0;
        return 1;
    }
    if (n->opcode == PC_LOP) {
        int o = local_size + 4 + n->q;
        if (o < 0 || o > 65536 - size)
            return 0;
        *off = o;
        *name = NULL;
        *far = 0;
        return 1;
    }
    if (n->opcode == PC_LDO && n->str) {
        *off = 0;
        *name = n->str;
        *far = n->s ? 1 : 0;
        return 1;
    }
    return 0;
}

static int cell_hits_scratch(int kind, const char *name, int slot, int size) {
    if (kind != 0 || name)
        return 0;
    return slot < 8 && slot + size > 2;
}

static void load_storage_word(cg_emitter_t *e, int kind, int ptr, unsigned disp,
                              const char *name, int far, int plus) {
    if (kind == 0)
        emit_local_load_word(e, ptr + plus);
    else if (kind == 1)
        emit_indexed_half(e, ptr, disp + (unsigned)plus, 0);
    else
        emit_named_half(e, "LDA", name, 0, far, (int)disp + plus);
}

static void store_storage_word(cg_emitter_t *e, int kind, int ptr, unsigned disp,
                               const char *name, int far, int plus) {
    if (kind == 0)
        emit_local_store_word(e, ptr + plus);
    else if (kind == 1)
        emit_indexed_half(e, ptr, disp + (unsigned)plus, 1);
    else
        emit_named_half(e, "STA", name, 0, far, (int)disp + plus);
}

static cg_ir_node_t *emit_float_storage_convert(cg_emitter_t *e,
                                               const cg_ir_node_t *n,
                                               int local_size,
                                               const cg_config_t *cfg) {
    int dk = 0;
    int dptr = 0;
    unsigned ddisp = 0;
    int dfar = 0;
    const char *dname = NULL;
    const cg_ir_node_t *src = NULL;
    int sk = 0;
    int sptr = 0;
    unsigned sdisp = 0;
    int sfar = 0;
    const char *sname = NULL;
    const cg_ir_node_t *cnv = NULL;
    cg_type_t from;
    if (cfg && cfg->fixed_point)
        return NULL;
    if (field_addr(n, local_size, &dk, &dptr, &ddisp, &dname, &dfar, &src)) {
        /* field destination */
    } else if (direct_word_cell(n, local_size, 1, &dptr, &dname, &dfar)) {
        dk = dname ? 2 : 0;
        ddisp = 0;
        src = n->next;
    } else {
        return NULL;
    }
    if (!src)
        return NULL;
    if (storage_float_cell(src, local_size, &sptr, &sname, &sfar)) {
        from = src->optype;
        sk = sname ? 2 : 0;
        sdisp = 0;
        cnv = src->next;
    } else {
        const cg_ir_node_t *ind = NULL;
        if (field_addr(src, local_size, &sk, &sptr, &sdisp, &sname, &sfar, &ind)) {
            /* field source */
        } else if (direct_word_cell(src, local_size, 1, &sptr, &sname, &sfar)) {
            sk = sname ? 2 : 0;
            sdisp = 0;
            ind = src->next;
        } else {
            return NULL;
        }
        if (!ind || ind->opcode != PC_IND || ind->q != 0)
            return NULL;
        if (ind->optype != CG_TYPE_REAL && ind->optype != CG_TYPE_DOUBLE)
            return NULL;
        from = ind->optype;
        cnv = ind->next;
    }
    if (!cnv || cnv->opcode != PC_CNV || (cg_type_t)cnv->q != from ||
        (cg_type_t)cnv->r != CG_TYPE_EXTENDED)
        return NULL;
    {
        const cg_ir_node_t *second = cnv->next;
        cg_type_t to;
        cg_ir_node_t *sto;
        int src_bytes;
        int dst_bytes;
        int words;
        int i;
        if (!second || second->opcode != PC_CNV ||
            (cg_type_t)second->q != CG_TYPE_EXTENDED)
            return NULL;
        to = (cg_type_t)second->r;
        if (!((from == CG_TYPE_REAL && to == CG_TYPE_DOUBLE) ||
              (from == CG_TYPE_DOUBLE && to == CG_TYPE_REAL)))
            return NULL;
        sto = second->next;
        if (!sto || sto->opcode != PC_STO || sto->optype != to)
            return NULL;
        src_bytes = cg_type_size(from);
        dst_bytes = cg_type_size(to);
        if (cell_hits_scratch(sk, sname, sptr, src_bytes) ||
            cell_hits_scratch(dk, dname, dptr, dst_bytes))
            return NULL;
        if (sk == 0 && (sptr < 0 || sptr > 65536 - src_bytes))
            return NULL;
        if (dk == 0 && (dptr < 0 || dptr > 65536 - dst_bytes))
            return NULL;
        if (sk == 1 && sdisp > 65536u - (unsigned)src_bytes)
            return NULL;
        if (dk == 1 && ddisp > 65536u - (unsigned)dst_bytes)
            return NULL;
        words = src_bytes / 2;
        for (i = words - 1; i >= 0; i--) {
            load_storage_word(e, sk, sptr, sdisp, sname, sfar, 2 * i);
            cg_emit_implied(e, "PHA");
        }
        if (from == CG_TYPE_REAL) {
            cg_emit_comment(e, "single to double (via extended)");
            cg_emit_jsl(e, "~S2X");
            cg_emit_jsl(e, "~X2D");
        } else {
            cg_emit_comment(e, "double to single (via extended)");
            cg_emit_jsl(e, "~D2X");
            cg_emit_jsl(e, "~X2S");
        }
        words = dst_bytes / 2;
        for (i = 0; i < words; i++) {
            cg_emit_implied(e, "PLA");
            store_storage_word(e, dk, dptr, ddisp, dname, dfar, 2 * i);
        }
        return sto;
    }
}

/* g.member is an absolute address plus a constant. The form is
 * LDA/STA name+offset, long absolute when the global is far.
 * A variable offset stays the pointer add. */
static int global_field(const cg_ir_node_t *n, const char **name, int *far,
                        unsigned *disp, const cg_ir_node_t **after) {
    if (!n || n->opcode != PC_LAO || !n->str)
        return 0;
    *name = n->str;
    *far = n->s ? 1 : 0;
    if (n->next && n->next->opcode == PC_LDC) {
        if (!const_word_add(n->next, disp, after))
            return 0;
        return 1;
    }
    *disp = 0;
    *after = n->next;
    return 1;
}

/* A long widened into a quad field. The sign bit is bit 31, the
 * high word, not bit 15 of the low word. A constant's extension
 * is 0 or $FFFF. A variable keeps one test of that high word. */
static void stash_word(cg_emitter_t *e, int mode, int base, int ptr,
                       unsigned disp, const char *name, int far, int plus) {
    if (mode == 0)
        emit_local_store_word(e, base + plus);
    else if (mode == 1)
        emit_indexed_half(e, ptr, disp + (unsigned)plus, 1);
    else
        emit_named_half(e, "STA", name, 0, far, (int)disp + plus);
}

static cg_ir_node_t *emit_long_widen(cg_emitter_t *e, const cg_ir_node_t *val,
                                    int local_size, int mode, int base, int ptr,
                                    unsigned disp, const char *gname, int gfar) {
    if (!val)
        return NULL;
    if ((mode == 0 && base > 65535 - 6) ||
        (mode != 0 && disp > 65535u - 6u))
        return NULL;
    if (val->opcode == PC_LDC && cg_type_is_long_sized(val->optype)) {
        uint32_t bits = (uint32_t)val->operand.long_val;
        const cg_ir_node_t *cnv = val->next;
        if (cnv && cnv->opcode == PC_NGL) {
            bits = 0u - bits;
            cnv = cnv->next;
        }
        if (!cnv || cnv->opcode != PC_CNV)
            return NULL;
        cg_type_t from = (cg_type_t)cnv->q;
        if (!cg_type_is_long_sized(from) ||
            !cg_type_is_quad_sized((cg_type_t)cnv->r))
            return NULL;
        cg_ir_node_t *sto = cnv->next;
        if (!sto || sto->opcode != PC_STO || !cg_type_is_quad_sized(sto->optype))
            return NULL;
        unsigned fill = (from == CG_TYPE_LONG && (bits & 0x80000000u))
                            ? 0xFFFFu : 0;
        unsigned i;
        unsigned w[4];
        w[0] = bits & 0xFFFFu;
        w[1] = (bits >> 16) & 0xFFFFu;
        w[2] = fill;
        w[3] = fill;
        for (i = 0; i < 4; i++) {
            cg_emit_immediate(e, "LDA", (int)w[i]);
            stash_word(e, mode, base, ptr, disp, gname, gfar, (int)(2 * i));
        }
        return sto;
    }
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    if (!long_slot(val, local_size, &src_off, &src_name, &src_far))
        return NULL;
    const cg_ir_node_t *cnv = val->next;
    if (!cnv || cnv->opcode != PC_CNV)
        return NULL;
    cg_type_t from = (cg_type_t)cnv->q;
    if (!cg_type_is_long_sized(from) || !cg_type_is_quad_sized((cg_type_t)cnv->r))
        return NULL;
    cg_ir_node_t *sto = cnv->next;
    if (!sto || sto->opcode != PC_STO || !cg_type_is_quad_sized(sto->optype))
        return NULL;
    if (mode == 0 && !src_name && src_off < base + 8 && base < src_off + 4)
        return NULL;
    emit_named_half(e, "LDA", src_name, src_off, src_far, 0);
    stash_word(e, mode, base, ptr, disp, gname, gfar, 0);
    emit_named_half(e, "LDA", src_name, src_off, src_far, 2);
    stash_word(e, mode, base, ptr, disp, gname, gfar, 2);
    if (from == CG_TYPE_LONG) {
        int sx = cg_lbl_id++;
        cg_emit_implied(e, "TAX");
        cg_emit_immediate(e, "LDA", 0);
        cg_emit_raw(e, "        CPX #$8000");
        cg_emit_bcc_over(e, sx);
        cg_emit_immediate(e, "LDA", 0xFFFF);
        cg_emit_lbl(e, "SX", sx);
    } else {
        cg_emit_immediate(e, "LDA", 0);
    }
    stash_word(e, mode, base, ptr, disp, gname, gfar, 4);
    stash_word(e, mode, base, ptr, disp, gname, gfar, 6);
    return sto;
}

static cg_ir_node_t *emit_frame_long_widen(cg_emitter_t *e, const cg_ir_node_t *addr,
                                          int local_size) {
    int slot = 0;
    const cg_ir_node_t *val = NULL;
    if (!frame_field_slot(addr, local_size, &slot, &val))
        return NULL;
    return emit_long_widen(e, val, local_size, 0, slot, 0, 0, NULL, 0);
}

static cg_ir_node_t *emit_dp_long_widen(cg_emitter_t *e, const cg_ir_node_t *lod,
                                       int local_size) {
    int ptr = 0;
    unsigned imm = 0;
    const cg_ir_node_t *val = NULL;
    if (!field_word_offset(lod, local_size, &ptr, &imm, &val))
        return NULL;
    if (!field_quad_disp(imm))
        return NULL;
    return emit_long_widen(e, val, local_size, 1, 0, ptr, imm, NULL, 0);
}

static cg_ir_node_t *emit_global_field(cg_emitter_t *e, const cg_ir_node_t *addr,
                                      int local_size) {
    const char *name = NULL;
    int far = 0;
    unsigned disp = 0;
    const cg_ir_node_t *next = NULL;
    if (!global_field(addr, &name, &far, &disp, &next) || !next)
        return NULL;
    {
        cg_ir_node_t *w = emit_long_widen(e, next, local_size, 2, 0, 0, disp,
                                          name, far);
        if (w)
            return w;
    }
    if (next->opcode == PC_IND && next->q == 0) {
        const cg_ir_node_t *ret = next->next;
        if (ret && ret->opcode == PC_RET && cg_type_is_long_sized(next->optype) &&
            cg_type_is_long_sized(ret->optype) && disp <= 65533u) {
            emit_named_half(e, "LDA", name, 0, far, (int)disp + 2);
            cg_emit_implied(e, "TAX");
            emit_named_half(e, "LDA", name, 0, far, (int)disp);
            cg_emit_implied(e, "TAY");
            long_ret_ready = 1;
            return (cg_ir_node_t *)next;
        }
        if (ret && ret->opcode == PC_RET && cg_type_size(next->optype) == 2 &&
            cg_type_size(ret->optype) == 2) {
            emit_named_half(e, "LDA", name, 0, far, (int)disp);
            cg_emit_implied(e, "TAY");
            word_ret_in_y = 1;
            return (cg_ir_node_t *)next;
        }
        if (ret && ret->opcode == PC_RET && cg_type_size(next->optype) == 1 &&
            !cg_type_is_long_sized(ret->optype) &&
            !cg_type_is_quad_sized(ret->optype) &&
            ret->optype != CG_TYPE_VOID) {
            cg_emit_raw(e, "        SEP #$20");
            emit_named_half(e, "LDA", name, 0, far, (int)disp);
            cg_emit_raw(e, "        REP #$20");
            cg_emit_immediate(e, "AND", 0x00FF);
            cg_emit_implied(e, "TAY");
            word_ret_in_y = 1;
            return (cg_ir_node_t *)next;
        }
        return NULL;
    }
    const cg_ir_node_t *val = next;
    cg_ir_node_t *sto = NULL;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    unsigned imm = 0;
    int is_const = 0;
    int long_src = 0;
    if (val->opcode == PC_LDC && cg_type_is_word_sized(val->optype)) {
        imm = (unsigned)val->operand.word_val & 0xFFFFu;
        cg_ir_node_t *use = val->next;
        imm = fold_word_const_run(imm, &use, NULL);
        sto = use;
        is_const = 1;
    } else if (val->opcode == PC_LDC && cg_type_is_long_sized(val->optype)) {
        sto = val->next;
        long_src = 1;
    } else if (cg_type_is_long_sized(val->optype) &&
               long_slot(val, local_size, &src_off, &src_name, &src_far)) {
        sto = val->next;
        long_src = 1;
    } else if (direct_word_cell(val, local_size, 0, &src_off, &src_name, &src_far)) {
        sto = val->next;
    } else if (cg_type_size(val->optype) == 1 &&
               (val->opcode == PC_LOD || val->opcode == PC_LOP ||
                val->opcode == PC_LDO)) {
        sto = val->next;
    } else {
        return NULL;
    }
    if (sto && sto->opcode == PC_CNV) {
        /* A conversion that changes the representation (a word or byte
         * widened to a long, a byte widened to a word) is not a plain
         * copy of the source cell.  Only a same-size conversion or a
         * word narrowed to a byte can be skipped.  Anything else takes
         * the pointer path, which sign- or zero-extends. */
        cg_type_t cfrom = (cg_type_t)sto->q;
        cg_type_t cto = (cg_type_t)sto->r;
        if (cg_type_size(cfrom) != cg_type_size(cto) &&
            !(cg_type_size(cto) == 1 && cg_type_size(cfrom) == 2))
            return NULL;
        sto = sto->next;
    }
    if (!sto || sto->opcode != PC_STO)
        return NULL;
    int width = cg_type_size(sto->optype);
    if (long_src || cg_type_is_long_sized(sto->optype)) {
        if (!cg_type_is_long_sized(sto->optype) || disp > 65533u)
            return NULL;
        if (val->opcode == PC_LDC && cg_type_is_long_sized(val->optype)) {
            uint32_t bits = (uint32_t)val->operand.long_val;
            cg_emit_immediate(e, "LDA", (int)(bits & 0xFFFF));
            emit_named_half(e, "STA", name, 0, far, (int)disp);
            cg_emit_immediate(e, "LDA", (int)((bits >> 16) & 0xFFFF));
            emit_named_half(e, "STA", name, 0, far, (int)disp + 2);
            return sto;
        }
        emit_named_half(e, "LDA", src_name, src_off, src_far, 0);
        emit_named_half(e, "STA", name, 0, far, (int)disp);
        emit_named_half(e, "LDA", src_name, src_off, src_far, 2);
        emit_named_half(e, "STA", name, 0, far, (int)disp + 2);
        return sto;
    }
    if (width != 1 && width != 2)
        return NULL;
    if (is_const)
        cg_emit_immediate(e, "LDA", (int)(width == 1 ? (imm & 0xFF) : imm));
    else if (cg_type_size(val->optype) == 1)
        emit_low_byte_in_a(e, val, local_size);
    else
        emit_cell_word(e, "LDA", src_name, src_off, src_far);
    if (width == 1)
        cg_emit_raw(e, "        SEP #$20");
    emit_named_half(e, "STA", name, 0, far, (int)disp);
    if (width == 1)
        cg_emit_raw(e, "        REP #$20");
    return sto;
}

static cg_ir_node_t *emit_frame_field_quad_copy(cg_emitter_t *e,
                                                const cg_ir_node_t *dst,
                                                int local_size) {
    int dst_off = 0;
    int slot = 0;
    const cg_ir_node_t *ind = NULL;
    int i;
    if (!dp_pointer_slot(dst, local_size, &dst_off))
        return NULL;
    if (!frame_field_slot(dst->next, local_size, &slot, &ind))
        return NULL;
    if (slot > 65535 - 6)
        return NULL;
    if (!ind || ind->opcode != PC_IND || ind->q != 0 ||
        !cg_type_is_quad_sized(ind->optype))
        return NULL;
    cg_ir_node_t *sto = ind->next;
    if (!sto || sto->opcode != PC_STO || !cg_type_is_quad_sized(sto->optype))
        return NULL;
    for (i = 0; i < 4; i++) {
        emit_local_load_word(e, slot + 2 * i);
        emit_indexed_half(e, dst_off, (unsigned)(2 * i), 1);
    }
    return sto;
}

/* A word loaded through that pointer and stored to a direct
 * cell. LDA [dp] reads the pointer's bank. The copy to $02 is
 * the same load after the address and the pointer are pushed.
 * A non-zero offset, a long, a pointer past the page, and a
 * global pointer stay that copy. A byte uses the byte load. */
static cg_ir_node_t *direct_ptr_word_load(const cg_ir_node_t *addr, int local_size,
                                          int *dst_off, const char **dst_name,
                                          int *dst_far, int *ptr_off) {
    if (!direct_word_cell(addr, local_size, 1, dst_off, dst_name, dst_far))
        return NULL;
    const cg_ir_node_t *lod = addr->next;
    if (!dp_pointer_slot(lod, local_size, ptr_off))
        return NULL;
    const cg_ir_node_t *ind = lod->next;
    if (!ind || ind->opcode != PC_IND || ind->q != 0)
        return NULL;
    if (cg_type_size(ind->optype) != 2)
        return NULL;
    cg_ir_node_t *sto = ind->next;
    while (sto && sto->opcode == PC_CNV &&
           cg_type_size((cg_type_t)sto->q) == 2 &&
           cg_type_size((cg_type_t)sto->r) == 2)
        sto = sto->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    return sto;
}

static cg_ir_node_t *emit_dp_ptr_word_load(cg_emitter_t *e, const cg_ir_node_t *addr,
                                          int local_size) {
    int dst_off = 0;
    int dst_far = 0;
    int ptr_off = 0;
    const char *dst_name = NULL;
    cg_ir_node_t *sto = direct_ptr_word_load(addr, local_size, &dst_off, &dst_name,
                                             &dst_far, &ptr_off);
    if (!sto)
        return NULL;
    char buf[40];
    snprintf(buf, sizeof(buf), "        LDA [%d]", ptr_off);
    cg_emit_raw(e, buf);
    emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
    return sto;
}

/* A long loaded through that pointer into a direct long. The
 * low word is stored, then Y selects the high word. When the
 * destination covers the pointer, both halves are read into
 * X and A before either store. A non-zero offset, a pointer
 * past the page, and a global pointer stay the copy. */
static int long_cells_overlap(int a, int b) {
    return a < b + 4 && b < a + 4;
}

static void emit_long_half(cg_emitter_t *e, const char *mnem, const char *name,
                           int offset, int far, int plus) {
    if (name) {
        char label[256];
        if (plus)
            snprintf(label, sizeof(label), "%s+%d", name, plus);
        else
            snprintf(label, sizeof(label), "%s", name);
        if (far)
            cg_emit_absolute_far(e, mnem, label);
        else
            cg_emit_absolute(e, mnem, label);
    } else {
        emit_cell_word(e, mnem, NULL, offset + plus, 0);
    }
}

static cg_ir_node_t *emit_dp_ptr_long_load(cg_emitter_t *e, const cg_ir_node_t *addr,
                                          int local_size) {
    int dst_off = 0;
    int dst_far = 0;
    int ptr_off = 0;
    const char *dst_name = NULL;
    if (!direct_word_cell(addr, local_size, 1, &dst_off, &dst_name, &dst_far))
        return NULL;
    const cg_ir_node_t *lod = addr->next;
    if (!dp_pointer_slot(lod, local_size, &ptr_off))
        return NULL;
    const cg_ir_node_t *ind = lod->next;
    if (!ind || ind->opcode != PC_IND || ind->q != 0)
        return NULL;
    if (!cg_type_is_long_sized(ind->optype))
        return NULL;
    cg_ir_node_t *sto = ind->next;
    if (!sto || sto->opcode != PC_STO || !cg_type_is_long_sized(sto->optype))
        return NULL;
    char buf[40];
    if (!dst_name && long_cells_overlap(dst_off, ptr_off)) {
        snprintf(buf, sizeof(buf), "        LDA [%d]", ptr_off);
        cg_emit_raw(e, buf);
        cg_emit_implied(e, "TAX");
        cg_emit_raw(e, "        LDY #$0002");
        snprintf(buf, sizeof(buf), "        LDA [%d],Y", ptr_off);
        cg_emit_raw(e, buf);
        emit_long_half(e, "STA", dst_name, dst_off, dst_far, 2);
        cg_emit_implied(e, "TXA");
        emit_long_half(e, "STA", dst_name, dst_off, dst_far, 0);
        return sto;
    }
    snprintf(buf, sizeof(buf), "        LDA [%d]", ptr_off);
    cg_emit_raw(e, buf);
    emit_long_half(e, "STA", dst_name, dst_off, dst_far, 0);
    cg_emit_raw(e, "        LDY #$0002");
    snprintf(buf, sizeof(buf), "        LDA [%d],Y", ptr_off);
    cg_emit_raw(e, buf);
    emit_long_half(e, "STA", dst_name, dst_off, dst_far, 2);
    return sto;
}

/* A quad loaded through that pointer into a direct quad. Four
 * words, low then high. When the destination covers the pointer,
 * the four words are parked before any store: three in $02-$06
 * and the high word in A. A pointer or destination in that
 * scratch stays the copy. */
static void emit_ptr_load_word(cg_emitter_t *e, int ptr, int disp) {
    char buf[48];
    if (disp == 0) {
        snprintf(buf, sizeof(buf), "        LDA [%d]", ptr);
        cg_emit_raw(e, buf);
        return;
    }
    cg_emit_immediate(e, "LDY", disp);
    snprintf(buf, sizeof(buf), "        LDA [%d],Y", ptr);
    cg_emit_raw(e, buf);
}

static cg_ir_node_t *emit_dp_ptr_quad_load(cg_emitter_t *e, const cg_ir_node_t *addr,
                                          int local_size) {
    int dst_off = 0;
    int dst_far = 0;
    int ptr_off = 0;
    const char *dst_name = NULL;
    int i;
    if (!direct_word_cell(addr, local_size, 1, &dst_off, &dst_name, &dst_far))
        return NULL;
    const cg_ir_node_t *lod = addr->next;
    if (!dp_pointer_slot(lod, local_size, &ptr_off))
        return NULL;
    const cg_ir_node_t *ind = lod->next;
    if (!ind || ind->opcode != PC_IND || ind->q != 0)
        return NULL;
    if (!cg_type_is_quad_sized(ind->optype))
        return NULL;
    cg_ir_node_t *sto = ind->next;
    if (!sto || sto->opcode != PC_STO || !cg_type_is_quad_sized(sto->optype))
        return NULL;
    int overlap = !dst_name && dst_off < ptr_off + 4 && ptr_off < dst_off + 8;
    int scratch_free = ptr_off >= 8 && (dst_name || dst_off >= 8);
    if (overlap && !scratch_free)
        return NULL;
    if (overlap) {
        for (i = 0; i < 3; i++) {
            emit_ptr_load_word(e, ptr_off, i * 2);
            cg_emit_direct(e, "STA", 2 + i * 2);
        }
        emit_ptr_load_word(e, ptr_off, 6);
        emit_long_half(e, "STA", dst_name, dst_off, dst_far, 6);
        for (i = 2; i >= 0; i--) {
            cg_emit_direct(e, "LDA", 2 + i * 2);
            emit_long_half(e, "STA", dst_name, dst_off, dst_far, i * 2);
        }
        return sto;
    }
    for (i = 0; i < 4; i++) {
        emit_ptr_load_word(e, ptr_off, i * 2);
        emit_long_half(e, "STA", dst_name, dst_off, dst_far, i * 2);
    }
    return sto;
}

/* A byte loaded through that pointer and stored to a direct
 * byte. SEP narrows both the load and the store. LDA [dp]
 * still reads the pointer's bank. A pointer past the page and
 * a global pointer stay the copy. */
static cg_ir_node_t *direct_ptr_byte_load(const cg_ir_node_t *addr, int local_size,
                                          int *dst_off, const char **dst_name,
                                          int *dst_far, int *ptr_off) {
    if (!direct_word_cell(addr, local_size, 1, dst_off, dst_name, dst_far))
        return NULL;
    const cg_ir_node_t *lod = addr->next;
    if (!dp_pointer_slot(lod, local_size, ptr_off))
        return NULL;
    const cg_ir_node_t *ind = lod->next;
    if (!ind || ind->opcode != PC_IND || ind->q != 0)
        return NULL;
    if (cg_type_size(ind->optype) != 1)
        return NULL;
    cg_ir_node_t *sto = ind->next;
    while (sto && sto->opcode == PC_CNV &&
           cg_type_size((cg_type_t)sto->q) == 1 &&
           cg_type_size((cg_type_t)sto->r) == 1)
        sto = sto->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 1)
        return NULL;
    return sto;
}

static cg_ir_node_t *emit_dp_ptr_byte_load(cg_emitter_t *e, const cg_ir_node_t *addr,
                                          int local_size) {
    int dst_off = 0;
    int dst_far = 0;
    int ptr_off = 0;
    const char *dst_name = NULL;
    cg_ir_node_t *sto = direct_ptr_byte_load(addr, local_size, &dst_off, &dst_name,
                                             &dst_far, &ptr_off);
    if (!sto)
        return NULL;
    cg_emit_raw(e, "        SEP #$20");
    char buf[64];
    snprintf(buf, sizeof(buf), "        LDA [%d]", ptr_off);
    cg_emit_raw(e, buf);
    if (dst_name) {
        if (dst_far)
            cg_emit_absolute_far(e, "STA", dst_name);
        else
            cg_emit_absolute(e, "STA", dst_name);
    } else if (dst_off <= 255) {
        cg_emit_direct(e, "STA", dst_off);
    } else {
        snprintf(buf, sizeof(buf), "        LDY #$%04X", dst_off);
        cg_emit_raw(e, buf);
        snprintf(buf, sizeof(buf), "        STA [$%02X],Y", CG_DP_FP);
        cg_emit_raw(e, buf);
    }
    cg_emit_raw(e, "        REP #$20");
    return sto;
}

static cg_ir_node_t *direct_ptr_const_store(const cg_ir_node_t *lod, int local_size,
                                            int *off_out, unsigned *imm_out) {
    if (!dp_pointer_slot(lod, local_size, off_out))
        return NULL;
    const cg_ir_node_t *ldc = lod->next;
    if (!ldc || ldc->opcode != PC_LDC || !cg_type_is_word_sized(ldc->optype))
        return NULL;
    unsigned imm = (unsigned)ldc->operand.word_val & 0xFFFFu;
    cg_ir_node_t *use = ldc->next;
    imm = fold_word_const_run(imm, &use, NULL);
    if (!use || use->opcode != PC_STO || cg_type_size(use->optype) != 2)
        return NULL;
    *imm_out = imm;
    return use;
}

static cg_ir_node_t *emit_dp_ptr_const(cg_emitter_t *e, const cg_ir_node_t *lod,
                                      int local_size) {
    int off = 0;
    unsigned imm = 0;
    cg_ir_node_t *sto = direct_ptr_const_store(lod, local_size, &off, &imm);
    if (!sto)
        return NULL;
    cg_emit_immediate(e, "LDA", (int)imm);
    char buf[40];
    snprintf(buf, sizeof(buf), "        STA [%d]", off);
    cg_emit_raw(e, buf);
    return sto;
}

/* A direct word stored through that same pointer. LDA the word
 * and STA [dp]. A pointer past the page stays the copy
 * through $02. */
static cg_ir_node_t *direct_ptr_word_store(const cg_ir_node_t *lod, int local_size,
                                           int *dst_off, int *src_off,
                                           const char **src_name, int *src_far) {
    if (!dp_pointer_slot(lod, local_size, dst_off))
        return NULL;
    const cg_ir_node_t *src = lod->next;
    if (!src)
        return NULL;
    cg_ir_node_t *use = src->next;
    while (use && use->opcode == PC_CNV &&
           cg_type_size((cg_type_t)use->q) == 2 &&
           cg_type_size((cg_type_t)use->r) == 2)
        use = use->next;
    if (!use || use->opcode != PC_STO || cg_type_size(use->optype) != 2)
        return NULL;
    if (!direct_word_cell(src, local_size, 0, src_off, src_name, src_far))
        return NULL;
    return use;
}

static cg_ir_node_t *emit_dp_ptr_word(cg_emitter_t *e, const cg_ir_node_t *lod,
                                     int local_size) {
    int dst_off = 0;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    cg_ir_node_t *sto = direct_ptr_word_store(lod, local_size, &dst_off,
                                              &src_off, &src_name, &src_far);
    if (!sto)
        return NULL;
    emit_cell_word(e, "LDA", src_name, src_off, src_far);
    char buf[40];
    snprintf(buf, sizeof(buf), "        STA [%d]", dst_off);
    cg_emit_raw(e, buf);
    return sto;
}

/* A byte constant stored through that pointer. SEP narrows the
 * write to the low byte, and STA [dp] still reads the pointer's
 * bank. A convert of the word constant to a byte is that low
 * byte. A byte variable stays the copy through $02. */
static cg_ir_node_t *direct_ptr_byte_store(const cg_ir_node_t *lod, int local_size,
                                           int *off_out, unsigned *imm_out) {
    if (!dp_pointer_slot(lod, local_size, off_out))
        return NULL;
    const cg_ir_node_t *ldc = lod->next;
    if (!ldc || ldc->opcode != PC_LDC || !cg_type_is_word_sized(ldc->optype))
        return NULL;
    unsigned imm = (unsigned)ldc->operand.word_val & 0xFFFFu;
    cg_ir_node_t *use = ldc->next;
    imm = fold_word_const_run(imm, &use, NULL);
    if (use && use->opcode == PC_CNV &&
        cg_type_size((cg_type_t)use->q) == 2 &&
        cg_type_size((cg_type_t)use->r) == 1)
        use = use->next;
    if (!use || use->opcode != PC_STO || cg_type_size(use->optype) != 1)
        return NULL;
    *imm_out = imm;
    return use;
}

static cg_ir_node_t *emit_dp_ptr_byte(cg_emitter_t *e, const cg_ir_node_t *lod,
                                     int local_size) {
    int off = 0;
    unsigned imm = 0;
    cg_ir_node_t *sto = direct_ptr_byte_store(lod, local_size, &off, &imm);
    if (!sto)
        return NULL;
    cg_emit_immediate(e, "LDA", (int)imm);
    cg_emit_raw(e, "        SEP #$20");
    char buf[40];
    snprintf(buf, sizeof(buf), "        STA [%d]", off);
    cg_emit_raw(e, buf);
    cg_emit_raw(e, "        REP #$20");
    return sto;
}

/* A direct byte. The slot is one byte, so a word load is not
 * this cell. */
static int direct_byte_cell(const cg_ir_node_t *n, int local_size,
                            int *offset_out, const char **name_out, int *far_out) {
    if (!n || cg_type_size(n->optype) != 1)
        return 0;
    if (n->opcode == PC_LOD) {
        if (n->q < 0)
            return 0;
        *offset_out = n->q;
        *name_out = NULL;
        *far_out = 0;
        return 1;
    }
    if (n->opcode == PC_LOP) {
        int off = local_size + 4 + n->q;
        if (off < 0)
            return 0;
        *offset_out = off;
        *name_out = NULL;
        *far_out = 0;
        return 1;
    }
    if (n->opcode == PC_LDO) {
        if (!n->str)
            return 0;
        *offset_out = 0;
        *name_out = n->str;
        *far_out = n->s ? 1 : 0;
        return 1;
    }
    return 0;
}

/* A direct byte stored through a direct-page pointer. SEP stays
 * in force across LDA and STA [dp], so one byte is written and
 * the pointer's bank is kept. */
static cg_ir_node_t *direct_ptr_byte_var(const cg_ir_node_t *lod, int local_size,
                                         int *dst_off, int *src_off,
                                         const char **src_name, int *src_far) {
    if (!dp_pointer_slot(lod, local_size, dst_off))
        return NULL;
    const cg_ir_node_t *src = lod->next;
    if (!direct_byte_cell(src, local_size, src_off, src_name, src_far))
        return NULL;
    cg_ir_node_t *sto = src->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 1)
        return NULL;
    return sto;
}

static cg_ir_node_t *emit_dp_ptr_bvar(cg_emitter_t *e, const cg_ir_node_t *lod,
                                     int local_size) {
    int dst_off = 0;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    cg_ir_node_t *sto = direct_ptr_byte_var(lod, local_size, &dst_off,
                                            &src_off, &src_name, &src_far);
    if (!sto)
        return NULL;
    cg_emit_raw(e, "        SEP #$20");
    if (src_name) {
        if (src_far)
            cg_emit_absolute_far(e, "LDA", src_name);
        else
            cg_emit_absolute(e, "LDA", src_name);
    } else if (src_off <= 255) {
        cg_emit_direct(e, "LDA", src_off);
    } else {
        char buf[64];
        snprintf(buf, sizeof(buf), "        LDY #$%04X", src_off);
        cg_emit_raw(e, buf);
        snprintf(buf, sizeof(buf), "        LDA [$%02X],Y", CG_DP_FP);
        cg_emit_raw(e, buf);
    }
    {
        char buf[40];
        snprintf(buf, sizeof(buf), "        STA [%d]", dst_off);
        cg_emit_raw(e, buf);
    }
    cg_emit_raw(e, "        REP #$20");
    return sto;
}

/* The low byte of a direct word, stored through that pointer.
 * LDA reads the word, SEP makes STA [dp] write one byte, and
 * the pointer's bank stays in the third byte. A convert of
 * that word to a byte is the same low byte. A pointer past
 * the page stays the copy. */
static cg_ir_node_t *direct_ptr_byte_word(const cg_ir_node_t *lod, int local_size,
                                          int *dst_off, int *src_off,
                                          const char **src_name, int *src_far) {
    if (!dp_pointer_slot(lod, local_size, dst_off))
        return NULL;
    const cg_ir_node_t *src = lod->next;
    if (!direct_word_cell(src, local_size, 0, src_off, src_name, src_far))
        return NULL;
    cg_ir_node_t *use = src->next;
    if (use && use->opcode == PC_CNV &&
        cg_type_size((cg_type_t)use->q) == 2 &&
        cg_type_size((cg_type_t)use->r) == 1)
        use = use->next;
    if (!use || use->opcode != PC_STO || cg_type_size(use->optype) != 1)
        return NULL;
    return use;
}

static cg_ir_node_t *emit_dp_ptr_bword(cg_emitter_t *e, const cg_ir_node_t *lod,
                                      int local_size) {
    int dst_off = 0;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    cg_ir_node_t *sto = direct_ptr_byte_word(lod, local_size, &dst_off,
                                             &src_off, &src_name, &src_far);
    if (!sto)
        return NULL;
    emit_cell_word(e, "LDA", src_name, src_off, src_far);
    cg_emit_raw(e, "        SEP #$20");
    char buf[40];
    snprintf(buf, sizeof(buf), "        STA [%d]", dst_off);
    cg_emit_raw(e, buf);
    cg_emit_raw(e, "        REP #$20");
    return sto;
}

/* A long constant stored through that pointer. Low word at
 * STA [dp], high word at STA [dp],Y. Those three pointer bytes
 * are the same ones the copy to $02 used, so the bank stays.
 * A pointer past the page stays the copy. */
static cg_ir_node_t *direct_ptr_long_store(const cg_ir_node_t *lod, int local_size,
                                           int *off_out, unsigned *lo_out,
                                           unsigned *hi_out) {
    if (!dp_pointer_slot(lod, local_size, off_out))
        return NULL;
    const cg_ir_node_t *ldc = lod->next;
    if (!ldc || ldc->opcode != PC_LDC || !cg_type_is_long_sized(ldc->optype))
        return NULL;
    uint32_t bits = (uint32_t)ldc->operand.long_val;
    cg_ir_node_t *use = ldc->next;
    if (!use || use->opcode != PC_STO || cg_type_size(use->optype) != 4)
        return NULL;
    *lo_out = bits & 0xFFFFu;
    *hi_out = (bits >> 16) & 0xFFFFu;
    return use;
}

/* Copy the pointer to $02/$04 before a multi-word store. The
 * first STA [dp] would overwrite this slot when the destination
 * is the pointer itself, and a later STA [dp],Y would reread
 * that new offset. off <= 253, so off+2 is still direct page.
 * A single word or byte store does not do this. */
static void snapshot_dp_pointer(cg_emitter_t *e, int off) {
    cg_emit_direct(e, "LDA", off);
    cg_emit_direct(e, "STA", 2);
    cg_emit_direct(e, "LDA", off + 2);
    cg_emit_direct(e, "STA", 4);
}

static cg_ir_node_t *emit_dp_ptr_long(cg_emitter_t *e, const cg_ir_node_t *lod,
                                     int local_size) {
    int off = 0;
    unsigned lo = 0;
    unsigned hi = 0;
    cg_ir_node_t *sto = direct_ptr_long_store(lod, local_size, &off, &lo, &hi);
    if (!sto)
        return NULL;
    snapshot_dp_pointer(e, off);
    cg_emit_immediate(e, "LDA", (int)lo);
    cg_emit_raw(e, "        STA [$02]");
    cg_emit_immediate(e, "LDA", (int)hi);
    cg_emit_immediate(e, "LDY", 2);
    cg_emit_raw(e, "        STA [$02],Y");
    return sto;
}

/* A direct long. Four bytes, low word at the slot. A float is
 * not this cell. */
static int direct_long_cell(const cg_ir_node_t *n, int local_size,
                            int *offset_out, const char **name_out, int *far_out) {
    if (!n || !cg_type_is_long_sized(n->optype))
        return 0;
    if (n->opcode == PC_LOD) {
        if (n->q < 0)
            return 0;
        *offset_out = n->q;
        *name_out = NULL;
        *far_out = 0;
        return 1;
    }
    if (n->opcode == PC_LOP) {
        int off = local_size + 4 + n->q;
        if (off < 0)
            return 0;
        *offset_out = off;
        *name_out = NULL;
        *far_out = 0;
        return 1;
    }
    if (n->opcode == PC_LDO) {
        if (!n->str)
            return 0;
        *offset_out = 0;
        *name_out = n->str;
        *far_out = n->s ? 1 : 0;
        return 1;
    }
    return 0;
}

/* A direct long stored through that pointer. The pointer is
 * copied to $02 first, then the low word and the high word go
 * through STA [$02] and STA [$02],Y. A convert that changes the
 * width is not this cell. A pointer past the page stays the
 * full spill. */
static cg_ir_node_t *direct_ptr_long_var(const cg_ir_node_t *lod, int local_size,
                                         int *dst_off, int *src_off,
                                         const char **src_name, int *src_far) {
    if (!dp_pointer_slot(lod, local_size, dst_off))
        return NULL;
    const cg_ir_node_t *src = lod->next;
    if (!direct_long_cell(src, local_size, src_off, src_name, src_far))
        return NULL;
    cg_ir_node_t *use = src->next;
    while (use && use->opcode == PC_CNV &&
           cg_type_size((cg_type_t)use->q) == 4 &&
           cg_type_size((cg_type_t)use->r) == 4)
        use = use->next;
    if (!use || use->opcode != PC_STO || cg_type_size(use->optype) != 4)
        return NULL;
    return use;
}

static cg_ir_node_t *emit_dp_ptr_lvar(cg_emitter_t *e, const cg_ir_node_t *lod,
                                     int local_size) {
    int dst_off = 0;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    cg_ir_node_t *sto = direct_ptr_long_var(lod, local_size, &dst_off,
                                            &src_off, &src_name, &src_far);
    if (!sto)
        return NULL;
    snapshot_dp_pointer(e, dst_off);
    char buf[256];
    if (src_name) {
        if (src_far)
            cg_emit_absolute_far(e, "LDA", src_name);
        else
            cg_emit_absolute(e, "LDA", src_name);
    } else {
        emit_local_load_word(e, src_off);
    }
    cg_emit_raw(e, "        STA [$02]");
    if (src_name) {
        snprintf(buf, sizeof(buf), "%s+2", src_name);
        if (src_far)
            cg_emit_absolute_far(e, "LDA", buf);
        else
            cg_emit_absolute(e, "LDA", buf);
    } else {
        emit_local_load_word(e, src_off + 2);
    }
    cg_emit_immediate(e, "LDY", 2);
    cg_emit_raw(e, "        STA [$02],Y");
    return sto;
}

/* A quad constant stored through that pointer. The pointer is
 * copied to $02 first. Four words, low then high, go through
 * STA [$02] and STA [$02],Y. A pointer past the page stays the
 * full spill. */
static cg_ir_node_t *direct_ptr_quad_store(const cg_ir_node_t *lod, int local_size,
                                           int *off_out, uint64_t *bits_out) {
    if (!dp_pointer_slot(lod, local_size, off_out))
        return NULL;
    const cg_ir_node_t *ldc = lod->next;
    if (!ldc || ldc->opcode != PC_LDC || !cg_type_is_quad_sized(ldc->optype))
        return NULL;
    cg_ir_node_t *use = ldc->next;
    if (!use || use->opcode != PC_STO || cg_type_size(use->optype) != 8)
        return NULL;
    *bits_out = (uint64_t)ldc->operand.quad_val;
    return use;
}

static cg_ir_node_t *emit_dp_ptr_quad(cg_emitter_t *e, const cg_ir_node_t *lod,
                                     int local_size) {
    int off = 0;
    uint64_t bits = 0;
    cg_ir_node_t *sto = direct_ptr_quad_store(lod, local_size, &off, &bits);
    if (!sto)
        return NULL;
    snapshot_dp_pointer(e, off);
    for (int i = 0; i < 4; i++) {
        unsigned word = (unsigned)((bits >> (16 * i)) & 0xFFFFu);
        cg_emit_immediate(e, "LDA", (int)word);
        if (i == 0) {
            cg_emit_raw(e, "        STA [$02]");
        } else {
            cg_emit_immediate(e, "LDY", i * 2);
            cg_emit_raw(e, "        STA [$02],Y");
        }
    }
    return sto;
}

/* A direct quad. Eight bytes, low word at the slot. A double is
 * not this cell. */
static int direct_quad_cell(const cg_ir_node_t *n, int local_size,
                            int *offset_out, const char **name_out, int *far_out) {
    if (!n || !cg_type_is_quad_sized(n->optype))
        return 0;
    if (n->opcode == PC_LOD) {
        if (n->q < 0)
            return 0;
        *offset_out = n->q;
        *name_out = NULL;
        *far_out = 0;
        return 1;
    }
    if (n->opcode == PC_LOP) {
        int off = local_size + 4 + n->q;
        if (off < 0)
            return 0;
        *offset_out = off;
        *name_out = NULL;
        *far_out = 0;
        return 1;
    }
    if (n->opcode == PC_LDO) {
        if (!n->str)
            return 0;
        *offset_out = 0;
        *name_out = n->str;
        *far_out = n->s ? 1 : 0;
        return 1;
    }
    return 0;
}

/* A direct quad stored through that pointer. The pointer is
 * copied to $02 first, then four words, low then high. A
 * pointer past the page stays the full spill. */
static cg_ir_node_t *direct_ptr_quad_var(const cg_ir_node_t *lod, int local_size,
                                         int *dst_off, int *src_off,
                                         const char **src_name, int *src_far) {
    if (!dp_pointer_slot(lod, local_size, dst_off))
        return NULL;
    const cg_ir_node_t *src = lod->next;
    if (!direct_quad_cell(src, local_size, src_off, src_name, src_far))
        return NULL;
    cg_ir_node_t *sto = src->next;
    if (!sto || sto->opcode != PC_STO || cg_type_size(sto->optype) != 8)
        return NULL;
    return sto;
}

static cg_ir_node_t *emit_dp_ptr_qvar(cg_emitter_t *e, const cg_ir_node_t *lod,
                                     int local_size) {
    int dst_off = 0;
    int src_off = 0;
    int src_far = 0;
    const char *src_name = NULL;
    cg_ir_node_t *sto = direct_ptr_quad_var(lod, local_size, &dst_off,
                                            &src_off, &src_name, &src_far);
    if (!sto)
        return NULL;
    snapshot_dp_pointer(e, dst_off);
    for (int i = 0; i < 4; i++) {
        if (src_name) {
            char label[256];
            if (i == 0)
                snprintf(label, sizeof(label), "%s", src_name);
            else
                snprintf(label, sizeof(label), "%s+%d", src_name, i * 2);
            if (src_far)
                cg_emit_absolute_far(e, "LDA", label);
            else
                cg_emit_absolute(e, "LDA", label);
        } else {
            emit_local_load_word(e, src_off + i * 2);
        }
        if (i == 0) {
            cg_emit_raw(e, "        STA [$02]");
        } else {
            cg_emit_immediate(e, "LDY", i * 2);
            cg_emit_raw(e, "        STA [$02],Y");
        }
    }
    return sto;
}

/* True when the next node's first instruction pops this word.
 * LDA # / PHA then leaves the value in A, and the peephole can
 * delete the pair. PEA would leave a PLA behind. */
static bool word_const_popped_next(const cg_ir_node_t *next) {
    if (!next) return false;
    switch (next->opcode) {
    case PC_IND:
    case PC_STR:
    case PC_SRO:
    case PC_ADI:
    case PC_NGI:
    case PC_INC:
    case PC_DEC:
    case PC_BAD:
    case PC_BIO:
    case PC_BXR:
    case PC_BNT:
    case PC_NOT:
    case PC_LND:
    case PC_LOR:
    case PC_EQU: case PC_NEQ:
    case PC_GRT: case PC_GEQ:
    case PC_LES: case PC_LEQ:
    case PC_CNV:
    case PC_FJP:
    case PC_TJP:
    case PC_XJP:
    case PC_RET:
    case PC_POP:
    case PC_IXA:
    case PC_PXA:
    case PC_GSOS:
    case PC_ABI:
    case PC_SWP:
        return true;
    default:
        return false;
    }
}

/* Ledger CG-11.  A floating function result travels as ORCA/C's does
 * (Gen.pas GenRetRev, SysFloat fp.asm ~CDoubleRet): the callee leaves the
 * extended value in the static `~RealVal` and returns its address, offset in
 * A and bank in X, exactly as a long is returned.  The caller copies the
 * value onto its own stack straight after the call, before anything else can
 * reuse ~RealVal, so two results live in one expression stay distinct.
 *
 * Here: A:X holds that address; strip `clean` argument bytes the caller
 * pushed, then push the ten-byte extended value high word first, so its low
 * word ends at 1,S where every float consumer expects it.  ~RealVal always
 * holds an extended whatever the declared type (the callee widens a `double`
 * or `real` result before storing it), so the copy is always ten bytes: the
 * value on the stack is the compute format, as after any float load.  DP
 * $04-$07 is codegen scratch in every frame, as for the long case. */
/* Ledger CC-78.  A long long call, ORCA/C 2.2's way (Gen.pas GenCup): the
 * eight bytes of result space went on the stack before the arguments (a
 * PC_TRSV of four words), so above the `extra` bytes of call target and the
 * `args` argument bytes.  X = their address, the call, then the arguments
 * go and the value is in place: nothing is pushed. */
static void emit_quad_result_call(cg_emitter_t *e, const char *target,
                                  int extra, int args) {
    cg_emit_comment(e, "long long result: X = its space");
    cg_emit_implied(e, "TSC");
    cg_emit_implied(e, "CLC");
    cg_emit_immediate(e, "ADC", extra + args + 1);
    cg_emit_implied(e, "TAX");
    cg_emit_jsl(e, target);
    if (args > 0) {
        cg_emit_implied(e, "TSC");
        cg_emit_implied(e, "CLC");
        cg_emit_immediate(e, "ADC", args);
        cg_emit_implied(e, "TCS");
    }
}

static void emit_float_result_push(cg_emitter_t *e, cg_type_t t, int clean) {
    int size = cg_type_size(CG_TYPE_EXTENDED);
    (void)t;
    cg_emit_comment(e, "float result: copy %d bytes from [A:X] (~RealVal)", size);
    cg_emit_direct(e, "STA", 4);
    cg_emit_direct(e, "STX", 6);
    if (clean > 0) {
        cg_emit_implied(e, "TSC");
        cg_emit_implied(e, "CLC");
        cg_emit_immediate(e, "ADC", clean);
        cg_emit_implied(e, "TCS");
    }
    for (int off = size - 2; off >= 0; off -= 2) {
        if (off > 0) {
            cg_emit_immediate(e, "LDY", off);
            cg_emit_raw(e, "        LDA [$04],Y");
        } else {
            cg_emit_raw(e, "        LDA [$04]");
        }
        cg_emit_implied(e, "PHA");
    }
}

/* Ledger CG-01.  The signed arms below apply a V-based overflow
 * correction (`BVC *+5 / EOR #$8000`) to the value in A.  That is
 * the correct fix-up for an INLINE 16-bit SEC/SBC, where V
 * genuinely describes the subtraction that just set N.
 *
 * After a runtime comparator it describes nothing of the sort: the
 * result arrives via `PLA`, which does not define V, so V survives
 * from inside ~CMP32/~CMP64/~FCMP -- whose last flag-setting
 * operation is the high-word SEC/SBC.  When those high words
 * overflow, V=1 reaches the correction, the EOR fires, and the sign
 * of the comparison flips.
 *
 * Measured: `long a=0x80000000, b=0x00010000` gives
 * a_hi-b_hi = $8000-$0001 = $7FFF with V=1, and all four of
 * a>b / a<b / a>=b / a<=b returned the opposite answer.
 *
 * The comparator has already done the signed comparison and hands
 * back {-1,0,+1}; N and Z alone describe it exactly, which is why
 * the unsigned runtime arms were always correct.  Signed runtime
 * comparisons therefore take the same path.
 */
static void emit_cmp_bool(cg_emitter_t *e, pcode_t op, bool is_unsigned,
                          bool runtime_cmp, bool push) {
    int cid = cg_lbl_id++;                      /* CG-02 */
    if (op == PC_GRT) {
        if (runtime_cmp) {
            /* Result {-1,0,+1} in A: N and Z say everything, and V is
             * not ours to read (CG-01).  Signed and unsigned alike. */
            cg_emit_branch_lbl(e, "BEQ", "CMPF", cid);
            cg_emit_branch_lbl(e, "BMI", "CMPF", cid);
        } else if (is_unsigned) {
            cg_emit_branch_lbl(e, "BCC", "CMPF", cid);
            cg_emit_branch_lbl(e, "BEQ", "CMPF", cid);
        } else {
            /* Signed >: check Z first, then overflow-correct N */
            cg_emit_branch_lbl(e, "BEQ", "CMPF", cid);  /* a==b -> false */
            cg_emit_branch_lbl(e, "BVC", "CMPV", cid);
            cg_emit_immediate(e, "EOR", 0x8000);  /* fix N for overflow */
            cg_emit_lbl(e, "CMPV", cid);
            cg_emit_branch_lbl(e, "BMI", "CMPF", cid);  /* a<b -> false */
        }
    } else if (op == PC_LEQ) {
        if (runtime_cmp) {
            /* BEQ -> true (a==b), BPL -> false (a>b).  N/Z only (CG-01). */
            cg_emit_branch_lbl(e, "BEQ", "CMPT", cid);
            cg_emit_branch_lbl(e, "BPL", "CMPF", cid);
        } else if (is_unsigned) {
            cg_emit_branch_lbl(e, "BEQ", "CMPT", cid);
            cg_emit_branch_lbl(e, "BCS", "CMPF", cid);
        } else {
            /* Signed <=: check Z first, then overflow-correct N */
            cg_emit_branch_lbl(e, "BEQ", "CMPT", cid);  /* a==b -> true */
            cg_emit_branch_lbl(e, "BVC", "CMPV", cid);
            cg_emit_immediate(e, "EOR", 0x8000);  /* fix N for overflow */
            cg_emit_lbl(e, "CMPV", cid);
            cg_emit_branch_lbl(e, "BPL", "CMPF", cid);  /* a>b -> false */
        }
    } else if (!is_unsigned && !runtime_cmp
               && (op == PC_GEQ || op == PC_LES)) {
        /* Signed >= or < from an INLINE SEC/SBC: V describes this
         * subtraction, so the overflow correction is valid here.  A
         * runtime comparator falls through to the N-only arm below
         * (CG-01). */
        cg_emit_branch_lbl(e, "BVC", "CMPV", cid);
        cg_emit_immediate(e, "EOR", 0x8000);
        cg_emit_lbl(e, "CMPV", cid);
        cg_emit_branch_lbl(e, op == PC_GEQ ? "BMI" : "BPL", "CMPF", cid);
    } else {
        /* EQU/NEQ (Z flag only) or unsigned GEQ/LES */
        const char *branch = "BNE";
        switch (op) {
            case PC_EQU: branch = "BNE"; break;
            case PC_NEQ: branch = "BEQ"; break;
            case PC_GEQ: branch = runtime_cmp ? "BMI" : "BCC"; break;
            case PC_LES: branch = runtime_cmp ? "BPL" : "BCS"; break;
            default: break;
        }
        cg_emit_branch_lbl(e, branch, "CMPF", cid);
    }

    cg_emit_lbl(e, "CMPT", cid);
    cg_emit_immediate(e, "LDA", 1);
    cg_emit_branch_lbl(e, "BRA", "CMPE", cid);
    cg_emit_lbl(e, "CMPF", cid);
    cg_emit_immediate(e, "LDA", 0);
    cg_emit_lbl(e, "CMPE", cid);
    if (push)
        cg_emit_implied(e, "PHA");
}

/* A 16-bit compare. Long, quad, and float compares call a routine
 * and are not this shape. */
static bool word_inline_cmp(const cg_ir_node_t *n) {
    if (!n) return false;
    switch (n->opcode) {
    case PC_EQU: case PC_NEQ:
    case PC_GRT: case PC_GEQ:
    case PC_LES: case PC_LEQ:
        return !cg_type_is_quad_sized(n->optype)
            && !cg_type_is_long_sized(n->optype)
            && !cg_type_is_float(n->optype);
    default:
        return false;
    }
}

/* SBC set N from the subtraction. When V is set, that N is the
 * opposite of the signed result. EOR #$8000 flips it. */
static void emit_n_fix(cg_emitter_t *e) {
    int id = cg_lbl_id++;
    cg_emit_branch_lbl(e, "BVC", "CMPV", id);
    cg_emit_immediate(e, "EOR", 0x8000);
    cg_emit_lbl(e, "CMPV", id);
}

/* Flags are a - b. when_true is a true-jump: branch to lab if the
 * compare holds. A false-jump branches if it does not. The boolean
 * 0/1 is not built. Unsigned reads C. Signed reads N after the
 * overflow fix, and V is the subtraction's own V. */
static void emit_cmp_branch(cg_emitter_t *e, pcode_t op, bool is_unsigned,
                            bool when_true, int lab) {
    if (op == PC_EQU) {
        cg_emit_branch_local(e, when_true ? "BEQ" : "BNE", lab);
    } else if (op == PC_NEQ) {
        cg_emit_branch_local(e, when_true ? "BNE" : "BEQ", lab);
    } else if (is_unsigned && op == PC_GEQ) {
        cg_emit_branch_local(e, when_true ? "BCS" : "BCC", lab);
    } else if (is_unsigned && op == PC_LES) {
        cg_emit_branch_local(e, when_true ? "BCC" : "BCS", lab);
    } else if (is_unsigned && op == PC_GRT) {
        if (when_true) {
            int skip = cg_lbl_id++;
            cg_emit_branch_lbl(e, "BEQ", "SKP", skip);
            cg_emit_branch_local(e, "BCS", lab);
            cg_emit_lbl(e, "SKP", skip);
        } else {
            cg_emit_branch_local(e, "BCC", lab);
            cg_emit_branch_local(e, "BEQ", lab);
        }
    } else if (is_unsigned && op == PC_LEQ) {
        if (when_true) {
            cg_emit_branch_local(e, "BEQ", lab);
            cg_emit_branch_local(e, "BCC", lab);
        } else {
            int skip = cg_lbl_id++;
            cg_emit_branch_lbl(e, "BEQ", "SKP", skip);
            cg_emit_branch_local(e, "BCS", lab);
            cg_emit_lbl(e, "SKP", skip);
        }
    } else if (op == PC_GEQ || op == PC_LES) {
        emit_n_fix(e);
        if (op == PC_GEQ)
            cg_emit_branch_local(e, when_true ? "BPL" : "BMI", lab);
        else
            cg_emit_branch_local(e, when_true ? "BMI" : "BPL", lab);
    } else if (op == PC_GRT) {
        if (when_true) {
            int skip = cg_lbl_id++;
            cg_emit_branch_lbl(e, "BEQ", "SKP", skip);
            emit_n_fix(e);
            cg_emit_branch_local(e, "BPL", lab);
            cg_emit_lbl(e, "SKP", skip);
        } else {
            cg_emit_branch_local(e, "BEQ", lab);
            emit_n_fix(e);
            cg_emit_branch_local(e, "BMI", lab);
        }
    } else {
        if (when_true) {
            cg_emit_branch_local(e, "BEQ", lab);
            emit_n_fix(e);
            cg_emit_branch_local(e, "BMI", lab);
        } else {
            int skip = cg_lbl_id++;
            cg_emit_branch_lbl(e, "BEQ", "SKP", skip);
            emit_n_fix(e);
            cg_emit_branch_local(e, "BPL", lab);
            cg_emit_lbl(e, "SKP", skip);
        }
    }
}

/* The left word is the only stack operand. Signed inequalities
 * need V, and CMP does not set V, so those subtract. Equality and
 * the unsigned compares use CMP. An unsigned compare with zero
 * still subtracts: the peephole deletes CMP #$0000 after PLA, and
 * PLA does not set the carry those branches read.
 * Returns true when the following false-jump or true-jump was
 * emitted from these flags, so the caller skips that node. */
static bool emit_const_word_cmp(cg_emitter_t *e, const cg_ir_node_t *cmp,
                                int imm) {
    bool is_unsigned = cg_type_is_unsigned(cmp->optype);
    bool relational = cmp->opcode != PC_EQU && cmp->opcode != PC_NEQ;
    bool needs_v = relational && !is_unsigned;
    bool branch = cmp->next && (cmp->next->opcode == PC_FJP ||
                                cmp->next->opcode == PC_TJP);
    cg_emit_implied(e, "PLA");
    if (needs_v || (imm == 0 && relational)) {
        cg_emit_implied(e, "SEC");
        cg_emit_immediate(e, "SBC", imm);
    } else {
        cg_emit_immediate(e, "CMP", imm);
    }
    if (branch) {
        emit_cmp_branch(e, cmp->opcode, is_unsigned,
                        cmp->next->opcode == PC_TJP, cmp->next->q);
        return true;
    }
    emit_cmp_bool(e, cmp->opcode, is_unsigned, false, true);
    return false;
}

/* A word-to-word convert changes no bits. */
static const cg_ir_node_t *skip_word_cnv(const cg_ir_node_t *n) {
    while (n && n->opcode == PC_CNV &&
           cg_type_size((cg_type_t)n->q) == 2 &&
           cg_type_size((cg_type_t)n->r) == 2)
        n = n->next;
    return n;
}

/* Equality reads Z. An unsigned compare reads C. CMP sets both.
 * A signed inequality also reads V, and CMP does not set V, so
 * that compare subtracts. */
static int cell_cmp_needs_sbc(pcode_t op, int is_unsigned) {
    if (is_unsigned || op == PC_EQU || op == PC_NEQ)
        return 0;
    return 1;
}

static int cell_word_cmp(const cg_ir_node_t *n) {
    return n && word_inline_cmp(n) && cg_type_size(n->optype) == 2;
}

/* Left cell, optional word convert, right cell, optional word
 * convert, then a 16-bit compare. The compare node is returned.
 * A constant, a byte, and a long are not this pair. */
static const cg_ir_node_t *cell_cmp_pair(const cg_ir_node_t *lhs, int local_size,
                                        int *lhs_off, const char **lhs_name, int *lhs_far,
                                        int *rhs_off, const char **rhs_name, int *rhs_far) {
    if (!direct_word_cell(lhs, local_size, 0, lhs_off, lhs_name, lhs_far))
        return NULL;
    const cg_ir_node_t *rhs = skip_word_cnv(lhs->next);
    if (!direct_word_cell(rhs, local_size, 0, rhs_off, rhs_name, rhs_far))
        return NULL;
    const cg_ir_node_t *cmp = skip_word_cnv(rhs->next);
    if (!cell_word_cmp(cmp))
        return NULL;
    return cmp;
}

static void emit_cell_cmp_flags(cg_emitter_t *e, pcode_t op, int is_unsigned,
                               const char *lhs_name, int lhs_off, int lhs_far,
                               const char *rhs_name, int rhs_off, int rhs_far) {
    emit_cell_word(e, "LDA", lhs_name, lhs_off, lhs_far);
    if (cell_cmp_needs_sbc(op, is_unsigned)) {
        cg_emit_implied(e, "SEC");
        emit_cell_alu_mem(e, "SBC", rhs_name, rhs_off, rhs_far);
    } else {
        emit_cell_alu_mem(e, "CMP", rhs_name, rhs_off, rhs_far);
    }
}

/* The compare's only consumer is a branch, or a store into a
 * direct cell. The branch reads the flags. The store leaves 0
 * or 1 in A and writes that cell. A logical not, a kept word,
 * and a store through a pointer stay on the stack. */
static cg_ir_node_t *direct_cell_cmp_load(cg_emitter_t *e, const cg_ir_node_t *lhs,
                                          int local_size) {
    int lhs_off = 0, lhs_far = 0, rhs_off = 0, rhs_far = 0;
    const char *lhs_name = NULL;
    const char *rhs_name = NULL;
    const cg_ir_node_t *cmp = cell_cmp_pair(lhs, local_size,
                                            &lhs_off, &lhs_name, &lhs_far,
                                            &rhs_off, &rhs_name, &rhs_far);
    if (!cmp || !cmp->next)
        return NULL;
    cg_ir_node_t *use = cmp->next;
    int is_unsigned = cg_type_is_unsigned(cmp->optype);
    if (use->opcode == PC_FJP || use->opcode == PC_TJP) {
        emit_cell_cmp_flags(e, cmp->opcode, is_unsigned,
                            lhs_name, lhs_off, lhs_far,
                            rhs_name, rhs_off, rhs_far);
        emit_cmp_branch(e, cmp->opcode, is_unsigned,
                        use->opcode == PC_TJP, use->q);
        return use;
    }
    if ((use->opcode == PC_STR || use->opcode == PC_SRO) &&
        cg_type_size(use->optype) == 2) {
        int dst_off = 0, dst_far = 0;
        const char *dst_name = NULL;
        if (use->opcode == PC_STR) {
            if (use->q < 0)
                return NULL;
            dst_off = use->q;
        } else {
            if (!use->str)
                return NULL;
            dst_name = use->str;
            dst_far = use->s ? 1 : 0;
        }
        emit_cell_cmp_flags(e, cmp->opcode, is_unsigned,
                            lhs_name, lhs_off, lhs_far,
                            rhs_name, rhs_off, rhs_far);
        emit_cmp_bool(e, cmp->opcode, is_unsigned, false, false);
        emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
        return use;
    }
    return NULL;
}

/* Address of the destination, then the same pair, then a word
 * store. One load of each operand. The boolean is written once. */
static cg_ir_node_t *direct_cell_cmp_addr(cg_emitter_t *e, const cg_ir_node_t *addr,
                                          int local_size) {
    int dst_off = 0, dst_far = 0;
    const char *dst_name = NULL;
    if (!direct_word_cell(addr, local_size, 1, &dst_off, &dst_name, &dst_far))
        return NULL;
    int lhs_off = 0, lhs_far = 0, rhs_off = 0, rhs_far = 0;
    const char *lhs_name = NULL;
    const char *rhs_name = NULL;
    const cg_ir_node_t *cmp = cell_cmp_pair(addr->next, local_size,
                                            &lhs_off, &lhs_name, &lhs_far,
                                            &rhs_off, &rhs_name, &rhs_far);
    if (!cmp || !cmp->next)
        return NULL;
    cg_ir_node_t *sto = cmp->next;
    if (sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    int is_unsigned = cg_type_is_unsigned(cmp->optype);
    emit_cell_cmp_flags(e, cmp->opcode, is_unsigned,
                        lhs_name, lhs_off, lhs_far,
                        rhs_name, rhs_off, rhs_far);
    emit_cmp_bool(e, cmp->opcode, is_unsigned, false, false);
    emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
    return sto;
}

/* 5 > a is a < 5, for a signed or an unsigned word. Equality
 * commutes. The cell is the left operand of the swapped
 * relation, and the constant is the immediate. */
static pcode_t swap_rel(pcode_t op) {
    if (op == PC_GRT) return PC_LES;
    if (op == PC_LES) return PC_GRT;
    if (op == PC_GEQ) return PC_LEQ;
    if (op == PC_LEQ) return PC_GEQ;
    return op;
}

static void emit_left_cmp_flags(cg_emitter_t *e, pcode_t op, int is_unsigned,
                                const char *name, int off, int far, unsigned imm) {
    int relational = op != PC_EQU && op != PC_NEQ;
    emit_cell_word(e, "LDA", name, off, far);
    if (cell_cmp_needs_sbc(op, is_unsigned) || (imm == 0 && relational)) {
        cg_emit_implied(e, "SEC");
        cg_emit_immediate(e, "SBC", (int)imm);
    } else {
        cg_emit_immediate(e, "CMP", (int)imm);
    }
}

/* Constant, direct word, 16-bit compare, branch. The branch is
 * the last node. A returned compare is not a branch. A byte is
 * not this cell. *out is set only on a match. */
static int emit_left_const_cmp(cg_emitter_t *e, const cg_ir_node_t *lod,
                               int local_size, unsigned imm,
                               cg_ir_node_t **out) {
    int off = 0, far = 0;
    const char *name = NULL;
    if (!lod || !direct_word_cell(lod, local_size, 0, &off, &name, &far))
        return 0;
    const cg_ir_node_t *cmp = skip_word_cnv(lod->next);
    if (!cell_word_cmp(cmp) || !cmp->next)
        return 0;
    cg_ir_node_t *br = cmp->next;
    if (br->opcode != PC_FJP && br->opcode != PC_TJP)
        return 0;
    pcode_t op = swap_rel(cmp->opcode);
    int is_unsigned = cg_type_is_unsigned(cmp->optype);
    emit_left_cmp_flags(e, op, is_unsigned, name, off, far, imm);
    emit_cmp_branch(e, op, is_unsigned, br->opcode == PC_TJP, br->q);
    *out = br;
    return 1;
}

/* Address, constant, direct word, compare, word store. The
 * boolean is written once. Subtract is not a compare. */
static cg_ir_node_t *direct_cell_cmpleft(cg_emitter_t *e, const cg_ir_node_t *addr,
                                         int local_size) {
    const cg_ir_node_t *ldc = addr->next;
    if (!ldc || ldc->opcode != PC_LDC || !cg_type_is_word_sized(ldc->optype))
        return NULL;
    unsigned imm = (unsigned)ldc->operand.word_val & 0xFFFFu;
    cg_ir_node_t *lod = ldc->next;
    imm = fold_word_const_run(imm, &lod, NULL);
    int off = 0, far = 0;
    const char *name = NULL;
    if (!lod || !direct_word_cell(lod, local_size, 0, &off, &name, &far))
        return NULL;
    const cg_ir_node_t *cmp = skip_word_cnv(lod->next);
    if (!cell_word_cmp(cmp) || !cmp->next)
        return NULL;
    cg_ir_node_t *sto = cmp->next;
    if (sto->opcode != PC_STO || cg_type_size(sto->optype) != 2)
        return NULL;
    int dst_off = 0, dst_far = 0;
    const char *dst_name = NULL;
    if (!direct_word_cell(addr, local_size, 1, &dst_off, &dst_name, &dst_far))
        return NULL;
    pcode_t op = swap_rel(cmp->opcode);
    int is_unsigned = cg_type_is_unsigned(cmp->optype);
    emit_left_cmp_flags(e, op, is_unsigned, name, off, far, imm);
    emit_cmp_bool(e, op, is_unsigned, false, false);
    emit_cell_word(e, "STA", dst_name, dst_off, dst_far);
    return sto;
}

/* ORCA/C asm { ... } text -> asmiigs source (blocker register A4e).  One instruction per line;
 * `name:` becomes a column-0 label; dcb/dcw/dcl are one/two/four constant bytes (asmiigs' own
 * `dcb` is "a block of N bytes"); C hex constants 0x1F become $1F and character
 * constants their value. */
/* The value of the C character constant at P ('A', '\n', '\x41', '\101'),
 * with *END just past it; -1 when P does not hold exactly one character. */
static int asm_char_constant(const char *p, const char **end) {
    if (*p != '\'') return -1;
    const char *q = p + 1;
    int v;
    if (*q == '\\') {
        q++;
        switch (*q) {
            case 'n': v = '\n'; q++; break;
            case 't': v = '\t'; q++; break;
            case 'r': v = '\r'; q++; break;
            case 'b': v = '\b'; q++; break;
            case 'f': v = '\f'; q++; break;
            case 'v': v = '\v'; q++; break;
            case 'a': v = 7; q++; break;
            case 'x': case 'X': {
                char *e;
                long h = strtol(q + 1, &e, 16);
                if (e == q + 1) return -1;
                v = (int)(h & 0xFF);
                q = e;
                break;
            }
            default:
                if (*q >= '0' && *q <= '7') {
                    v = 0;
                    for (int k = 0; k < 3 && *q >= '0' && *q <= '7'; k++) v = v * 8 + (*q++ - '0');
                    v &= 0xFF;
                } else if (*q) {
                    v = (unsigned char)*q++;          /* \' \" \\ \? */
                } else {
                    return -1;
                }
        }
    } else if (*q && *q != '\'') {
        v = (unsigned char)*q++;
    } else {
        return -1;
    }
    if (*q != '\'') return -1;
    *end = q + 1;
    return v;
}

static void asm_operand_text(char *dst, size_t cap, const char *src) {
    size_t n = 0;
    for (const char *p = src; *p && n + 2 < cap; ) {
        const char *ce;
        int cv = asm_char_constant(p, &ce);
        if (cv >= 0 && n + 4 < cap) {
            /* ORCA/C reads an operand as a C expression, so a character
             * constant is its value; asmiigs would read 'A' inside DC I1'..'
             * as the end of the field (CC-56). */
            n += (size_t)snprintf(dst + n, cap - n, "$%02X", cv);
            p = ce;
            continue;
        }
        if (isalnum((unsigned char)*p) || *p == '_' || *p == '~') {
            const char *b = p;
            while (isalnum((unsigned char)*p) || *p == '_' || *p == '~') p++;
            if (b[0] == '0' && (b[1] == 'x' || b[1] == 'X') && p - b > 2) {
                dst[n++] = '$';
                b += 2;
            }
            while (b < p && n + 1 < cap) dst[n++] = *b++;
        } else {
            dst[n++] = *p++;
        }
    }
    dst[n] = '\0';
}

/* Replace each frame placeholder the front end left in an asm operand --
 * \001L<q>\001 for a local, \001P<q>\001 for a parameter -- with the direct-page
 * address gen gives that object everywhere else: a local at q, a parameter at
 * local_size + 4 + q (CC-53).  Returns false when one lies beyond direct page,
 * where no asm operand can reach it. */
static bool asm_frame_operands(char *dst, size_t cap, const char *src, int local_size) {
    size_t n = 0;
    bool ok = true;
    while (*src && n + 1 < cap) {
        if (src[0] == '\001' && (src[1] == 'L' || src[1] == 'P')) {
            char kind = src[1];
            char *end;
            long q = strtol(src + 2, &end, 10);
            if (*end == '\001') {
                long a = kind == 'L' ? q : local_size + 4 + q;
                if (a < 0 || a > 255) ok = false;
                n += (size_t)snprintf(dst + n, cap - n, "%ld", a);
                if (n >= cap) n = cap - 1;
                src = end + 1;
                continue;
            }
        }
        dst[n++] = *src++;
    }
    dst[n] = '\0';
    return ok;
}

static void emit_asm_text(cg_emitter_t *e, const char *text, int local_size);

void cg_gen_emit_asm(cg_emitter_t *e, const char *text) {
    emit_asm_text(e, text, 0);
}

static void emit_asm_text(cg_emitter_t *e, const char *text, int local_size) {
    if (!text) return;
    const char *t = text;
    while (*t) {
        const char *eol = strchr(t, '\n');
        size_t len = eol ? (size_t)(eol - t) : strlen(t);
        char line[512];
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, t, len);
        line[len] = '\0';
        t = eol ? eol + 1 : t + len;
        char *q = line;
        while (*q == ' ' || *q == '\t') q++;
        /* labels */
        for (;;) {
            char *r = q;
            while (isalnum((unsigned char)*r) || *r == '_') r++;
            char *c2 = r;
            while (*c2 == ' ' || *c2 == '\t') c2++;
            if (r > q && *c2 == ':') {
                char lab[160];
                snprintf(lab, sizeof(lab), "%.*s", (int)(r - q), q);
                cg_emit_raw(e, lab);
                q = c2 + 1;
                while (*q == ' ' || *q == '\t') q++;
            } else break;
        }
        if (!*q) continue;
        char *m = q;
        while (isalnum((unsigned char)*q)) q++;
        char mn[8];
        snprintf(mn, sizeof(mn), "%.*s", (int)(q - m) > 7 ? 7 : (int)(q - m), m);
        while (*q == ' ' || *q == '\t') q++;
        char op[400];
        char *last = q + strlen(q);
        while (last > q && (last[-1] == ' ' || last[-1] == '\t' || last[-1] == '\r')) last--;
        *last = '\0';
        char raw[400];
        asm_operand_text(raw, sizeof(raw), q);
        if (!asm_frame_operands(op, sizeof(op), raw, local_size)) {
            cg_emit_raw(e, "        AERROR 'an asm operand names an automatic variable "
                           "or parameter beyond direct page (frame too large)'");
            continue;
        }
        char out[520];
        if (!strcasecmp(mn, "dcb")) snprintf(out, sizeof(out), "        DC I1'%s'", op);
        else if (!strcasecmp(mn, "dcw")) snprintf(out, sizeof(out), "        DC I2'%s'", op);
        else if (!strcasecmp(mn, "dcl")) snprintf(out, sizeof(out), "        DC I4'%s'", op);
        else if (*op) snprintf(out, sizeof(out), "        %s %s", mn, op);
        else snprintf(out, sizeof(out), "        %s", mn);
        cg_emit_raw(e, out);
    }
}

/* Ledger CG-acc-pick.  The bytes the instructions and data of generated
 * assembly text take, as asmiigs assembles them: the forms emit_asm.c and the
 * two generators write.  An estimate for text it does not know (inline asm is
 * the same in both versions of a function). */
static bool pick_word_mn(const char *mn, const char *const *set) {
    for (; *set; set++) if (!strcasecmp(mn, *set)) return true;
    return false;
}

static long pick_dc_bytes(const char *p) {
    long n = 0;
    while (*p) {
        if (*p == '"') {                        /* a string: its characters */
            for (p++; *p && *p != '"'; p++) n++;
            if (*p) p++;
        } else if ((p[0] == 'I' || p[0] == 'i') && p[1] >= '1' && p[1] <= '4' && p[2] == '\'') {
            int w = p[1] - '0';
            n += w;
            for (p += 3; *p && *p != '\''; p++) if (*p == ',') n += w;
            if (*p) p++;
        } else {
            p++;
        }
    }
    return n;
}

static long pick_line_bytes(const char *line, bool *m8, bool *x8) {
    static const char *const m_ops[] = {"LDA", "ADC", "AND", "CMP", "EOR", "ORA", "SBC",
                                        "BIT", NULL};
    static const char *const x_ops[] = {"LDX", "LDY", "CPX", "CPY", NULL};
    static const char *const br2[] = {"BRA", "BEQ", "BNE", "BCC", "BCS", "BPL", "BMI",
                                       "BVC", "BVS", NULL};
    static const char *const dirs[] = {"LONGA", "LONGI", "EXPORT", "IMPORT", "ENTRY", "END",
                                       "ENDP", "PROC", "START", "DATA", "ALIGN", "CASE",
                                       "OBJCASE", "GEQU", "EQU", NULL};
    char mn[16], op[256];
    const char *p = line;
    if (*p == ';' || *p == '\0' || *p == '\n') return 0;
    if (*p != ' ' && *p != '\t') {              /* a label, perhaps with a directive */
        while (*p && *p != ' ' && *p != '\t' && *p != '\n') p++;
    }
    while (*p == ' ' || *p == '\t') p++;
    int k = 0;
    while (*p && *p != ' ' && *p != '\t' && *p != '\n' && k < 15) mn[k++] = *p++;
    mn[k] = 0;
    if (!k || mn[0] == ';') return 0;
    while (*p == ' ' || *p == '\t') p++;
    k = 0;
    while (*p && *p != '\n' && *p != ';' && k < 255) op[k++] = *p++;
    while (k && (op[k - 1] == ' ' || op[k - 1] == '\t')) k--;
    op[k] = 0;
    if (!strcasecmp(mn, "DS")) return strtol(op, NULL, 0);
    if (!strcasecmp(mn, "DC")) return pick_dc_bytes(op);
    if (pick_word_mn(mn, dirs)) return 0;
    if (!strcasecmp(mn, "SEP") || !strcasecmp(mn, "REP")) {
        long v = op[0] == '#' ? (op[1] == '$' ? strtol(op + 2, NULL, 16) : strtol(op + 1, NULL, 0)) : 0;
        bool set = !strcasecmp(mn, "SEP");
        if (v & 0x20) *m8 = set;
        if (v & 0x10) *x8 = set;
        return 2;
    }
    if (!op[0] || !strcasecmp(op, "A")) return 1;
    if (pick_word_mn(mn, br2)) return 2;
    if (!strcasecmp(mn, "BRL") || !strcasecmp(mn, "PER") || !strcasecmp(mn, "PEA") ||
        !strcasecmp(mn, "MVN") || !strcasecmp(mn, "MVP")) return 3;
    if (!strcasecmp(mn, "JSL") || !strcasecmp(mn, "JML")) return 4;
    if (!strcasecmp(mn, "PEI")) return 2;
    if (op[0] == '#') {
        if (pick_word_mn(mn, m_ops)) return *m8 ? 2 : 3;
        if (pick_word_mn(mn, x_ops)) return *x8 ? 2 : 3;
        return 2;
    }
    if (op[0] == '[' || op[0] == '(' || strstr(op, ",S") || strstr(op, ",s")) return 2;
    if (op[0] == '>') return 4;
    if (op[0] == '$') {
        int digits = 0;
        for (const char *q = op + 1; isxdigit((unsigned char)*q); q++) digits++;
        return digits <= 2 ? 2 : digits <= 4 ? 3 : 4;
    }
    if (isdigit((unsigned char)op[0])) return strtol(op, NULL, 0) < 0x100 ? 2 : 3;
    return 3;                                   /* a symbol: absolute */
}

static long pick_text_bytes(FILE *f) {
    char line[1024];
    long n = 0;
    bool m8 = false, x8 = false;
    fseek(f, 0, SEEK_SET);
    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        n += pick_line_bytes(line, &m8, &x8);
        while (len == sizeof(line) - 1 && line[len - 1] != '\n' && fgets(line, sizeof(line), f))
            len = strlen(line);         /* the rest of a long line (a -g marker) */
    }
    return n;
}

/* Copy a generated function to `e`; `note`, if any, after its first line
 * that names it. */
static void pick_copy(cg_emitter_t *e, FILE *f, const char *note) {
    bool noted = !note;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = size > 0 ? malloc((size_t)size + 1) : NULL;
    if (!text) return;
    size_t got = fread(text, 1, (size_t)size, f);
    text[got] = 0;
    for (char *line = text, *nl; line && *line; line = nl ? nl + 1 : NULL) {
        nl = strchr(line, '\n');
        if (nl) *nl = 0;
        cg_emit_raw(e, line);
        if (!noted && strstr(line, "--- Function: ")) {
            cg_emit_comment(e, "%s", note);
            noted = true;
        }
    }
    free(text);
}

static void gen_function_stack(cg_emitter_t *e, const gen_func_record_t *func,
                               const cg_config_t *config, const char *acc_note);

static void gen_function(cg_emitter_t *e, const gen_func_record_t *func,
                         const cg_config_t *config) {
    if (!func->name || !func->ir_head) return;
    word_ret_in_y = 0;

    /* Ledger CG-acc-1: the accumulator generator takes the functions it
     * covers whole; the rest are generated below.  Ledger CG-acc-lines: with
     * -g too (it writes the source locations), since -g must change no
     * instruction.  Ledger CG-acc-default: in either shape when the front end
     * asks (config->acc_gen: cciigs unless --gen=stack); it is told the shape,
     * and the forms only MPW's bytes need stay under that shape.  A function
     * that accesses a volatile object stays here:
     * the accumulator generator reuses a value in A and merges loads, and a
     * volatile access must happen every time (CG-05, CG-acc-fixes). */
    cg_acc_set_mpw_shape(config->mpw_shape);
    bool acc_tried = config->acc_gen && !func->vol.qualified;
    /* Ledger CG-acc-pick.  In the idealized shape a function the accumulator
     * generator covers is generated both ways and the smaller is kept (the
     * accumulator's on a tie).  Under --shape=mpw the accumulator generator's
     * is kept: it is MPW IIGS C's shape. */
    if (acc_tried && config->acc_pick && !config->mpw_shape) {
        FILE *ta = tmpfile(), *ts = tmpfile();
        cg_emitter_t *ea = ta ? cg_emitter_create(ta) : NULL;
        cg_emitter_t *es = ts ? cg_emitter_create(ts) : NULL;
        if (ea && es) {
            bool ok = cg_acc_function(ea, func->name, func->entry_alias, func->is_private,
                                      func->ir_head, &func->locals, func->param_size);
            if (ok) {
                char note[96];
                word_ret_in_y = 0;
                gen_function_stack(es, func, config, NULL);
                long ba = pick_text_bytes(ta), bs = pick_text_bytes(ts);
                bool stack = bs < ba;
                snprintf(note, sizeof(note), "accumulator generator: %ld bytes, this one %ld",
                         ba, bs);
                pick_copy(e, stack ? ts : ta, stack ? note : NULL);
                cg_emitter_merge_externs(e, stack ? es : ea);
            }
            cg_emitter_free(ea);
            cg_emitter_free(es);
            fclose(ta);
            fclose(ts);
            if (ok) return;
            word_ret_in_y = 0;
            gen_function_stack(e, func, config, cg_acc_reason());
            return;
        }
        if (ea) cg_emitter_free(ea);
        if (es) cg_emitter_free(es);
        if (ta) fclose(ta);
        if (ts) fclose(ts);
    }
    if (acc_tried &&
        cg_acc_function(e, func->name, func->entry_alias, func->is_private,
                        func->ir_head, &func->locals, func->param_size))
        return;
    gen_function_stack(e, func, config, acc_tried ? cg_acc_reason() : NULL);
}

/* The stack generator.  `acc_note`: why the accumulator generator did not
 * take the function, written as a comment. */
static void gen_function_stack(cg_emitter_t *e, const gen_func_record_t *func,
                               const cg_config_t *config, const char *acc_note) {
    cg_emit_blank(e);
    cg_emit_comment(e, "--- Function: %s ---", func->name);
    if (acc_note) cg_emit_comment(e, "accumulator generator: %s", acc_note);

    /* PROC directive */
    if (func->is_private)
        cg_emit_proc_start_private(e, func->name);
    else
        cg_emit_proc_start(e, func->name);
    if (func->entry_alias && strcmp(func->entry_alias, func->name) != 0)
        cg_emit_proc_alias(e, func->entry_alias);

    /* Walk the IR and generate code */
    const char *debug_file=NULL;int debug_line=0;
    cg_ir_node_t *prev_ir_node = NULL;
    for (cg_ir_node_t *n = func->ir_head; n; prev_ir_node = n, n = n->next) {
        if(config->debug_info) {
            /* A marker covers every instruction up to the next one, so a node
             * WITHOUT a location must close the open range explicitly rather
             * than silently inherit it (LOOPA-10). */
            bool located = n->source_file && n->line_number > 0;
            if(located && (!debug_file || strcmp(debug_file,n->source_file)!=0 ||
                           debug_line!=n->line_number)) {
                cg_emit_source_marker(e,n->source_file,n->line_number);
                debug_file=n->source_file;debug_line=n->line_number;
            } else if(!located && debug_file) {
                cg_emit_source_marker(e,NULL,0);
                debug_file=NULL;debug_line=0;
            }
        }
        switch (n->opcode) {

        /*=== Function entry ===*/
        case PC_ENT:
            /* __saveds (n->s != 0): a toolbox/GS-OS callback (WDEF/CDEF/MDEF)
             * is JSL'd by the toolbox with ITS OWN DP/DBR.  Save the caller
             * DBR (PHB) and ESTABLISH DBR=$00 so the bank-0 globals the cciigs
             * DBR=$00 data model assumes stay reachable.  The caller DP is
             * already saved by the normal PHD frame setup below (and restored
             * by PLD in the epilogue); the saved DBR byte sits just below the
             * frame and is popped (PLB) in the epilogue after frame teardown.
             * PEA $0000 / PLB / PLB sets DBR=$00 explicitly (PHK/PLB would set
             * it to the bank-of-code, NOT $00). */
            if (n->s) {
                cg_emit_comment(e, "__saveds: save caller DBR, set DBR=$00");
                cg_emit_implied(e, "PHB");
                cg_emit_pea_value(e, 0x0000);
                cg_emit_implied(e, "PLB");
                cg_emit_implied(e, "PLB");
            }
            if (n->q > 0) {
                cg_emit_comment(e, "local frame: %d bytes", n->q);
                cg_emit_implied(e, "TSC");
                cg_emit_implied(e, "SEC");
                cg_emit_immediate(e, "SBC", n->q);
                cg_emit_implied(e, "TCS");
                cg_emit_implied(e, "PHD");
                cg_emit_implied(e, "TCD");
            } else {
                cg_emit_implied(e, "PHD");
                cg_emit_implied(e, "TSC");
                cg_emit_implied(e, "TCD");
            }
            quad_ret_slot = (
                             n->operand.long_val > 0) ? (int)n->operand.long_val : 0;
            if (quad_ret_slot) {
                /* CC-78: X is the caller's eight-byte result space. */
                cg_emit_comment(e, "long long result: pointer from X");
                cg_emit_direct(e, "STX", quad_ret_slot);
                cg_emit_direct(e, "STZ", quad_ret_slot + 2);
            }
            /* Large-frame support: if locals+params+saved-regs can exceed
               the 1-byte DP offset limit (255), store the current DP as a
               24-bit self-pointer at DP $0C-$0E so DP-indirect-LONG-indexed
               access (LDA [$0C],Y) can reach any 16-bit offset in bank 0 —
               where the frame/stack live — regardless of DBR. */
            if (func->local_size + func->param_size + 6 > 255) {
                cg_emit_comment(e, "frame self-ptr (24-bit) for large-frame access");
                cg_emit_implied(e, "TDC");                /* A = current DP */
                cg_emit_direct(e, "STA", CG_DP_FP);       /* $0C-$0D = DP */
                cg_emit_direct(e, "STZ", CG_DP_FP + 2);   /* $0E-$0F = bank 0 */
            }
            break;

        /*=== Function exit ===*/
        case PC_RET:
            /* Pop return value into registers, then do epilogue + RTL.
             * ORCA-compatible convention: word returns in A, long returns A=low X=high.
             * PLD and TSC/TCS don't modify X or Y, so use Y as temp for A. */
            if (cg_type_is_float(n->optype)) {
                /* CG-11: the value goes to ~RealVal and its address comes
                 * back in Y (offset, moved to A below) and X (bank). */
                char rbuf[48];
                cg_emit_comment(e, "float return: value to ~RealVal, A=offset X=bank");
                /* A storage-format result is widened first: ~RealVal holds
                 * an extended, as ORCA's ~CDoubleRet leaves it. */
                if (n->optype == CG_TYPE_REAL)
                    cg_emit_jsl(e, "~S2X");
                else if (n->optype == CG_TYPE_DOUBLE)
                    cg_emit_jsl(e, "~D2X");
                for (int off = 0; off < cg_type_size(CG_TYPE_EXTENDED); off += 2) {
                    cg_emit_implied(e, "PLA");
                    snprintf(rbuf, sizeof(rbuf), off ? "        STA >~RealVal+%d"
                                                     : "        STA >~RealVal", off);
                    cg_emit_raw(e, rbuf);
                }
                cg_emit_raw(e, "        LDY #~RealVal");
                cg_emit_raw(e, "        LDX #^~RealVal");
            } else if (cg_type_is_quad_sized(n->optype) && quad_ret_slot) {
                /* CC-78: low word first, into the caller's result space. */
                char qbuf[48];
                cg_emit_comment(e, "long long return: value to [result pointer]");
                for (int off = 0; off < 8; off += 2) {
                    cg_emit_implied(e, "PLA");
                    if (off) {
                        cg_emit_immediate(e, "LDY", off);
                        snprintf(qbuf, sizeof(qbuf), "        STA [$%02X],Y", quad_ret_slot);
                    } else {
                        snprintf(qbuf, sizeof(qbuf), "        STA [$%02X]", quad_ret_slot);
                    }
                    cg_emit_raw(e, qbuf);
                }
            } else if (cg_type_is_long_sized(n->optype)) {
                cg_emit_comment(e, "long return: A=low, X=high");
                if (!long_ret_ready) {
                    cg_emit_implied(e, "PLA");   /* A = low word */
                    cg_emit_implied(e, "TAY");   /* Y = low word (survives epilogue) */
                    cg_emit_implied(e, "PLX");   /* X = high word (survives epilogue) */
                }
                long_ret_ready = 0;
            } else if (n->optype != CG_TYPE_VOID &&
                       !cg_type_is_quad_sized(n->optype)) {
                /* A direct word return already left the value in Y. */
                if (!word_ret_in_y) {
                    cg_emit_implied(e, "PLA");   /* A = return value */
                    cg_emit_implied(e, "TAY");   /* Y survives the epilogue */
                }
                word_ret_in_y = 0;
            }
            if (func->local_size > 0) {
                cg_emit_comment(e, "epilogue");
                cg_emit_implied(e, "PLD");
                cg_emit_implied(e, "TSC");
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", func->local_size);
                cg_emit_implied(e, "TCS");
            } else {
                cg_emit_implied(e, "PLD");
            }
            /* __saveds (n->r != 0): the caller DP was just restored by the PLD
             * above; now restore the caller DBR saved by the prologue's PHB.
             * The frame teardown left SP one byte below the saved-DBR byte, so
             * PLB pops it and lands SP exactly where the non-__saveds path is
             * (just below the JSL return address) — the Pascal arg-strip / RTL
             * below run unchanged. */
            if (n->r) {
                cg_emit_comment(e, "__saveds: restore caller DBR");
                cg_emit_implied(e, "PLB");
            }
            /* Pascal/toolbox convention (n->s != 0): the CALLEE strips its own
             * `n->q` argument bytes.  SP now points just below the 3-byte JSL
             * return address (args sit immediately above it: param low byte at
             * S+4 per the PC_LOP layout).  Relocate the 3-byte return address
             * UP over the args using stack-relative addressing (no extra
             * registers — the return value is already parked in Y / Y+X), then
             * raise SP by the arg bytes so the trailing RTL lands clean and the
             * caller sees a popped stack.  Mirrors the ORCA "callee-pops"
             * EndCall epilogue. */
            if (n->s && n->q > 0) {
                int pb = n->q;
                char buf[64];
                cg_emit_comment(e, "pascal: strip %d arg byte(s) (callee-pops)", pb);
                if (pb + 3 <= 255) {
                    /* Ledger CC-pascal-ret: the return address (PCL/PCH at
                     * 1,S, bank at 3,S) moved up by pb.  The high word (PCH,
                     * bank) first, then the low word (PCL, PCH): the second
                     * rewrites one byte of the first with the same value.
                     * This copied PCL/PCH first, then the bank from 3,S;
                     * with pb = 2 that byte had just become PCL, so a pascal
                     * function with one word argument returned to bank PCL. */
                    cg_emit_raw(e, "        LDA 2,S");            /* PCH/bank     */
                    snprintf(buf, sizeof(buf), "        STA %d,S", 2 + pb);
                    cg_emit_raw(e, buf);
                    cg_emit_raw(e, "        LDA 1,S");            /* PCL/PCH      */
                    snprintf(buf, sizeof(buf), "        STA %d,S", 1 + pb);
                    cg_emit_raw(e, buf);
                    cg_emit_implied(e, "TSC");
                    cg_emit_implied(e, "CLC");
                    cg_emit_immediate(e, "ADC", pb);
                    cg_emit_implied(e, "TCS");
                } else {
                    /* Large arg block: route the 3-byte return address through
                     * DP scratch (caller's DP is live here, but $04/$06 are
                     * codegen scratch in every frame), bump SP, push it back. */
                    cg_emit_implied(e, "PLA");                   /* PCL/PCH      */
                    cg_emit_direct(e, "STA", 4);
                    cg_emit_raw(e, "        SEP #$20");
                    cg_emit_implied(e, "PLA");                   /* bank         */
                    cg_emit_direct(e, "STA", 6);
                    cg_emit_raw(e, "        REP #$20");
                    cg_emit_implied(e, "TSC");
                    cg_emit_implied(e, "CLC");
                    cg_emit_immediate(e, "ADC", pb);
                    cg_emit_implied(e, "TCS");
                    cg_emit_raw(e, "        SEP #$20");
                    cg_emit_direct(e, "LDA", 6);                 /* bank         */
                    cg_emit_implied(e, "PHA");
                    cg_emit_raw(e, "        REP #$20");
                    cg_emit_direct(e, "LDA", 4);                 /* PCL/PCH      */
                    cg_emit_implied(e, "PHA");
                }
            }
            if (cg_type_is_long_sized(n->optype) || cg_type_is_float(n->optype)) {
                cg_emit_implied(e, "TYA");       /* A = low word */
            } else if (n->optype != CG_TYPE_VOID &&
                       !cg_type_is_quad_sized(n->optype)) {
                cg_emit_implied(e, "TYA");       /* A = return value */
            }
            cg_emit_implied(e, "RTL");
            break;

        /*=== End of procedure ===*/
        case DC_ENP:
            cg_emit_proc_end(e);
            break;

        /*=== Load constant (word) ===*/
        case PC_LDC:
            {
                cg_ir_node_t *ca = emit_const_addr_access(e, n, func->local_size);
                if (ca) {
                    n = ca; /* loop steps past the access */
                    break;
                }
            }
            if (cg_type_is_word_sized(n->optype)) {
                unsigned imm = (unsigned)n->operand.word_val & 0xFFFFu;
                cg_ir_node_t *use = n->next;
                /* The constant is the operand. Negate and complement
                 * are the wrapped bits. Logical NOT is 0 or 1.
                 * What follows sees that result. */
                cg_ir_node_t *last_unary = NULL;
                imm = fold_word_const_run(imm, &use, &last_unary);
                if (last_unary)
                    n = last_unary; /* loop steps past each unary */
                cg_ir_node_t *wide_end = NULL;
                if (use && use->opcode == PC_CNV &&
                    ((cg_type_t)use->q == CG_TYPE_WORD || (cg_type_t)use->q == CG_TYPE_UWORD) &&
                    ((cg_type_t)use->r == CG_TYPE_LONG || (cg_type_t)use->r == CG_TYPE_ULONG) &&
                    emit_const_long_op(e, (cg_type_t)use->q == CG_TYPE_UWORD
                                              ? (uint32_t)imm
                                              : (uint32_t)(int32_t)(int16_t)imm,
                                       use->next, &wide_end)) {
                    n = wide_end; /* loop steps past conversion, operation, and any fused branch */
                } else if (use && use->opcode == PC_CNV &&
                    ((cg_type_t)use->q == CG_TYPE_WORD || (cg_type_t)use->q == CG_TYPE_UWORD) &&
                    ((cg_type_t)use->r == CG_TYPE_LLONG || (cg_type_t)use->r == CG_TYPE_ULLONG) &&
                    emit_const_quad_op(e, (cg_type_t)use->q == CG_TYPE_UWORD
                                              ? (uint64_t)imm
                                              : (uint64_t)(int64_t)(int16_t)imm,
                                       use->next, &wide_end)) {
                    n = wide_end;
                } else if (use && (use->opcode == PC_SLQ ||
                            use->opcode == PC_SRQ ||
                            use->opcode == PC_SAQ)) {
                    emit_const_quad_shift(e, (int)imm, use->opcode);
                    n = use; /* loop steps past the 64-bit shift */
                } else if (use && (use->opcode == PC_SHL ||
                            use->opcode == PC_SHR ||
                            use->opcode == PC_ASR)) {
                    emit_const_word_shift(e, (int)imm, use->opcode);
                    n = use; /* loop steps past the shift */
                } else if (use && (use->opcode == PC_MPI ||
                                   use->opcode == PC_UMI) &&
                           cg_type_size(use->optype) == 2 &&
                           emit_const_word_mul_plan(e, (uint16_t)imm)) {
                    n = use; /* loop steps past the multiply */
                } else if (use && (use->opcode == PC_UDI || use->opcode == PC_UIM) &&
                           cg_type_size(use->optype) == 2 &&
                           emit_const_word_udivmod(e, (uint16_t)imm, use->opcode)) {
                    n = use; /* loop steps past the divide/mod */
                } else if (use && use->opcode == PC_DVI &&
                           cg_type_size(use->optype) == 2 &&
                           (imm & 0x8000u) == 0 &&
                           word_one_bit_shift(imm) >= 0) {
                    /* Positive powers of two only. 0x8000 is -32768,
                     * not a shift of 15. A negative dividend is biased
                     * so the shift rounds toward zero. */
                    emit_const_word_sdiv(e, word_one_bit_shift(imm));
                    n = use; /* loop steps past the divide */
                } else if (use && (use->opcode == PC_DVI || use->opcode == PC_MOD) &&
                           cg_type_size(use->optype) == 2 &&
                           emit_const_word_sdivmod(e, (int16_t)imm, use->opcode)) {
                    n = use; /* loop steps past signed word div/mod */
                } else if (use && use->opcode == PC_UIM &&
                           cg_type_size(use->optype) == 2 &&
                           word_one_bit_shift(imm) >= 0) {
                    /* The remainder is the bits below that one bit.
                     * Modulo 1 clears the word. */
                    emit_const_word_alu(e, (int)((imm - 1u) & 0xFFFFu), PC_BAD);
                    n = use; /* loop steps past the remainder */
                } else if (use && use->opcode == PC_ADI &&
                           cg_type_size(use->optype) == 4) {
                    /* Word constant added to an address: carry into
                     * the high word (CG-07). */
                    emit_const_word_alu(e, (int)imm, PC_ADI);
                    cg_emit_stack_rel(e, "LDA", 3);
                    cg_emit_immediate(e, "ADC", 0);
                    cg_emit_stack_rel(e, "STA", 3);
                    n = use; /* loop steps past the operation */
                } else if (use && (use->opcode == PC_ADI ||
                                   use->opcode == PC_SBI ||
                                   use->opcode == PC_BAD ||
                                   use->opcode == PC_BIO ||
                                   use->opcode == PC_BXR)) {
                    emit_const_word_alu(e, (int)imm, use->opcode);
                    n = use; /* loop steps past the operation */
                } else if (use && emit_left_const_cmp(e, use, func->local_size,
                                                      imm, &n)) {
                    /* n is the branch. The loop steps past it. */
                } else if (word_inline_cmp(use)) {
                    if (emit_const_word_cmp(e, use, (int)imm))
                        n = use->next; /* past the compare and its branch */
                    else
                        n = use; /* loop steps past the compare */
                } else if (use && (use->opcode == PC_FJP ||
                                   use->opcode == PC_TJP)) {
                    /* False jump is taken when the word is zero.
                     * True jump is taken when it is not. The word
                     * is never pushed: a taken jump is BRA, and a
                     * jump that cannot fire is nothing. */
                    bool take = use->opcode == PC_FJP ? (imm == 0)
                                                      : (imm != 0);
                    if (take)
                        cg_emit_branch_local(e, "BRA", use->q);
                    n = use; /* loop steps past the branch */
                } else if (use && use->opcode == PC_STR &&
                           cg_type_size(use->optype) == 2) {
                    /* The slot is known. LDA # / STA writes it.
                     * Pushing the word and popping it into STA was
                     * two instructions longer, and a byte store is
                     * not this arm. */
                    cg_emit_immediate(e, "LDA", (int)imm);
                    emit_local_store_word(e, use->q);
                    n = use;
                } else if (use && use->opcode == PC_STR &&
                           cg_type_size(use->optype) == 1) {
                    /* A byte slot takes the low byte under SEP/REP.
                     * Reached by the CG-04 rewrite of a byte store
                     * through a local's address. */
                    cg_emit_immediate(e, "LDA", (int)imm);
                    emit_local_store_byte(e, use->q);
                    n = use;
                } else if (use && use->opcode == PC_SRO &&
                           cg_type_size(use->optype) == 2) {
                    emit_named_word_store(e, imm, use->s, use->str);
                    n = use;
                } else if (!word_const_popped_next(use)) {
                    /* The word stays on the stack. PEA is 3 bytes and
                     * 5 cycles and does not write A. LDA # / PHA is 4
                     * bytes and, with M=0, 7 cycles. The peephole
                     * rewrites that pair only above -O0, and a label
                     * between the two stops it. A consumer whose first
                     * instruction is PLA keeps LDA # / PHA: the
                     * peephole deletes the push and uses A. */
                    char pea[40];
                    snprintf(pea, sizeof(pea), "        PEA #$%04X", imm);
                    cg_emit_raw(e, pea);
                } else {
                    cg_emit_immediate(e, "LDA", (int)imm);
                    cg_emit_implied(e, "PHA");
                }
            } else if (cg_type_is_quad_sized(n->optype)) {
                cg_ir_node_t *quad_end = NULL;
                if (emit_const_quad_op(e, (uint64_t)n->operand.quad_val, n->next, &quad_end)) {
                    n = quad_end;
                } else {
                    /* Push 64-bit value: high word first, then low word */
                    int64_t val64 = n->operand.quad_val;
                    cg_emit_pea_value(e, (int)((val64 >> 48) & 0xFFFF));
                    cg_emit_pea_value(e, (int)((val64 >> 32) & 0xFFFF));
                    cg_emit_pea_value(e, (int)((val64 >> 16) & 0xFFFF));
                    cg_emit_pea_value(e, (int)(val64 & 0xFFFF));
                }
            } else if (cg_type_is_float(n->optype)) {
                if (config && config->fixed_point) {
                    /* Push 16.16 fixed-point in 10-byte slot */
                    int32_t fixed = (int32_t)(n->operand.real_val * 65536.0);
                    /* 5 words: padding(3) + hi(1) + lo(1) */
                    cg_emit_pea_value(e, 0);    /* padding word 5 */
                    cg_emit_pea_value(e, 0);    /* padding word 4 */
                    cg_emit_pea_value(e, 0);    /* padding word 3 */
                    cg_emit_pea_value(e, (fixed >> 16) & 0xFFFF);  /* integer part */
                    cg_emit_pea_value(e, fixed & 0xFFFF);          /* fraction part */
                } else {
                    /* Push SANE Extended (10 bytes): convert C double at compile time */
                    uint16_t ext[5];
                    double_to_extended_words(n->operand.real_val, ext);
                    /* Push high word first (sign+exp), low word last */
                    for (int i = 4; i >= 0; i--)
                        cg_emit_pea_value(e, ext[i]);
                }
            } else if (cg_type_is_long_sized(n->optype)) {
                cg_ir_node_t *long_end = NULL;
                if (try_fuse_stack_divmod_const(e, prev_ir_node,
                                                (uint32_t)n->operand.long_val,
                                                n->next, func->local_size,
                                                func->ir_head)) {
                    n = n->next;
                } else if (emit_const_long_op(e, (uint32_t)n->operand.long_val, n->next, &long_end)) {
                    n = long_end; /* loop steps past operation and any fused branch */
                } else {
                    /* Push 32-bit value: high word first, then low word */
                    int32_t val = n->operand.long_val;
                    cg_emit_pea_value(e, (val >> 16) & 0xFFFF);
                    cg_emit_pea_value(e, val & 0xFFFF);
                }
            }
            break;

        /*=== Load local variable ===*/
        case PC_LOD: {
            {
                cg_ir_node_t *pd = emit_ptr_field_deref(e, n, func->local_size,
                                                       func->param_size);
                if (pd) {
                    n = pd;
                    break;
                }
            }
            {
                cg_ir_node_t *wp = emit_wide_ptr(e, n, func->local_size,
                                                 func->param_size);
                if (wp) {
                    n = wp;
                    break;
                }
            }
            {
                cg_ir_node_t *fc = emit_float_storage_convert(e, n, func->local_size,
                                                             config);
                if (!fc)
                    fc = emit_float_field_copy(e, n, func->local_size);
                if (fc) {
                    n = fc;
                    break;
                }
            }
            {
                cg_ir_node_t *fn = emit_float_narrow_store(e, n, func->local_size,
                                                           config);
                if (fn) {
                    n = fn;
                    break;
                }
            }
            {
                cg_ir_node_t *pi = emit_dp_index(e, n, func->local_size);
                if (pi) {
                    n = pi;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_word_return(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_word_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_byte_return(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_byte_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_long_return(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_long_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_long_widen(e, n, func->local_size);
                if (!pf)
                    pf = emit_dp_field_widen(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_quad_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_quad_copy(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_field_quad_copy(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_const(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_word(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_byte(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_bvar(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_bword(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_long(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_lvar(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_quad(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_qvar(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            cg_ir_node_t *cmpn = direct_cell_cmp_load(e, n, func->local_size);
            if (cmpn) {
                n = cmpn;
                break;
            }
            {
                cg_ir_node_t *pret = emit_dp_ptr_byte_return(e, n, func->local_size);
                if (!pret)
                    pret = emit_dp_ptr_long_return(e, n, func->local_size);
                if (!pret)
                    pret = emit_dp_ptr_word_return(e, n, func->local_size);
                if (pret) {
                    n = pret;
                    break;
                }
            }
            if (emit_word_return_cell(e, n, func->local_size))
                break;
            if (n->optype == CG_TYPE_BYTE || n->optype == CG_TYPE_UBYTE) {
                /* 1-byte local: read exactly one byte, don't touch neighbor. */
                emit_local_load_byte(e, n->q);
                cg_emit_implied(e, "PHA");
            } else if (cg_type_is_word_sized(n->optype)) {
                /* Direct page access to local (or indirect-indexed
                   for offsets > 255 — see emit_push_local_word). */
                emit_push_local_word(e, n->q);
            } else if (cg_type_is_float(n->optype)) {
                /* As wide as the type, high word first: a float/double local
                 * holds its 4/8-byte storage format; extended is 10 bytes
                 * (unchanged). */
                for (int off = cg_type_size(n->optype) - 2; off >= 0; off -= 2) {
                    emit_push_local_word(e, n->q + off);
                }
            } else if (cg_type_is_quad_sized(n->optype)) {
                emit_push_local_word(e, n->q + 6);
                emit_push_local_word(e, n->q + 4);
                emit_push_local_word(e, n->q + 2);
                emit_push_local_word(e, n->q);
            } else if (cg_type_is_long_sized(n->optype)) {
                emit_push_local_word(e, n->q + 2);
                emit_push_local_word(e, n->q);
            }
            break;
        }

        /*=== Load global variable ===*/
        case PC_LDO: {
            {
                cg_ir_node_t *gx = emit_global_index(e, n, func->local_size);
                if (gx) {
                    n = gx;
                    break;
                }
            }
            {
                cg_ir_node_t *gi = emit_global_indirect(e, n, func->local_size);
                if (gi) {
                    n = gi;
                    break;
                }
            }
            {
                cg_ir_node_t *cmpn = direct_cell_cmp_load(e, n, func->local_size);
                if (cmpn) {
                    n = cmpn;
                    break;
                }
            }
            if (emit_word_return_cell(e, n, func->local_size))
                break;
            /* FAR globals (n->s set, via cg_emit_load_global_far) use forced-
             * LONG addressing (LDAL, $AF) so the access is bank-independent
             * under the DBR=$00 model.  Near globals are byte-identical. */
            void (*emit_abs)(cg_emitter_t *, const char *, const char *) =
                n->s ? cg_emit_absolute_far : cg_emit_absolute;
            if (n->optype == CG_TYPE_BYTE || n->optype == CG_TYPE_UBYTE) {
                /* 1-byte global: read exactly one byte, mask, don't touch neighbor. */
                cg_emit_raw(e, "        SEP #$20");
                emit_abs(e, "LDA", n->str);
                cg_emit_raw(e, "        REP #$20");
                cg_emit_immediate(e, "AND", 0x00FF);
                cg_emit_implied(e, "PHA");
            } else if (cg_type_is_word_sized(n->optype)) {
                emit_abs(e, "LDA", n->str);
                cg_emit_implied(e, "PHA");
            } else if (cg_type_is_float(n->optype)) {
                /* As wide as the type: 4 (single), 8 (double) or 10 (extended)
                 * bytes, high words first.  A float/double global is STORED in
                 * its 4/8-byte format; reading 10 bytes for every float type
                 * ran past the object (the extended case is unchanged). */
                char buf[256];
                for (int off = cg_type_size(n->optype) - 2; off >= 0; off -= 2) {
                    if (off) {
                        snprintf(buf, sizeof(buf), "%s+%d", n->str, off);
                        emit_abs(e, "LDA", buf);
                    } else {
                        emit_abs(e, "LDA", n->str);
                    }
                    cg_emit_implied(e, "PHA");
                }
            } else if (cg_type_is_quad_sized(n->optype)) {
                char buf[256];
                snprintf(buf, sizeof(buf), "%s+6", n->str);
                emit_abs(e, "LDA", buf);
                cg_emit_implied(e, "PHA");
                snprintf(buf, sizeof(buf), "%s+4", n->str);
                emit_abs(e, "LDA", buf);
                cg_emit_implied(e, "PHA");
                snprintf(buf, sizeof(buf), "%s+2", n->str);
                emit_abs(e, "LDA", buf);
                cg_emit_implied(e, "PHA");
                emit_abs(e, "LDA", n->str);
                cg_emit_implied(e, "PHA");
            } else if (cg_type_is_long_sized(n->optype)) {
                char buf[256];
                snprintf(buf, sizeof(buf), "%s+2", n->str);
                emit_abs(e, "LDA", buf);
                cg_emit_implied(e, "PHA");
                emit_abs(e, "LDA", n->str);
                cg_emit_implied(e, "PHA");
            }
            break;
        }

        /*=== Load parameter (DP-relative) ===*/
        case PC_LOP: {
            {
                cg_ir_node_t *pd = emit_ptr_field_deref(e, n, func->local_size,
                                                       func->param_size);
                if (pd) {
                    n = pd;
                    break;
                }
            }
            {
                cg_ir_node_t *wp = emit_wide_ptr(e, n, func->local_size,
                                                 func->param_size);
                if (wp) {
                    n = wp;
                    break;
                }
            }
            {
                cg_ir_node_t *fc = emit_float_storage_convert(e, n, func->local_size,
                                                             config);
                if (!fc)
                    fc = emit_float_field_copy(e, n, func->local_size);
                if (fc) {
                    n = fc;
                    break;
                }
            }
            {
                cg_ir_node_t *fn = emit_float_narrow_store(e, n, func->local_size,
                                                           config);
                if (fn) {
                    n = fn;
                    break;
                }
            }
            {
                cg_ir_node_t *pi = emit_dp_index(e, n, func->local_size);
                if (pi) {
                    n = pi;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_word_return(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_word_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_byte_return(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_byte_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_long_return(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_long_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_long_widen(e, n, func->local_size);
                if (!pf)
                    pf = emit_dp_field_widen(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_quad_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_dp_field_quad_copy(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_field_quad_copy(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_const(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_word(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_byte(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_bvar(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_bword(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_long(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_lvar(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_quad(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            {
                cg_ir_node_t *pst = emit_dp_ptr_qvar(e, n, func->local_size);
                if (pst) {
                    n = pst;
                    break;
                }
            }
            cg_ir_node_t *cmpn = direct_cell_cmp_load(e, n, func->local_size);
            if (cmpn) {
                n = cmpn;
                break;
            }
            {
                cg_ir_node_t *pret = emit_dp_ptr_byte_return(e, n, func->local_size);
                if (!pret)
                    pret = emit_dp_ptr_long_return(e, n, func->local_size);
                if (!pret)
                    pret = emit_dp_ptr_word_return(e, n, func->local_size);
                if (pret) {
                    n = pret;
                    break;
                }
            }
            if (emit_word_return_cell(e, n, func->local_size))
                break;
            /* Switched from stack-relative (LDA n,S) to DP-direct (LDA dp).
             * Stack-relative is fragile because every prior PHA/PEA in the
             * same expression shifts SP, breaking the static n,S offset.
             * DP doesn't change within a function, so DP-direct addressing
             * is immune.
             *
             * Layout: DP = SP_entry - local_size (set in PC_ENT prologue).
             * Param low byte at SP_entry + 4 + n->q = DP + local_size + 4 + n->q.
             * For offsets > 255 (large frames — typical for string-returning
             * functions whose 256-byte result buffer pushes the param area
             * past DP+255), route through `emit_push_local_word` which
             * automatically falls back to indirect-indexed access via the
             * DP+$0C frame self-pointer.  Otherwise asmiigs silently emits
             * absolute addressing for `LDA <274>` and reads zero-page
             * garbage instead of the param. */
            cg_emit_comment(e, "load param at offset %d", n->q);
            int base = func->local_size + 4 + n->q;
            if (n->optype == CG_TYPE_BYTE || n->optype == CG_TYPE_UBYTE) {
                /* Opus 5.6 audit (v3.0.1): a char parameter occupies a word
                 * slot, but a store to it writes only the low byte, so the
                 * high byte keeps whatever the caller passed.  Loading the
                 * word (PEI) after 'c &= 0x7F' pushed $FF41 instead of $0041.
                 * Read the byte and widen it as the parameter's type says. */
                emit_local_load_byte(e, base);
                if (n->optype == CG_TYPE_BYTE) {
                    cg_emit_immediate(e, "CMP", 0x0080);
                { int sx = cg_lbl_id++;
                  cg_emit_bcc_over(e, sx);
                  cg_emit_immediate(e, "ORA", 0xFF00);
                  cg_emit_lbl(e, "SX", sx); }
                }
                cg_emit_implied(e, "PHA");
            } else if (cg_type_is_word_sized(n->optype)) {
                emit_push_local_word(e, base);
            } else if (cg_type_is_float(n->optype)) {
                /* A float parameter is loaded at its own width: the extended
                 * the caller pushed (10), or, once cciigs has narrowed it on
                 * entry (ledger CC-58), a single (4) or double (8). */
                for (int off = cg_type_size(n->optype) - 2; off >= 0; off -= 2)
                    emit_push_local_word(e, base + off);
            } else if (cg_type_is_quad_sized(n->optype)) {
                emit_push_local_word(e, base + 6);
                emit_push_local_word(e, base + 4);
                emit_push_local_word(e, base + 2);
                emit_push_local_word(e, base);
            } else if (cg_type_is_long_sized(n->optype)) {
                emit_push_local_word(e, base + 2);  /* high word */
                emit_push_local_word(e, base);      /* low word */
            }
            break;
        }

        /*=== Load address of parameter ===*/
        case PC_LAP: {
            {
                cg_ir_node_t *pd = emit_ptr_field_deref(e, n, func->local_size,
                                                       func->param_size);
                if (pd) {
                    n = pd;
                    break;
                }
            }
            {
                cg_ir_node_t *wp = emit_wide_ptr(e, n, func->local_size,
                                                 func->param_size);
                if (wp) {
                    n = wp;
                    break;
                }
            }
            {
                cg_ir_node_t *fc = emit_float_storage_convert(e, n, func->local_size,
                                                             config);
                if (!fc)
                    fc = emit_float_field_copy(e, n, func->local_size);
                if (fc) {
                    n = fc;
                    break;
                }
            }
            {
                cg_ir_node_t *fn = emit_float_narrow_store(e, n, func->local_size,
                                                           config);
                if (fn) {
                    n = fn;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_field_return(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_field_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_field_long_return(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_field_long_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_long_widen(e, n, func->local_size);
                if (!pf)
                    pf = emit_frame_field_widen(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_field_quad_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            int rmw_off = 0, rmw_width = 0;
            const char *rmw_name = NULL;
            const char *rmw_op = NULL;
            cg_ir_node_t *rmw = direct_cell_rmw(n, func->local_size,
                                                &rmw_off, &rmw_name,
                                                &rmw_op, &rmw_width);
            if (rmw) {
                emit_direct_rmw(e, rmw_op, rmw_off, rmw_name, rmw_width);
                n = rmw;
                break;
            }
            {
                int alu_off = 0;
                const char *alu_name = NULL;
                unsigned alu_imm = 0;
                pcode_t alu_op = PC_ADI;
                cg_ir_node_t *alu = direct_cell_alu(n, func->local_size,
                                                    &alu_off, &alu_name,
                                                    &alu_imm, &alu_op);
                if (alu) {
                    emit_cell_const(e, alu_name, alu_off, alu_imm, alu_op);
                    n = alu;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned sh_imm = 0;
                pcode_t sh_op = PC_SHL;
                cg_ir_node_t *sh = direct_cell_shift(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &sh_imm, &sh_op);
                if (sh) {
                    emit_cell_shift(e, sh_op, sh_imm,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = sh;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned sc_imm = 0;
                pcode_t sc_op = PC_MPI;
                cg_ir_node_t *sc = direct_cell_scale(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &sc_imm, &sc_op);
                if (sc) {
                    emit_cell_scale(e, sc_op, sc_imm,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = sc;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned ml_imm = 0;
                pcode_t ml_op = PC_MPI;
                cg_ir_node_t *ml = direct_cell_mleft(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &ml_imm, &ml_op);
                if (ml) {
                    emit_cell_scale(e, ml_op, ml_imm,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = ml;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned ld_imm = 0;
                pcode_t ld_op = PC_ADI;
                cg_ir_node_t *ld = direct_cell_lad(n, func->local_size,
                                                   &dst_off, &dst_name, &dst_far,
                                                   &src_off, &src_name, &src_far,
                                                   &ld_imm, &ld_op);
                if (ld) {
                    emit_cell_lad(e, ld_op, ld_imm,
                                  dst_name, dst_off, dst_far,
                                  src_name, src_off, src_far);
                    n = ld;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned sb_imm = 0;
                cg_ir_node_t *sb = direct_cell_sleft(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &sb_imm);
                if (sb) {
                    emit_cell_sleft(e, sb_imm,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = sb;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                int un_neg = 0;
                int un_add = 0;
                cg_ir_node_t *un = direct_cell_unary(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &un_neg, &un_add);
                if (un) {
                    emit_cell_unary(e, un_neg, un_add,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = un;
                    break;
                }
            }
            {
                cg_ir_node_t *lcmp = direct_cell_cmpleft(e, n, func->local_size);
                if (lcmp) {
                    n = lcmp;
                    break;
                }
            }
            {
                cg_ir_node_t *cmpn = direct_cell_cmp_addr(e, n, func->local_size);
                if (cmpn) {
                    n = cmpn;
                    break;
                }
            }
            {
                cg_ir_node_t *pl = emit_dp_ptr_quad_load(e, n, func->local_size);
                if (!pl)
                    pl = emit_dp_ptr_long_load(e, n, func->local_size);
                if (pl) {
                    n = pl;
                    break;
                }
            }
            {
                cg_ir_node_t *pl = emit_dp_ptr_byte_load(e, n, func->local_size);
                if (pl) {
                    n = pl;
                    break;
                }
            }
            {
                cg_ir_node_t *pl = emit_dp_ptr_word_load(e, n, func->local_size);
                if (pl) {
                    n = pl;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0, src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                cg_ir_node_t *cpy = direct_cell_copy(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far);
                if (cpy) {
                    emit_cell_copy(e, dst_name, dst_off, dst_far,
                                   src_name, src_off, src_far);
                    n = cpy;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int lhs_off = 0, lhs_far = 0;
                int rhs_off = 0, rhs_far = 0;
                const char *dst_name = NULL;
                const char *lhs_name = NULL;
                const char *rhs_name = NULL;
                pcode_t bin_op = PC_ADI;
                cg_ir_node_t *bin = direct_cell_binop(n, func->local_size,
                                                      &dst_off, &dst_name, &dst_far,
                                                      &lhs_off, &lhs_name, &lhs_far,
                                                      &rhs_off, &rhs_name, &rhs_far,
                                                      &bin_op);
                if (bin) {
                    emit_cell_binop(e, bin_op,
                                    dst_name, dst_off, dst_far,
                                    lhs_name, lhs_off, lhs_far,
                                    rhs_name, rhs_off, rhs_far);
                    n = bin;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int lhs_off = 0, lhs_far = 0;
                const char *dst_name = NULL;
                const char *lhs_name = NULL;
                unsigned k_imm = 0;
                pcode_t k_op = PC_ADI;
                cg_ir_node_t *kbin = direct_cell_kbin(n, func->local_size,
                                                      &dst_off, &dst_name, &dst_far,
                                                      &lhs_off, &lhs_name, &lhs_far,
                                                      &k_imm, &k_op);
                if (kbin) {
                    emit_cell_kbin(e, k_op, k_imm,
                                   dst_name, dst_off, dst_far,
                                   lhs_name, lhs_off, lhs_far);
                    n = kbin;
                    break;
                }
            }
            /* DP-relative: param address = DP + local_size + 4 + n->q.
             * (See comment on PC_LOP for the full derivation.) */
            cg_emit_comment(e, "addr of param at offset %d", n->q);
            cg_emit_pea_value(e, 0);             /* Bank byte (always 0) */
            cg_emit_implied(e, "TDC");
            cg_emit_implied(e, "CLC");
            cg_emit_immediate(e, "ADC", func->local_size + 4 + n->q);
            cg_emit_implied(e, "PHA");
            break;
        }

        /*=== Load address of local ===*/
        case PC_LLA: {
            /* &local[k]: the slot is known (CG-04). */
            cg_fold_local_index(n, 0);
            {
                cg_ir_node_t *pd = emit_ptr_field_deref(e, n, func->local_size,
                                                       func->param_size);
                if (pd) {
                    n = pd;
                    break;
                }
            }
            {
                cg_ir_node_t *wp = emit_wide_ptr(e, n, func->local_size,
                                                 func->param_size);
                if (wp) {
                    n = wp;
                    break;
                }
            }
            {
                cg_ir_node_t *fc = emit_float_storage_convert(e, n, func->local_size,
                                                             config);
                if (!fc)
                    fc = emit_float_field_copy(e, n, func->local_size);
                if (fc) {
                    n = fc;
                    break;
                }
            }
            {
                cg_ir_node_t *fn = emit_float_narrow_store(e, n, func->local_size,
                                                           config);
                if (fn) {
                    n = fn;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_field_return(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_field_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_field_long_return(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_field_long_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_long_widen(e, n, func->local_size);
                if (!pf)
                    pf = emit_frame_field_widen(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            {
                cg_ir_node_t *pf = emit_frame_field_quad_store(e, n, func->local_size);
                if (pf) {
                    n = pf;
                    break;
                }
            }
            int rmw_off = 0, rmw_width = 0;
            const char *rmw_name = NULL;
            const char *rmw_op = NULL;
            cg_ir_node_t *rmw = direct_cell_rmw(n, func->local_size,
                                                &rmw_off, &rmw_name,
                                                &rmw_op, &rmw_width);
            if (rmw) {
                emit_direct_rmw(e, rmw_op, rmw_off, rmw_name, rmw_width);
                n = rmw;
                break;
            }
            {
                int alu_off = 0;
                const char *alu_name = NULL;
                unsigned alu_imm = 0;
                pcode_t alu_op = PC_ADI;
                cg_ir_node_t *alu = direct_cell_alu(n, func->local_size,
                                                    &alu_off, &alu_name,
                                                    &alu_imm, &alu_op);
                if (alu) {
                    emit_cell_const(e, alu_name, alu_off, alu_imm, alu_op);
                    n = alu;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned sh_imm = 0;
                pcode_t sh_op = PC_SHL;
                cg_ir_node_t *sh = direct_cell_shift(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &sh_imm, &sh_op);
                if (sh) {
                    emit_cell_shift(e, sh_op, sh_imm,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = sh;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned sc_imm = 0;
                pcode_t sc_op = PC_MPI;
                cg_ir_node_t *sc = direct_cell_scale(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &sc_imm, &sc_op);
                if (sc) {
                    emit_cell_scale(e, sc_op, sc_imm,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = sc;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned ml_imm = 0;
                pcode_t ml_op = PC_MPI;
                cg_ir_node_t *ml = direct_cell_mleft(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &ml_imm, &ml_op);
                if (ml) {
                    emit_cell_scale(e, ml_op, ml_imm,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = ml;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned ld_imm = 0;
                pcode_t ld_op = PC_ADI;
                cg_ir_node_t *ld = direct_cell_lad(n, func->local_size,
                                                   &dst_off, &dst_name, &dst_far,
                                                   &src_off, &src_name, &src_far,
                                                   &ld_imm, &ld_op);
                if (ld) {
                    emit_cell_lad(e, ld_op, ld_imm,
                                  dst_name, dst_off, dst_far,
                                  src_name, src_off, src_far);
                    n = ld;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned sb_imm = 0;
                cg_ir_node_t *sb = direct_cell_sleft(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &sb_imm);
                if (sb) {
                    emit_cell_sleft(e, sb_imm,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = sb;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                int un_neg = 0;
                int un_add = 0;
                cg_ir_node_t *un = direct_cell_unary(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &un_neg, &un_add);
                if (un) {
                    emit_cell_unary(e, un_neg, un_add,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = un;
                    break;
                }
            }
            {
                cg_ir_node_t *lcmp = direct_cell_cmpleft(e, n, func->local_size);
                if (lcmp) {
                    n = lcmp;
                    break;
                }
            }
            {
                cg_ir_node_t *cmpn = direct_cell_cmp_addr(e, n, func->local_size);
                if (cmpn) {
                    n = cmpn;
                    break;
                }
            }
            {
                cg_ir_node_t *pl = emit_dp_ptr_quad_load(e, n, func->local_size);
                if (!pl)
                    pl = emit_dp_ptr_long_load(e, n, func->local_size);
                if (pl) {
                    n = pl;
                    break;
                }
            }
            {
                cg_ir_node_t *pl = emit_dp_ptr_byte_load(e, n, func->local_size);
                if (pl) {
                    n = pl;
                    break;
                }
            }
            {
                cg_ir_node_t *pl = emit_dp_ptr_word_load(e, n, func->local_size);
                if (pl) {
                    n = pl;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0, src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                cg_ir_node_t *cpy = direct_cell_copy(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far);
                if (cpy) {
                    emit_cell_copy(e, dst_name, dst_off, dst_far,
                                   src_name, src_off, src_far);
                    n = cpy;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int lhs_off = 0, lhs_far = 0;
                int rhs_off = 0, rhs_far = 0;
                const char *dst_name = NULL;
                const char *lhs_name = NULL;
                const char *rhs_name = NULL;
                pcode_t bin_op = PC_ADI;
                cg_ir_node_t *bin = direct_cell_binop(n, func->local_size,
                                                      &dst_off, &dst_name, &dst_far,
                                                      &lhs_off, &lhs_name, &lhs_far,
                                                      &rhs_off, &rhs_name, &rhs_far,
                                                      &bin_op);
                if (bin) {
                    emit_cell_binop(e, bin_op,
                                    dst_name, dst_off, dst_far,
                                    lhs_name, lhs_off, lhs_far,
                                    rhs_name, rhs_off, rhs_far);
                    n = bin;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int lhs_off = 0, lhs_far = 0;
                const char *dst_name = NULL;
                const char *lhs_name = NULL;
                unsigned k_imm = 0;
                pcode_t k_op = PC_ADI;
                cg_ir_node_t *kbin = direct_cell_kbin(n, func->local_size,
                                                      &dst_off, &dst_name, &dst_far,
                                                      &lhs_off, &lhs_name, &lhs_far,
                                                      &k_imm, &k_op);
                if (kbin) {
                    emit_cell_kbin(e, k_op, k_imm,
                                   dst_name, dst_off, dst_far,
                                   lhs_name, lhs_off, lhs_far);
                    n = kbin;
                    break;
                }
            }
            unsigned imm = 0;
            cg_ir_node_t *sto = const_word_indirect_store(n->next, &imm);
            if (sto) {
                /* The local slot is the address. STA of that offset
                 * replaces TDC / ADC / the pushed constant / STA [$02]. */
                cg_emit_immediate(e, "LDA", (int)imm);
                emit_local_store_word(e, n->q);
                n = sto; /* loop steps past the constant and the store */
                break;
            }
            /* No shape above matched. A load through the address is a
             * load of the local, and a value stored through it is a store
             * to the slot: rewrite the consumer and emit nothing here, so
             * the loop lowers the LOD or the value and STR next, with
             * their own fusions (ledger CG-04; ORCA/C DAG.pas 2477-2495
             * makes pc_sto of pc_lda a pc_str). A member displacement
             * the field fusions above declined folds into the slot
             * first (CG-07). */
            cg_fold_local_index(n, 1);
            if (n->next && n->next->opcode == PC_IND &&
                (n->next->optype == CG_TYPE_BYTE || n->next->optype == CG_TYPE_UBYTE ||
                 cg_type_is_word_sized(n->next->optype) ||
                 cg_type_is_long_sized(n->next->optype) ||
                 cg_type_is_quad_sized(n->next->optype)) &&
                !cg_type_is_float(n->next->optype) &&
                n->q + n->next->q >= 0 && n->q + n->next->q <= 0x7FFF) {
                n->next->opcode = PC_LOD;
                n->next->q += n->q;
                break;
            }
            {
                cg_ir_node_t *st = cg_local_store_of(n);
                if (st) {
                    st->opcode = PC_STR;
                    st->q = n->q;
                    n->lowered_store = st;
                    break;
                }
            }
            cg_emit_pea_value(e, 0);             /* Bank byte (always 0) */
            cg_emit_implied(e, "TDC");
            cg_emit_implied(e, "CLC");
            cg_emit_immediate(e, "ADC", n->q);
            cg_emit_implied(e, "PHA");
            break;
        }

        /*=== Load address of global ===*/
        case PC_LAO: {
            {
                cg_ir_node_t *pd = emit_ptr_field_deref(e, n, func->local_size,
                                                       func->param_size);
                if (pd) {
                    n = pd;
                    break;
                }
            }
            {
                cg_ir_node_t *wp = emit_wide_ptr(e, n, func->local_size,
                                                 func->param_size);
                if (wp) {
                    n = wp;
                    break;
                }
            }
            {
                cg_ir_node_t *fc = emit_float_storage_convert(e, n, func->local_size,
                                                             config);
                if (!fc)
                    fc = emit_float_field_copy(e, n, func->local_size);
                if (fc) {
                    n = fc;
                    break;
                }
            }
            {
                cg_ir_node_t *fn = emit_float_narrow_store(e, n, func->local_size,
                                                           config);
                if (fn) {
                    n = fn;
                    break;
                }
            }
            {
                cg_ir_node_t *gf = emit_global_field(e, n, func->local_size);
                if (gf) {
                    n = gf;
                    break;
                }
            }
            int rmw_off = 0, rmw_width = 0;
            const char *rmw_name = NULL;
            const char *rmw_op = NULL;
            cg_ir_node_t *rmw = direct_cell_rmw(n, func->local_size,
                                                &rmw_off, &rmw_name,
                                                &rmw_op, &rmw_width);
            if (rmw) {
                emit_direct_rmw(e, rmw_op, rmw_off, rmw_name, rmw_width);
                n = rmw;
                break;
            }
            {
                int alu_off = 0;
                const char *alu_name = NULL;
                unsigned alu_imm = 0;
                pcode_t alu_op = PC_ADI;
                cg_ir_node_t *alu = direct_cell_alu(n, func->local_size,
                                                    &alu_off, &alu_name,
                                                    &alu_imm, &alu_op);
                if (alu) {
                    emit_cell_const(e, alu_name, alu_off, alu_imm, alu_op);
                    n = alu;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned sh_imm = 0;
                pcode_t sh_op = PC_SHL;
                cg_ir_node_t *sh = direct_cell_shift(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &sh_imm, &sh_op);
                if (sh) {
                    emit_cell_shift(e, sh_op, sh_imm,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = sh;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned sc_imm = 0;
                pcode_t sc_op = PC_MPI;
                cg_ir_node_t *sc = direct_cell_scale(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &sc_imm, &sc_op);
                if (sc) {
                    emit_cell_scale(e, sc_op, sc_imm,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = sc;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned ml_imm = 0;
                pcode_t ml_op = PC_MPI;
                cg_ir_node_t *ml = direct_cell_mleft(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &ml_imm, &ml_op);
                if (ml) {
                    emit_cell_scale(e, ml_op, ml_imm,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = ml;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned ld_imm = 0;
                pcode_t ld_op = PC_ADI;
                cg_ir_node_t *ld = direct_cell_lad(n, func->local_size,
                                                   &dst_off, &dst_name, &dst_far,
                                                   &src_off, &src_name, &src_far,
                                                   &ld_imm, &ld_op);
                if (ld) {
                    emit_cell_lad(e, ld_op, ld_imm,
                                  dst_name, dst_off, dst_far,
                                  src_name, src_off, src_far);
                    n = ld;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                unsigned sb_imm = 0;
                cg_ir_node_t *sb = direct_cell_sleft(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &sb_imm);
                if (sb) {
                    emit_cell_sleft(e, sb_imm,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = sb;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                int un_neg = 0;
                int un_add = 0;
                cg_ir_node_t *un = direct_cell_unary(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far,
                                                     &un_neg, &un_add);
                if (un) {
                    emit_cell_unary(e, un_neg, un_add,
                                    dst_name, dst_off, dst_far,
                                    src_name, src_off, src_far);
                    n = un;
                    break;
                }
            }
            {
                cg_ir_node_t *lcmp = direct_cell_cmpleft(e, n, func->local_size);
                if (lcmp) {
                    n = lcmp;
                    break;
                }
            }
            {
                cg_ir_node_t *cmpn = direct_cell_cmp_addr(e, n, func->local_size);
                if (cmpn) {
                    n = cmpn;
                    break;
                }
            }
            {
                cg_ir_node_t *pl = emit_dp_ptr_quad_load(e, n, func->local_size);
                if (!pl)
                    pl = emit_dp_ptr_long_load(e, n, func->local_size);
                if (pl) {
                    n = pl;
                    break;
                }
            }
            {
                cg_ir_node_t *pl = emit_dp_ptr_byte_load(e, n, func->local_size);
                if (pl) {
                    n = pl;
                    break;
                }
            }
            {
                cg_ir_node_t *pl = emit_dp_ptr_word_load(e, n, func->local_size);
                if (pl) {
                    n = pl;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0, src_off = 0, src_far = 0;
                const char *dst_name = NULL;
                const char *src_name = NULL;
                cg_ir_node_t *cpy = direct_cell_copy(n, func->local_size,
                                                     &dst_off, &dst_name, &dst_far,
                                                     &src_off, &src_name, &src_far);
                if (cpy) {
                    emit_cell_copy(e, dst_name, dst_off, dst_far,
                                   src_name, src_off, src_far);
                    n = cpy;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int lhs_off = 0, lhs_far = 0;
                int rhs_off = 0, rhs_far = 0;
                const char *dst_name = NULL;
                const char *lhs_name = NULL;
                const char *rhs_name = NULL;
                pcode_t bin_op = PC_ADI;
                cg_ir_node_t *bin = direct_cell_binop(n, func->local_size,
                                                      &dst_off, &dst_name, &dst_far,
                                                      &lhs_off, &lhs_name, &lhs_far,
                                                      &rhs_off, &rhs_name, &rhs_far,
                                                      &bin_op);
                if (bin) {
                    emit_cell_binop(e, bin_op,
                                    dst_name, dst_off, dst_far,
                                    lhs_name, lhs_off, lhs_far,
                                    rhs_name, rhs_off, rhs_far);
                    n = bin;
                    break;
                }
            }
            {
                int dst_off = 0, dst_far = 0;
                int lhs_off = 0, lhs_far = 0;
                const char *dst_name = NULL;
                const char *lhs_name = NULL;
                unsigned k_imm = 0;
                pcode_t k_op = PC_ADI;
                cg_ir_node_t *kbin = direct_cell_kbin(n, func->local_size,
                                                      &dst_off, &dst_name, &dst_far,
                                                      &lhs_off, &lhs_name, &lhs_far,
                                                      &k_imm, &k_op);
                if (kbin) {
                    emit_cell_kbin(e, k_op, k_imm,
                                   dst_name, dst_off, dst_far,
                                   lhs_name, lhs_off, lhs_far);
                    n = kbin;
                    break;
                }
            }
            unsigned imm = 0;
            cg_ir_node_t *sto = const_word_indirect_store(n->next, &imm);
            if (sto) {
                emit_named_word_store(e, imm, n->s, n->str);
                n = sto; /* loop steps past the constant and the store */
                break;
            }
            /* Push the label's REAL bank (`PEA ^label`, relocated by the
             * linker), then its offset.  GSnux R0 (6): this used to push an
             * assumed bank 0 for every non-__far global and for every
             * function designator, so `&g`, a decayed array and a function
             * pointer were wrong whenever the program loaded outside bank 0
             * (`PEA $0000 / PEA g`).  Reads and writes of near globals stay
             * DBR-relative: crt0 establishes DBR = the program bank. */
            char buf[256];
            snprintf(buf, sizeof(buf), "        PEA ^%s", n->str);
            cg_emit_raw(e, buf);
            cg_emit_absolute(e, "PEA", n->str);     /* Label address (offset) */
            break;
        }

        /*=== Load string constant address ===*/
        case PC_LCA: {
            /* A string literal lives in the program's data, so its address
             * carries the program's bank, not bank 0 (GSnux R0 (6)). */
            char buf[64];
            snprintf(buf, sizeof(buf), "        PEA ^%s%d", str_prefix, n->q);
            cg_emit_raw(e, buf);                    /* Bank byte (relocated) */
            snprintf(buf, sizeof(buf), "%s%d", str_prefix, n->q);
            cg_emit_absolute(e, "PEA", buf);        /* String label */
            break;
        }

        /*=== Load indirect (dereference pointer on stack) ===*/
        case PC_IND: {
            cg_emit_comment(e, "load indirect offset=%d", n->q);
            cg_emit_implied(e, "PLA");
            cg_emit_direct(e, "STA", 2);    /* pointer low word */
            cg_emit_implied(e, "PLA");
            cg_emit_direct(e, "STA", 4);    /* pointer bank, never discard it */
            if (n->q != 0) {
                cg_emit_direct(e, "LDA", 2);
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", n->q & 0xFFFF);
                cg_emit_direct(e, "STA", 2);
                cg_emit_direct(e, "LDA", 4);
                cg_emit_immediate(e, "ADC", (int)((uint32_t)n->q >> 16));
                cg_emit_direct(e, "STA", 4);
            }
            int width = cg_type_size(n->optype);
            if (width == 1) {
                cg_emit_raw(e, "        SEP #$20");
                cg_emit_raw(e, "        LDA [$02]");
                cg_emit_raw(e, "        REP #$20");
                cg_emit_immediate(e, "AND", 0x00FF);
                cg_emit_implied(e, "PHA");
            } else {
                /* Push high words first; 24-bit indexed addressing also
                 * carries correctly when a value straddles a bank. */
                for (int offset = width - 2; offset >= 0; offset -= 2) {
                    if (offset) {
                        cg_emit_immediate(e, "LDY", offset);
                        cg_emit_raw(e, "        LDA [$02],Y");
                    } else {
                        cg_emit_raw(e, "        LDA [$02]");
                    }
                    cg_emit_implied(e, "PHA");
                }
            }
            break;
        }

        /*=== Store to local ===*/
        case PC_STR:
            if (n->optype == CG_TYPE_BYTE || n->optype == CG_TYPE_UBYTE) {
                /* 1-byte local: write exactly one byte, don't clobber neighbor. */
                cg_emit_implied(e, "PLA");
                emit_local_store_byte(e, n->q);
            } else if (cg_type_is_word_sized(n->optype)) {
                cg_emit_implied(e, "PLA");
                emit_local_store_word(e, n->q);
            } else if (cg_type_is_float(n->optype)) {
                /* Pop as many bytes as the type holds, low word first: 4, 8
                 * or 10 (the extended case is unchanged). */
                for (int off = 0; off < cg_type_size(n->optype); off += 2) {
                    cg_emit_implied(e, "PLA");
                    emit_local_store_word(e, n->q + off);
                }
            } else if (cg_type_is_quad_sized(n->optype)) {
                cg_emit_implied(e, "PLA");
                emit_local_store_word(e, n->q);
                cg_emit_implied(e, "PLA");
                emit_local_store_word(e, n->q + 2);
                cg_emit_implied(e, "PLA");
                emit_local_store_word(e, n->q + 4);
                cg_emit_implied(e, "PLA");
                emit_local_store_word(e, n->q + 6);
            } else if (cg_type_is_long_sized(n->optype)) {
                cg_emit_implied(e, "PLA");
                emit_local_store_word(e, n->q);
                cg_emit_implied(e, "PLA");
                emit_local_store_word(e, n->q + 2);
            }
            break;

        /*=== Store to global ===*/
        case PC_SRO: {
            /* FAR globals (n->s set, via cg_emit_store_global_far) use forced-
             * LONG addressing (STAL, $8F).  Near globals byte-identical. */
            void (*emit_abs)(cg_emitter_t *, const char *, const char *) =
                n->s ? cg_emit_absolute_far : cg_emit_absolute;
            if (n->optype == CG_TYPE_BYTE || n->optype == CG_TYPE_UBYTE) {
                /* 1-byte global: write exactly one byte, don't clobber neighbor. */
                cg_emit_implied(e, "PLA");
                cg_emit_raw(e, "        SEP #$20");
                emit_abs(e, "STA", n->str);
                cg_emit_raw(e, "        REP #$20");
            } else if (cg_type_is_word_sized(n->optype)) {
                cg_emit_implied(e, "PLA");
                emit_abs(e, "STA", n->str);
            } else if (cg_type_is_float(n->optype)) {
                /* Pop as many bytes as the type holds, low word first: 4, 8 or
                 * 10 (the extended case is unchanged). */
                char buf[256];
                int width = cg_type_size(n->optype);
                for (int off = 0; off < width; off += 2) {
                    cg_emit_implied(e, "PLA");
                    if (off) {
                        snprintf(buf, sizeof(buf), "%s+%d", n->str, off);
                        emit_abs(e, "STA", buf);
                    } else {
                        emit_abs(e, "STA", n->str);
                    }
                }
            } else if (cg_type_is_quad_sized(n->optype)) {
                cg_emit_implied(e, "PLA");
                emit_abs(e, "STA", n->str);
                {
                    char buf[256];
                    cg_emit_implied(e, "PLA");
                    snprintf(buf, sizeof(buf), "%s+2", n->str);
                    emit_abs(e, "STA", buf);
                    cg_emit_implied(e, "PLA");
                    snprintf(buf, sizeof(buf), "%s+4", n->str);
                    emit_abs(e, "STA", buf);
                    cg_emit_implied(e, "PLA");
                    snprintf(buf, sizeof(buf), "%s+6", n->str);
                    emit_abs(e, "STA", buf);
                }
            } else if (cg_type_is_long_sized(n->optype)) {
                cg_emit_implied(e, "PLA");
                emit_abs(e, "STA", n->str);
                cg_emit_implied(e, "PLA");
                {
                    char buf[256];
                    snprintf(buf, sizeof(buf), "%s+2", n->str);
                    emit_abs(e, "STA", buf);
                }
            }
            break;
        }

        /*=== Store indirect ===*/
        case PC_STO: {
            cg_emit_comment(e, "store indirect");
            int width = cg_type_size(n->optype);
            int stacked = width < 2 ? 2 : width;
            /* The address sits below the value. Read it without disturbing
             * the value, then pop each word directly into its destination.
             * This needs no value scratch and leaves the frame self-pointer
             * at $0C-$0F intact even for ten-byte Extended stores. */
            cg_emit_stack_rel(e, "LDA", stacked + 1);
            cg_emit_direct(e, "STA", 2);
            cg_emit_stack_rel(e, "LDA", stacked + 3);
            cg_emit_direct(e, "STA", 4);
            if (width == 1) {
                cg_emit_implied(e, "PLA");
                cg_emit_raw(e, "        SEP #$20");
                cg_emit_raw(e, "        STA [$02]");
                cg_emit_raw(e, "        REP #$20");
            } else {
                for (int offset = 0; offset < width; offset += 2) {
                    cg_emit_implied(e, "PLA");
                    if (offset) {
                        cg_emit_immediate(e, "LDY", offset);
                        cg_emit_raw(e, "        STA [$02],Y");
                    } else {
                        cg_emit_raw(e, "        STA [$02]");
                    }
                }
            }
            cg_emit_implied(e, "PLA");      /* consumed destination low word */
            cg_emit_implied(e, "PLA");      /* consumed destination bank */
            break;
        }

        /*=== Word arithmetic ===*/
        case PC_ADI:
            cg_emit_implied(e, "PLA");
            cg_emit_implied(e, "CLC");
            cg_emit_stack_rel(e, "ADC", 1);
            cg_emit_stack_rel(e, "STA", 1);
            if (cg_type_size(n->optype) == 4) {
                /* A word added to an address: the carry reaches the
                 * high word, so an object straddling a bank is
                 * addressed in the next bank (ledger CG-07; ORCA/C
                 * adds displacements with pc_inc on cgULong). */
                cg_emit_stack_rel(e, "LDA", 3);
                cg_emit_immediate(e, "ADC", 0);
                cg_emit_stack_rel(e, "STA", 3);
            }
            break;

        case PC_SBI:
            /* Stack: ... a b, b on top. SBC is not commutative, so the
             * add shape (pop b, operate on 1,S) would compute b-a.
             * Read a at 3,S, subtract b at 1,S, write the difference
             * over a, then drop b. One word remains, in A and on the
             * stack, and X and the DP scratch are left alone.
             * Replaces PLA/TAX/PLA/PHX/SEC/SBC 1,S/PLX/PHA.
             * Bytes 9 -> 8. Opcode-table base cycles 26 -> 18; in the
             * 16-bit accumulator mode this emitter uses, each stack
             * access costs one more cycle, 32 -> 22. */
            cg_emit_stack_rel(e, "LDA", 3); /* a */
            cg_emit_implied(e, "SEC");
            cg_emit_stack_rel(e, "SBC", 1); /* a - b */
            cg_emit_stack_rel(e, "STA", 3); /* difference over a */
            cg_emit_implied(e, "PLA");      /* drop b; difference is top */
            break;

        case PC_MPI:
            cg_emit_comment(e, "multiply (calls ~MUL16)");
            cg_emit_jsl(e, "~MUL16");
            break;

        case PC_DVI:
            cg_emit_comment(e, "divide (calls ~DIV16)");
            cg_emit_jsl(e, "~DIV16");
            break;

        case PC_MOD:
            cg_emit_comment(e, "modulus (calls ~MOD16)");
            cg_emit_jsl(e, "~MOD16");
            break;

        case PC_NGI:
            cg_emit_implied(e, "PLA");
            cg_emit_implied(e, "EOR #$FFFF");
            cg_emit_implied(e, "INA");
            cg_emit_implied(e, "PHA");
            break;

        case PC_INC:
            if (cg_type_is_quad_sized(n->optype)) {
                /* 64-bit increment: carry through all four words.  It took the
                 * 16-bit path, so 0xFFFF + 1 lost its carry into word 1. */
                cg_emit_implied(e, "PLA");            /* word 0 (low) */
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", n->q & 0xFFFF);
                cg_emit_implied(e, "PHA");
                cg_emit_stack_rel(e, "LDA", 3);      /* word 1 */
                cg_emit_immediate(e, "ADC", (n->q >> 16) & 0xFFFF);
                cg_emit_stack_rel(e, "STA", 3);
                cg_emit_stack_rel(e, "LDA", 5);      /* word 2 */
                cg_emit_immediate(e, "ADC", 0);
                cg_emit_stack_rel(e, "STA", 5);
                cg_emit_stack_rel(e, "LDA", 7);      /* word 3 (high) */
                cg_emit_immediate(e, "ADC", 0);
                cg_emit_stack_rel(e, "STA", 7);
            } else if (cg_type_is_long_sized(n->optype)) {
                /* 32-bit increment: low word + carry to high word */
                cg_emit_implied(e, "PLA");            /* low word */
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", n->q & 0xFFFF);
                cg_emit_implied(e, "PHA");
                cg_emit_stack_rel(e, "LDA", 3);      /* high word */
                cg_emit_immediate(e, "ADC", (n->q >> 16) & 0xFFFF);
                cg_emit_stack_rel(e, "STA", 3);
            } else if (n->q == 1) {
                cg_emit_implied(e, "PLA");
                cg_emit_implied(e, "INA");
                cg_emit_implied(e, "PHA");
            } else {
                cg_emit_implied(e, "PLA");
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", n->q);
                cg_emit_implied(e, "PHA");
            }
            break;

        case PC_DEC:
            if (cg_type_is_quad_sized(n->optype)) {
                /* 64-bit decrement: borrow through all four words */
                cg_emit_implied(e, "PLA");            /* word 0 (low) */
                cg_emit_implied(e, "SEC");
                cg_emit_immediate(e, "SBC", n->q & 0xFFFF);
                cg_emit_implied(e, "PHA");
                cg_emit_stack_rel(e, "LDA", 3);      /* word 1 */
                cg_emit_immediate(e, "SBC", (n->q >> 16) & 0xFFFF);
                cg_emit_stack_rel(e, "STA", 3);
                cg_emit_stack_rel(e, "LDA", 5);      /* word 2 */
                cg_emit_immediate(e, "SBC", 0);
                cg_emit_stack_rel(e, "STA", 5);
                cg_emit_stack_rel(e, "LDA", 7);      /* word 3 (high) */
                cg_emit_immediate(e, "SBC", 0);
                cg_emit_stack_rel(e, "STA", 7);
            } else if (cg_type_is_long_sized(n->optype)) {
                /* 32-bit decrement: low word - borrow from high word */
                cg_emit_implied(e, "PLA");            /* low word */
                cg_emit_implied(e, "SEC");
                cg_emit_immediate(e, "SBC", n->q & 0xFFFF);
                cg_emit_implied(e, "PHA");
                cg_emit_stack_rel(e, "LDA", 3);      /* high word */
                cg_emit_immediate(e, "SBC", (n->q >> 16) & 0xFFFF);
                cg_emit_stack_rel(e, "STA", 3);
            } else if (n->q == 1) {
                cg_emit_implied(e, "PLA");
                cg_emit_implied(e, "DEA");
                cg_emit_implied(e, "PHA");
            } else {
                cg_emit_implied(e, "PLA");
                cg_emit_implied(e, "SEC");
                cg_emit_immediate(e, "SBC", n->q);
                cg_emit_implied(e, "PHA");
            }
            break;

        /*=== Bitwise word ===*/
        case PC_BAD:
            cg_emit_implied(e, "PLA");
            cg_emit_stack_rel(e, "AND", 1);
            cg_emit_stack_rel(e, "STA", 1);
            break;

        case PC_BIO:
            cg_emit_implied(e, "PLA");
            cg_emit_stack_rel(e, "ORA", 1);
            cg_emit_stack_rel(e, "STA", 1);
            break;

        case PC_BXR:
            cg_emit_implied(e, "PLA");
            cg_emit_stack_rel(e, "EOR", 1);
            cg_emit_stack_rel(e, "STA", 1);
            break;

        case PC_BNT:
            cg_emit_implied(e, "PLA");
            cg_emit_immediate(e, "EOR", 0xFFFF);
            cg_emit_implied(e, "PHA");
            break;

        case PC_SHL:
            cg_emit_comment(e, "shift left (calls ~SHL16)");
            cg_emit_jsl(e, "~SHL16");
            break;

        case PC_SHR:
            cg_emit_comment(e, "shift right unsigned (calls ~LSHR16)");
            cg_emit_jsl(e, "~LSHR16");
            break;

        case PC_ASR:
            cg_emit_comment(e, "arith shift right (calls ~ASHR16)");
            cg_emit_jsl(e, "~ASHR16");
            break;

        /*=== Unsigned word arithmetic ===*/
        case PC_UMI:
            cg_emit_comment(e, "unsigned multiply (calls ~UMUL16)");
            cg_emit_jsl(e, "~UMUL16");
            break;

        case PC_UDI:
            cg_emit_comment(e, "unsigned divide (calls ~UDIV16)");
            cg_emit_jsl(e, "~UDIV16");
            break;

        case PC_UIM:
            cg_emit_comment(e, "unsigned modulus (calls ~UMOD16)");
            cg_emit_jsl(e, "~UMOD16");
            break;

        /*=== Long (32-bit) arithmetic ===*/
        case PC_ADL:
            cg_emit_comment(e, "32-bit add (calls ~ADD32)");
            cg_emit_jsl(e, "~ADD32");
            break;

        case PC_SBL:
            cg_emit_comment(e, "32-bit subtract (calls ~SUB32)");
            cg_emit_jsl(e, "~SUB32");
            break;

        case PC_MPL:
            cg_emit_comment(e, "32-bit multiply (calls ~MUL32)");
            cg_emit_jsl(e, "~MUL32");
            break;

        case PC_DVL:
            cg_emit_comment(e, "32-bit divide (calls ~DIV32)");
            cg_emit_jsl(e, "~DIV32");
            break;

        case PC_MDL:
            cg_emit_comment(e, "32-bit modulus (calls ~MOD32)");
            cg_emit_jsl(e, "~MOD32");
            break;

        case PC_UML:
            cg_emit_comment(e, "32-bit unsigned multiply (calls ~UMUL32)");
            cg_emit_jsl(e, "~UMUL32");
            break;

        case PC_UDL:
            cg_emit_comment(e, "32-bit unsigned divide (calls ~UDIV32)");
            cg_emit_jsl(e, cg_const_special32_allowed() ? "~UDIV32" : "~UDIV32C");
            break;

        case PC_ULM:
            cg_emit_comment(e, "32-bit unsigned modulus (calls ~UMOD32)");
            cg_emit_jsl(e, cg_const_special32_allowed() ? "~UMOD32" : "~UMOD32C");
            break;

        case PC_NGL:
            cg_emit_comment(e, "negate 32-bit (calls ~NEG32)");
            cg_emit_jsl(e, "~NEG32");
            break;

        /*=== Long bitwise ===*/
        case PC_BNL:
            cg_emit_comment(e, "32-bit AND (calls ~AND32)");
            cg_emit_jsl(e, "~AND32");
            break;

        case PC_BOL:
            cg_emit_comment(e, "32-bit OR (calls ~OR32)");
            cg_emit_jsl(e, "~OR32");
            break;

        case PC_BXL:
            cg_emit_comment(e, "32-bit XOR (calls ~XOR32)");
            cg_emit_jsl(e, "~XOR32");
            break;

        case PC_BTL:
            cg_emit_comment(e, "32-bit NOT (calls ~NOT32)");
            cg_emit_jsl(e, "~NOT32");
            break;

        case PC_SLL:
            cg_emit_comment(e, "32-bit shift left (calls ~SHL32)");
            cg_emit_jsl(e, "~SHL32");
            break;

        case PC_SLR:
            cg_emit_comment(e, "32-bit logical shift right (calls ~LSHR32)");
            cg_emit_jsl(e, "~LSHR32");
            break;

        case PC_SAR:
            cg_emit_comment(e, "32-bit arith shift right (calls ~ASHR32)");
            cg_emit_jsl(e, "~ASHR32");
            break;

        /*=== Quad (64-bit) arithmetic ===*/
        case PC_ADQ:
            cg_emit_comment(e, "64-bit add (calls ~ADD64)");
            cg_emit_jsl(e, "~ADD64");
            break;

        case PC_SBQ:
            cg_emit_comment(e, "64-bit subtract (calls ~SUB64)");
            cg_emit_jsl(e, "~SUB64");
            break;

        case PC_MPQ:
            cg_emit_comment(e, "64-bit multiply (calls ~MUL64)");
            cg_emit_jsl(e, "~MUL64");
            break;

        case PC_DVQ:
            cg_emit_comment(e, "64-bit divide (calls ~DIV64)");
            cg_emit_jsl(e, "~DIV64");
            break;

        case PC_MDQ:
            cg_emit_comment(e, "64-bit modulus (calls ~MOD64)");
            cg_emit_jsl(e, "~MOD64");
            break;

        case PC_UMQ:
            cg_emit_comment(e, "64-bit unsigned multiply (calls ~UMUL64)");
            cg_emit_jsl(e, "~UMUL64");
            break;

        case PC_UDQ:
            cg_emit_comment(e, "64-bit unsigned divide (calls ~UDIV64)");
            cg_emit_jsl(e, "~UDIV64");
            break;

        case PC_UQM:
            cg_emit_comment(e, "64-bit unsigned modulus (calls ~UMOD64)");
            cg_emit_jsl(e, "~UMOD64");
            break;

        case PC_NGQ:
            cg_emit_comment(e, "negate 64-bit (calls ~NEG64)");
            cg_emit_jsl(e, "~NEG64");
            break;

        /*=== Quad bitwise ===*/
        case PC_BNQ:
            cg_emit_comment(e, "64-bit AND (calls ~AND64)");
            cg_emit_jsl(e, "~AND64");
            break;

        case PC_BOQ:
            cg_emit_comment(e, "64-bit OR (calls ~OR64)");
            cg_emit_jsl(e, "~OR64");
            break;

        case PC_BXQ:
            cg_emit_comment(e, "64-bit XOR (calls ~XOR64)");
            cg_emit_jsl(e, "~XOR64");
            break;

        case PC_BTQ:
            cg_emit_comment(e, "64-bit NOT (calls ~NOT64)");
            cg_emit_jsl(e, "~NOT64");
            break;

        case PC_SLQ:
            cg_emit_comment(e, "64-bit shift left (calls ~SHL64)");
            cg_emit_jsl(e, "~SHL64");
            break;

        case PC_SRQ:
            cg_emit_comment(e, "64-bit logical shift right (calls ~LSHR64)");
            cg_emit_jsl(e, "~LSHR64");
            break;

        case PC_SAQ:
            cg_emit_comment(e, "64-bit arith shift right (calls ~ASHR64)");
            cg_emit_jsl(e, "~ASHR64");
            break;

        /*=== Float arithmetic (runtime library stubs) ===*/
        case PC_ADR:
            cg_emit_comment(e, "float add (calls ~FADD)");
            cg_emit_jsl(e, "~FADD");
            break;

        case PC_SBR:
            cg_emit_comment(e, "float subtract (calls ~FSUB)");
            cg_emit_jsl(e, "~FSUB");
            break;

        case PC_MPR:
            cg_emit_comment(e, "float multiply (calls ~FMUL)");
            cg_emit_jsl(e, "~FMUL");
            break;

        case PC_DVR:
            cg_emit_comment(e, "float divide (calls ~FDIV)");
            cg_emit_jsl(e, "~FDIV");
            break;

        case PC_NGR:
            cg_emit_comment(e, "float negate (calls ~FNEG)");
            cg_emit_jsl(e, "~FNEG");
            break;

        case PC_ABR:
            cg_emit_comment(e, "float abs (calls ~FABS)");
            cg_emit_jsl(e, "~FABS");
            break;

        /*=== Logical ===*/
        case PC_NOT: {
            int id = cg_lbl_id++;                       /* CG-02 */
            cg_emit_implied(e, "PLA");
            cg_emit_immediate(e, "CMP", 0);
            cg_emit_branch_lbl(e, "BNE", "NOTF", id);
            cg_emit_immediate(e, "LDA", 1);
            cg_emit_branch_lbl(e, "BRA", "NOTE", id);
            cg_emit_lbl(e, "NOTF", id);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_lbl(e, "NOTE", id);
            cg_emit_implied(e, "PHA");
            break;
        }

        case PC_LND: {
            /* Logical AND: (a b -- a&&b) */
            int id = cg_lbl_id++;                       /* CG-02 */
            cg_emit_implied(e, "PLA");
            cg_emit_branch_lbl(e, "BEQ", "LNDF", id);
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_branch_lbl(e, "BEQ", "LNDF", id);
            cg_emit_immediate(e, "LDA", 1);
            cg_emit_branch_lbl(e, "BRA", "LNDE", id);
            cg_emit_lbl(e, "LNDF", id);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_lbl(e, "LNDE", id);
            cg_emit_stack_rel(e, "STA", 1);
            break;
        }

        case PC_LOR: {
            /* Logical OR: (a b -- a||b) */
            int id = cg_lbl_id++;                       /* CG-02 */
            cg_emit_implied(e, "PLA");
            cg_emit_branch_lbl(e, "BNE", "LORT", id);
            cg_emit_stack_rel(e, "LDA", 1);
            cg_emit_branch_lbl(e, "BNE", "LORT", id);
            cg_emit_immediate(e, "LDA", 0);
            cg_emit_branch_lbl(e, "BRA", "LORE", id);
            cg_emit_lbl(e, "LORT", id);
            cg_emit_immediate(e, "LDA", 1);
            cg_emit_lbl(e, "LORE", id);
            cg_emit_stack_rel(e, "STA", 1);
            break;
        }

        /*=== Comparisons ===*/
        case PC_EQU: case PC_NEQ:
        case PC_GRT: case PC_GEQ:
        case PC_LES: case PC_LEQ: {
            /* Pop both operands, compare, push 0 or 1.
             * Three branch patterns (all end with LDA #1 / BRA *+5 / LDA #0 / PHA):
             *   Pattern A (EQU, NEQ, GEQ, LES): single branch *+7 to false
             *   Pattern B (GRT): two branches *+9, *+7 to false
             *   Pattern C (LEQ): BEQ *+4 to true, then branch *+7 to false
             */
            bool is_unsigned = cg_type_is_unsigned(n->optype);
            bool runtime_cmp = false;  /* true if comparison done by runtime stub */

            if (cg_type_is_quad_sized(n->optype)) {
                /* 64-bit comparison via runtime stub.
                 * Returns result on stack: <0 if a<b, 0 if a==b, >0 if a>b. */
                cg_emit_comment(e, "64-bit compare (calls %s)",
                                is_unsigned ? "~CMPU64" : "~CMP64");
                cg_emit_jsl(e, is_unsigned ? "~CMPU64" : "~CMP64");
                cg_emit_implied(e, "PLA");  /* pop result into A, sets N/Z */
                runtime_cmp = true;
            } else if (cg_type_is_long_sized(n->optype)) {
                /* Inline 32-bit comparison (no ~CMP32/~CMPU32 call). */
                if (n->opcode == PC_EQU || n->opcode == PC_NEQ) {
                    cg_emit_implied(e, "PLA");
                    cg_emit_direct(e, "STA", 4);
                    cg_emit_implied(e, "PLA");
                    cg_emit_direct(e, "STA", 6);
                    cg_emit_implied(e, "PLA");
                    cg_emit_direct(e, "EOR", 4);
                    cg_emit_direct(e, "STA", 4);
                    cg_emit_implied(e, "PLA");
                    cg_emit_direct(e, "EOR", 6);
                    cg_emit_direct(e, "ORA", 4);
                    emit_wide_cmp_finish(e, n->opcode, is_unsigned, false, n, &n);
                } else if (n->opcode == PC_LES || n->opcode == PC_GEQ) {
                    cg_emit_implied(e, "PLA");
                    cg_emit_direct(e, "STA", 4);
                    cg_emit_implied(e, "PLA");
                    cg_emit_direct(e, "STA", 6);
                    cg_emit_implied(e, "PLA");
                    cg_emit_implied(e, "SEC");
                    cg_emit_direct(e, "SBC", 4);
                    cg_emit_implied(e, "PLA");
                    cg_emit_direct(e, "SBC", 6);
                    emit_wide_cmp_finish(e, n->opcode, is_unsigned, false, n, &n);
                } else {
                    /* a > b <=> b < a; a <= b <=> b >= a */
                    pcode_t eff_op = (n->opcode == PC_GRT) ? PC_LES : PC_GEQ;
                    cg_emit_implied(e, "PLA");
                    cg_emit_implied(e, "TAX");
                    cg_emit_implied(e, "PLA");
                    cg_emit_implied(e, "TAY");
                    cg_emit_implied(e, "PLA");
                    cg_emit_direct(e, "STA", 4);
                    cg_emit_implied(e, "PLA");
                    cg_emit_direct(e, "STA", 6);
                    cg_emit_implied(e, "TXA");
                    cg_emit_implied(e, "SEC");
                    cg_emit_direct(e, "SBC", 4);
                    cg_emit_implied(e, "TYA");
                    cg_emit_direct(e, "SBC", 6);
                    emit_wide_cmp_finish(e, eff_op, is_unsigned, false, n, &n);
                }
                break;
            } else if (cg_type_is_float(n->optype)) {
                /* Float comparison via runtime stub */
                cg_emit_comment(e, "float compare (calls ~FCMP)");
                cg_emit_jsl(e, "~FCMP");
                cg_emit_implied(e, "PLA");  /* pop result into A, sets N/Z */
                runtime_cmp = true;
            } else {
                /* 16-bit word comparison: SEC; SBC sets N/Z/C/V flags.
                 * Signed: N flag (BMI/BPL) indicates relationship.
                 * Unsigned: C flag (BCC/BCS) indicates relationship.
                 * Use DP scratch to avoid PLX clobbering N/Z flags. */
                cg_emit_implied(e, "PLA");      /* b */
                cg_emit_direct(e, "STA", 4);    /* save b to DP scratch $04 */
                cg_emit_implied(e, "PLA");      /* a */
                cg_emit_implied(e, "SEC");
                cg_emit_direct(e, "SBC", 4);    /* A = a - b, N/Z/C/V correct */
            }

            /* A following branch wants the flags, not a 0/1 word.
             * A runtime compare's PLA does not define V, so that
             * boolean stays materialized (CG-01). */
            if (!runtime_cmp && n->next &&
                (n->next->opcode == PC_FJP || n->next->opcode == PC_TJP)) {
                emit_cmp_branch(e, n->opcode, is_unsigned,
                                n->next->opcode == PC_TJP, n->next->q);
                n = n->next;
            } else {
                emit_cmp_bool(e, n->opcode, is_unsigned, runtime_cmp, true);
            }
            break;
        }

        /*=== Type conversion ===*/
        case PC_CNV: {
            cg_type_t from = (cg_type_t)n->q;
            cg_type_t to = (cg_type_t)n->r;

            if ((to == CG_TYPE_BYTE || to == CG_TYPE_UBYTE) && from != to) {
                /* Narrowing to byte. BUGFIX 2026-07-22: word/long/quad -> byte
                 * had NO branch, so (char)/(unsigned char) casts emitted nothing
                 * and the value was stored untruncated -- `int a=0x1234;
                 * (unsigned char)a` yielded 0x1234 not 0x34. Checked FIRST
                 * because cg_type_is_word_sized() counts BYTE/UBYTE, so the
                 * long->word / quad->word branches below would otherwise catch
                 * long->byte and skip the mask. A byte lives on the stack in a
                 * word slot (byte-in-word): mask the low 8 bits, then a signed
                 * char sign-extends from bit 7 and an unsigned char stays
                 * zero-extended. Reduce a wider source to its low word first. */
                cg_emit_comment(e, "truncate to byte");
                if (cg_type_is_float(from)) {
                    /* Ledger CC-63: a floating source is converted to an int
                     * first.  Masking its low word took a mantissa fragment and
                     * left the rest (8 bytes of an extended) on the stack. */
                    if (from == CG_TYPE_REAL)        cg_emit_jsl(e, "~S2X");
                    else if (from == CG_TYPE_DOUBLE) cg_emit_jsl(e, "~D2X");
                    else if (from == CG_TYPE_COMP)   cg_emit_jsl(e, "~QTOF");
                    cg_emit_jsl(e, "~FTOI");
                }
                cg_emit_implied(e, "PLA");           /* low word */
                if (cg_type_is_float(from)) {
                    /* one word, from ~FTOI */
                } else if (cg_type_is_long_sized(from)) {
                    cg_emit_implied(e, "PLX");       /* discard 1 high word */
                } else if (cg_type_is_quad_sized(from)) {
                    cg_emit_implied(e, "PLX");
                    cg_emit_implied(e, "PLX");
                    cg_emit_implied(e, "PLX");       /* discard 3 high words */
                }
                cg_emit_immediate(e, "AND", 0x00FF); /* keep low 8 bits */
                if (to == CG_TYPE_BYTE) {            /* signed char: extend bit 7 */
                    cg_emit_immediate(e, "CMP", 0x0080);
                    { int sx = cg_lbl_id++;                    /* CG-02 */
          cg_emit_bcc_over(e, sx);
          cg_emit_immediate(e, "ORA", 0xFF00);
          cg_emit_lbl(e, "SX", sx); }
                }
                cg_emit_implied(e, "PHA");           /* push byte-in-word result */
            }
            else if (from == CG_TYPE_BYTE && cg_type_is_word_sized(to)) {
                /* Byte to word: sign extension */
                cg_emit_implied(e, "PLA");
                cg_emit_comment(e, "sign extend byte to word");
                cg_emit_immediate(e, "AND", 0x00FF);
                cg_emit_immediate(e, "CMP", 0x0080);
                { int sx = cg_lbl_id++;                    /* CG-02 */
          cg_emit_bcc_over(e, sx);
          cg_emit_immediate(e, "ORA", 0xFF00);
          cg_emit_lbl(e, "SX", sx); }
                cg_emit_implied(e, "PHA");
            }
            else if (cg_type_is_word_sized(from) && cg_type_is_quad_sized(to)) {
                /* Word to quad: sign-extend or zero-extend from 2 to 8 bytes */
                cg_emit_implied(e, "PLA");       /* A = word value */
                if (from == CG_TYPE_BYTE) {
                    /* A signed BYTE arrives zero-extended in the low 8 bits; the
                     * word->quad extension below inspects bit 15, so promote the
                     * byte's bit-7 sign into the full word first, else a negative
                     * char (e.g. $FF = -1) would wrongly zero-extend to +255. */
                    cg_emit_comment(e, "sign extend byte to word");
                    cg_emit_immediate(e, "AND", 0x00FF);
                    cg_emit_immediate(e, "CMP", 0x0080);
                    { int sx = cg_lbl_id++;                    /* CG-02 */
          cg_emit_bcc_over(e, sx);
          cg_emit_immediate(e, "ORA", 0xFF00);
          cg_emit_lbl(e, "SX", sx); }
                }
                cg_emit_implied(e, "TAX");       /* X = low word (save) */
                if (from == CG_TYPE_WORD || from == CG_TYPE_BYTE) {
                    cg_emit_comment(e, "sign extend word to quad");
                    cg_emit_immediate(e, "LDA", 0x0000);
                    cg_emit_raw(e, "        CPX #$8000");
                    { int sx = cg_lbl_id++;                    /* CG-02 */
          cg_emit_bcc_over(e, sx);
          cg_emit_immediate(e, "LDA", 0xFFFF);
          cg_emit_lbl(e, "SX", sx); }
                } else {
                    cg_emit_comment(e, "zero extend word to quad");
                    cg_emit_immediate(e, "LDA", 0x0000);
                }
                cg_emit_implied(e, "PHA");       /* word 3 (high) */
                cg_emit_implied(e, "PHA");       /* word 2 */
                cg_emit_implied(e, "PHA");       /* word 1 */
                cg_emit_implied(e, "PHX");       /* word 0 (low) */
            }
            else if (cg_type_is_word_sized(from) && cg_type_is_long_sized(to)) {
                /* Word to long: sign-extend or zero-extend */
                cg_emit_implied(e, "PLA");       /* A = word value */
                if (from == CG_TYPE_BYTE) {
                    /* A signed BYTE arrives zero-extended in the low 8 bits; the
                     * word->long extension below inspects bit 15, so promote the
                     * byte's bit-7 sign into the full word first, else a negative
                     * char (e.g. $FF = -1) would wrongly zero-extend to +255. */
                    cg_emit_comment(e, "sign extend byte to word");
                    cg_emit_immediate(e, "AND", 0x00FF);
                    cg_emit_immediate(e, "CMP", 0x0080);
                    { int sx = cg_lbl_id++;                    /* CG-02 */
          cg_emit_bcc_over(e, sx);
          cg_emit_immediate(e, "ORA", 0xFF00);
          cg_emit_lbl(e, "SX", sx); }
                }
                cg_emit_implied(e, "TAX");       /* X = low word (save) */
                if (from == CG_TYPE_WORD || from == CG_TYPE_BYTE) {
                    /* Signed: sign-extend */
                    cg_emit_comment(e, "sign extend word to long");
                    cg_emit_immediate(e, "LDA", 0x0000);
                    cg_emit_raw(e, "        CPX #$8000");
                    { int sx = cg_lbl_id++;                    /* CG-02 */
          cg_emit_bcc_over(e, sx);
          cg_emit_immediate(e, "LDA", 0xFFFF);
          cg_emit_lbl(e, "SX", sx); }
                } else {
                    /* Unsigned: zero-extend */
                    cg_emit_comment(e, "zero extend word to long");
                    cg_emit_immediate(e, "LDA", 0x0000);
                }
                cg_emit_implied(e, "PHA");       /* push high word */
                cg_emit_implied(e, "PHX");       /* push low word */
            }
            else if (cg_type_is_long_sized(from) && cg_type_is_quad_sized(to)) {
                /* Long to quad: sign-extend or zero-extend from 4 to 8 bytes.
                 * A long is pushed high word first, so the low word is on
                 * top and the sign bit (bit 31) is at 3,S. Peeking 1,S
                 * used the low word and turned 0x8000 into a negative quad
                 * and -65536 into a positive one. */
                cg_emit_stack_rel(e, "LDA", 3);  /* peek at hi_word (sign bit) */
                cg_emit_implied(e, "TAX");       /* X = hi_word for sign check */
                if (from == CG_TYPE_LONG) {
                    cg_emit_comment(e, "sign extend long to quad");
                    cg_emit_immediate(e, "LDA", 0x0000);
                    cg_emit_raw(e, "        CPX #$8000");
                    { int sx = cg_lbl_id++;                    /* CG-02 */
          cg_emit_bcc_over(e, sx);
          cg_emit_immediate(e, "LDA", 0xFFFF);
          cg_emit_lbl(e, "SX", sx); }
                } else {
                    cg_emit_comment(e, "zero extend long to quad");
                    cg_emit_immediate(e, "LDA", 0x0000);
                }
                /* Now push 2 extension words UNDER the existing 2 words */
                /* Actually easier: pop both, push 4 in correct order */
                cg_emit_implied(e, "TAX");       /* X = extension word */
                cg_emit_implied(e, "PLA");       /* lo_word */
                cg_emit_direct(e, "STA", 4);     /* temp lo */
                cg_emit_implied(e, "PLA");       /* hi_word */
                cg_emit_direct(e, "STA", 6);     /* temp hi */
                cg_emit_implied(e, "PHX");       /* push word 3 (extension high) */
                cg_emit_implied(e, "PHX");       /* push word 2 (extension) */
                cg_emit_direct(e, "LDA", 6);
                cg_emit_implied(e, "PHA");       /* push word 1 (original hi) */
                cg_emit_direct(e, "LDA", 4);
                cg_emit_implied(e, "PHA");       /* push word 0 (original lo) */
            }
            else if (cg_type_is_quad_sized(from) && cg_type_is_word_sized(to)) {
                /* Quad to word: keep low word, discard top 6 bytes */
                cg_emit_comment(e, "truncate quad to word");
                cg_emit_implied(e, "PLA");       /* word 0 (low) */
                cg_emit_implied(e, "TAX");       /* save result */
                cg_emit_implied(e, "PLA");       /* discard word 1 */
                cg_emit_implied(e, "PLA");       /* discard word 2 */
                cg_emit_implied(e, "PLA");       /* discard word 3 */
                cg_emit_implied(e, "PHX");       /* push result */
            }
            else if (cg_type_is_quad_sized(from) && cg_type_is_long_sized(to)) {
                /* Quad to long: keep low 4 bytes, discard top 4 */
                cg_emit_comment(e, "truncate quad to long");
                cg_emit_implied(e, "PLA");       /* word 0 (lo) */
                cg_emit_direct(e, "STA", 4);
                cg_emit_implied(e, "PLA");       /* word 1 (hi of long) */
                cg_emit_direct(e, "STA", 6);
                cg_emit_implied(e, "PLA");       /* discard word 2 */
                cg_emit_implied(e, "PLA");       /* discard word 3 */
                cg_emit_direct(e, "LDA", 6);
                cg_emit_implied(e, "PHA");       /* push hi word */
                cg_emit_direct(e, "LDA", 4);
                cg_emit_implied(e, "PHA");       /* push lo word */
            }
            else if (cg_type_is_long_sized(from) && cg_type_is_word_sized(to)) {
                /* Long to word: truncate (keep low word) */
                cg_emit_comment(e, "truncate long to word");
                cg_emit_implied(e, "PLA");       /* low word */
                cg_emit_implied(e, "PLX");       /* discard high word */
                cg_emit_implied(e, "PHA");       /* push result */
            }
            else if (cg_type_is_float(from) && cg_type_is_float(to)) {
                /* Float storage <-> extended working format.  EXTENDED is the
                 * on-stack compute format; REAL (single, 4B) and DOUBLE (8B) are
                 * the in-memory storage formats.  A load widens storage->EXTENDED
                 * (~S2X/~D2X); a store narrows EXTENDED->storage (~X2S/~X2D).
                 * COMP (SANE's 64-bit integer real) is its own compute type:
                 * ledger CG-13 -- it fell through every arm below, so `q := e`
                 * left ten bytes where eight were stored and `d := q` read a
                 * comp's bits as an extended.  A comp conversion widens the
                 * source to extended (~QTOF is FOZ2X + Comp) and narrows to the
                 * target (~X2C is FOX2Z + Comp, which rounds, as any SANE real
                 * store does; ~FTOQ is the truncating integer cast). */
                if ((from == CG_TYPE_COMP || to == CG_TYPE_COMP) && from != to) {
                    cg_emit_comment(e, "comp conversion (via extended)");
                    if (from == CG_TYPE_COMP)        cg_emit_jsl(e, "~QTOF");
                    else if (from == CG_TYPE_REAL)   cg_emit_jsl(e, "~S2X");
                    else if (from == CG_TYPE_DOUBLE) cg_emit_jsl(e, "~D2X");
                    if (to == CG_TYPE_COMP)          cg_emit_jsl(e, "~X2C");
                    else if (to == CG_TYPE_REAL)     cg_emit_jsl(e, "~X2S");
                    else if (to == CG_TYPE_DOUBLE)   cg_emit_jsl(e, "~X2D");
                } else if (from == CG_TYPE_EXTENDED && to == CG_TYPE_REAL) {
                    cg_emit_comment(e, "extended to single (calls ~X2S)");
                    cg_emit_jsl(e, "~X2S");
                } else if (from == CG_TYPE_REAL && to == CG_TYPE_EXTENDED) {
                    cg_emit_comment(e, "single to extended (calls ~S2X)");
                    cg_emit_jsl(e, "~S2X");
                } else if (from == CG_TYPE_EXTENDED && to == CG_TYPE_DOUBLE) {
                    cg_emit_comment(e, "extended to double (calls ~X2D)");
                    cg_emit_jsl(e, "~X2D");
                } else if (from == CG_TYPE_DOUBLE && to == CG_TYPE_EXTENDED) {
                    cg_emit_comment(e, "double to extended (calls ~D2X)");
                    cg_emit_jsl(e, "~D2X");
                } else if (from == CG_TYPE_REAL && to == CG_TYPE_DOUBLE) {
                    /* single -> double: widen to extended, then narrow */
                    cg_emit_comment(e, "single to double (via extended)");
                    cg_emit_jsl(e, "~S2X");
                    cg_emit_jsl(e, "~X2D");
                } else if (from == CG_TYPE_DOUBLE && to == CG_TYPE_REAL) {
                    cg_emit_comment(e, "double to single (via extended)");
                    cg_emit_jsl(e, "~D2X");
                    cg_emit_jsl(e, "~X2S");
                }
                /* EXTENDED<->EXTENDED or same-type: nothing to do. */
            }
            else if (cg_type_is_float(from) && !cg_type_is_float(to)) {
                /* Float/Double to Integer.  ~FTOI and its siblings take the
                 * extended compute format; a REAL or DOUBLE value on the
                 * stack is still in its storage format and is widened first
                 * (CG-12: `trunc(d)` of a Pascal double fed ~FTOI raw bits). */
                if (from == CG_TYPE_REAL) {
                    cg_emit_comment(e, "single to extended (calls ~S2X)");
                    cg_emit_jsl(e, "~S2X");
                } else if (from == CG_TYPE_DOUBLE) {
                    cg_emit_comment(e, "double to extended (calls ~D2X)");
                    cg_emit_jsl(e, "~D2X");
                }
                if (cg_type_is_quad_sized(to)) {
                    cg_emit_comment(e, "float to quad (calls ~FTOQ)");
                    cg_emit_jsl(e, "~FTOQ");
                } else if (to == CG_TYPE_ULONG) {
                    /* Ledger CC-60: ~FTOL saturates at 2^31.  Convert to a
                     * quad and keep its low long, as a cast keeps the value. */
                    cg_emit_comment(e, "float to unsigned long (via ~FTOQ)");
                    cg_emit_jsl(e, "~FTOQ");
                    cg_emit_implied(e, "PLA");       /* word 0 */
                    cg_emit_implied(e, "PLX");       /* word 1 */
                    cg_emit_implied(e, "PLY");       /* discard word 2 */
                    cg_emit_implied(e, "PLY");       /* discard word 3 */
                    cg_emit_implied(e, "PHX");
                    cg_emit_implied(e, "PHA");
                } else if (to == CG_TYPE_UWORD) {
                    /* Ledger CC-60: ~FTOI saturates at 2^15.  Convert to a
                     * long and keep its low word. */
                    cg_emit_comment(e, "float to unsigned (via ~FTOL)");
                    cg_emit_jsl(e, "~FTOL");
                    cg_emit_implied(e, "PLA");       /* low word */
                    cg_emit_implied(e, "PLX");       /* discard high word */
                    cg_emit_implied(e, "PHA");
                } else if (cg_type_is_long_sized(to)) {
                    cg_emit_comment(e, "float to long (calls ~FTOL)");
                    cg_emit_jsl(e, "~FTOL");
                } else {
                    cg_emit_comment(e, "float to int (calls ~FTOI)");
                    cg_emit_jsl(e, "~FTOI");
                }
            }
            else if (!cg_type_is_float(from) && cg_type_is_float(to)) {
                /* Integer to Float/Double.  Ledger CC-60: ~ITOF and ~LTOF
                 * are signed, so an unsigned word is zero-extended to a long
                 * and an unsigned long to a quad first ((double)40000u was
                 * -25536). */
                if (from == CG_TYPE_BYTE) {
                    /* Ledger CC-63: a signed char sits zero-extended in its
                     * word; sign-extend it so ~ITOF sees -1, not 255. */
                    cg_emit_implied(e, "PLA");
                    cg_emit_comment(e, "sign extend byte to word");
                    cg_emit_immediate(e, "AND", 0x00FF);
                    cg_emit_immediate(e, "CMP", 0x0080);
                    { int sx = cg_lbl_id++;
                      cg_emit_bcc_over(e, sx);
                      cg_emit_immediate(e, "ORA", 0xFF00);
                      cg_emit_lbl(e, "SX", sx); }
                    cg_emit_implied(e, "PHA");
                    cg_emit_comment(e, "int to float (calls ~ITOF)");
                    cg_emit_jsl(e, "~ITOF");
                } else if (from == CG_TYPE_UWORD) {
                    cg_emit_comment(e, "unsigned to float (zero-extend, ~LTOF)");
                    cg_emit_implied(e, "PLA");
                    cg_emit_pea_value(e, 0x0000);
                    cg_emit_implied(e, "PHA");
                    cg_emit_jsl(e, "~LTOF");
                } else if (from == CG_TYPE_ULONG) {
                    cg_emit_comment(e, "unsigned long to float (zero-extend, ~QTOF)");
                    cg_emit_implied(e, "PLA");       /* low word */
                    cg_emit_implied(e, "PLX");       /* high word */
                    cg_emit_pea_value(e, 0x0000);
                    cg_emit_pea_value(e, 0x0000);
                    cg_emit_implied(e, "PHX");
                    cg_emit_implied(e, "PHA");
                    cg_emit_jsl(e, "~QTOF");
                } else if (cg_type_is_quad_sized(from)) {
                    cg_emit_comment(e, "quad to float (calls ~QTOF)");
                    cg_emit_jsl(e, "~QTOF");
                } else if (cg_type_is_long_sized(from)) {
                    cg_emit_comment(e, "long to float (calls ~LTOF)");
                    cg_emit_jsl(e, "~LTOF");
                } else {
                    cg_emit_comment(e, "int to float (calls ~ITOF)");
                    cg_emit_jsl(e, "~ITOF");
                }
                /* Those produce an extended; a REAL or DOUBLE target is the
                 * storage format, so narrow it as a float store would (CG-12:
                 * `d := 7` left ten bytes for an eight-byte store). */
                if (to == CG_TYPE_REAL) {
                    cg_emit_comment(e, "extended to single (calls ~X2S)");
                    cg_emit_jsl(e, "~X2S");
                } else if (to == CG_TYPE_DOUBLE) {
                    cg_emit_comment(e, "extended to double (calls ~X2D)");
                    cg_emit_jsl(e, "~X2D");
                }
            }
            break;
        }

        /*=== Labels ===*/
        case DC_LAB:
            cg_emit_local_label(e, n->q);
            break;

        /*=== Branches ===*/
        case PC_FJP:
            cg_emit_implied(e, "PLA");
            cg_emit_immediate(e, "CMP", 0);
            cg_emit_branch_local(e, "BEQ", n->q);
            break;

        case PC_TJP:
            cg_emit_implied(e, "PLA");
            cg_emit_immediate(e, "CMP", 0);
            cg_emit_branch_local(e, "BNE", n->q);
            break;

        case PC_UJP:
            cg_emit_branch_local(e, "BRA", n->q);
            break;

        case PC_XJP: {
            /* Indexed jump table for dense switch statements */
            int min_val = n->q, max_val = n->r;
            int range = max_val - min_val + 1;
            int def_lab = n->s;
            static int xjp_id = 0;
            int tid = xjp_id++;
            char buf[64];
            cg_emit_implied(e, "PLA");
            if (min_val != 0) {
                cg_emit_implied(e, "SEC");
                cg_emit_immediate(e, "SBC", min_val);
            }
            cg_emit_immediate(e, "CMP", range);
            cg_emit_branch_local(e, "BCS", def_lab);
            cg_emit_implied(e, "ASL A");
            cg_emit_implied(e, "TAX");
            snprintf(buf, sizeof(buf), "        JMP (_XJT%d,X)", tid);
            cg_emit_raw(e, buf);
            snprintf(buf, sizeof(buf), "_XJT%d", tid);
            cg_emit_raw(e, buf);
            /* Consume range DC_LAB nodes as jump table entries.
             * Use `DC A2'_Lx'` rather than `DW _Lx` so asmiigs emits a
             * relocation record (its DC handler treats `A`-typed
             * operands as addresses needing reloc; `DW` emits raw
             * segment offsets and the linker leaves them unpatched,
             * sending the indirect jump to low memory). */
            for (int i = 0; i < range && n->next; i++) {
                n = n->next;
                snprintf(buf, sizeof(buf), "        DC A2'_L%d'", n->q);
                cg_emit_raw(e, buf);
            }
            break;
        }

        case PC_ASM:
            emit_asm_text(e, n->str, func->local_size);
            break;

        /*=== Function calls ===*/
        case PC_TRSV:
            for (int w = 0; w < n->q; w++)
                cg_emit_implied(e, "PHA");
            break;

        case PC_CUP:
            if (n->r == 3) {
                /* ORCA/C inline(code, addr): result space is already on the
                 * stack (PC_TRSV) and the arguments were pushed left to right;
                 * the callee pops them and leaves the result where the
                 * p-code expects its value. */
                cg_emit_comment(e, "toolbox $%04X via $%06lX (%d arg bytes)",
                                (unsigned)n->s, (unsigned long)n->operand.long_val & 0xFFFFFFul, n->q);
                cg_emit_immediate(e, "LDX", n->s);
                cg_emit_absolute_num(e, "JSL", (int)n->operand.long_val);
                if (config->mpw_shape) {
                    /* Ledger CG-acc-15, MPW shape: the error (0 when carry is
                     * clear) goes to _toolErr.  The result is on the stack. */
                    static int tbi_id = 0;
                    char tb[64];
                    int tid = tbi_id++;
                    snprintf(tb, sizeof(tb), "        BCS _TBI%d", tid);
                    cg_emit_raw(e, tb);
                    cg_emit_raw(e, "        LDA #$0000");
                    snprintf(tb, sizeof(tb), "_TBI%d   STA >_toolErr", tid);
                    cg_emit_raw(e, tb);
                }
                break;
            }
            cg_emit_comment(e, "call %s (%d arg bytes)%s", n->str, n->q,
                            n->r == 2 ? " [SANE: result left on stack]" :
                            n->r     ? " [pascal: callee-pops]" : "");
            if (cg_type_is_quad_sized(n->optype) && n->r == 0) {
                emit_quad_result_call(e, n->str, 0, n->q);
                break;
            }
            cg_emit_jsl(e, n->str);
            if (n->r == 2) {
                /* Ledger RT-03, SANE "ABI => S": the callee adjusted the stack
                 * and the RESULT is sitting where the args were.  Nothing to
                 * clean, nothing to push -- emitting the "result in A" sequence
                 * here is what discarded a 10-byte ~Sqrt result and left
                 * ~Round's stack 8 bytes high. */
                break;
            }
            if (cg_type_is_float(n->optype)) {
                /* CG-11: A:X addresses the result in ~RealVal. */
                emit_float_result_push(e, n->optype, n->r ? 0 : n->q);
                break;
            }
            if (n->r) {
                /* Pascal/toolbox convention: the CALLEE already stripped the
                 * args.  The caller does NOT clean up — it only presents the
                 * return value on the p-code stack (A / A:X already hold it). */
                if (cg_type_is_long_sized(n->optype)) {
                    cg_emit_implied(e, "PHX");
                    cg_emit_implied(e, "PHA");
                } else if (n->optype != CG_TYPE_VOID) {
                    cg_emit_implied(e, "PHA");
                }
                break;
            }
            /* Caller-side parameter cleanup + push return value.
             * After JSL: A (and X for long) hold return value,
             * SP points at the caller-pushed arguments.
             * Clean args BEFORE pushing return value onto clean stack. */
            if (n->q > 0 && cg_type_is_long_sized(n->optype)) {
                cg_emit_direct(e, "STA", 4);   /* save A to DP $04 */
                cg_emit_direct(e, "STX", 6);   /* save X to DP $06 */
                cg_emit_implied(e, "TSC");
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", n->q);
                cg_emit_implied(e, "TCS");
                cg_emit_direct(e, "LDX", 6);
                cg_emit_implied(e, "PHX");
                cg_emit_direct(e, "LDA", 4);
                cg_emit_implied(e, "PHA");
            } else if (n->q > 0 && n->optype != CG_TYPE_VOID) {
                cg_emit_implied(e, "TAY");      /* save return in Y */
                cg_emit_implied(e, "TSC");
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", n->q);
                cg_emit_implied(e, "TCS");
                cg_emit_implied(e, "TYA");
                cg_emit_implied(e, "PHA");
            } else if (n->q > 0) {
                /* Void return: just clean up args */
                cg_emit_implied(e, "TSC");
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", n->q);
                cg_emit_implied(e, "TCS");
            } else {
                /* No args: just push return value */
                if (cg_type_is_long_sized(n->optype)) {
                    cg_emit_implied(e, "PHX");
                    cg_emit_implied(e, "PHA");
                } else if (n->optype != CG_TYPE_VOID) {
                    cg_emit_implied(e, "PHA");
                }
            }
            break;

        case PC_CUI:
            cg_emit_comment(e, "indirect call (%d arg bytes)%s", n->q,
                            n->r ? " [pascal: callee-pops]" : "");
            if (cg_type_is_quad_sized(n->optype) && n->r == 0) {
                emit_quad_result_call(e, "~CALLIND", 4, n->q);   /* ~CALLIND keeps X */
                break;
            }
            cg_emit_jsl(e, "~CALLIND");
            if (cg_type_is_float(n->optype)) {
                emit_float_result_push(e, n->optype, n->r ? 0 : n->q);  /* CG-11 */
                break;
            }
            if (n->r) {
                /* Pascal: callee already popped args; present return only. */
                if (cg_type_is_long_sized(n->optype)) {
                    cg_emit_implied(e, "PHX");
                    cg_emit_implied(e, "PHA");
                } else if (n->optype != CG_TYPE_VOID) {
                    cg_emit_implied(e, "PHA");
                }
                break;
            }
            /* Same caller-side cleanup as PC_CUP */
            if (n->q > 0 && cg_type_is_long_sized(n->optype)) {
                cg_emit_direct(e, "STA", 4);
                cg_emit_direct(e, "STX", 6);
                cg_emit_implied(e, "TSC");
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", n->q);
                cg_emit_implied(e, "TCS");
                cg_emit_direct(e, "LDX", 6);
                cg_emit_implied(e, "PHX");
                cg_emit_direct(e, "LDA", 4);
                cg_emit_implied(e, "PHA");
            } else if (n->q > 0 && n->optype != CG_TYPE_VOID) {
                cg_emit_implied(e, "TAY");
                cg_emit_implied(e, "TSC");
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", n->q);
                cg_emit_implied(e, "TCS");
                cg_emit_implied(e, "TYA");
                cg_emit_implied(e, "PHA");
            } else if (n->q > 0) {
                cg_emit_implied(e, "TSC");
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", n->q);
                cg_emit_implied(e, "TCS");
            } else {
                if (cg_type_is_long_sized(n->optype)) {
                    cg_emit_implied(e, "PHX");
                    cg_emit_implied(e, "PHA");
                } else if (n->optype != CG_TYPE_VOID) {
                    cg_emit_implied(e, "PHA");
                }
            }
            break;

        /*=== Block move ===*/
        case PC_MOV:
            cg_emit_comment(e, "block move %d bytes", n->q);
            cg_emit_pea_value(e, n->q);
            cg_emit_jsl(e, "~BLKMOV");
            break;

        /*=== Stack cleanup ===*/
        case PC_STK:
            if (n->q > 0) {
                cg_emit_comment(e, "clean %d bytes from stack", n->q);
                cg_emit_implied(e, "TSC");
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", n->q);
                cg_emit_implied(e, "TCS");
            }
            break;

        /*=== Pop (discard) ===*/
        case PC_POP:
            if (n->q == 2) {
                cg_emit_implied(e, "PLA");
            } else if (n->q > 0) {
                cg_emit_implied(e, "TSC");
                cg_emit_implied(e, "CLC");
                cg_emit_immediate(e, "ADC", n->q);
                cg_emit_implied(e, "TCS");
            }
            break;

        /*=== Duplicate top of stack ===*/
        case PC_DUP: {
            /* Copy the top SIZE bytes, highest word first: after each push
             * the next word down is again at SIZE-1,S.  Ledger CC-69: only
             * 2 and 4 bytes were handled, so a quad (a long long switch
             * value), a double or an extended was duplicated as one word. */
            int size = cg_type_size(n->optype);
            if (size < 2) size = 2;
            size = (size + 1) & ~1;
            for (int w = 0; w < size / 2; w++) {
                cg_emit_stack_rel(e, "LDA", size - 1);
                cg_emit_implied(e, "PHA");
            }
            break;
        }

        /*=== Line number ===*/
        case PC_LNM:
            cg_emit_comment(e, "line %d", n->q);
            break;

        /*=== Index array ===*/
        case PC_IXA:
            if (n->q == 1) {
                /* base + index: simple add */
                cg_emit_implied(e, "PLA");
                cg_emit_implied(e, "CLC");
                cg_emit_stack_rel(e, "ADC", 1);
                cg_emit_stack_rel(e, "STA", 1);
            } else if (n->q == 2) {
                cg_emit_implied(e, "PLA");
                cg_emit_implied(e, "ASL A");
                cg_emit_implied(e, "CLC");
                cg_emit_stack_rel(e, "ADC", 1);
                cg_emit_stack_rel(e, "STA", 1);
            } else {
                /* general: multiply index by element_size, add to base */
                cg_emit_comment(e, "index * %d + base", n->q);
                cg_emit_pea_value(e, n->q);
                cg_emit_jsl(e, "~MUL16");
                cg_emit_implied(e, "PLA");
                cg_emit_implied(e, "CLC");
                cg_emit_stack_rel(e, "ADC", 1);
                cg_emit_stack_rel(e, "STA", 1);
            }
            if (n->r) {
                /* The base may straddle a bank: carry (PC-21). */
                cg_emit_stack_rel(e, "LDA", 3);
                cg_emit_immediate(e, "ADC", 0);
                cg_emit_stack_rel(e, "STA", 3);
            }
            break;

        /*=== Pointer +/- 32-bit offset (GSnux R0 (1)(2)) ===*/
        case PC_PXA: {
            /* Stack: 1,S = offset low, 3,S = offset high, then the pointer
             * (low, high).  Scale the offset by q (a power of two) with
             * shifts through the DP scratch word $06, then add it to, or
             * subtract it from, the whole pointer so the carry reaches the
             * bank.  DP $04-$07 is codegen scratch (CG_DP_RESERVED). */
            int shift = 0;
            while (shift < 16 && (1 << shift) < n->q) shift++;
            cg_emit_comment(e, "pointer %s offset * %d (32-bit)",
                            n->r ? "-" : "+", n->q);
            cg_emit_implied(e, "PLA");              /* A = offset low */
            cg_emit_implied(e, "PLX");              /* X = offset high */
            cg_emit_direct(e, "STX", 6);
            for (int i = 0; i < shift; i++) {
                cg_emit_implied(e, "ASL A");
                cg_emit_direct(e, "ROL", 6);
            }
            if (!n->r) {
                cg_emit_implied(e, "CLC");
                cg_emit_stack_rel(e, "ADC", 1);
                cg_emit_stack_rel(e, "STA", 1);
                cg_emit_stack_rel(e, "LDA", 3);
                cg_emit_direct(e, "ADC", 6);
                cg_emit_stack_rel(e, "STA", 3);
            } else {
                cg_emit_direct(e, "STA", 4);
                cg_emit_stack_rel(e, "LDA", 1);
                cg_emit_implied(e, "SEC");
                cg_emit_direct(e, "SBC", 4);
                cg_emit_stack_rel(e, "STA", 1);
                cg_emit_stack_rel(e, "LDA", 3);
                cg_emit_direct(e, "SBC", 6);
                cg_emit_stack_rel(e, "STA", 3);
            }
            break;
        }

        /*=== Tool calls ===*/
        case PC_TL1: case PC_TL2:
            cg_emit_immediate(e, "LDX", n->q);
            cg_emit_absolute_num(e, "JSL", 0xE10000);
            /* Ledger PC-tool-result: a TL2's result is already on the stack,
             * in the result space the caller pushed before the arguments
             * (pciigs emit_tool_result_space).  It pushed A here, a word the
             * tool never set. */
            break;

        /*=== C-CCITOOLBOX: full sigdb-driven toolbox frame =================*/
        /* The caller has already pushed the C args RIGHT-TO-LEFT (leftmost on
         * top).  This is the byte-proven `resource_glue.s` transform done
         * INLINE: reserve result space, re-push the C args in toolbox/Pascal
         * L->R order by ABI width, LDX/JSL $E10000, pull the result, clean the
         * C args, and leave the C-ABI return value (word in A, long/ptr in
         * A:X) so the surrounding expression code is unchanged. */
        case PC_TBOX: {
            int callnum  = n->q;
            int retwords = n->r;
            int cargbytes = n->s;
            const char *kinds = n->str ? n->str : "";
            int nparams = (int)strlen(kinds);

            cg_emit_comment(e, "toolbox $%04X (%d C arg bytes, %d ret words)",
                            (unsigned)callnum, cargbytes, retwords);

            /* Per-param base offset (lo-word) in the C-pushed frame, before any
             * frame push.  Leftmost param[0] is on top at offset 1,S. */
            int base[64];
            {
                int off = 1;
                for (int i = 0; i < nparams && i < 64; i++) {
                    base[i] = off;
                    off += (kinds[i] == 'l') ? 4 : 2;
                }
            }

            /* (a) reserve result space: one PHA per result word. */
            for (int w = 0; w < retwords; w++)
                cg_emit_implied(e, "PHA");

            /* (b) re-push C args in toolbox L->R order.  `shift` tracks bytes
             * pushed in THIS frame so far (the C args sit `shift` deeper). */
            int shift = retwords * 2;
            for (int i = 0; i < nparams && i < 64; i++) {
                if (kinds[i] == 'l') {
                    /* 4-byte: push HI word first, then LO (toolbox order).
                     * C-stack: lo @ base, hi @ base+2.  After pushing hi the
                     * stack shifts +2, so lo lands at the same literal offset. */
                    cg_emit_stack_rel(e, "LDA", base[i] + shift + 2); /* hi */
                    cg_emit_implied(e, "PHA");
                    shift += 2;
                    cg_emit_stack_rel(e, "LDA", base[i] + shift);     /* lo */
                    cg_emit_implied(e, "PHA");
                    shift += 2;
                } else {
                    /* 2-byte word. */
                    cg_emit_stack_rel(e, "LDA", base[i] + shift);
                    cg_emit_implied(e, "PHA");
                    shift += 2;
                }
            }

            /* (c) dispatch. */
            cg_emit_immediate(e, "LDX", callnum);
            cg_emit_absolute_num(e, "JSL", 0xE10000);
            if (n->operand.long_val) {
                /* Ledger CG-acc-7, MPW shape: the error (0 when carry is
                 * clear) goes to _toolErr.  The result is still on the stack. */
                static int tbe_id = 0;
                char tb[64];
                int tid = tbe_id++;
                snprintf(tb, sizeof(tb), "        BCS _TBE%d", tid);
                cg_emit_raw(e, tb);
                cg_emit_raw(e, "        LDA #$0000");
                snprintf(tb, sizeof(tb), "_TBE%d   STA >_toolErr", tid);
                cg_emit_raw(e, tb);
            }

            /* (d) pull the result into A (and X for a long/ptr) BEFORE cleaning
             * the C args (the result space sits on top now).  Low word first. */
            if (retwords >= 1) {
                cg_emit_implied(e, "PLA");                 /* result lo -> A */
                if (retwords >= 2) {
                    cg_emit_implied(e, "TAY");             /* stash lo in Y */
                    cg_emit_implied(e, "PLA");             /* result hi -> A */
                    cg_emit_implied(e, "TAX");             /* hi -> X */
                    cg_emit_implied(e, "TYA");             /* lo back in A */
                }
            }

            /* (e) clean the caller-pushed C args off the stack (the caller's
             * C-ABI contract: callee leaves args; here the frame cleans them
             * so the value is presented C-style).  Preserve A:X across the SP
             * adjust by routing through Y / DP scratch as PC_CUP does. */
            if (cargbytes > 0) {
                if (retwords >= 2) {
                    /* long/ptr return in A:X — save, adjust SP, restore. */
                    cg_emit_direct(e, "STA", 4);   /* lo -> DP $04 */
                    cg_emit_direct(e, "STX", 6);   /* hi -> DP $06 */
                    cg_emit_implied(e, "TSC");
                    cg_emit_implied(e, "CLC");
                    cg_emit_immediate(e, "ADC", cargbytes);
                    cg_emit_implied(e, "TCS");
                    cg_emit_direct(e, "LDX", 6);
                    cg_emit_direct(e, "LDA", 4);
                } else if (retwords == 1) {
                    /* word return in A — save in Y across the SP adjust. */
                    cg_emit_implied(e, "TAY");
                    cg_emit_implied(e, "TSC");
                    cg_emit_implied(e, "CLC");
                    cg_emit_immediate(e, "ADC", cargbytes);
                    cg_emit_implied(e, "TCS");
                    cg_emit_implied(e, "TYA");
                } else {
                    /* void return — just adjust SP. */
                    cg_emit_implied(e, "TSC");
                    cg_emit_implied(e, "CLC");
                    cg_emit_immediate(e, "ADC", cargbytes);
                    cg_emit_implied(e, "TCS");
                }
            }

            /* (f) present the C-ABI return value on the (now clean) p-code
             * stack so the surrounding expression sees it the way a PC_CUP
             * call would: word -> PHA; long/ptr -> PHX (hi) then PHA (lo). */
            if (retwords >= 2) {
                cg_emit_implied(e, "PHX");
                cg_emit_implied(e, "PHA");
            } else if (retwords == 1) {
                cg_emit_implied(e, "PHA");
            }
            break;
        }

        /*=== C-GSOSCALL: class-1 GS/OS inline dispatch ===================*/
        /* The caller pushed ONE C arg: a 4-byte pointer to the param-block
         * (offset lo word on top, bank word beneath).  We patch that runtime
         * pointer into an inline `DC I4` slot, then emit the class-1 dispatch
         * exactly like the asm _GSOSCALL desugar (dir_rosetta.c):
         *     jsl  $E100A8 ; dc i2'selector' ; dc i4'<runtime blk ptr>'
         * GS/OS returns carry+A=error; we present A as the C word result. */
        case PC_GSOS: {
            static int gsos_id = 0;
            int tid = gsos_id++;
            int selector = n->q;
            int cargbytes = n->r;
            char buf[80];

            if (n->s) {
                /* Ledger CC-shape-gsos.  MPW IIGS C's form (Apple's FOLDERPRIV,
                 * code resource $8018 id 1 at $2D): the block pointer is
                 * already on the stack; push the call number and enter at
                 * the stack-based entry, which removes all 6 bytes.  The
                 * error (0 when carry is clear) goes to _toolErr. */
                cg_emit_comment(e, "GS/OS class-1 $%04X (stack entry, MPW shape)",
                                (unsigned)selector);
                snprintf(buf, sizeof(buf), "        PEA $%04X", (unsigned)selector);
                cg_emit_raw(e, buf);
                cg_emit_raw(e, "        LDX #$0000");
                cg_emit_absolute_num(e, "JSL", 0xE100B0);
                snprintf(buf, sizeof(buf), "        BCS _GSE%d", tid);
                cg_emit_raw(e, buf);
                cg_emit_raw(e, "        LDA #$0000");
                snprintf(buf, sizeof(buf), "_GSE%d   STA >_toolErr", tid);
                cg_emit_raw(e, buf);
                if (n->optype != CG_TYPE_VOID)
                    cg_emit_implied(e, "PHA");
                break;
            }
            cg_emit_comment(e, "GS/OS class-1 $%04X (inline dispatch)",
                            (unsigned)selector);

            /* Pop the 4-byte C pointer arg and stash it in DP scratch.
             * p-code pushed it long-style: lo word on top, hi/bank beneath. */
            cg_emit_implied(e, "PLA");          /* A = ptr lo word (offset) */
            cg_emit_direct(e, "STA", 4);        /* DP $04 = offset */
            cg_emit_implied(e, "PLA");          /* A = ptr hi word (bank)   */
            cg_emit_direct(e, "STA", 6);        /* DP $06 = bank            */

            /* Patch the runtime pointer into the inline param-block slot.
             * The slot (_GSBLK%d) is an INLINE data word living in the S16
             * load bank, NOT bank 0.  Under the cciigs DBR=$00 data model a
             * plain `STA _GSBLK%d` (opcode $8D, absolute) would patch bank 0
             * and leave the real inline slot $000000 — the $E100A8 dispatcher
             * then reads a garbage param-block ptr (badPathSyntax, refNum
             * unwritten).  Force LONG (`>`, opcode $8F) so the patch is
             * bank-independent and lands in the actual load bank. */
            cg_emit_direct(e, "LDA", 4);
            snprintf(buf, sizeof(buf), "        STA >_GSBLK%d", tid);
            cg_emit_raw(e, buf);
            cg_emit_direct(e, "LDA", 6);
            snprintf(buf, sizeof(buf), "        STA >_GSBLK%d+2", tid);
            cg_emit_raw(e, buf);

            /* Dispatch: jsl $E100A8 ; dc i2'selector' ; dc i4'<blk ptr>'.
             * The selector + block ptr are INLINE bytes the dispatcher reads
             * (and skips past) — the class-1 GS/OS calling convention. */
            cg_emit_absolute_num(e, "JSL", 0xE100A8);
            snprintf(buf, sizeof(buf), "        DC I2'$%04X'", (unsigned)selector);
            cg_emit_raw(e, buf);
            snprintf(buf, sizeof(buf), "_GSBLK%d DC I4'$000000'", tid);
            cg_emit_raw(e, buf);

            /* GS/OS sets carry on error and returns the error code in A.
             * Present A on the p-code stack as the C `Word` return value
             * (0 = no error).  The arg was already popped above, so no extra
             * stack cleanup is needed. */
            (void)cargbytes;
            if (n->optype != CG_TYPE_VOID)
                cg_emit_implied(e, "PHA");
            break;
        }

        /*=== Absolute value ===*/
        case PC_ABI: {
            /* 16-bit abs: if positive, skip negate */
            static int abi_id = 0;
            int tid = abi_id++;
            char buf[64];
            cg_emit_implied(e, "PLA");
            snprintf(buf, sizeof(buf), "        BPL _ABI%d", tid);
            cg_emit_raw(e, buf);
            cg_emit_raw(e, "        EOR #$FFFF");
            cg_emit_implied(e, "INA");
            snprintf(buf, sizeof(buf), "_ABI%d", tid);
            cg_emit_raw(e, buf);
            cg_emit_implied(e, "PHA");
            break;
        }

        case PC_ABL: {
            /* 32-bit abs: test sign of high word, negate if negative */
            static int abl_id = 0;
            int tid = abl_id++;
            char buf[64];
            cg_emit_comment(e, "abs 32-bit");
            cg_emit_stack_rel(e, "LDA", 3);  /* high word (sign bit) */
            snprintf(buf, sizeof(buf), "        BPL _ABL%d", tid);
            cg_emit_raw(e, buf);
            cg_emit_jsl(e, "~NEG32");
            snprintf(buf, sizeof(buf), "_ABL%d", tid);
            cg_emit_raw(e, buf);
            break;
        }

        /*=== Stack swap ===*/
        case PC_SWP:
            /* Swap top two words: (a b -- b a) */
            cg_emit_implied(e, "PLA");       /* A = b */
            cg_emit_implied(e, "TAX");       /* X = b */
            cg_emit_implied(e, "PLA");       /* A = a */
            cg_emit_implied(e, "PHX");       /* push b */
            cg_emit_implied(e, "PHA");       /* push a */
            break;

        /*=== No operation ===*/
        case PC_NOP:
            break;

        default:
            cg_emit_comment(e, "ERROR: unhandled pcode %s", cg_pcode_name(n->opcode));
            break;
        }
    }
    if(debug_file)cg_emit_source_marker(e,NULL,0);
}

/* A global whose initializer holds address constants (GSnux R0 (4)): emit its
 * bytes, with `DC I<n>'sym+addend'` at each relocated offset so the linker
 * patches the full address (all 24 bits, the bank included). */
static int emit_global_with_relocs(cg_emitter_t *e, const gen_global_entry_t *g) {
    int esz = g->size > 0 ? g->size : 1;
    int count = g->init_count > 1 ? g->init_count : 1;
    int total = esz * count;
    if (g->init_count <= 1 && g->type == CG_TYPE_POINTER && esz < 4) total = 4;
    uint8_t *img = calloc((size_t)(total > 0 ? total : 1), 1);
    if (!img) return 0;
    for (int j = 0; j < count && g->has_init; j++) {
        int32_t v = (g->init_count > 1 && g->init_values) ? g->init_values[j] : g->init_value;
        for (int b = 0; b < esz && b < 4 && j * esz + b < total; b++)
            img[j * esz + b] = (uint8_t)((v >> (8 * b)) & 0xFF);
    }
    const char *label = g->name;
    int off = 0;
    while (off < total) {
        const cg_data_reloc_t *r = NULL;
        for (int k = 0; k < g->reloc_count; k++)
            if (g->relocs[k].offset == off) { r = &g->relocs[k]; break; }
        if (r) {
            char expr[160], line[256], sym[80];
            const char *rs = r->sym;
            int sid;
            char tail;
            if (str_prefix[0] != '_' && sscanf(rs, "_S%d%c", &sid, &tail) == 1) {
                snprintf(sym, sizeof(sym), "%s%d", str_prefix, sid);
                rs = sym;
            }
            if (r->addend > 0)
                snprintf(expr, sizeof(expr), "%s+%ld", rs, (long)r->addend);
            else if (r->addend < 0)
                snprintf(expr, sizeof(expr), "%s-%ld", rs, (long)-r->addend);
            else
                snprintf(expr, sizeof(expr), "%s", rs);
            snprintf(line, sizeof(line), "%-8s DC I%d'%s'",
                     label ? label : "", r->size, expr);
            cg_emit_raw(e, line);
            off += r->size > 0 ? r->size : 1;
        } else {
            cg_emit_dc_byte(e, label, img[off]);
            off++;
        }
        label = NULL;
    }
    free(img);
    return total;
}

/* One global's storage: its label and initial bytes, or reserved space.
 * Returns the bytes written. */
static int emit_global_storage(cg_emitter_t *e, const gen_global_entry_t *g) {
    /* What cg_emit_dc_value writes for one element: 1, 4, else 2. */
    int dcsz = (g->size == 1) ? 1 : (g->size == 4) ? 4 : 2;
    /* Ledger CC-67: an initialized global is exported as a zeroed
     * one is (cg_emit_ds); without it `int g = 42;` was invisible to
     * every other unit ("Undefined symbol 'g'" at link). */
    if (g->name && g->name[0] && (g->has_init || g->reloc_count > 0))
        cg_emit_export(e, g->name);
    if (g->reloc_count > 0)
        return emit_global_with_relocs(e, g);
    if (g->has_init && g->init_is_string_ref) {
        /* Global pointer to string constant: emit label DC A2'_Sn' */
        char buf[64];
        snprintf(buf, sizeof(buf), "%-8s DC    A2'%s%d'",
                 g->name ? g->name : "", str_prefix, g->init_value);
        cg_emit_raw(e, buf);
        return 2;
    }
    if (g->has_init && g->init_count > 1) {
        /* Aggregate initializer: emit label + DC per element */
        cg_emit_dc_value(e, g->name, g->size, g->init_values[0]);
        for (int j = 1; j < g->init_count; j++)
            cg_emit_dc_value(e, NULL, g->size, g->init_values[j]);
        return g->init_count * dcsz;
    }
    if (g->has_init) {
        /* Scalar initialized global: emit DC with value */
        cg_emit_dc_value(e, g->name, g->size, g->init_value);
        return dcsz;
    }
    cg_emit_ds(e, g->name, g->size);
    return g->size > 0 ? g->size : 0;
}

/* Ledger CG-mpw-data.  MPW IIGS C's data layout, after the code (Apple's
 * FOLDERPRIV: its six functions at $0000..$1037, fstActive at $1038, the
 * aggregates from $103A):
 *   SEG '~globals'  the scalars: the initialized in source order, then the rest;
 *   SEG '~arrays'   the initialized aggregates in source order, each string
 *                   literal after the data declared before it (":FolderPriv.data"
 *                   between getPath's statics and OpenFile's), then the
 *                   uninitialized aggregates in source order (privParms, namebuf).
 * Items are global indexes, or -(string + 1). */
static void emit_mpw_block(cg_emitter_t *e, const gen_builder_view_t *view,
                           const char *seg, const int *items, int n) {
    if (n == 0) return;
    char buf[64];
    cg_emit_blank(e);
    snprintf(buf, sizeof(buf), "        SEG '%s'", seg);
    cg_emit_raw(e, buf);
    int max_align = 1;
    for (int k = 0; k < n; k++)
        if (items[k] >= 0 && view->globals[items[k]].align > max_align)
            max_align = view->globals[items[k]].align;
    if (max_align > 1) {
        snprintf(buf, sizeof(buf), "        ALIGN %d", max_align);
        cg_emit_raw(e, buf);
    }
    int off = 0;
    for (int k = 0; k < n; k++) {
        if (items[k] < 0) {
            int s = -items[k] - 1;
            char label[32];
            snprintf(label, sizeof(label), "%s%d", str_prefix, s);
            cg_emit_dc_string(e, label, view->string_table[s].data,
                              view->string_table[s].length,
                              !view->config.pascal_strings,
                              view->config.pascal_strings);
            off += view->string_table[s].length + 1;   /* NUL or length byte */
            continue;
        }
        const gen_global_entry_t *g = &view->globals[items[k]];
        if (g->align > 1 && off % g->align != 0) {
            snprintf(buf, sizeof(buf), "        DS %d", g->align - off % g->align);
            cg_emit_raw(e, buf);
            off += g->align - off % g->align;
        }
        off += emit_global_storage(e, g);
    }
}

static bool global_initialized(const gen_global_entry_t *g) {
    return g->has_init || g->reloc_count > 0;
}

static void emit_mpw_data(cg_emitter_t *e, const gen_builder_view_t *view) {
    static int items[CG_MAX_GLOBALS + CG_MAX_STRINGS];
    int n = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < view->global_count; i++) {
            const gen_global_entry_t *g = &view->globals[i];
            if (!g->aggregate && global_initialized(g) == (pass == 0)) items[n++] = i;
        }
    emit_mpw_block(e, view, "~globals", items, n);
    n = 0;
    int s = 0;
    for (int i = 0; i <= view->global_count; i++) {
        while (s < view->string_count && view->string_table[s].after_global <= i)
            items[n++] = -(s++) - 1;
        if (i < view->global_count && view->globals[i].aggregate &&
            global_initialized(&view->globals[i]))
            items[n++] = i;
    }
    for (int i = 0; i < view->global_count; i++)
        if (view->globals[i].aggregate && !global_initialized(&view->globals[i]))
            items[n++] = i;
    emit_mpw_block(e, view, "~arrays", items, n);
}

/*===========================================================================
 * Public API
 *===========================================================================*/

int cg_generate(cg_builder_t *builder, FILE *output) {
    if (!builder || !output) return -1;

    gen_builder_view_t *view = (gen_builder_view_t *)builder;

    cg_emitter_t *e = cg_emitter_create(output);
    if (!e) return -1;

    str_prefix = view->config.mpw_shape ? "S~" : "_S";

    /* File header */
    cg_emit_file_header(e, NULL);

    /* Extern declarations */
    if (view->extern_count > 0) {
        for (int i = 0; i < view->extern_count; i++) {
            char buf[256];
            snprintf(buf, sizeof(buf), "        EXTERN %s", view->externs[i]);
            cg_emit_raw(e, buf);
        }
        cg_emit_blank(e);
    }

    /* Global data section (under the MPW shape, after the code: CG-mpw-data) */
    if (view->global_count > 0 && !view->config.mpw_shape) {
        cg_emit_comment(e, "=== Global Data ===");
        /* Alignment (GSnux R0 (5)): start the block on the largest boundary
         * any global needs (asmiigs raises the segment's ALIGN to match, so
         * the linker places it there), then pad before each aligned global.
         * `off` tracks the bytes each branch below emits. */
        int max_align = 1;
        for (int i = 0; i < view->global_count; i++)
            if (view->globals[i].align > max_align) max_align = view->globals[i].align;
        if (max_align > 1) {
            char abuf[48];
            snprintf(abuf, sizeof(abuf), "        ALIGN %d", max_align);
            cg_emit_raw(e, abuf);
        }
        int off = 0;
        for (int i = 0; i < view->global_count; i++) {
            const gen_global_entry_t *g = &view->globals[i];
            int ga = g->align;
            if (ga > 1 && off % ga != 0) {
                char pbuf[48];
                snprintf(pbuf, sizeof(pbuf), "        DS %d", ga - off % ga);
                cg_emit_raw(e, pbuf);
                off += ga - off % ga;
            }
            off += emit_global_storage(e, g);
        }
        cg_emit_blank(e);
    }

    /* String pool */
    if (view->string_count > 0 && !view->config.mpw_shape) {
        cg_emit_comment(e, "=== String Constants ===");
        for (int i = 0; i < view->string_count; i++) {
            char label[32];
            snprintf(label, sizeof(label), "_S%d", i);
            cg_emit_dc_string(e, label,
                              view->string_table[i].data,
                              view->string_table[i].length,
                              !view->config.pascal_strings,
                              view->config.pascal_strings);
        }
        cg_emit_blank(e);
    }

    /* Ledger CG-acc-9: the accumulator generator addresses the unit's own
     * data far and externs absolute, as MPW IIGS C did. */
    static const char *acc_names[CG_MAX_GLOBALS];
    for (int i = 0; i < view->global_count && i < CG_MAX_GLOBALS; i++)
        acc_names[i] = view->globals[i].name;
    cg_acc_set_defined(acc_names, view->global_count);
    /* Ledger CG-mpw-data: under the MPW shape a scalar is in `~globals`,
     * reached through the data bank. */
    static const char *acc_near_list[CG_MAX_GLOBALS];
    int near_count = 0;
    for (int i = 0; view->config.mpw_shape && i < view->global_count &&
                    i < CG_MAX_GLOBALS; i++)
        if (!view->globals[i].aggregate) acc_near_list[near_count++] = view->globals[i].name;
    cg_acc_set_near(acc_near_list, near_count);

    /* Optimize and generate each function */
    for (int i = 0; i < view->func_count; i++) {
        /* P-code optimization */
        if (view->config.optimize && view->config.opt_level > 0) {
            /* Every load of a volatile object stays: no discarded read
             * dropped here, no SSA value substitution below, no reload
             * deleted by the native peephole (CG-05).  Loads of anything
             * else stay optimisable (TST-21); a function whose volatile
             * object the front end could not name keeps every load. */
            cg_optimize_function_vs(&view->functions[i].ir_head,
                                    &view->functions[i].ir_tail,
                                    &view->functions[i].vol);

            /* At O2, run DAG/SSA optimizations */
            if (view->config.opt_level >= 2 && !view->functions[i].vol.all) {
                void *dag_ctx = NULL;
                cg_dag_build_blocks(view->functions[i].ir_head,
                                    view->functions[i].ir_tail,
                                    &dag_ctx);
                if (dag_ctx) {
                    cg_dag_compute_dominators(dag_ctx);
                    cg_dag_cse(dag_ctx);
                    cg_ssa_optimize_vs(&view->functions[i].ir_head,
                                       &view->functions[i].ir_tail,
                                       dag_ctx, &view->functions[i].vol);
                    cg_dag_free(dag_ctx);
                }
            }
        }

        /* Native peephole optimization */
        if (view->config.native_peephole && view->config.opt_level > 0) {
            /* Generate to temp buffer, optimize, emit to real output */
            FILE *tmp = tmpfile();
            if (tmp) {
                cg_emitter_t *te = cg_emitter_create(tmp);
                if (te) {
                    gen_function(te, &view->functions[i], &view->config);
                    cg_emitter_merge_externs(e, te);
                    cg_emitter_free(te);

                    /* Read back lines and run peephole */
                    fseek(tmp, 0, SEEK_SET);

                    /* Whole lines, however long.  A fixed fgets buffer split
                     * a long line (a -g marker with a long file name) into two
                     * peephole lines, the first of which the peephole then
                     * truncated -- the marker came out with its middle gone
                     * (LOOPA-10 follow-on). */
                    cg_peephole_begin();
                    set_peephole_volatile(&view->functions[i]);
                    size_t cap = 512, len = 0;
                    char *line = malloc(cap);
                    int ch;
                    while (line && (ch = fgetc(tmp)) != EOF) {
                        if (len + 2 > cap) {
                            char *grown = realloc(line, cap * 2);
                            if (!grown) { free(line); line = NULL; break; }
                            line = grown;
                            cap *= 2;
                        }
                        line[len++] = (char)ch;
                        if (ch == '\n') {
                            line[len] = '\0';
                            cg_peephole_add_line(line);
                            len = 0;
                        }
                    }
                    if (line && len) {
                        line[len] = '\0';
                        cg_peephole_add_line(line);
                    }
                    if (!line) {
                        /* Out of memory: emit the function unoptimised rather
                         * than a partial one. */
                        cg_peephole_end();
                        fseek(tmp, 0, SEEK_SET);
                        while ((ch = fgetc(tmp)) != EOF) fputc(ch, output);
                        fclose(tmp);
                        continue;
                    }
                    free(line);
                    cg_peephole_optimize();
                    cg_peephole_emit(output);
                    cg_peephole_end();
                }
                fclose(tmp);
            } else {
                /* Fallback: generate directly without peephole */
                gen_function(e, &view->functions[i], &view->config);
            }
        } else {
            gen_function(e, &view->functions[i], &view->config);
        }
    }

    if (view->config.mpw_shape) emit_mpw_data(e, view);
    cg_acc_set_near(NULL, 0);
    str_prefix = "_S";

    /* File footer */
    cg_emit_file_footer(e);

    cg_emitter_free(e);

    /* Cleanup peephole resources */
    if (view->config.native_peephole && view->config.opt_level > 0) {
        cg_peephole_free();
    }

    return 0;
}

int cg_generate_function(cg_builder_t *builder, cg_ir_node_t *func_ir, FILE *output) {
    /* Not yet used - cg_generate handles everything */
    (void)builder; (void)func_ir; (void)output;
    return 0;
}
