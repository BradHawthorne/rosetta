/**
 * @file hw_context.h
 * @brief Apple IIgs Hardware Context State Tracker
 *
 * Tracks the state of IIgs hardware subsystems during disassembly,
 * including memory banking, video modes, disk state, and audio.
 * Provides pattern detection for common hardware access sequences.
 *
 * Part of Rosetta v2 Phase 2: State Tracking & Symbol Lookup
 */

#ifndef HW_CONTEXT_H
#define HW_CONTEXT_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "hw/iigs_hardware.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Video Mode Enumeration
 *===========================================================================*/

/**
 * Video mode classification
 */
typedef enum {
    VIDEO_MODE_TEXT40,      /* 40-column text */
    VIDEO_MODE_TEXT80,      /* 80-column text */
    VIDEO_MODE_LORES,       /* Lo-res graphics */
    VIDEO_MODE_DLORES,      /* Double lo-res graphics */
    VIDEO_MODE_HIRES,       /* Hi-res graphics */
    VIDEO_MODE_DHIRES,      /* Double hi-res graphics */
    VIDEO_MODE_SHR_320,     /* Super hi-res 320 mode */
    VIDEO_MODE_SHR_640,     /* Super hi-res 640 mode */
    VIDEO_MODE_UNKNOWN      /* Unknown/indeterminate */
} video_mode_t;

/*===========================================================================
 * Memory State
 *===========================================================================*/

/**
 * Memory banking and switch state
 */
typedef struct {
    bool store_80;          /* 80STORE enabled ($C001) */
    bool read_aux;          /* RAMRD - read from aux ($C003) */
    bool write_aux;         /* RAMWRT - write to aux ($C005) */
    bool int_cxrom;         /* INTCXROM - internal slot ROM ($C006) */
    bool slotc3rom;         /* SLOTC3ROM - slot 3 ROM ($C00B) */
    bool altzp;             /* ALTZP - alt zero page ($C009) */
    bool lc_bank2;          /* Language card bank 2 selected */
    bool lc_read_ram;       /* LC read from RAM (vs ROM) */
    bool lc_write_ram;      /* LC write to RAM enabled */
    bool lc_prewrite;       /* LC pre-write latch (need 2 accesses) */
} hw_memory_state_t;

/*===========================================================================
 * Video State
 *===========================================================================*/

/**
 * Video mode and display state
 */
typedef struct {
    bool text;              /* Text mode ($C051) */
    bool mixed;             /* Mixed mode ($C053) */
    bool page2;             /* Page 2 display ($C055) */
    bool hires;             /* Hi-res mode ($C057) */
    bool col80;             /* 80-column mode ($C00D) */
    bool altchar;           /* Alternate charset ($C00F) */
    bool double_res;        /* Double resolution ($C05E sets, $C05F clears) */
    bool super_hires;       /* Super hi-res enabled ($C029 bit 7) */
    bool linear_shr;        /* SHR screen memory linearised ($C029 bit 6) */
    /* Ledger DSM-15.  320 vs 640 is NOT a soft-switch bit: it is per-scanline
     * in the SCB (shr_regs.h SCB_640_MODE 0x80).  This used to be set from
     * $C029 bit 0, which the verified reference gives as the bank latch
     * inhibit -- an unrelated bit.  Nothing on the soft-switch path can set
     * it now; a caller that knows the SCB may still do so. */
    bool shr_640;           /* SHR 640 mode (vs 320) -- from the SCB, not $C029 */
    uint8_t text_fg;        /* Text foreground color */
    uint8_t text_bg;        /* Text background color */
    uint8_t border;         /* Border color */
    video_mode_t mode;      /* Computed video mode */
} hw_video_state_t;

/*===========================================================================
 * Disk State
 *===========================================================================*/

/**
 * IWM disk controller state
 */
typedef struct {
    bool motor_on;          /* Drive motor on ($C0E9) */
    uint8_t drive;          /* Selected drive (0 or 1) */
    bool q6;                /* Q6 latch state */
    bool q7;                /* Q7 latch state */
    bool write_mode;        /* Write mode active (Q6=0, Q7=1) */
    uint8_t phase;          /* Current stepper phase (0-3) */
    uint8_t phase_bits;     /* Phase enable bits */
    uint32_t motor_on_pc;   /* PC where motor was turned on */
} hw_disk_state_t;

/*===========================================================================
 * Audio State
 *===========================================================================*/

/**
 * Audio subsystem state (speaker + DOC)
 */
typedef struct {
    bool speaker_toggled;   /* Speaker was accessed this pass */
    uint32_t last_speaker_pc; /* PC of last speaker access */
    uint32_t speaker_count; /* Speaker access count */
    bool doc_enabled;       /* Ensoniq DOC enabled */
    bool doc_busy;          /* DOC busy flag */
    uint8_t doc_volume;     /* DOC volume level */
    bool doc_ram_access;    /* DOC RAM access mode */
    uint16_t doc_addr;      /* DOC address register */
} hw_audio_state_t;

/*===========================================================================
 * ADB State
 *===========================================================================*/

/**
 * Apple Desktop Bus state
 */
typedef struct {
    uint8_t status;         /* ADB status register */
    uint8_t modifiers;      /* Keyboard modifier keys */
    bool mouse_down;        /* Mouse button state */
    bool data_pending;      /* Data waiting to be read */
} hw_adb_state_t;

/*===========================================================================
 * Access History
 *===========================================================================*/

/**
 * Single I/O access record
 */
typedef struct {
    uint32_t pc;            /* PC of access */
    uint16_t addr;          /* I/O address accessed */
    uint8_t value;          /* Value read/written */
    bool is_write;          /* true=write, false=read */
    uint8_t opcode;         /* Opcode that caused access */
} hw_access_t;

#define HW_HISTORY_SIZE 64  /* Number of history entries */

/*===========================================================================
 * Complete Hardware Context
 *===========================================================================*/

/**
 * Complete hardware context structure
 */
typedef struct {
    /* Subsystem states */
    hw_memory_state_t memory;
    hw_video_state_t video;
    hw_disk_state_t disk;
    hw_audio_state_t audio;
    hw_adb_state_t adb;

    /* CPU mode */
    bool emulation_mode;    /* 65816 emulation mode */
    bool fast_mode;         /* IIgs fast mode (2.8 MHz) */

    /* Shadow register */
    uint8_t shadow_reg;     /* $C035 shadow register */

    /* Speed register */
    uint8_t speed_reg;      /* $C036 speed register */

    /* Access history (circular buffer) */
    hw_access_t history[HW_HISTORY_SIZE];
    int history_head;       /* Next write position */
    int history_count;      /* Number of valid entries */

    /* Statistics */
    uint32_t total_io_reads;
    uint32_t total_io_writes;
    uint32_t subsys_accesses[IIGS_SUBSYS_COUNT];
} hw_context_t;

/*===========================================================================
 * Lifecycle Functions
 *===========================================================================*/

/**
 * Initialize hardware context to power-on state
 */
void hwctx_init(hw_context_t *ctx);

/**
 * Reset hardware context to default state
 */
void hwctx_reset(hw_context_t *ctx);

/*===========================================================================
 * State Update Functions
 *===========================================================================*/

/**
 * Process an I/O access and update state
 *
 * @param ctx Hardware context
 * @param pc Program counter of access
 * @param addr I/O address ($C0xx)
 * @param value Value read or written
 * @param is_write true for write, false for read
 * @param opcode Opcode that caused access
 * @return Subsystem that was affected
 */
iigs_subsystem_t hwctx_update(hw_context_t *ctx, uint32_t pc,
                               uint16_t addr, uint8_t value,
                               bool is_write, uint8_t opcode);

/**
 * Update memory banking state
 * @return true if state changed
 */
bool hwctx_update_memory(hw_context_t *ctx, uint16_t addr, bool is_write);

/**
 * Update video mode state
 * @return true if state changed
 */
bool hwctx_update_video(hw_context_t *ctx, uint16_t addr, uint8_t value, bool is_write);

/**
 * Update disk controller state
 * @return true if state changed
 */
bool hwctx_update_disk(hw_context_t *ctx, uint16_t addr, bool is_write);

/**
 * Update audio state
 */
void hwctx_update_audio(hw_context_t *ctx, uint16_t addr, uint8_t value, bool is_write);

/**
 * Update ADB state
 */
void hwctx_update_adb(hw_context_t *ctx, uint16_t addr, uint8_t value, bool is_write);

/*===========================================================================
 * History Functions
 *===========================================================================*/

/**
 * Add access to history buffer
 */
void hwctx_add_history(hw_context_t *ctx, uint32_t pc, uint16_t addr,
                       uint8_t value, bool is_write, uint8_t opcode);

/**
 * Get history entry (0 = most recent)
 * @return Pointer to entry, or NULL if index out of range
 */
const hw_access_t *hwctx_get_history(const hw_context_t *ctx, int index);

/**
 * Clear history buffer
 */
void hwctx_clear_history(hw_context_t *ctx);

/*===========================================================================
 * Pattern Detection Functions
 *===========================================================================*/

/**
 * Detect keyboard read pattern (KBD then KBDSTRB)
 */
bool hwctx_detect_keyread(const hw_context_t *ctx);

/**
 * Detect disk read sequence
 */
bool hwctx_detect_diskread(const hw_context_t *ctx);

/**
 * Detect disk write sequence
 */
bool hwctx_detect_diskwrite(const hw_context_t *ctx);

/**
 * Detect sound initialization pattern
 */
bool hwctx_detect_sound_init(const hw_context_t *ctx);

/**
 * Detect VBL wait loop pattern
 */
bool hwctx_detect_vbl_wait(const hw_context_t *ctx);

/**
 * Detect video mode change sequence
 */
bool hwctx_detect_video_mode_change(const hw_context_t *ctx);

/**
 * Detect language card setup sequence
 */
bool hwctx_detect_lc_setup(const hw_context_t *ctx);

/*===========================================================================
 * State Query Functions
 *===========================================================================*/

/**
 * Check if speaker was recently toggled
 */
bool hwctx_speaker_active(const hw_context_t *ctx);

/**
 * Clear speaker activity flag
 */
void hwctx_clear_speaker(hw_context_t *ctx);

/**
 * Check if disk motor is on
 */
bool hwctx_disk_motor_on(const hw_context_t *ctx);

/**
 * Get selected disk drive (0 or 1)
 */
int hwctx_disk_drive(const hw_context_t *ctx);

/**
 * Get current video mode
 */
video_mode_t hwctx_get_video_mode(const hw_context_t *ctx);

/**
 * Get video mode as string
 */
const char *hwctx_video_mode_str(const hw_context_t *ctx);

/**
 * Get memory state description
 * @return Number of characters written
 */
int hwctx_memory_str(const hw_context_t *ctx, char *buf, size_t buflen);

/**
 * Check if in emulation mode
 */
bool hwctx_is_emulation_mode(const hw_context_t *ctx);

/**
 * Check if running at fast speed
 */
bool hwctx_is_fast_mode(const hw_context_t *ctx);

/*===========================================================================
 * Utility Functions
 *===========================================================================*/

/**
 * Get name for video mode
 */
const char *hwctx_video_mode_name(video_mode_t mode);

/**
 * Compute effective video mode from state
 */
video_mode_t hwctx_compute_video_mode(const hw_video_state_t *video);

/**
 * Get subsystem access count
 */
uint32_t hwctx_get_subsys_count(const hw_context_t *ctx, iigs_subsystem_t subsys);

/**
 * Format context summary for debug output
 * @return Number of characters written
 */
int hwctx_format_summary(const hw_context_t *ctx, char *buf, size_t buflen);

#ifdef __cplusplus
}
#endif

#endif /* HW_CONTEXT_H */
