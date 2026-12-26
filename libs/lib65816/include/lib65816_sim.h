/**
 * @file lib65816_sim.h
 * @brief Headless 65816 Simulator API
 *
 * A lightweight, library-based CPU simulator for unit testing and cycle counting.
 * Part of Project Rosetta v2.1.
 */

#ifndef LIB65816_SIM_H
#define LIB65816_SIM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "lib65816_cpu.h"
#include "lib65816_omf.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Data Structures
 *===========================================================================*/

/**
 * @brief CPU Register State
 */
typedef struct {
    uint32_t a;     /* Accumulator (C) - 32-bit for ext32 */
    uint32_t x;     /* X Index - 32-bit for ext32 */
    uint32_t y;     /* Y Index - 32-bit for ext32 */
    uint32_t s;     /* Stack Pointer - 32-bit for ext32 */
    uint16_t dp;    /* Direct Page */
    uint8_t  dbr;   /* Data Bank Register */
    uint8_t  pbr;   /* Program Bank Register */
    uint16_t pc;    /* Program Counter */
    uint8_t  p;     /* Status Register (N V M X D I Z C) */
    bool     e;     /* Emulation Mode Flag */
    bool     e32;   /* ext32 32-bit Mode Flag */
    bool     stopped; /* CPU stopped (WAI/STOP/limit reached) */
} sim_regs_t;

/**
 * @brief Memory Access Callback
 * Return true to handle the access, false to let simulator handle it.
 */
typedef bool (*sim_mem_cb_t)(void *user_data, uint32_t addr, uint8_t *value, bool is_write);

typedef enum {
    SIM_STOP_NONE = 0,
    SIM_STOP_STP,
    SIM_STOP_WAI,
    SIM_STOP_BRK,
    SIM_STOP_COP,
    SIM_STOP_QUIT_GSOS,
    SIM_STOP_UNKNOWN_OPCODE,
    SIM_STOP_CYCLE_LIMIT,
    SIM_STOP_EXTERNAL
} sim_stop_reason_t;

const char *lib65816_sim_stop_reason_name(sim_stop_reason_t reason);

/**
 * @brief Simulator Context
 */
typedef struct {
    sim_regs_t regs;
    
    /* Memory Management (Sparse 64KB banks) */
    /* 4GB address space = 65536 banks of 64KB */
    uint8_t *banks[65536];
    
    /* State */
    uint64_t cycles;
    uint64_t cycle_limit; /* 0 = unlimited */
    sim_stop_reason_t stop_reason;
    
    /* Callbacks */
    sim_mem_cb_t mem_hook;
    void *user_data;

    /* Diagnostic: last unknown opcode encountered (0 = none).  Set when
     * the step dispatcher falls through to the default case.  Accompanied
     * by stopping the sim so that unknown opcodes cannot silently pass
     * tests expecting compiled-code correctness. */
    uint8_t unknown_opcode;
    uint32_t unknown_opcode_pc;  /* bank<<16 | pc where seen */

    /* Toolbox trap configuration.  When trap_bank_e1 is true, JSL into
     * bank $E1 (the standard toolbox dispatcher) is intercepted and the
     * tool number in X is recorded.  Not every call is a stub: SANE
     * FP816/ELEMS816 ($090A/$0B0A) is MODELLED (ledger SIM-10), the
     * TextTools output calls append to captured_output, NewHandle hands
     * out blocks (next_handle_addr/next_heap_addr), the GS/OS dispatcher
     * at $E100A8 stops on QuitGS ($2029, SIM_STOP_QUIT_GSOS) and skips
     * other calls; anything else returns success with A=0.  See sim.c.
     * Last-call info is exposed for test inspection. */
    bool     trap_bank_e1;
    uint16_t last_tool_call;     /* X register at last toolbox JSL */
    uint32_t toolbox_call_count; /* total toolbox calls intercepted */
    uint32_t sane_unmodelled;    /* SANE ops the FP816 model does not implement */

    /* Captured output buffer.  Tier 2 toolbox stubs (e.g., WriteCString,
     * WriteLine in the TextTools $1F set) intercept the call and append
     * the would-be-printed bytes here instead of sending to a real
     * console.  Tests inspect this to verify program output without
     * needing a full toolbox shell.  4KB is enough for hello-world
     * style fixtures; tests that exceed it should up the size or chunk. */
    char     captured_output[4096];
    uint32_t captured_output_len;

    /* Console input, ledger RT-09.  TextTools ReadChar ($220C) hands these
     * bytes out in order.  The text is caller-set and survives
     * lib65816_sim_reset, which only rewinds the position.  A read past the
     * end returns CR and counts in console_input_overrun, so a harness can
     * tell a program that asked for more input than it was given.  With no
     * text set (console_input_set false) ReadChar keeps the generic stub's
     * behaviour: the result word the caller pushed is left as it was. */
    char     console_input[1024];
    uint32_t console_input_len;
    uint32_t console_input_pos;
    uint32_t console_input_overrun;
    bool     console_input_set;

    /* Bump-pointer state for the NewHandle stub.  Master-pointer slots
     * live at $00:9000+ (4 bytes each); allocated heap memory at $00:A000+.
     * Reset on lib65816_sim_reset.  Tests that exercise large numbers of
     * allocations should reset between iterations. */
    uint32_t next_handle_addr;
    uint32_t next_heap_addr;

    /* SANE direct-page residency.  Ledger LOOPA-01.  SANEStartUp takes ONE
     * word, the direct page SANE will use for its private state (Apple's
     * GSToolbox/SANE/sane.asm SaneStartup: `lda ZPToUse,s` with ZPToUse = 7,
     * then `jml oEndCall2`).  A direct page is always in bank $00, so that
     * page must be bank-$00 memory the program OWNS -- its loader-given
     * direct-page/stack block or a block it allocated -- or SANE writes its
     * state over someone else's memory.  When check_sane_dp is set (caller
     * configured, survives reset like trap_bank_e1), each SANEStartUp whose
     * 256-byte page is not inside an owned bank-$00 range counts in
     * sane_dp_unowned.  Owned ranges come from lib65816_sim_add_owned() and
     * from every block the NewHandle stub hands out. */
    bool     check_sane_dp;
    uint16_t sane_dp;
    uint32_t sane_dp_unowned;
    uint32_t owned_count;
    uint32_t owned_lo[16];
    uint32_t owned_hi[16];      /* exclusive */

    /* Internal */
    cpu_state_t cpu_state; /* Cached CPU state for M/X flags */
} sim_context_t;

/*===========================================================================
 * Lifecycle
 *===========================================================================*/

/**
 * @brief Create a new simulator instance
 * @return Pointer to context or NULL on failure
 */
sim_context_t* lib65816_sim_create(void);

/**
 * @brief Destroy simulator instance
 */
void lib65816_sim_destroy(sim_context_t *ctx);

/**
 * @brief Reset simulator to power-on state
 */
void lib65816_sim_reset(sim_context_t *ctx);

/**
 * @brief Record [lo, lo+len) as memory the running program owns (for the
 *        SANE direct-page residency check; see check_sane_dp).
 */
void lib65816_sim_add_owned(sim_context_t *ctx, uint32_t lo, uint32_t len);

/*===========================================================================
 * Memory Access
 *===========================================================================*/

/**
 * @brief Write byte to memory (allocates bank if needed)
 */
void lib65816_sim_write8(sim_context_t *ctx, uint32_t addr, uint8_t val);

/**
 * @brief Read byte from memory (returns 0 if unmapped)
 */
/* True when the host's `long double` is the same 80-bit format SANE Extended
 * uses, so the FP816 model is exact rather than rounded to 53 bits.
 * Ledger SIM-10. */
bool lib65816_sim_sane_is_exact(void);

/* Console input for TextTools ReadChar ($220C).  Ledger RT-09.  Returns false
 * when the text does not fit the buffer (nothing is set then). */
bool lib65816_sim_set_console_input(sim_context_t *ctx, const char *text,
                                    size_t len);

uint8_t lib65816_sim_read8(sim_context_t *ctx, uint32_t addr);

/**
 * @brief Write word to memory (little-endian)
 */
void lib65816_sim_write16(sim_context_t *ctx, uint32_t addr, uint16_t val);

/**
 * @brief Read word from memory (little-endian)
 */
uint16_t lib65816_sim_read16(sim_context_t *ctx, uint32_t addr);

/**
 * @brief Write 32-bit word to memory (little-endian)
 */
void lib65816_sim_write32(sim_context_t *ctx, uint32_t addr, uint32_t val);

/**
 * @brief Read 32-bit word from memory (little-endian)
 */
uint32_t lib65816_sim_read32(sim_context_t *ctx, uint32_t addr);

/**
 * @brief Load data block into memory
 */
void lib65816_sim_load(sim_context_t *ctx, uint32_t addr, const uint8_t *data, size_t size);

/*===========================================================================
 * Execution
 *===========================================================================*/

/**
 * @brief Step one instruction
 * @return Number of cycles consumed
 */
int lib65816_sim_step(sim_context_t *ctx);

/**
 * @brief Run until stopped or cycle limit reached
 * @return Total cycles consumed in this run
 */
uint64_t lib65816_sim_run(sim_context_t *ctx);

/*===========================================================================
 * Inspection
 *===========================================================================*/

/**
 * @brief Check condition code flags
 */
bool lib65816_sim_get_flag(sim_context_t *ctx, char flag_char);

/*===========================================================================
 * OMF Bridge
 *===========================================================================*/

/**
 * @brief Load the first non-empty code segment of an OMF file into memory.
 *
 * Finds the first segment with data_len > 0, copies its bytes into the
 * sim at load_addr, then applies single-segment relocations (per-segment
 * REL/cREL records).  Intersegment references (cINTERSEG) are not
 * handled — the OMF must be either fully self-contained or linked
 * upstream.  Returns the number of bytes loaded, or 0 on error.
 *
 * If entry_out is non-NULL, it receives the segment's declared entry
 * point (segment-local offset, not absolute), suitable for
 * `ctx->regs.pc = load_addr + entry_out` when entry_out > 0, or
 * `ctx->regs.pc = load_addr` otherwise.
 */
size_t lib65816_sim_load_omf(sim_context_t *ctx, const omf_file_t *omf,
                             uint32_t load_addr, uint32_t *entry_out);

#ifdef __cplusplus
}
#endif

#endif /* LIB65816_SIM_H */
