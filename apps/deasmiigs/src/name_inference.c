/**
 * @file name_inference.c
 * @brief Pattern-based function name inference engine
 *
 * Infers meaningful function names from hardware access patterns,
 * ROM call patterns, structural patterns, and data access patterns.
 * Replaces auto-generated sub_XXXXXX / loc_XXXXXX labels with
 * descriptive names like read_key, draw_sprite, main_loop, etc.
 *
 * Part of Source Code Recovery Pipeline — Pass 4A
 */

#include "disasm_internal.h"
#include "luma_equates.h"
#include "prodos8.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>

/*===========================================================================
 * Configuration
 *===========================================================================*/

/* Minimum confidence to apply a name (0-100) */
#define MIN_CONFIDENCE 30

/* Maximum naming candidates per function */
#define MAX_CANDIDATES 16

/* Maximum refs to scan per function */
#define MAX_FUNC_REFS 256

/*===========================================================================
 * Hardware Address Classifications
 *===========================================================================*/

typedef enum {
    HW_KEYBOARD     = 0x01,
    HW_KBDSTROBE    = 0x02,
    HW_SPEAKER      = 0x04,
    HW_VIDEO_MODE   = 0x08,
    HW_BUTTON       = 0x10,
    HW_PADDLE       = 0x20,
    HW_ANNUNCIATOR  = 0x40,
    HW_DISK         = 0x80,
} hw_class_t;

static uint32_t classify_hw_addr(uint32_t addr) {
    uint16_t a = (uint16_t)(addr & 0xFFFF);
    if (a == 0xC000) return HW_KEYBOARD;
    if (a == 0xC010) return HW_KBDSTROBE;
    if (a == 0xC030) return HW_SPEAKER;
    if (a >= 0xC050 && a <= 0xC057) return HW_VIDEO_MODE;
    if (a >= 0xC058 && a <= 0xC05F) return HW_ANNUNCIATOR;
    if (a >= 0xC061 && a <= 0xC063) return HW_BUTTON;
    if (a >= 0xC064 && a <= 0xC067) return HW_PADDLE;
    if (a == 0xC070) return HW_PADDLE; /* paddle trigger */
    if (a >= 0xC0E0 && a <= 0xC0EF) return HW_DISK;
    return 0;
}

/*===========================================================================
 * ROM Call Classifications
 *===========================================================================*/

typedef enum {
    ROM_PLOT        = 0x0001,
    ROM_HLINE       = 0x0002,
    ROM_VLINE       = 0x0004,
    ROM_CLRSCR      = 0x0008,
    ROM_SETTXT      = 0x0010,
    ROM_SETGR       = 0x0020,
    ROM_VTAB        = 0x0040,
    ROM_HOME        = 0x0080,
    ROM_COUT        = 0x0100,
    ROM_RDKEY       = 0x0200,
    ROM_WAIT        = 0x0400,
    ROM_PREAD       = 0x0800,
    ROM_BELL        = 0x1000,
    ROM_GETLN       = 0x2000,
    ROM_PRBYTE      = 0x4000,
    ROM_GBASCALC    = 0x8000,
    ROM_BASCALC     = 0x10000,
    ROM_SETCOL      = 0x20000,
    ROM_CROUT       = 0x40000,
    ROM_RDCHAR      = 0x80000,
    ROM_SETINV      = 0x100000,
    ROM_SETNORM     = 0x200000,
    ROM_SCROLL      = 0x400000,
    ROM_PRODOS_MLI  = 0x800000,
    ROM_HGR_POSN    = 0x1000000,
    ROM_HGR_PLOT    = 0x2000000,
    ROM_HGR_LINE    = 0x4000000,
    ROM_HGR_DRAW    = 0x8000000,
    ROM_HGR_COLOR   = 0x10000000,
    ROM_IOUTS       = 0x20000000,
} rom_class_t;

static uint32_t classify_rom_call(uint32_t addr) {
    switch (addr & 0xFFFF) {
        case 0xF800: case 0xF80E: return ROM_PLOT;
        case 0xF819: return ROM_HLINE;
        case 0xF828: return ROM_VLINE;
        case 0xF832: case 0xF836: return ROM_CLRSCR;
        case 0xF847: return ROM_GBASCALC;
        case 0xF856: return ROM_SETCOL;
        case 0xF85F: return ROM_PLOT; /* SCRN - read screen */
        case 0xFB1E: return ROM_PREAD;
        case 0xFB2F: return ROM_SETTXT; /* INIT */
        case 0xFB39: return ROM_SETTXT;
        case 0xFB40: return ROM_SETGR;
        case 0xFBC1: return ROM_BASCALC;
        case 0xFBD0: case 0xFBDD: return ROM_BELL;
        case 0xFC10: case 0xFC1A: return ROM_CLRSCR; /* CLREOL */
        case 0xFC22: case 0xFC24: return ROM_VTAB;
        case 0xFC42: return ROM_CLRSCR; /* CLREOP */
        case 0xFC58: return ROM_HOME;
        case 0xFC62: case 0xFC66: return ROM_CROUT; /* CR, LF */
        case 0xFC70: return ROM_SCROLL;
        case 0xFCA8: return ROM_WAIT;
        case 0xFCFD: case 0xFD0C: case 0xFD18: return ROM_RDKEY;
        case 0xFD35: return ROM_RDCHAR;
        case 0xFD5A: case 0xFD5C: case 0xFD67: return ROM_GETLN;
        case 0xFD6A: return ROM_CROUT; /* CROUT1 */
        case 0xFD8B: case 0xFD8E: return ROM_CROUT;
        case 0xFD92: return ROM_PRBYTE;
        case 0xFDA3: return ROM_PRBYTE; /* PRHEX */
        case 0xFDAD: case 0xFDB0: case 0xFDBF: case 0xFDED: return ROM_COUT;
        case 0xFE80: return ROM_SETINV;
        case 0xFE84: return ROM_SETNORM;
        case 0xFF3A: return ROM_BELL;
        case 0xBF00: return ROM_PRODOS_MLI;
        case 0xF411: return ROM_HGR_POSN;   /* HPOSN */
        case 0xF457: return ROM_HGR_PLOT;   /* HPLOT0 */
        case 0xF53A: return ROM_HGR_LINE;   /* HGLIN */
        case 0xF601: return ROM_HGR_DRAW;   /* DRAW1 */
        case 0xF6EC: return ROM_HGR_COLOR;  /* SETHCOL */
        case 0xFDF0: return ROM_IOUTS;      /* IOUTS */
        default: return 0;
    }
}

/*===========================================================================
 * Function Profile — What a function does
 *===========================================================================*/

typedef struct {
    uint32_t func_addr;
    uint32_t func_end;          /* End address (start of next func or data) */

    /* Hardware access bitmask */
    uint32_t hw_reads;          /* OR of hw_class_t for read accesses */
    uint32_t hw_writes;         /* OR of hw_class_t for write accesses */

    /* ROM call bitmask */
    uint32_t rom_calls;         /* OR of rom_class_t for JSR targets */

    /* Memory region accesses */
    bool accesses_hgr;          /* Writes to $2000-$3FFF or $4000-$5FFF */
    bool accesses_text_screen;  /* Writes to $0400-$07FF or $0800-$0BFF */
    bool accesses_lores;        /* Writes to $0400-$07FF with GR mode */

    /* Structural */
    size_t instruction_count;
    size_t call_count;          /* Number of JSR/JSL this function makes */
    size_t caller_count;        /* How many callers */
    bool is_leaf;               /* Makes no calls */
    bool is_entry_point;        /* First function or no callers */
    bool has_loop;              /* Contains backward branch */
    bool calls_self;            /* Recursive */
    bool ends_with_jmp;         /* Ends with JMP (not RTS) — tail call/trampoline */
    uint32_t tail_call_target;  /* JMP target address (if ends_with_jmp) */

    /* Callee list (for pattern matching) */
    uint32_t callees[32];
    size_t callee_count;
} func_profile_t;

/*===========================================================================
 * Name Candidate
 *===========================================================================*/

typedef struct {
    char name[48];
    int confidence;             /* 0-100 */
    const char *reason;         /* Short description of why */
} name_candidate_t;

/*===========================================================================
 * Profile Builder — Scan xrefs to build a function's access profile
 *===========================================================================*/

/**
 * Determine function end address: scan forward from entry to find
 * next function entry or data region boundary.
 */
/* TUNE-007: True if `addr` looks like an intra-function landing
 * pad (loop head, conditional target) rather than a separate function
 * entry.  The key signal: the label has incoming BRANCH-type xrefs
 * but ZERO CALL-type xrefs.  A branch that's never called is almost
 * always an intra-function target — backward branches close loops,
 * forward conditional branches are if/else landings.
 *
 * This lets the enclosing function boundary extend past the label,
 * so profile metrics (text-screen writes, HGR writes, instruction
 * count) count the whole routine rather than just the prologue. */
static bool loc_label_is_intra_function(disasm_context_t *ctx,
                                         uint32_t func_addr,
                                         uint32_t addr) {
    if (!ctx || !ctx->disasm_xref_ctx) return false;
    (void)func_addr;  /* reserved for future range-validation */
    size_t branches = 0;
    for (size_t i = 0; i < ctx->disasm_xref_ctx->ref_count; i++) {
        const disasm_xref_entry_t *ref = &ctx->disasm_xref_ctx->refs[i];
        if (ref->to_addr != addr) continue;
        if (ref->type == DISASM_XREF_CALL) {
            /* Any CALL makes this a real function entry. */
            return false;
        }
        if (ref->type == DISASM_XREF_JUMP ||
            ref->type == DISASM_XREF_BRANCH) {
            branches++;
        }
    }
    /* Only branch-reached — treat as intra-function.  Labels with no
     * xrefs at all (unreachable / data-labels) keep being boundaries. */
    return branches > 0;
}

static uint32_t find_func_end(disasm_context_t *ctx, uint32_t func_addr) {
    uint32_t bin_start = ctx->base_address;
    uint32_t bin_end = bin_start + (uint32_t)ctx->data_size;
    (void)bin_start;
    uint32_t best_end = bin_end;

    /* Check all symbols: find the next sub_/loc_/irq_/data_ label after func_addr */
    if (ctx->symbols) {
        for (size_t i = 0; i < ctx->symbols->bucket_count; i++) {
            for (symbol_t *sym = ctx->symbols->buckets[i]; sym; sym = sym->next) {
                if (sym->value > func_addr && sym->value < best_end) {
                    /* sub_, irq_, data_ always terminate a function
                     * (they're independently-reached entries).  loc_
                     * labels only terminate if they're reached from
                     * outside the candidate function — a loop head or
                     * conditional target that's only branched to from
                     * within is NOT a function boundary. */
                    if (strncmp(sym->name, "sub_", 4) == 0 ||
                        strncmp(sym->name, "irq_", 4) == 0 ||
                        strncmp(sym->name, "data_", 5) == 0) {
                        best_end = sym->value;
                    } else if (strncmp(sym->name, "loc_", 4) == 0) {
                        if (!loc_label_is_intra_function(ctx, func_addr,
                                                          sym->value)) {
                            best_end = sym->value;
                        }
                    }
                }
            }
        }
    }

    return best_end;
}

/**
 * Build access profile for a function by scanning all xrefs
 * originating from within the function's address range.
 */
static void build_func_profile(disasm_context_t *ctx,
                                uint32_t func_addr,
                                func_profile_t *prof) {
    memset(prof, 0, sizeof(*prof));
    prof->func_addr = func_addr;
    prof->func_end = find_func_end(ctx, func_addr);

    if (!ctx->disasm_xref_ctx) return;

    uint32_t bin_start = ctx->base_address;

    /* Scan ALL xrefs, collect those originating from within this function */
    for (size_t i = 0; i < ctx->disasm_xref_ctx->ref_count; i++) {
        disasm_xref_entry_t *ref = &ctx->disasm_xref_ctx->refs[i];

        /* Refs FROM this function */
        if (ref->from_addr >= func_addr && ref->from_addr < prof->func_end) {
            uint32_t target = ref->to_addr;

            switch (ref->type) {
                case DISASM_XREF_CALL: {
                    prof->call_count++;

                    /* Classify ROM call */
                    uint32_t rc = classify_rom_call(target);
                    if (rc) prof->rom_calls |= rc;

                    /* Track callees */
                    if (prof->callee_count < 32) {
                        bool dup = false;
                        for (size_t c = 0; c < prof->callee_count; c++) {
                            if (prof->callees[c] == target) { dup = true; break; }
                        }
                        if (!dup) prof->callees[prof->callee_count++] = target;
                    }

                    /* Recursive? */
                    if (target == func_addr) prof->calls_self = true;
                    break;
                }

                case DISASM_XREF_JUMP:
                    /* JMP outside function = tail call */
                    if (target < func_addr || target >= prof->func_end) {
                        prof->ends_with_jmp = true;
                        prof->tail_call_target = target;
                    }
                    break;

                case DISASM_XREF_BRANCH:
                    /* Backward branch = loop */
                    if (target < ref->from_addr) prof->has_loop = true;
                    break;

                case DISASM_XREF_DATA_READ:
                case DISASM_XREF_DATA_WRITE: {
                    bool is_write = (ref->type == DISASM_XREF_DATA_WRITE);

                    /* Classify hardware access */
                    uint32_t hw = classify_hw_addr(target);
                    if (hw) {
                        if (is_write) prof->hw_writes |= hw;
                        else prof->hw_reads |= hw;
                    }

                    /* Memory region classification */
                    uint16_t t16 = (uint16_t)(target & 0xFFFF);
                    if (is_write) {
                        if (t16 >= 0x2000 && t16 < 0x6000)
                            prof->accesses_hgr = true;
                        if ((t16 >= 0x0400 && t16 < 0x0800) ||
                            (t16 >= 0x0800 && t16 < 0x0C00))
                            prof->accesses_text_screen = true;
                    }
                    break;
                }

                default:
                    break;
            }
        }

        /* Refs TO this function (for caller count) */
        if (ref->to_addr == func_addr &&
            (ref->type == DISASM_XREF_CALL ||
             ref->type == DISASM_XREF_JUMP)) {
            prof->caller_count++;
        }
    }

    /* Count instructions in function range */
    if (ctx->is_code) {
        uint32_t off = func_addr - bin_start;
        uint32_t end_off = prof->func_end - bin_start;
        if (end_off > ctx->data_size) end_off = (uint32_t)ctx->data_size;
        while (off < end_off) {
            if (ctx->is_code[off / 8] & (1 << (off % 8))) {
                prof->instruction_count++;
                int ilen = lib65816_get_instruction_size(
                    ctx->data[off], ctx->cpu_state.m_flag, ctx->cpu_state.x_flag, false);
                if (ilen <= 0) ilen = 1;
                off += (uint32_t)ilen;
            } else {
                off++;
            }
        }
    }

    prof->is_leaf = (prof->call_count == 0);
    prof->is_entry_point = (prof->caller_count == 0);
}

/*===========================================================================
 * Naming Rules — CPU Vector Table (TUNE-004)
 *
 * On 65816 a routine whose address appears only in the CPU vector
 * table is by construction an interrupt/fault handler.  The emulation
 * vectors ($FFFA/$FFFC/$FFFE) and native vectors ($FFE4..$FFEE) sit
 * at fixed ROM-tail addresses, so we can detect them directly from
 * the raw bytes when a binary's address range covers the vector zone.
 *
 * This fires high-confidence (85%) so it outranks generic structural
 * guesses; a handler named ``IRQ_Handler`` is far more useful than
 * ``sub_FFnn`` even if the handler body is just an SEI/BRA stub.
 *===========================================================================*/

typedef struct {
    uint16_t vec_addr;          /* Address of the 2-byte vector entry */
    const char *emul_name;      /* Name to use if this is an emulation vector */
    const char *native_name;    /* Name to use if this is a native vector */
} cpu_vector_t;

static const cpu_vector_t cpu_vectors[] = {
    /* Native-mode vectors ($FFE4-$FFEE) */
    {0xFFE4, NULL,              "COP_Handler"},
    {0xFFE6, NULL,              "BRK_Handler"},
    {0xFFE8, NULL,              "ABORT_Handler"},
    {0xFFEA, NULL,              "NMI_Handler"},
    {0xFFEE, NULL,              "IRQ_Handler"},
    /* Emulation-mode vectors ($FFFA-$FFFE) */
    {0xFFFA, "NMI_Handler",     NULL},
    {0xFFFC, "Reset_Handler",   NULL},
    {0xFFFE, "IRQ_Handler",     NULL},
};

static int name_from_vector_table(disasm_context_t *ctx,
                                   const func_profile_t *prof,
                                   name_candidate_t *candidates, int max_cand) {
    if (max_cand <= 0) return 0;
    if (!ctx || !ctx->data) return 0;

    uint32_t bin_start = ctx->base_address;
    uint32_t bin_end = bin_start + (uint32_t)ctx->data_size;

    int n = 0;
    uint16_t target_low = (uint16_t)(prof->func_addr & 0xFFFF);

    for (size_t i = 0; i < sizeof(cpu_vectors)/sizeof(cpu_vectors[0]); i++) {
        uint32_t vec_addr = cpu_vectors[i].vec_addr;
        /* Vector entry must be inside this binary's byte range */
        if (vec_addr < bin_start || vec_addr + 1 >= bin_end) continue;

        uint32_t vec_off = vec_addr - bin_start;
        uint16_t stored = (uint16_t)ctx->data[vec_off] |
                          ((uint16_t)ctx->data[vec_off + 1] << 8);
        if (stored != target_low) continue;

        /* Prefer native-vector names when the module has run in native
         * mode (m_flag or x_flag tracked as 16-bit somewhere), otherwise
         * fall back to emulation-vector names.  A plain 6502 binary has
         * neither native name set so the emulation-vector branch wins. */
        const char *picked = cpu_vectors[i].emul_name;
        if (!picked) picked = cpu_vectors[i].native_name;
        if (!picked) continue;

        candidates[n].confidence = 85;
        snprintf(candidates[n].name, sizeof(candidates[n].name),
                 "%s", picked);
        candidates[n].reason = "reached only via CPU vector table";
        if (++n >= max_cand) break;
    }

    return n;
}

/*===========================================================================
 * Naming Rules — Hardware Access Patterns
 *===========================================================================*/

static int name_from_hw_access(const func_profile_t *prof,
                                name_candidate_t *candidates, int max_cand) {
    if (max_cand <= 0) return 0;
    int n = 0;

    /* Keyboard read + strobe = get_key (the full input cycle) */
    if ((prof->hw_reads & HW_KEYBOARD) && (prof->hw_writes & HW_KBDSTROBE ||
         prof->hw_reads & HW_KBDSTROBE)) {
        if (prof->has_loop) {
            candidates[n].confidence = 80;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "wait_key");
            candidates[n].reason = "keyboard read+strobe with loop";
        } else {
            candidates[n].confidence = 70;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "read_key");
            candidates[n].reason = "keyboard read+strobe";
        }
        if (++n >= max_cand) return n;
    }
    /* Keyboard read only (no strobe) = check_key / poll */
    else if (prof->hw_reads & HW_KEYBOARD) {
        candidates[n].confidence = 50;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "check_key");
        candidates[n].reason = "keyboard read (no strobe)";
        if (++n >= max_cand) return n;
    }

    /* Speaker toggle */
    if (prof->hw_reads & HW_SPEAKER || prof->hw_writes & HW_SPEAKER) {
        if (prof->has_loop) {
            candidates[n].confidence = 70;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "make_sound");
            candidates[n].reason = "speaker toggle with loop";
        } else {
            candidates[n].confidence = 60;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "click_speaker");
            candidates[n].reason = "speaker toggle";
        }
        if (++n >= max_cand) return n;
    }

    /* Button read */
    if (prof->hw_reads & HW_BUTTON) {
        candidates[n].confidence = 60;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "read_button");
        candidates[n].reason = "button I/O read";
        if (++n >= max_cand) return n;
    }

    /* Paddle read */
    if (prof->hw_reads & HW_PADDLE) {
        candidates[n].confidence = 65;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "read_paddle");
        candidates[n].reason = "paddle I/O read";
        if (++n >= max_cand) return n;
    }

    /* Video mode switching */
    if (prof->hw_writes & HW_VIDEO_MODE || prof->hw_reads & HW_VIDEO_MODE) {
        /* Check if this function also does other significant work */
        if (prof->call_count == 0 && prof->instruction_count < 20) {
            candidates[n].confidence = 55;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "set_video_mode");
            candidates[n].reason = "video mode switch";
            if (++n >= max_cand) return n;
        }
    }

    return n;
}

/*===========================================================================
 * Naming Rules — ROM Call Patterns
 *===========================================================================*/

static int name_from_rom_calls(const func_profile_t *prof,
                                name_candidate_t *candidates, int max_cand) {
    if (max_cand <= 0) return 0;
    int n = 0;

    /* Dominant pattern: function that primarily does text output */
    if (prof->rom_calls & ROM_COUT) {
        if (prof->rom_calls & ROM_HOME) {
            candidates[n].confidence = 65;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "clear_and_print");
            candidates[n].reason = "calls HOME + COUT";
            if (++n >= max_cand) return n;
        }
        else if (prof->rom_calls & ROM_VTAB) {
            candidates[n].confidence = 60;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "print_at");
            candidates[n].reason = "calls VTAB + COUT";
            if (++n >= max_cand) return n;
        }
        else if (prof->has_loop) {
            candidates[n].confidence = 60;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "print_string");
            candidates[n].reason = "calls COUT in loop";
            if (++n >= max_cand) return n;
        }
        else {
            candidates[n].confidence = 45;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "print_char");
            candidates[n].reason = "calls COUT";
            if (++n >= max_cand) return n;
        }
    }

    /* Screen clearing */
    if ((prof->rom_calls & ROM_HOME) && !(prof->rom_calls & ROM_COUT)) {
        candidates[n].confidence = 55;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "clear_screen");
        candidates[n].reason = "calls HOME";
        if (++n >= max_cand) return n;
    }

    /* Keyboard input via ROM */
    if (prof->rom_calls & ROM_RDKEY) {
        if (prof->rom_calls & ROM_COUT) {
            candidates[n].confidence = 55;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "input_char");
            candidates[n].reason = "calls RDKEY + COUT";
        } else {
            candidates[n].confidence = 60;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "get_key");
            candidates[n].reason = "calls RDKEY";
        }
        if (++n >= max_cand) return n;
    }

    /* Line input */
    if (prof->rom_calls & ROM_GETLN) {
        candidates[n].confidence = 65;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "get_input_line");
        candidates[n].reason = "calls GETLN";
        if (++n >= max_cand) return n;
    }

    /* Graphics setup */
    if (prof->rom_calls & ROM_SETGR) {
        candidates[n].confidence = 55;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "init_graphics");
        candidates[n].reason = "calls SETGR";
        if (++n >= max_cand) return n;
    }

    /* Text mode setup */
    if ((prof->rom_calls & ROM_SETTXT) && !(prof->rom_calls & ROM_COUT)) {
        candidates[n].confidence = 50;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "init_text");
        candidates[n].reason = "calls SETTXT/INIT";
        if (++n >= max_cand) return n;
    }

    /* Delay function */
    if ((prof->rom_calls & ROM_WAIT) && prof->is_leaf) {
        candidates[n].confidence = 55;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "delay");
        candidates[n].reason = "calls WAIT (leaf)";
        if (++n >= max_cand) return n;
    }

    /* Lo-res plotting */
    if (prof->rom_calls & ROM_PLOT) {
        if (prof->rom_calls & ROM_HLINE || prof->rom_calls & ROM_VLINE) {
            candidates[n].confidence = 60;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "draw_shape");
            candidates[n].reason = "calls PLOT + HLINE/VLINE";
        } else {
            candidates[n].confidence = 55;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "plot_point");
            candidates[n].reason = "calls PLOT";
        }
        if (++n >= max_cand) return n;
    }

    /* Hi-res pixel plotting — HPOSN positions the HGR cursor, then
     * the function reads/writes pixels directly. This is a plot_pixel
     * routine, NOT a multiply despite ASL/ADC patterns for coord math.
     * BUT: if function has many callees, HPOSN is just incidental (e.g.,
     * a game logic function that calls HPOSN among many other routines). */
    if (prof->rom_calls & ROM_HGR_POSN) {
        /* Demote confidence when HPOSN is just one of many calls */
        int hgr_conf_adj = (prof->callee_count > 3) ? -20 : 0;

        if (prof->rom_calls & ROM_HGR_LINE) {
            candidates[n].confidence = 65 + hgr_conf_adj;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "draw_hgr_line");
            candidates[n].reason = "calls HPOSN + HGLIN";
        } else if (prof->rom_calls & ROM_HGR_PLOT) {
            candidates[n].confidence = 65 + hgr_conf_adj;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "draw_hgr_point");
            candidates[n].reason = "calls HPOSN + HPLOT0";
        } else if (prof->callee_count <= 1 && prof->has_loop) {
            candidates[n].confidence = 60;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "plot_pixel");
            candidates[n].reason = "calls HPOSN in loop (focused)";
        } else if (prof->callee_count <= 1) {
            candidates[n].confidence = 55;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "plot_pixel");
            candidates[n].reason = "calls HPOSN (focused)";
        } else {
            /* Many callees — HPOSN is incidental, don't name after it */
            candidates[n].confidence = 25;  /* Below MIN_CONFIDENCE */
            snprintf(candidates[n].name, sizeof(candidates[n].name), "plot_pixel");
            candidates[n].reason = "calls HPOSN (incidental)";
        }
        if (++n >= max_cand) return n;
    }

    /* Hi-res shape table drawing */
    if ((prof->rom_calls & ROM_HGR_DRAW) &&
        !(prof->rom_calls & ROM_HGR_POSN)) {
        candidates[n].confidence = 60;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "draw_shape");
        candidates[n].reason = "calls DRAW1";
        if (++n >= max_cand) return n;
    }

    /* Hi-res color setting */
    if ((prof->rom_calls & ROM_HGR_COLOR) &&
        !(prof->rom_calls & ROM_HGR_POSN) &&
        !(prof->rom_calls & ROM_HGR_DRAW)) {
        candidates[n].confidence = 45;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "set_hgr_color");
        candidates[n].reason = "calls SETHCOL";
        if (++n >= max_cand) return n;
    }

    /* Text output via IOUTS (character output hook) */
    if (prof->rom_calls & ROM_IOUTS) {
        if (prof->has_loop) {
            candidates[n].confidence = 55;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "write_text_screen");
            candidates[n].reason = "calls IOUTS in loop";
        } else {
            candidates[n].confidence = 45;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "output_char");
            candidates[n].reason = "calls IOUTS";
        }
        if (++n >= max_cand) return n;
    }

    /* Base address calculation = graphics routine */
    if (prof->rom_calls & ROM_GBASCALC) {
        candidates[n].confidence = 45;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "calc_screen_addr");
        candidates[n].reason = "calls GBASCALC";
        if (++n >= max_cand) return n;
    }

    /* Hex output */
    if (prof->rom_calls & ROM_PRBYTE) {
        candidates[n].confidence = 50;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "print_hex");
        candidates[n].reason = "calls PRBYTE/PRHEX";
        if (++n >= max_cand) return n;
    }

    /* Bell */
    if (prof->rom_calls & ROM_BELL && prof->is_leaf) {
        candidates[n].confidence = 50;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "beep");
        candidates[n].reason = "calls BELL (leaf)";
        if (++n >= max_cand) return n;
    }

    /* ProDOS MLI */
    if (prof->rom_calls & ROM_PRODOS_MLI) {
        if (prof->call_count == 1 && prof->instruction_count < 15) {
            candidates[n].confidence = 50;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "prodos_call");
            candidates[n].reason = "calls MLI (simple wrapper)";
        } else {
            candidates[n].confidence = 40;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "file_operation");
            candidates[n].reason = "calls MLI";
        }
        if (++n >= max_cand) return n;
    }

    /* VTAB/cursor positioning (without text output) */
    if ((prof->rom_calls & ROM_VTAB) && !(prof->rom_calls & ROM_COUT)) {
        candidates[n].confidence = 45;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "set_cursor_pos");
        candidates[n].reason = "calls VTAB (cursor positioning)";
        if (++n >= max_cand) return n;
    }

    /* CROUT/newline (without text output) */
    if ((prof->rom_calls & ROM_CROUT) && !(prof->rom_calls & ROM_COUT)) {
        candidates[n].confidence = 40;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "newline");
        candidates[n].reason = "calls CROUT (newline)";
        if (++n >= max_cand) return n;
    }

    /* SCROLL */
    if (prof->rom_calls & ROM_SCROLL) {
        candidates[n].confidence = 45;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "scroll_screen");
        candidates[n].reason = "calls SCROLL";
        if (++n >= max_cand) return n;
    }

    /* BASCALC - text screen base address calculation */
    if (prof->rom_calls & ROM_BASCALC) {
        candidates[n].confidence = 40;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "calc_text_addr");
        candidates[n].reason = "calls BASCALC";
        if (++n >= max_cand) return n;
    }

    return n;
}

/*===========================================================================
 * Naming Rules — Tail-Call Trampoline Detection
 *
 * Detects tiny functions that JSR to an inline-param reader then JMP to a
 * known ROM routine.  Common in Apple II programs using Applesoft FP math:
 *   JSR utility   ; read inline 2-byte address from caller's stack
 *   JMP MOVFM     ; load float from that address
 * Names based on what the ROM routine does, not on structure.
 *===========================================================================*/

typedef struct {
    uint16_t rom_addr;
    const char *trampoline_name;
} tail_call_name_t;

static const tail_call_name_t tail_call_names[] = {
    /* Applesoft floating-point math */
    {0xE7A7, "fp_sub"},         /* FSUB  - float subtract */
    {0xE7BE, "fp_add"},         /* FADD  - float add */
    {0xE97F, "fp_multiply"},    /* FMULT - float multiply */
    {0xEA69, "fp_divide"},      /* FDIV  - float divide */
    {0xEAF9, "fp_load"},        /* MOVFM - load float from memory */
    {0xEB2B, "fp_store"},       /* MOVMF - store float to memory */
    {0xEB93, "fp_float"},       /* FLOAT1 - byte to float */
    {0xEBB2, "fp_compare"},     /* FCMP  - float compare */
    {0xEBF2, "fp_int"},         /* QINT  - float to integer */
    {0xEED0, "fp_negate"},      /* NEGOP - negate float */
    {0xEFAE, "fp_random"},      /* RND   - random number */

    /* HGR graphics */
    {0xF411, "hgr_position"},   /* HPOSN  - position cursor */
    {0xF457, "hgr_plot"},       /* HPLOT0 - plot point */
    {0xF53A, "hgr_line"},       /* HGLIN  - draw line */
    {0xF601, "draw_shape"},     /* DRAW1  - draw shape table */
    {0xF6EC, "set_hgr_color"},  /* SETHCOL - set HGR color */

    /* Text/screen routines */
    {0xFC22, "set_cursor_row"}, /* VTAB   - set vertical tab */
    {0xFC24, "set_cursor_row"}, /* VTAB+2 */
    {0xFC58, "clear_screen"},   /* HOME   - clear and home */
    {0xFCA8, "delay"},          /* WAIT   - delay loop */
    {0xFD0C, "read_key"},       /* RDKEY  - read keyboard */
    {0xFDAD, "print_char"},     /* COUT   - output character */
    {0xFDED, "print_char"},     /* COUT1  */
    {0xFD8E, "print_newline"},  /* CROUT  */

    {0, NULL}
};

static int name_from_tail_call(disasm_context_t *ctx,
                                const func_profile_t *prof,
                                name_candidate_t *candidates, int max_cand) {
    if (max_cand <= 0) return 0;
    int n = 0;

    /* Only applies to tiny functions that end with JMP */
    if (!prof->ends_with_jmp || prof->instruction_count > 8)
        return 0;

    /* Scan function bytes to find the LAST JMP ($4C) in actual code.
     * We can't trust prof->tail_call_target because the function range
     * may include trailing data bytes that decode as false JMP instructions.
     * Instead, walk real instructions using the is_code bitmap. */
    uint32_t jmp_target = 0;
    uint32_t bin_start = ctx->base_address;
    uint32_t off = prof->func_addr - bin_start;
    uint32_t end_off = prof->func_end - bin_start;
    if (end_off > ctx->data_size) end_off = (uint32_t)ctx->data_size;

    /* Walk only is_code-marked bytes to avoid false decoding of data */
    size_t real_instrs = 0;
    while (off < end_off && off + 2 < ctx->data_size) {
        if (!(ctx->is_code && (ctx->is_code[off / 8] & (1 << (off % 8))))) {
            off++;
            continue;
        }
        uint8_t opcode = ctx->data[off];
        int ilen = lib65816_get_instruction_size(
            opcode, ctx->cpu_state.m_flag, ctx->cpu_state.x_flag, false);
        if (ilen <= 0) ilen = 1;

        if (opcode == 0x4C && off + 2 < ctx->data_size) {
            /* JMP absolute — extract 16-bit target from bytes */
            jmp_target = ctx->data[off + 1] | (ctx->data[off + 2] << 8);
        }
        real_instrs++;
        /* Stop after a few instructions to avoid going past real function end */
        if (real_instrs > prof->instruction_count + 2) break;
        off += (uint32_t)ilen;
    }

    if (jmp_target == 0) return 0;

    uint16_t target = (uint16_t)jmp_target;

    /* Check ROM name table first */
    for (const tail_call_name_t *tc = tail_call_names; tc->trampoline_name; tc++) {
        if (tc->rom_addr == target) {
            candidates[n].confidence = 75;
            snprintf(candidates[n].name, sizeof(candidates[n].name),
                     "%s", tc->trampoline_name);
            candidates[n].reason = "trampoline to ROM routine";
            if (++n >= max_cand) return n;
            return n;
        }
    }

    /* Fallback: if JMP target is in ROM range and has a known name,
     * use a generic "do_<romname>" pattern */
    const char *rom_name = prodos8_rom_name(target);
    if (rom_name && prof->instruction_count <= 5) {
        /* EXT-07: room for "do_" in the 48-byte candidate name. */
        char lower_name[48 - 3];
        size_t j = 0;
        for (size_t i = 0; rom_name[i] && j < sizeof(lower_name) - 1; i++) {
            lower_name[j++] = (char)tolower((unsigned char)rom_name[i]);
        }
        lower_name[j] = '\0';
        candidates[n].confidence = 70;
        snprintf(candidates[n].name, sizeof(candidates[n].name),
                 "do_%s", lower_name);
        candidates[n].reason = "trampoline to named ROM routine";
        if (++n >= max_cand) return n;
    }

    return n;
}

/*===========================================================================
 * Naming Rules — Memory Access Patterns
 *===========================================================================*/

static int name_from_memory_access(const func_profile_t *prof,
                                    name_candidate_t *candidates, int max_cand) {
    if (max_cand <= 0) return 0;
    int n = 0;

    /* HGR memory writer = drawing function */
    if (prof->accesses_hgr) {
        if (prof->has_loop) {
            candidates[n].confidence = 55;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "draw_hgr");
            candidates[n].reason = "writes HGR memory in loop";
        } else {
            candidates[n].confidence = 40;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "plot_hgr");
            candidates[n].reason = "writes HGR memory";
        }
        if (++n >= max_cand) return n;
    }

    /* Text screen writer */
    if (prof->accesses_text_screen && !(prof->rom_calls & ROM_COUT)) {
        candidates[n].confidence = 45;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "write_text_screen");
        candidates[n].reason = "writes text screen memory";
        if (++n >= max_cand) return n;
    }

    return n;
}

/*===========================================================================
 * Naming Rules — Opcode Pattern Analysis
 *===========================================================================*/

static int name_from_opcode_patterns(disasm_context_t *ctx,
                                      const func_profile_t *prof,
                                      name_candidate_t *candidates, int max_cand) {
    if (max_cand <= 0) return 0;
    int n = 0;
    if (!ctx->is_code || !ctx->data) return 0;

    uint32_t off_start = prof->func_addr - ctx->base_address;
    uint32_t off_end = prof->func_end - ctx->base_address;
    if (off_end > ctx->data_size) off_end = (uint32_t)ctx->data_size;

    /* Count opcode categories */
    int cmp_count = 0, branch_count = 0;
    int arith_count = 0, shift_count = 0;
    int load_count = 0, store_count = 0;
    int inc_count = 0, dec_count = 0;
    int and_count = 0, ora_count = 0, eor_count = 0;
    int indirect_load = 0, indirect_store = 0;
    bool has_indirect_jmp = false;
    bool has_jsr = false;
    int total_instrs = 0;
    bool is_trampoline = false; /* Single JMP abs as the whole function */

    uint32_t off = off_start;
    while (off < off_end) {
        if (!(ctx->is_code[off / 8] & (1 << (off % 8)))) { off++; continue; }
        uint8_t opcode = ctx->data[off];
        total_instrs++;

        switch (opcode) {
            /* CMP / CPX / CPY */
            case 0xC9: case 0xC5: case 0xCD: case 0xD5: case 0xDD: case 0xD9:
            case 0xE0: case 0xE4: case 0xEC:
            case 0xC0: case 0xC4: case 0xCC:
                cmp_count++; break;
            /* ADC / SBC */
            case 0x69: case 0x65: case 0x6D: case 0x75: case 0x7D: case 0x79:
            case 0xE9: case 0xE5: case 0xED: case 0xF5: case 0xFD: case 0xF9:
                arith_count++; break;
            /* ASL / LSR / ROL / ROR */
            case 0x0A: case 0x06: case 0x0E: case 0x16: case 0x1E:
            case 0x4A: case 0x46: case 0x4E: case 0x56: case 0x5E:
            case 0x2A: case 0x26: case 0x2E: case 0x36: case 0x3E:
            case 0x6A: case 0x66: case 0x6E: case 0x76: case 0x7E:
                shift_count++; break;
            /* LDA / LDX / LDY */
            case 0xA9: case 0xA5: case 0xAD: case 0xB5: case 0xBD: case 0xB9:
            case 0xA2: case 0xA6: case 0xAE: case 0xB6: case 0xBE:
            case 0xA0: case 0xA4: case 0xAC: case 0xB4: case 0xBC:
                load_count++; break;
            /* LDA (dp),Y / LDA (dp,X) — indirect */
            case 0xB1: case 0xA1:
                indirect_load++; load_count++; break;
            /* STA / STX / STY */
            case 0x85: case 0x8D: case 0x95: case 0x9D: case 0x99:
            case 0x86: case 0x8E: case 0x96:
            case 0x84: case 0x8C: case 0x94:
                store_count++; break;
            /* STA (dp),Y / STA (dp,X) — indirect */
            case 0x91: case 0x81:
                indirect_store++; store_count++; break;
            /* INC / INX / INY */
            case 0xE6: case 0xEE: case 0xF6: case 0xFE: case 0xE8: case 0xC8:
                inc_count++; break;
            /* DEC / DEX / DEY */
            case 0xC6: case 0xCE: case 0xD6: case 0xDE: case 0xCA: case 0x88:
                dec_count++; break;
            /* AND */
            case 0x29: case 0x25: case 0x2D: case 0x35: case 0x3D: case 0x39:
                and_count++; break;
            /* ORA */
            case 0x09: case 0x05: case 0x0D: case 0x15: case 0x1D: case 0x19:
                ora_count++; break;
            /* EOR */
            case 0x49: case 0x45: case 0x4D: case 0x55: case 0x5D: case 0x59:
                eor_count++; break;
            /* JMP ($xxxx) */
            case 0x6C:
                has_indirect_jmp = true; break;
            /* JMP abs */
            case 0x4C:
                is_trampoline = true; /* Will confirm total_instrs==1 after loop */
                break;
            /* JSR */
            case 0x20:
                has_jsr = true; break;
        }

        /* Branch opcodes */
        if (opcode == 0x10 || opcode == 0x30 || opcode == 0x50 || opcode == 0x70 ||
            opcode == 0x90 || opcode == 0xB0 || opcode == 0xD0 || opcode == 0xF0) {
            branch_count++;
        }

        int ilen = lib65816_get_instruction_size(
            opcode, ctx->cpu_state.m_flag, ctx->cpu_state.x_flag, false);
        if (ilen <= 0) ilen = 1;
        off += (uint32_t)ilen;
    }

    if (total_instrs == 0) return 0;

    /* RTS stub: function whose only instruction is RTS (noop placeholder) */
    if (total_instrs == 1 && off_start < ctx->data_size &&
        ctx->data[off_start] == 0x60) {
        candidates[n].confidence = 40;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "noop_stub");
        candidates[n].reason = "single RTS instruction";
        if (++n >= max_cand) return n;
    }

    /* Mask-and-return: short function with AND #$7F = strip Apple II high bit */
    if (and_count >= 1 && total_instrs <= 6 && !has_jsr) {
        /* Scan for AND #$7F (opcode 0x29, operand 0x7F) */
        uint32_t scan = off_start;
        bool has_mask_7f = false;
        while (scan < off_end) {
            if (!(ctx->is_code[scan / 8] & (1 << (scan % 8)))) { scan++; continue; }
            if (ctx->data[scan] == 0x29 && scan + 1 < off_end &&
                ctx->data[scan + 1] == 0x7F) {
                has_mask_7f = true;
                break;
            }
            int slen = lib65816_get_instruction_size(
                ctx->data[scan], ctx->cpu_state.m_flag, ctx->cpu_state.x_flag, false);
            if (slen <= 0) slen = 1;
            scan += (uint32_t)slen;
        }
        if (has_mask_7f) {
            candidates[n].confidence = 45;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "strip_high_bit");
            candidates[n].reason = "AND #$7F mask (strip Apple II high bit)";
            if (++n >= max_cand) return n;
        }
    }

    /* Trampoline: function whose only instruction is JMP abs */
    if (is_trampoline) is_trampoline = (total_instrs == 1);
    if (is_trampoline) {
        uint32_t target_off = off_start + 1;
        if (target_off + 1 < ctx->data_size) {
            uint16_t target = ctx->data[target_off] | (ctx->data[target_off + 1] << 8);
            const char *target_name = symtab_name_for_value(ctx->symbols, target);
            if (target_name && strncmp(target_name, "sub_", 4) != 0 &&
                strncmp(target_name, "loc_", 4) != 0) {
                /* Target has a meaningful name — name as trampoline */
                candidates[n].confidence = 55;
                snprintf(candidates[n].name, sizeof(candidates[n].name),
                         "jmp_%s", target_name);
                candidates[n].reason = "trampoline (JMP to named target)";
                if (++n >= max_cand) return n;
            } else {
                /* Target has auto-name — still useful as trampoline */
                candidates[n].confidence = 35;
                snprintf(candidates[n].name, sizeof(candidates[n].name), "trampoline");
                candidates[n].reason = "single JMP instruction";
                if (++n >= max_cand) return n;
            }
        }
    }

    /* JMP indirect = jump table dispatch */
    if (has_indirect_jmp) {
        candidates[n].confidence = 65;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "jump_dispatch");
        candidates[n].reason = "indirect JMP (dispatch table)";
        if (++n >= max_cand) return n;
    }

    /* CMP-heavy + branch-heavy = comparison/branching function */
    if (cmp_count >= 3 && branch_count >= 3 &&
        cmp_count + branch_count > total_instrs / 2) {
        candidates[n].confidence = 45;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "check_value");
        candidates[n].reason = "CMP+branch dominated";
        if (++n >= max_cand) return n;
    }

    /* Shift-heavy = multiply/divide pattern */
    if (shift_count >= 2 && shift_count > arith_count) {
        if (arith_count > 0) {
            candidates[n].confidence = 45;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "multiply");
            candidates[n].reason = "shift+add pattern";
        } else {
            candidates[n].confidence = 40;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "shift_bits");
            candidates[n].reason = "shift-dominated";
        }
        if (++n >= max_cand) return n;
    }

    /* Arithmetic-heavy = calculation */
    if (arith_count >= 3 && arith_count > total_instrs / 3) {
        candidates[n].confidence = 40;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "calculate");
        candidates[n].reason = "arithmetic-dominated";
        if (++n >= max_cand) return n;
    }

    /* EOR-heavy = toggle/encrypt pattern */
    if (eor_count >= 2) {
        candidates[n].confidence = 40;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "xor_transform");
        candidates[n].reason = "EOR-dominated";
        if (++n >= max_cand) return n;
    }

    /* Load-store with no computation = data move/copy */
    if (load_count >= 2 && store_count >= 2 &&
        arith_count == 0 && shift_count == 0 && cmp_count == 0 && !has_jsr) {
        if (prof->has_loop) {
            if (indirect_load > 0 || indirect_store > 0) {
                candidates[n].confidence = 50;
                snprintf(candidates[n].name, sizeof(candidates[n].name), "copy_block");
                candidates[n].reason = "indirect load-store loop";
            } else {
                candidates[n].confidence = 45;
                snprintf(candidates[n].name, sizeof(candidates[n].name), "fill_memory");
                candidates[n].reason = "load-store loop";
            }
        } else {
            candidates[n].confidence = 35;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "move_data");
            candidates[n].reason = "load-store sequence";
        }
        if (++n >= max_cand) return n;
    }

    /* Indirect load/store heavy = pointer-based access */
    if (indirect_load + indirect_store >= 3 && prof->has_loop) {
        if (indirect_store > indirect_load) {
            candidates[n].confidence = 45;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "write_indirect");
            candidates[n].reason = "indirect store loop";
        } else if (indirect_load > indirect_store) {
            candidates[n].confidence = 45;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "read_indirect");
            candidates[n].reason = "indirect load loop";
        } else {
            candidates[n].confidence = 45;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "process_array");
            candidates[n].reason = "indirect load+store loop";
        }
        if (++n >= max_cand) return n;
    }

    /* AND/ORA heavy = bitmask/flag operations */
    if (and_count + ora_count >= 2 && and_count + ora_count > arith_count) {
        candidates[n].confidence = 35;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "update_flags");
        candidates[n].reason = "AND/ORA bitmask";
        if (++n >= max_cand) return n;
    }

    /* Inc/Dec dominated small leaf = counter updater */
    if (inc_count + dec_count >= 2 && total_instrs <= 8 && prof->is_leaf) {
        if (inc_count > dec_count) {
            candidates[n].confidence = 35;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "increment");
            candidates[n].reason = "INC-dominated leaf";
        } else {
            candidates[n].confidence = 35;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "decrement");
            candidates[n].reason = "DEC-dominated leaf";
        }
        if (++n >= max_cand) return n;
    }

    /* Tiny getter: 1-3 instrs, loads only, no stores, leaf */
    if (prof->is_leaf && total_instrs <= 3 && load_count >= 1 &&
        store_count == 0 && !has_jsr) {
        candidates[n].confidence = 35;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "get_value");
        candidates[n].reason = "tiny load-only leaf";
        if (++n >= max_cand) return n;
    }

    /* Tiny setter: 1-3 instrs, stores only or store + load, leaf */
    if (prof->is_leaf && total_instrs <= 3 && store_count >= 1 &&
        load_count <= 1 && !has_jsr) {
        candidates[n].confidence = 35;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "set_value");
        candidates[n].reason = "tiny store leaf";
        if (++n >= max_cand) return n;
    }

    /* Loop with decrement + branch = countdown/delay */
    if (prof->has_loop && dec_count >= 1 && arith_count == 0 &&
        prof->is_leaf && total_instrs <= 8) {
        candidates[n].confidence = 40;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "delay_loop");
        candidates[n].reason = "decrement loop (delay)";
        if (++n >= max_cand) return n;
    }

    /* Loop with compare = search/scan */
    if (prof->has_loop && cmp_count >= 1 && load_count >= 1 &&
        prof->is_leaf && store_count == 0) {
        candidates[n].confidence = 40;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "scan_table");
        candidates[n].reason = "loop with compare (search)";
        if (++n >= max_cand) return n;
    }

    /* Negate/absolute value: CMP + branch + EOR + SEC + ADC (sign handling) */
    if (cmp_count >= 1 && eor_count >= 1 && arith_count >= 1 &&
        branch_count >= 1 && prof->is_leaf && total_instrs <= 8) {
        candidates[n].confidence = 50;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "abs_value");
        candidates[n].reason = "CMP+EOR+ADC (absolute value/negate)";
        if (++n >= max_cand) return n;
    }

    /* Table lookup + arithmetic: loads from indexed address, adds, stores.
     * Common for coordinate calculation, table interpolation. */
    if (load_count >= 2 && arith_count >= 2 && prof->is_leaf &&
        total_instrs >= 5 && total_instrs <= 15 && !prof->has_loop) {
        candidates[n].confidence = 35;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "lookup_add");
        candidates[n].reason = "table lookup + arithmetic";
        if (++n >= max_cand) return n;
    }

    /* Branch + arithmetic: conditional computation */
    if (branch_count >= 2 && arith_count >= 1 && prof->is_leaf &&
        total_instrs >= 4 && total_instrs <= 10) {
        candidates[n].confidence = 30;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "adjust");
        candidates[n].reason = "conditional arithmetic";
        if (++n >= max_cand) return n;
    }

    /* Store-heavy leaf = initialize/setup */
    if (store_count >= 3 && store_count > load_count && prof->is_leaf &&
        !prof->has_loop) {
        candidates[n].confidence = 35;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "store_values");
        candidates[n].reason = "store-heavy (initialization)";
        if (++n >= max_cand) return n;
    }

    return n;
}

/*===========================================================================
 * Naming Rules — Callee-Name Propagation (Second Pass)
 *===========================================================================*/

static int name_from_callees(disasm_context_t *ctx,
                              const func_profile_t *prof,
                              name_candidate_t *candidates, int max_cand) {
    if (max_cand <= 0) return 0;
    int n = 0;
    if (prof->callee_count == 0) return 0;

    /* Categorize callees by their (possibly already-renamed) names */
    bool calls_speaker = false, calls_display = false;
    bool calls_clear = false, calls_key = false;
    bool calls_draw = false;
    int named_callees = 0;

    for (size_t i = 0; i < prof->callee_count; i++) {
        const char *cname = symtab_name_for_value(ctx->symbols, prof->callees[i]);
        if (!cname) continue;
        /* Skip auto-names — only count meaningful (renamed) callees */
        if (strncmp(cname, "sub_", 4) == 0 || strncmp(cname, "loc_", 4) == 0)
            continue;
        named_callees++;

        if (strstr(cname, "speaker") || strstr(cname, "sound") || strstr(cname, "beep"))
            calls_speaker = true;
        if (strstr(cname, "text_screen") || strstr(cname, "print") || strstr(cname, "display"))
            calls_display = true;
        if (strstr(cname, "clear"))
            calls_clear = true;
        if (strstr(cname, "key") || strstr(cname, "input"))
            calls_key = true;
        if (strstr(cname, "draw") || strstr(cname, "plot") || strstr(cname, "hgr"))
            calls_draw = true;
    }

    /* Only apply callee-based rules if we have meaningful callee info */
    if (named_callees == 0) return 0;

    /* Sound-related: calls speaker functions but not display/key */
    if (calls_speaker && !calls_display && !calls_key) {
        if (prof->has_loop) {
            candidates[n].confidence = 45;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "play_sound");
            candidates[n].reason = "calls speaker functions in loop";
        } else {
            candidates[n].confidence = 35;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "make_noise");
            candidates[n].reason = "calls speaker functions";
        }
        if (++n >= max_cand) return n;
    }

    /* Display-related: calls display/print functions */
    if (calls_display && !calls_speaker && !calls_key) {
        if (calls_clear) {
            candidates[n].confidence = 40;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "refresh_display");
            candidates[n].reason = "calls clear + display";
        } else {
            candidates[n].confidence = 35;
            snprintf(candidates[n].name, sizeof(candidates[n].name), "update_display");
            candidates[n].reason = "calls display functions";
        }
        if (++n >= max_cand) return n;
    }

    /* Drawing-related */
    if (calls_draw) {
        candidates[n].confidence = 35;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "render");
        candidates[n].reason = "calls drawing functions";
        if (++n >= max_cand) return n;
    }

    /* Mixed I/O: display + key = interactive */
    if (calls_display && calls_key) {
        candidates[n].confidence = 35;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "interact");
        candidates[n].reason = "calls display + key functions";
        if (++n >= max_cand) return n;
    }

    return n;
}

/*===========================================================================
 * Naming Rules — Structural Patterns
 *===========================================================================*/

static int name_from_structure(disasm_context_t *ctx,
                                const func_profile_t *prof,
                                name_candidate_t *candidates, int max_cand) {
    if (max_cand <= 0) return 0;
    int n = 0;

    /* Entry point (first function in binary, or the --entry address) */
    if (prof->func_addr == ctx->options.entry_point) {
        candidates[n].confidence = 90;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "start");
        candidates[n].reason = "entry point";
        if (++n >= max_cand) return n;
    }

    /* Single-caller init pattern: called exactly once, from entry point,
     * and is one of the first few callees of the entry */
    if (prof->caller_count == 1 && prof->call_count > 3 &&
        !prof->has_loop) {
        /* Check if called from entry */
        disasm_xref_entry_t refs[4];
        size_t got = disasm_xref_get_refs_to(ctx->disasm_xref_ctx,
                                              prof->func_addr, refs, 4);
        for (size_t i = 0; i < got; i++) {
            if (refs[i].type == DISASM_XREF_CALL &&
                refs[i].from_addr >= ctx->options.entry_point &&
                refs[i].from_addr < ctx->options.entry_point + 32) {
                candidates[n].confidence = 60;
                snprintf(candidates[n].name, sizeof(candidates[n].name), "init");
                candidates[n].reason = "called once from entry, no loop, many calls";
                if (++n >= max_cand) return n;
                break;
            }
        }
    }

    /* Tight wait loop: small function, has loop, reads I/O, leaf */
    if (prof->is_leaf && prof->has_loop &&
        prof->instruction_count < 10 &&
        (prof->hw_reads & (HW_KEYBOARD | HW_BUTTON | HW_PADDLE))) {
        candidates[n].confidence = 65;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "wait_input");
        candidates[n].reason = "tight I/O poll loop";
        if (++n >= max_cand) return n;
    }

    /* Dispatcher: only does JSR/JMP, no significant computation */
    if (prof->call_count >= 3 && prof->instruction_count < prof->call_count * 4 &&
        prof->is_leaf == false && !prof->has_loop) {
        candidates[n].confidence = 40;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "dispatch");
        candidates[n].reason = "mostly calls, little computation";
        if (++n >= max_cand) return n;
    }

    /* Main loop: has loop, makes many calls, no specific hardware access.
     * Don't override memory/hw-specific names (text screen writer, etc.) */
    if (prof->has_loop && prof->call_count >= 5 &&
        !prof->accesses_text_screen && !prof->accesses_hgr &&
        (prof->func_addr == ctx->options.entry_point || prof->caller_count <= 2)) {
        /* Higher confidence for very call-heavy loops (20+) */
        int conf = (prof->call_count >= 20) ? 55 :
                   (prof->call_count >= 10) ? 50 : 45;
        candidates[n].confidence = conf;
        snprintf(candidates[n].name, sizeof(candidates[n].name),
                 prof->call_count >= 20 ? "game_loop" : "main_loop");
        candidates[n].reason = "loop with many calls at/near entry";
        if (++n >= max_cand) return n;
    }

    /* Single-callee wrapper: makes exactly 1 call, few instructions */
    if (prof->callee_count == 1 && prof->instruction_count <= 4 &&
        prof->instruction_count > 0) {
        const char *callee_name = symtab_name_for_value(ctx->symbols,
                                                         prof->callees[0]);
        if (callee_name && strncmp(callee_name, "sub_", 4) != 0 &&
            strncmp(callee_name, "loc_", 4) != 0) {
            candidates[n].confidence = 40;
            snprintf(candidates[n].name, sizeof(candidates[n].name),
                     "call_%s", callee_name);
            candidates[n].reason = "single-callee wrapper";
            /* Truncate if too long */
            candidates[n].name[sizeof(candidates[n].name) - 1] = '\0';
            if (++n >= max_cand) return n;
        }
    }

    /* Heavily-called leaf utility (5+ callers, leaf) */
    if (prof->caller_count >= 5 && prof->is_leaf &&
        prof->instruction_count >= 1 && prof->instruction_count <= 20) {
        candidates[n].confidence = 30;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "utility");
        candidates[n].reason = "heavily-called leaf utility";
        if (++n >= max_cand) return n;
    }

    /* Loop + call retry pattern: small function with loop and exactly 1 call.
     * Common for "retry until success" or "poll with callback". */
    if (prof->has_loop && prof->call_count == 1 && prof->instruction_count <= 6) {
        candidates[n].confidence = 40;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "retry_loop");
        candidates[n].reason = "loop with single call (retry)";
        if (++n >= max_cand) return n;
    }

    /* Multiple callers, tiny non-leaf (wrapper/bridge) */
    if (prof->caller_count >= 3 && prof->instruction_count <= 2 &&
        !prof->is_leaf) {
        candidates[n].confidence = 30;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "bridge");
        candidates[n].reason = "tiny multi-caller wrapper";
        if (++n >= max_cand) return n;
    }

    /* Loop with many calls = game loop or update cycle */
    if (prof->has_loop && prof->call_count >= 3 && prof->call_count < 5 &&
        prof->caller_count >= 1) {
        candidates[n].confidence = 35;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "update");
        candidates[n].reason = "loop with multiple calls";
        if (++n >= max_cand) return n;
    }

    /* Function called from many places with no loop = shared routine */
    if (prof->caller_count >= 5 && !prof->has_loop && !prof->is_leaf &&
        prof->call_count <= 2) {
        candidates[n].confidence = 30;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "process");
        candidates[n].reason = "widely-called subroutine";
        if (++n >= max_cand) return n;
    }

    /* Recursive function */
    if (prof->calls_self) {
        candidates[n].confidence = 45;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "recurse");
        candidates[n].reason = "recursive function";
        if (++n >= max_cand) return n;
    }

    /* Multiple callers, leaf = shared helper */
    if (prof->caller_count >= 3 && prof->is_leaf) {
        candidates[n].confidence = 30;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "helper");
        candidates[n].reason = "multi-caller leaf helper";
        if (++n >= max_cand) return n;
    }

    /* Tiny leaf function (1-5 instructions) = helper/accessor */
    if (prof->is_leaf && prof->instruction_count <= 5 &&
        prof->instruction_count > 0 && prof->caller_count >= 2) {
        candidates[n].confidence = 30;
        snprintf(candidates[n].name, sizeof(candidates[n].name), "helper");
        candidates[n].reason = "tiny leaf function";
        if (++n >= max_cand) return n;
    }

    return n;
}

/*===========================================================================
 * Name Deduplication — Append suffix if name already used
 *===========================================================================*/

/**
 * Make `name` unique in `symbols` by appending _2, _3, ...
 *
 * Ledger DSM-11.  This used to stop at `_99` with the comment "If we somehow
 * exhaust 100 suffixes, leave the last one" -- and leaving the last one means
 * emitting a name that is already taken.  200 stubs of `JMP $FDED` produced
 * **102 definitions of `print_char_99`**, which asmiigs accepts (MULTIDEF is a
 * warning, the first definition freezes, exit 0), so the rebuilt source
 * assembled cleanly into the wrong bytes.
 *
 * The loop is now bounded only by the name buffer: the base is shortened as the
 * suffix grows so `%s_%d` always fits, and exhausting the space is reported to
 * the caller instead of being papered over.
 *
 * @return true if `name` is unique on return, false if no unique name was found
 *         (in which case `name` is left as the caller passed it).
 */
static bool deduplicate_name(symbol_table_t *symbols, char *name, size_t name_size) {
    if (!symtab_lookup(symbols, name)) return true; /* Already unique */

    /* Strip existing _N suffix to avoid double-suffixing (call_utility_2_2) */
    char base[48];
    strncpy(base, name, sizeof(base) - 1);
    base[sizeof(base) - 1] = '\0';

    /* Find trailing _N pattern and remove it */
    char *last_us = strrchr(base, '_');
    if (last_us && last_us > base) {
        bool all_digits = true;
        for (const char *p = last_us + 1; *p; p++) {
            if (!isdigit((unsigned char)*p)) { all_digits = false; break; }
        }
        if (all_digits && last_us[1] != '\0') {
            *last_us = '\0'; /* Trim _N suffix */
        }
    }

    /* Keep the base short enough that <base>_<suffix> always fits: without
     * this, a long base would make every candidate truncate to the SAME
     * string and the loop would spin forever without finding a free name. */
    size_t room = name_size > 12 ? name_size - 12 : 1;
    if (strlen(base) >= room) base[room - 1] = '\0';

    for (unsigned suffix = 2; suffix < 1000000u; suffix++) {
        int n = snprintf(name, name_size, "%s_%u", base, suffix);
        if (n < 0 || (size_t)n >= name_size) break;   /* cannot fit -- give up */
        if (!symtab_lookup(symbols, name)) return true;
    }
    /* Restore the caller's base name: an OCCUPIED name is worse than an
     * un-renamed one, because the emitted source then defines a label twice. */
    strncpy(name, base, name_size - 1);
    name[name_size - 1] = '\0';
    return false;
}

/*===========================================================================
 * Symbol Renaming — Replace auto-label with inferred name
 *===========================================================================*/

/**
 * Rename a symbol in the hash table.
 * This properly removes from old bucket and re-inserts in new bucket.
 * Uses hash_djb2() from lib65816 to match the symtab's internal hashing.
 */
bool symtab_rename(symbol_table_t *table, const char *old_name,
                           const char *new_name) {
    if (!table || !old_name || !new_name) return false;
    if (strcmp(old_name, new_name) == 0) return true; /* No-op */

    /* Ledger DSM-11.  Refuse a rename ONTO a name that is already taken.  This
     * used to re-insert into the new bucket regardless, so a dedup miss became
     * two symbols with the same name -- which asmiigs reports as MULTIDEF, a
     * warning, and then silently freezes at the first definition.  Refusing here
     * makes the caller keep the unique auto-label instead, so the emitted source
     * can never define one label twice. */
    /* DSM-140: in a case-insensitive table a rename that changes only the
     * case finds the symbol itself, which is not a taken name. */
    symbol_t *taken = symtab_lookup(table, new_name);
    if (taken && strcmp(taken->name, old_name) != 0) return false;

    /* Compute hash using the same function as the symbol table */
    uint32_t old_h = (table->case_sensitive ? hash_djb2(old_name)
                                             : hash_djb2_nocase(old_name))
                     % table->bucket_count;

    /* Find and remove from old bucket */
    symbol_t *prev = NULL;
    symbol_t *sym = table->buckets[old_h];
    while (sym) {
        if (strcmp(sym->name, old_name) == 0) break;
        prev = sym;
        sym = sym->next;
    }
    if (!sym) return false; /* Not found */

    /* Remove from old bucket chain */
    if (prev) prev->next = sym->next;
    else table->buckets[old_h] = sym->next;
    sym->next = NULL;

    /* Update name */
    free(sym->name);
    sym->name = strdup_safe(new_name);
    if (!sym->name) return false;

    /* Invalidate L1 cache entries that might reference old name */
    for (int i = 0; i < SYMTAB_L1_CACHE_SIZE; i++) {
        if (table->l1_cache[i] == sym) {
            table->l1_cache[i] = NULL;
        }
    }

    /* Re-insert into new bucket */
    uint32_t new_h = (table->case_sensitive ? hash_djb2(new_name)
                                             : hash_djb2_nocase(new_name))
                     % table->bucket_count;

    sym->next = table->buckets[new_h];
    table->buckets[new_h] = sym;

    return true;
}

/*===========================================================================
 * Main Entry Point — Run Name Inference on All Functions
 *===========================================================================*/

/**
 * Run pattern-based name inference on all auto-labeled functions.
 * Called after auto-label generation but before output.
 *
 * @param ctx Disassembly context with populated symbols and xrefs
 * @return Number of functions renamed
 */
size_t name_inference_run(disasm_context_t *ctx) {
    if (!ctx || !ctx->symbols || !ctx->disasm_xref_ctx) return 0;

    size_t renamed = 0;
    size_t total_funcs = 0;

    /* Collect all sub_/irq_ labels (function entries) */
    typedef struct { uint32_t addr; char name[64]; } func_entry_t;
    func_entry_t *funcs = NULL;
    size_t func_count = 0;
    size_t func_cap = 0;

    for (size_t i = 0; i < ctx->symbols->bucket_count; i++) {
        for (symbol_t *sym = ctx->symbols->buckets[i]; sym; sym = sym->next) {
            if (strncmp(sym->name, "sub_", 4) == 0 ||
                strncmp(sym->name, "irq_", 4) == 0 ||
                strncmp(sym->name, "func_", 5) == 0) {
                if (func_count >= func_cap) {
                    func_cap = func_cap ? func_cap * 2 : 128;
                    funcs = realloc(funcs, func_cap * sizeof(func_entry_t));
                    if (!funcs) return 0;
                }
                funcs[func_count].addr = sym->value;
                strncpy(funcs[func_count].name, sym->name,
                        sizeof(funcs[func_count].name) - 1);
                funcs[func_count].name[sizeof(funcs[func_count].name) - 1] = '\0';
                func_count++;
            }
        }
    }

    total_funcs = func_count;

    /* Sort by address for deterministic processing */
    for (size_t i = 0; i < func_count; i++) {
        for (size_t j = i + 1; j < func_count; j++) {
            if (funcs[j].addr < funcs[i].addr) {
                func_entry_t tmp = funcs[i];
                funcs[i] = funcs[j];
                funcs[j] = tmp;
            }
        }
    }

    /* Process each function */
    for (size_t fi = 0; fi < func_count; fi++) {
        func_profile_t prof;
        build_func_profile(ctx, funcs[fi].addr, &prof);

        /* Guard: skip naming for data-as-code regions.
         * Functions starting with BRK ($00) with <=1 callers are likely data
         * misidentified as code (e.g., shape tables, zero-padded data).
         * Functions with 2+ callers are real code even if they start with BRK. */
        uint32_t func_off = funcs[fi].addr - ctx->base_address;
        if (func_off < ctx->data_size) {
            uint8_t first_byte = ctx->data[func_off];
            if (first_byte == 0x00) {  /* BRK opcode = possible data */
                /* Count CALL xrefs to this address */
                disasm_xref_entry_t brk_refs[8];
                size_t brk_ref_count = disasm_xref_get_refs_to(
                    ctx->disasm_xref_ctx, funcs[fi].addr, brk_refs, 8);
                size_t brk_call_count = 0;
                for (size_t br = 0; br < brk_ref_count; br++) {
                    if (brk_refs[br].type == DISASM_XREF_CALL) brk_call_count++;
                }
                if (brk_call_count <= 1) {
                    if (ctx->options.verbose) {
                        fprintf(stderr, "  name_inference: SKIP %s ($%04X) — starts with BRK (data-as-code)\n",
                                funcs[fi].name, funcs[fi].addr);
                    }
                    continue;
                }
            }
        }

        /* Guard: skip functions with very sparse code coverage.
         * If <10% of bytes in the range are marked as code AND the function
         * has <=1 callers, it's likely data with a coincidental xref.
         * Functions with 2+ callers are kept even if sparse (boundary error).
         *
         * Exception: interrupt handlers (irq_ prefix from
         * PATTERN_INTERRUPT) are reached by CPU hardware dispatch, not by
         * callers, and routinely consist of a tiny SEI/BRA self-lock
         * inside a large zero-padded bank tail.  The sparse-code test
         * misclassifies them, so give the `name_from_vector_table` rule
         * a chance to name them anyway. */
        bool is_irq_candidate = (strncmp(funcs[fi].name, "irq_", 4) == 0);
        if (!is_irq_candidate && ctx->is_code && prof.func_end > funcs[fi].addr) {
            uint32_t range = prof.func_end - funcs[fi].addr;
            if (range > 32 && prof.instruction_count < range / 10) {
                /* Count callers before skipping */
                disasm_xref_entry_t sp_refs[8];
                size_t sp_ref_count = disasm_xref_get_refs_to(
                    ctx->disasm_xref_ctx, funcs[fi].addr, sp_refs, 8);
                size_t sp_call_count = 0;
                for (size_t sr = 0; sr < sp_ref_count; sr++) {
                    if (sp_refs[sr].type == DISASM_XREF_CALL) sp_call_count++;
                }
                if (sp_call_count <= 1) {
                    if (ctx->options.verbose) {
                        fprintf(stderr, "  name_inference: SKIP %s ($%04X) — sparse code (%zu instrs in %u bytes)\n",
                                funcs[fi].name, funcs[fi].addr,
                                prof.instruction_count, range);
                    }
                    continue;
                }
            }
        }

        /* Collect naming candidates from all rule categories */
        name_candidate_t candidates[MAX_CANDIDATES];
        int cand_count = 0;

        cand_count += name_from_vector_table(ctx, &prof,
                        candidates + cand_count, MAX_CANDIDATES - cand_count);
        cand_count += name_from_structure(ctx, &prof,
                        candidates + cand_count, MAX_CANDIDATES - cand_count);
        cand_count += name_from_hw_access(&prof,
                        candidates + cand_count, MAX_CANDIDATES - cand_count);
        cand_count += name_from_rom_calls(&prof,
                        candidates + cand_count, MAX_CANDIDATES - cand_count);
        cand_count += name_from_tail_call(ctx, &prof,
                        candidates + cand_count, MAX_CANDIDATES - cand_count);
        cand_count += name_from_memory_access(&prof,
                        candidates + cand_count, MAX_CANDIDATES - cand_count);
        cand_count += name_from_opcode_patterns(ctx, &prof,
                        candidates + cand_count, MAX_CANDIDATES - cand_count);

        if (ctx->options.verbose) {
            fprintf(stderr, "  profile %s ($%04X-$%04X): %zu instrs, %zu calls, %zu callers, "
                    "hw_r=%08X hw_w=%08X rom=%08X leaf=%d loop=%d entry=%d hgr=%d txt=%d\n",
                    funcs[fi].name, prof.func_addr, prof.func_end,
                    prof.instruction_count, prof.call_count, prof.caller_count,
                    prof.hw_reads, prof.hw_writes, prof.rom_calls,
                    prof.is_leaf, prof.has_loop, prof.is_entry_point,
                    prof.accesses_hgr, prof.accesses_text_screen);
        }

        if (ctx->options.verbose && cand_count > 0) {
            fprintf(stderr, "    -> %d candidates:", cand_count);
            for (int c = 0; c < cand_count; c++)
                fprintf(stderr, " [%s %d%%]", candidates[c].name, candidates[c].confidence);
            fprintf(stderr, "\n");
        }

        if (cand_count == 0) continue;

        /* Pick highest confidence candidate */
        int best_idx = 0;
        for (int c = 1; c < cand_count; c++) {
            if (candidates[c].confidence > candidates[best_idx].confidence)
                best_idx = c;
        }

        if (candidates[best_idx].confidence < MIN_CONFIDENCE) continue;

        /* Deduplicate: ensure name doesn't collide with existing symbols */
        deduplicate_name(ctx->symbols, candidates[best_idx].name,
                         sizeof(candidates[best_idx].name));

        /* Rename the symbol */
        if (symtab_rename(ctx->symbols, funcs[fi].name,
                          candidates[best_idx].name)) {
            renamed++;
            if (ctx->options.verbose) {
                fprintf(stderr, "  name_inference: %s -> %s (%s, %d%%)\n",
                        funcs[fi].name, candidates[best_idx].name,
                        candidates[best_idx].reason,
                        candidates[best_idx].confidence);
            }
        }
    }

    if (ctx->options.verbose && total_funcs > 0) {
        fprintf(stderr, "Name inference pass 1: renamed %zu/%zu functions (%.0f%%)\n",
                renamed, total_funcs,
                total_funcs > 0 ? (100.0 * renamed / total_funcs) : 0.0);
    }

    /* ===================================================================
     * Pass 2: Callee-name propagation
     * Now that some functions have been renamed, use their names to
     * infer names for their callers.
     * =================================================================== */
    size_t pass2_renamed = 0;

    /* Re-collect remaining sub_/irq_ labels (not yet renamed) */
    size_t remaining_count = 0;
    for (size_t i = 0; i < ctx->symbols->bucket_count; i++) {
        for (symbol_t *sym = ctx->symbols->buckets[i]; sym; sym = sym->next) {
            if (strncmp(sym->name, "sub_", 4) == 0 ||
                strncmp(sym->name, "irq_", 4) == 0 ||
                strncmp(sym->name, "func_", 5) == 0) {
                uint32_t a = sym->value;
                if (a < ctx->base_address || a >= ctx->base_address + ctx->data_size)
                    continue;
                if (remaining_count >= func_cap) {
                    func_cap = func_cap ? func_cap * 2 : 128;
                    funcs = realloc(funcs, func_cap * sizeof(func_entry_t));
                    if (!funcs) return renamed;
                }
                funcs[remaining_count].addr = a;
                strncpy(funcs[remaining_count].name, sym->name,
                        sizeof(funcs[remaining_count].name) - 1);
                funcs[remaining_count].name[sizeof(funcs[remaining_count].name) - 1] = '\0';
                remaining_count++;
            }
        }
    }

    /* Sort pass 2 functions by address */
    for (size_t i = 0; i < remaining_count; i++) {
        for (size_t j = i + 1; j < remaining_count; j++) {
            if (funcs[j].addr < funcs[i].addr) {
                func_entry_t tmp = funcs[i];
                funcs[i] = funcs[j];
                funcs[j] = tmp;
            }
        }
    }

    for (size_t fi = 0; fi < remaining_count; fi++) {
        func_profile_t prof;
        build_func_profile(ctx, funcs[fi].addr, &prof);

        name_candidate_t candidates[MAX_CANDIDATES];
        int cand_count = 0;

        /* Pass 2 only applies callee-based naming */
        cand_count += name_from_callees(ctx, &prof,
                        candidates, MAX_CANDIDATES);

        if (cand_count == 0) continue;

        int best_idx = 0;
        for (int c = 1; c < cand_count; c++) {
            if (candidates[c].confidence > candidates[best_idx].confidence)
                best_idx = c;
        }

        if (candidates[best_idx].confidence < MIN_CONFIDENCE) continue;

        deduplicate_name(ctx->symbols, candidates[best_idx].name,
                         sizeof(candidates[best_idx].name));

        if (symtab_rename(ctx->symbols, funcs[fi].name,
                          candidates[best_idx].name)) {
            pass2_renamed++;
            if (ctx->options.verbose) {
                fprintf(stderr, "  name_inference p2: %s -> %s (%s, %d%%)\n",
                        funcs[fi].name, candidates[best_idx].name,
                        candidates[best_idx].reason,
                        candidates[best_idx].confidence);
            }
        }
    }

    renamed += pass2_renamed;

    /* ===================================================================
     * Pass 3: Iterative caller-to-callee name propagation
     * If an unnamed function is called exclusively by ONE named function,
     * name it "caller_N" (e.g., init_2 for a helper called only by init).
     * Also handles multi-caller functions with tiered confidence.
     * Runs in a convergence loop: newly named functions become eligible
     * callers for the next round.
     * =================================================================== */
    size_t pass3_renamed = 0;

#define MAX_PASS3_ITERATIONS 5
    for (int pass3_iter = 0; pass3_iter < MAX_PASS3_ITERATIONS; pass3_iter++) {
        size_t pass3_round_renamed = 0;

        /* Re-collect remaining sub_/irq_ labels (not yet renamed) */
        remaining_count = 0;
        for (size_t i = 0; i < ctx->symbols->bucket_count; i++) {
            for (symbol_t *sym = ctx->symbols->buckets[i]; sym; sym = sym->next) {
                if (strncmp(sym->name, "sub_", 4) == 0 ||
                    strncmp(sym->name, "irq_", 4) == 0 ||
                    strncmp(sym->name, "func_", 5) == 0) {
                    uint32_t a = sym->value;
                    if (a < ctx->base_address || a >= ctx->base_address + ctx->data_size)
                        continue;
                    if (remaining_count >= func_cap) {
                        func_cap = func_cap ? func_cap * 2 : 128;
                        funcs = realloc(funcs, func_cap * sizeof(func_entry_t));
                        if (!funcs) return renamed;
                    }
                    funcs[remaining_count].addr = a;
                    strncpy(funcs[remaining_count].name, sym->name,
                            sizeof(funcs[remaining_count].name) - 1);
                    funcs[remaining_count].name[sizeof(funcs[remaining_count].name) - 1] = '\0';
                    remaining_count++;
                }
            }
        }

        if (remaining_count == 0) break;

        /* Build a sorted list of all function entry addresses for quick lookup.
         * A "function" is any label with a CALL xref targeting it.
         * Rebuilt each iteration because names change. */
        uint32_t *func_entries = NULL;
        const char **func_names = NULL;
        size_t func_entry_count = 0;

        for (size_t i = 0; i < ctx->symbols->bucket_count; i++) {
            for (symbol_t *sym = ctx->symbols->buckets[i]; sym; sym = sym->next) {
                if (sym->type != SYM_LABEL) continue;
                if (sym->value < ctx->base_address ||
                    sym->value >= ctx->base_address + ctx->data_size) continue;
                disasm_xref_entry_t check_refs[4];
                size_t check_got = disasm_xref_get_refs_to(ctx->disasm_xref_ctx,
                                                            sym->value, check_refs, 4);
                bool is_func = false;
                for (size_t cr = 0; cr < check_got; cr++) {
                    if (check_refs[cr].type == DISASM_XREF_CALL) {
                        is_func = true;
                        break;
                    }
                }
                if (sym->value == ctx->options.entry_point) is_func = true;
                if (!is_func) continue;

                func_entry_count++;
                func_entries = realloc(func_entries,
                                        func_entry_count * sizeof(uint32_t));
                func_names = realloc(func_names,
                                      func_entry_count * sizeof(const char *));
                if (!func_entries || !func_names) break;
                func_entries[func_entry_count - 1] = sym->value;
                func_names[func_entry_count - 1] = sym->name;
            }
        }

        /* Sort by address for binary search */
        for (size_t i = 0; i < func_entry_count; i++) {
            for (size_t j = i + 1; j < func_entry_count; j++) {
                if (func_entries[j] < func_entries[i]) {
                    uint32_t ta = func_entries[i];
                    func_entries[i] = func_entries[j];
                    func_entries[j] = ta;
                    const char *tn = func_names[i];
                    func_names[i] = func_names[j];
                    func_names[j] = tn;
                }
            }
        }

        for (size_t fi = 0; fi < remaining_count; fi++) {
            disasm_xref_entry_t refs[64];
            size_t got = disasm_xref_get_refs_to(ctx->disasm_xref_ctx,
                                                  funcs[fi].addr, refs, 64);

            /* Collect caller info with names tracked */
            const char *caller_names_arr[16];
            int caller_name_count = 0;
            int total_call_refs = 0;
            int unnamed_caller_count = 0;
            int named_ref_count = 0;   /* CALL refs from a real named caller */

            for (size_t r = 0; r < got; r++) {
                if (refs[r].type != DISASM_XREF_CALL) continue;
                total_call_refs++;

                /* Binary search: find containing function (largest entry
                 * address <= the call site). */
                const char *caller_name = NULL;
                uint32_t caller_entry = 0;
                bool caller_found = false;
                int lo = 0, hi = (int)func_entry_count - 1;
                while (lo <= hi) {
                    int mid = (lo + hi) / 2;
                    if (func_entries[mid] <= refs[r].from_addr) {
                        caller_entry = func_entries[mid];
                        caller_found = true;
                        lo = mid + 1;
                    } else {
                        hi = mid - 1;
                    }
                }

                /* Re-fetch the caller's name by value instead of trusting the
                 * func_names[] snapshot: an earlier symtab_rename() in this
                 * same Pass-3 round frees the old sym->name buffer, leaving the
                 * cached pointer dangling (use-after-free).  Looking it up live
                 * always yields the current, valid name. */
                if (caller_found)
                    caller_name = symtab_name_for_value(ctx->symbols, caller_entry);

                if (!caller_name) { unnamed_caller_count++; continue; }
                /* Auto-names count as unnamed */
                if (strncmp(caller_name, "sub_", 4) == 0 ||
                    strncmp(caller_name, "loc_", 4) == 0 ||
                    strncmp(caller_name, "data_", 5) == 0) {
                    unnamed_caller_count++;
                    continue;
                }

                /* Every ref that reaches here is from a real named caller. */
                named_ref_count++;

                /* Track unique named callers */
                bool dup = false;
                for (int nc = 0; nc < caller_name_count; nc++) {
                    if (strcmp(caller_names_arr[nc], caller_name) == 0) {
                        dup = true;
                        break;
                    }
                }
                if (!dup && caller_name_count < 16) {
                    caller_names_arr[caller_name_count++] = caller_name;
                }
            }

            if (total_call_refs == 0 || caller_name_count == 0) continue;

            char new_name[64] = {0};

            /* Tier 1: ALL callers = same named function, no unnamed */
            if (caller_name_count == 1 && unnamed_caller_count == 0) {
                strncpy(new_name, caller_names_arr[0], sizeof(new_name) - 4);
                new_name[sizeof(new_name) - 4] = '\0';
            }
            /* Tier 2: ALL callers named (different names), no unnamed
             * -> find common prefix, name funcname_helper */
            else if (caller_name_count >= 2 && unnamed_caller_count == 0) {
                /* Find common prefix at _ boundary */
                const char *base = caller_names_arr[0];
                size_t prefix_len = strlen(base);
                for (int nc = 1; nc < caller_name_count; nc++) {
                    size_t j = 0;
                    while (j < prefix_len && caller_names_arr[nc][j] == base[j])
                        j++;
                    prefix_len = j;
                }
                /* Trim to _ boundary */
                while (prefix_len > 0 && base[prefix_len - 1] != '_')
                    prefix_len--;
                if (prefix_len > 1) {
                    /* Has common prefix like "draw_" */
                    char prefix[32];
                    size_t plen = prefix_len - 1; /* strip trailing _ */
                    if (plen >= sizeof(prefix)) plen = sizeof(prefix) - 1;
                    memcpy(prefix, base, plen);
                    prefix[plen] = '\0';
                    snprintf(new_name, sizeof(new_name), "%s_helper", prefix);
                } else {
                    /* No common prefix — use most frequent caller base */
                    const char *us = strchr(caller_names_arr[0], '_');
                    size_t blen = us ? (size_t)(us - caller_names_arr[0])
                                     : strlen(caller_names_arr[0]);
                    if (blen >= 48) blen = 47;
                    char cbase[48];
                    memcpy(cbase, caller_names_arr[0], blen);
                    cbase[blen] = '\0';
                    snprintf(new_name, sizeof(new_name), "%s_helper", cbase);
                }
            }
            /* Tier 3: >=75% of CALL refs come from a single named caller,
             * with some unnamed callers.  Use the count of refs attributable
             * to that dominant named caller (named_ref_count), NOT
             * caller_name_count: caller_name_count is always 1 in this branch,
             * so `caller_name_count*4 >= total_call_refs*3` was dead code that
             * could only fire when total_call_refs <= 1. */
            else if (caller_name_count == 1 &&
                     (named_ref_count * 4) >= (total_call_refs * 3)) {
                strncpy(new_name, caller_names_arr[0], sizeof(new_name) - 4);
                new_name[sizeof(new_name) - 4] = '\0';
            }

            if (new_name[0] == '\0') continue;

            deduplicate_name(ctx->symbols, new_name, sizeof(new_name));

            if (symtab_rename(ctx->symbols, funcs[fi].name, new_name)) {
                pass3_round_renamed++;
                if (ctx->options.verbose) {
                    fprintf(stderr, "  name_inference p3.%d: %s -> %s\n",
                            pass3_iter + 1, funcs[fi].name, new_name);
                }
            }
        }

        free(func_entries);
        free(func_names);
        func_entries = NULL;
        func_names = NULL;

        pass3_renamed += pass3_round_renamed;

        if (ctx->options.verbose && pass3_round_renamed > 0) {
            fprintf(stderr, "  Pass 3 iteration %d: renamed %zu functions\n",
                    pass3_iter + 1, pass3_round_renamed);
        }

        if (pass3_round_renamed == 0) break; /* Converged */
    }

    renamed += pass3_renamed;

    free(funcs);

    /*=====================================================================
     * Pass 4: String-proximity data labels
     *
     * For each detected string, if the address has a data_ label,
     * rename it to str_<first_word> based on string content.
     *=====================================================================*/
    size_t pass4_renamed = 0;
    for (size_t si = 0; si < ctx->string_count; si++) {
        const string_info_t *s = &ctx->strings[si];
        if (s->length < 4) continue;

        /* Check if there's a data_ label at this address */
        const char *label = symtab_name_for_value(ctx->symbols, s->addr);
        if (!label || strncmp(label, "data_", 5) != 0) continue;

        /* Read string content from binary */
        uint32_t off = s->addr - ctx->base_address;
        if (off + s->length > ctx->data_size) continue;

        /* Extract first word, lowercase, strip high bit */
        char word[17];
        size_t wi = 0;
        for (uint16_t bi = 0; bi < s->length && wi < 16; bi++) {
            uint8_t ch = ctx->data[off + bi] & 0x7F; /* Strip high bit */
            if (ch == ' ' || ch == '\0' || ch == 0x0D) {
                if (wi > 0) break; /* End of first word */
                continue; /* Skip leading spaces */
            }
            if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a'; /* Lowercase */
            if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
                word[wi++] = (char)ch;
            }
        }
        word[wi] = '\0';
        if (wi < 2) continue; /* Need at least 2 chars */

        /* Copy old name before rename (symtab_rename frees it) */
        char old_label[48];
        strncpy(old_label, label, sizeof(old_label) - 1);
        old_label[sizeof(old_label) - 1] = '\0';

        char new_name[48];
        snprintf(new_name, sizeof(new_name), "str_%s", word);
        deduplicate_name(ctx->symbols, new_name, sizeof(new_name));

        if (symtab_rename(ctx->symbols, old_label, new_name)) {
            pass4_renamed++;
            if (ctx->options.verbose) {
                fprintf(stderr, "  name_inference p4: %s -> %s\n", old_label, new_name);
            }
        }
    }
    renamed += pass4_renamed;

    /*=====================================================================
     * Pass 4b: Fallback function naming
     *
     * Any remaining sub_/irq_/func_ function whose entry point is in a
     * code region and has at least 1 caller gets renamed to routine_XXXX.
     * This provides scoping information ("this is a callable routine") and
     * counts as a named label in quality scoring.
     *=====================================================================*/
    size_t pass4b_renamed = 0;
    if (ctx->disasm_xref_ctx && ctx->is_code) {
        for (size_t i = 0; i < ctx->symbols->bucket_count; i++) {
            for (symbol_t *sym = ctx->symbols->buckets[i]; sym; sym = sym->next) {
                if (sym->type != SYM_LABEL) continue;
                if (sym->value < ctx->base_address ||
                    sym->value >= ctx->base_address + ctx->data_size) continue;
                if (strncmp(sym->name, "sub_", 4) != 0 &&
                    strncmp(sym->name, "irq_", 4) != 0 &&
                    strncmp(sym->name, "func_", 5) != 0) continue;

                /* Verify entry point is code, not data */
                size_t off = (size_t)(sym->value - ctx->base_address);
                if (!(ctx->is_code[off / 8] & (1 << (off % 8)))) continue;

                /* Must have at least 1 CALL xref or be the entry point */
                bool has_caller = (sym->value == ctx->options.entry_point);
                if (!has_caller) {
                    disasm_xref_entry_t xrefs[4];
                    size_t got = disasm_xref_get_refs_to(ctx->disasm_xref_ctx,
                                                          sym->value, xrefs, 4);
                    for (size_t r = 0; r < got; r++) {
                        if (xrefs[r].type == DISASM_XREF_CALL) {
                            has_caller = true;
                            break;
                        }
                    }
                }
                if (!has_caller) continue;

                /* Use the full 24-bit address (bank + offset) so distinct
                 * addresses in inputs larger than 64KB can't collide, and
                 * deduplicate to guarantee unique labels even so. */
                char new_name[64];
                snprintf(new_name, sizeof(new_name), "routine_%06X",
                         (unsigned)(sym->value & 0xFFFFFF));
                deduplicate_name(ctx->symbols, new_name, sizeof(new_name));
                char old_name[32];
                strncpy(old_name, sym->name, sizeof(old_name) - 1);
                old_name[sizeof(old_name) - 1] = '\0';
                if (symtab_rename(ctx->symbols, old_name, new_name)) {
                    pass4b_renamed++;
                    if (ctx->options.verbose) {
                        fprintf(stderr, "  name_inference p4b: %s -> %s\n",
                                old_name, new_name);
                    }
                }
            }
        }
    }
    renamed += pass4b_renamed;

    /*=====================================================================
     * Pass 5: Function-scoped branch labels
     *
     * For each named function, rename loc_ labels within its address
     * range to funcname_Ln (L1, L2, ...).
     *=====================================================================*/
    size_t pass5_renamed = 0;

    /* Collect all named functions with CALL xrefs */
    typedef struct {
        uint32_t addr;
        uint32_t end;
        const char *name;
    } named_func_t;

    size_t nf_count = 0;
    size_t nf_cap = 128;
    named_func_t *nfs = (named_func_t *)alloc_zero(nf_cap * sizeof(named_func_t));

    for (size_t i = 0; i < ctx->symbols->bucket_count; i++) {
        for (symbol_t *sym = ctx->symbols->buckets[i]; sym; sym = sym->next) {
            if (sym->type != SYM_LABEL) continue;
            if (sym->value < ctx->base_address ||
                sym->value >= ctx->base_address + ctx->data_size) continue;

            /* Skip loc_ and data_ — these aren't functions */
            if (strncmp(sym->name, "loc_", 4) == 0 ||
                strncmp(sym->name, "data_", 5) == 0) continue;

            /* Must have CALL xref targeting it (i.e., it's a function) */
            disasm_xref_entry_t check_refs[4];
            size_t check_got = disasm_xref_get_refs_to(ctx->disasm_xref_ctx,
                                                        sym->value, check_refs, 4);
            bool is_func = false;
            for (size_t cr = 0; cr < check_got; cr++) {
                if (check_refs[cr].type == DISASM_XREF_CALL) {
                    is_func = true;
                    break;
                }
            }
            if (sym->value == ctx->options.entry_point) is_func = true;
            if (!is_func) continue;

            /* For unnamed functions (sub_/irq_/func_), verify the entry
             * point is actually code — skip false positives in data. */
            bool is_unnamed = (strncmp(sym->name, "sub_", 4) == 0 ||
                               strncmp(sym->name, "irq_", 4) == 0 ||
                               strncmp(sym->name, "func_", 5) == 0);
            if (is_unnamed && ctx->is_code) {
                size_t off = (size_t)(sym->value - ctx->base_address);
                if (!(ctx->is_code[off / 8] & (1 << (off % 8))))
                    continue;  /* Entry point is data, not code */
            }

            if (nf_count >= nf_cap) {
                nf_cap *= 2;
                nfs = (named_func_t *)realloc_safe(nfs, nf_cap * sizeof(named_func_t));
            }
            nfs[nf_count].addr = sym->value;
            nfs[nf_count].end = find_func_end(ctx, sym->value);
            /* For unnamed functions, use fn_XXXX as the base name for
             * branch label generation (fn_ is not an auto-label prefix) */
            if (is_unnamed) {
                char *fn_name = (char *)alloc_zero(16);
                snprintf(fn_name, 16, "fn_%04X",
                         (unsigned)(sym->value & 0xFFFF));
                nfs[nf_count].name = fn_name;
            } else {
                nfs[nf_count].name = sym->name;
            }
            nf_count++;
        }
    }

    /* Sort named functions by address for proper end-of-function calculation */
    for (size_t i = 0; i < nf_count; i++) {
        for (size_t j = i + 1; j < nf_count; j++) {
            if (nfs[j].addr < nfs[i].addr) {
                named_func_t tmp = nfs[i];
                nfs[i] = nfs[j];
                nfs[j] = tmp;
            }
        }
    }

    /* Also collect ALL function entry addresses (including unnamed sub_) for
     * better end-of-function boundaries. A named function ends at the next
     * function entry (named or unnamed), NOT at the next loc_ label. */
    uint32_t *all_func_addrs = NULL;
    size_t all_func_count = 0;
    size_t all_func_cap = 256;
    all_func_addrs = (uint32_t *)alloc_zero(all_func_cap * sizeof(uint32_t));

    for (size_t i = 0; i < ctx->symbols->bucket_count; i++) {
        for (symbol_t *sym = ctx->symbols->buckets[i]; sym; sym = sym->next) {
            if (sym->type != SYM_LABEL) continue;
            if (sym->value < ctx->base_address ||
                sym->value >= ctx->base_address + ctx->data_size) continue;

            /* Check if this is a function entry (has CALL xref or is entry point) */
            disasm_xref_entry_t cr[4];
            size_t cg = disasm_xref_get_refs_to(ctx->disasm_xref_ctx,
                                                  sym->value, cr, 4);
            bool is_f = false;
            for (size_t k = 0; k < cg; k++) {
                if (cr[k].type == DISASM_XREF_CALL) { is_f = true; break; }
            }
            if (sym->value == ctx->options.entry_point) is_f = true;
            /* Also treat data_ labels as function boundaries */
            if (strncmp(sym->name, "data_", 5) == 0) is_f = true;
            if (!is_f) continue;

            if (all_func_count >= all_func_cap) {
                all_func_cap *= 2;
                all_func_addrs = (uint32_t *)realloc_safe(all_func_addrs,
                    all_func_cap * sizeof(uint32_t));
            }
            all_func_addrs[all_func_count++] = sym->value;
        }
    }

    /* Sort all function addresses */
    for (size_t i = 0; i < all_func_count; i++) {
        for (size_t j = i + 1; j < all_func_count; j++) {
            if (all_func_addrs[j] < all_func_addrs[i]) {
                uint32_t t = all_func_addrs[i];
                all_func_addrs[i] = all_func_addrs[j];
                all_func_addrs[j] = t;
            }
        }
    }

    /* For each named function, collect and rename loc_ labels within range */
    for (size_t fi = 0; fi < nf_count; fi++) {
        /* Find this function's end using all_func_addrs (next function entry) */
        uint32_t func_end = ctx->base_address + (uint32_t)ctx->data_size;
        for (size_t k = 0; k < all_func_count; k++) {
            if (all_func_addrs[k] > nfs[fi].addr) {
                func_end = all_func_addrs[k];
                break;
            }
        }

        /* Collect loc_ label ADDRESSES in this function's range.
         * We only store addresses (not name pointers) because symtab_rename
         * frees old names, which would create dangling pointers. */
        uint32_t loc_addrs[64];
        size_t loc_count = 0;

        for (size_t i = 0; i < ctx->symbols->bucket_count; i++) {
            for (symbol_t *sym = ctx->symbols->buckets[i]; sym; sym = sym->next) {
                if (sym->type != SYM_LABEL) continue;
                if (sym->value <= nfs[fi].addr || sym->value >= func_end) continue;
                if (strncmp(sym->name, "loc_", 4) != 0) continue;
                if (loc_count < 64) {
                    loc_addrs[loc_count++] = sym->value;
                }
            }
        }

        if (loc_count == 0) continue;

        /* Sort by address */
        for (size_t i = 0; i < loc_count - 1; i++) {
            for (size_t j = i + 1; j < loc_count; j++) {
                if (loc_addrs[j] < loc_addrs[i]) {
                    uint32_t ta = loc_addrs[i];
                    loc_addrs[i] = loc_addrs[j];
                    loc_addrs[j] = ta;
                }
            }
        }

        /* Rename loc_ -> funcname_Ln */
        /* Truncate function name to keep total under 48 chars */
        char func_base[32];
        strncpy(func_base, nfs[fi].name, sizeof(func_base) - 1);
        func_base[sizeof(func_base) - 1] = '\0';

        for (size_t li = 0; li < loc_count; li++) {
            /* Look up current name by address */
            const char *cur_name = symtab_name_for_value(ctx->symbols,
                                                          loc_addrs[li]);
            if (!cur_name || strncmp(cur_name, "loc_", 4) != 0) continue;

            /* Copy old name before rename (symtab_rename frees it) */
            char old_copy[48];
            strncpy(old_copy, cur_name, sizeof(old_copy) - 1);
            old_copy[sizeof(old_copy) - 1] = '\0';

            char new_name[48];
            snprintf(new_name, sizeof(new_name), "%s_L%zu", func_base, li + 1);
            deduplicate_name(ctx->symbols, new_name, sizeof(new_name));

            if (symtab_rename(ctx->symbols, old_copy, new_name)) {
                pass5_renamed++;
                if (ctx->options.verbose) {
                    fprintf(stderr, "  name_inference p5: %s -> %s\n",
                            old_copy, new_name);
                }
            }
        }
    }

    free(nfs);
    free(all_func_addrs);
    renamed += pass5_renamed;

    /* Report function renames separately from label renames */
    size_t func_renamed = renamed - pass4_renamed - pass5_renamed;
    if (ctx->options.verbose && total_funcs > 0) {
        fprintf(stderr, "Name inference: %zu/%zu functions (%.0f%%)",
                func_renamed, total_funcs,
                total_funcs > 0 ? (100.0 * func_renamed / total_funcs) : 0.0);
        if (pass4_renamed > 0)
            fprintf(stderr, ", %zu string labels", pass4_renamed);
        if (pass4b_renamed > 0)
            fprintf(stderr, ", %zu fallback routines", pass4b_renamed);
        if (pass5_renamed > 0)
            fprintf(stderr, ", %zu branch labels", pass5_renamed);
        fprintf(stderr, "\n");
    }

    return renamed;
}
