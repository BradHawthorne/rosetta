/**
 * @file hw_context.c
 * @brief Apple IIgs Hardware Context State Tracker Implementation
 *
 * Implements state tracking for IIgs hardware subsystems including
 * memory banking, video modes, disk controller, and audio.
 *
 * Part of Rosetta v2 Phase 2: State Tracking & Symbol Lookup
 */

#include <string.h>
#include <stdio.h>
#include "hw_context.h"
#include "hw/softswitch_regs.h"
#include "hw/io_patterns.h"

/*===========================================================================
 * Video Mode Names
 *===========================================================================*/

static const char *video_mode_names[] = {
    "TEXT40",
    "TEXT80",
    "LORES",
    "DLORES",
    "HIRES",
    "DHIRES",
    "SHR320",
    "SHR640",
    "UNKNOWN"
};

/* Forward declarations */
static void hwctx_update_lc_state(hw_context_t *ctx, uint16_t addr);

/*===========================================================================
 * Lifecycle Functions
 *===========================================================================*/

void hwctx_init(hw_context_t *ctx) {
    if (!ctx) return;
    memset(ctx, 0, sizeof(*ctx));

    /* Set default power-on state */
    ctx->memory.lc_bank2 = true;        /* Bank 2 selected by default */
    ctx->video.text = true;             /* Start in text mode */
    ctx->video.mode = VIDEO_MODE_TEXT40;
    ctx->emulation_mode = true;         /* 65816 starts in emulation mode */
    ctx->fast_mode = false;             /* Start slow (1 MHz) */
}

void hwctx_reset(hw_context_t *ctx) {
    if (!ctx) return;

    /* Preserve statistics but reset state */
    uint32_t reads = ctx->total_io_reads;
    uint32_t writes = ctx->total_io_writes;

    hwctx_init(ctx);

    ctx->total_io_reads = reads;
    ctx->total_io_writes = writes;
}

/*===========================================================================
 * Main Update Function
 *===========================================================================*/

iigs_subsystem_t hwctx_update(hw_context_t *ctx, uint32_t pc,
                               uint16_t addr, uint8_t value,
                               bool is_write, uint8_t opcode) {
    if (!ctx) return IIGS_SUBSYS_UNKNOWN;

    /* Update statistics */
    if (is_write) {
        ctx->total_io_writes++;
    } else {
        ctx->total_io_reads++;
    }

    /* Add to history */
    hwctx_add_history(ctx, pc, addr, value, is_write, opcode);

    /* Classify and update appropriate subsystem */
    iigs_subsystem_t subsys = io_patterns_get_subsystem(addr);
    if (subsys < IIGS_SUBSYS_COUNT) {
        ctx->subsys_accesses[subsys]++;
    }

    switch (subsys) {
        case IIGS_SUBSYS_MEMORY:
        case IIGS_SUBSYS_LANGUAGE_CARD:
            hwctx_update_memory(ctx, addr, is_write);
            break;

        case IIGS_SUBSYS_VIDEO:
        case IIGS_SUBSYS_SHR:
            hwctx_update_video(ctx, addr, value, is_write);
            break;

        case IIGS_SUBSYS_IWM:
            hwctx_update_disk(ctx, addr, is_write);
            break;

        case IIGS_SUBSYS_SPEAKER:
        case IIGS_SUBSYS_DOC:
            hwctx_update_audio(ctx, addr, value, is_write);
            break;

        case IIGS_SUBSYS_ADB:
        case IIGS_SUBSYS_KEYBOARD:
            hwctx_update_adb(ctx, addr, value, is_write);
            /* $C000 is dual-purpose: keyboard read / 80STORE off write */
            if (addr == SS_80STORECLR && is_write) {
                hwctx_update_memory(ctx, addr, is_write);
            }
            break;

        case IIGS_SUBSYS_MEGA2:
            /* Handle speed register */
            if (addr == SPEED && is_write) {
                ctx->speed_reg = value;
                ctx->fast_mode = (value & 0x80) != 0;
            }
            break;

        case IIGS_SUBSYS_SHADOW:
            if (addr == SHADOW && is_write) {
                ctx->shadow_reg = value;
            }
            break;

        /* Ledger DSM-15.  There was no case for either of these, so they fell to
         * `default: break;`.  io_patterns.c classifies $C006/$C007/$C00A/$C00B as
         * ROM and $C034 as CLOCK, which meant `memory.int_cxrom`, `memory.slotc3rom`
         * and `video.border` could never leave their initial values and roughly 45
         * lines of the two updaters were dead.  A missing switch case is invisible:
         * nothing warns, and the fields simply read as "not set" forever. */
        case IIGS_SUBSYS_ROM:
            hwctx_update_memory(ctx, addr, is_write);
            break;

        case IIGS_SUBSYS_CLOCK:
            /* $C034 is dual-purpose: high nibble clock control, low nibble border
             * colour.  The video updater owns the half that has a state field. */
            hwctx_update_video(ctx, addr, value, is_write);
            break;

        default:
            break;
    }

    return subsys;
}

/*===========================================================================
 * Memory State Update
 *===========================================================================*/

bool hwctx_update_memory(hw_context_t *ctx, uint16_t addr, bool is_write) {
    if (!ctx) return false;
    bool changed = false;

    switch (addr) {
        case SS_80STORECLR:  /* $C000 write */
            if (is_write && ctx->memory.store_80) {
                ctx->memory.store_80 = false;
                changed = true;
            }
            break;

        case SS_80STORESET:  /* $C001 */
            if (!ctx->memory.store_80) {
                ctx->memory.store_80 = true;
                changed = true;
            }
            break;

        case RDMAINRAM:  /* $C002 */
            if (ctx->memory.read_aux) {
                ctx->memory.read_aux = false;
                changed = true;
            }
            break;

        case RDCARDRAM:  /* $C003 */
            if (!ctx->memory.read_aux) {
                ctx->memory.read_aux = true;
                changed = true;
            }
            break;

        case WRMAINRAM:  /* $C004 */
            if (ctx->memory.write_aux) {
                ctx->memory.write_aux = false;
                changed = true;
            }
            break;

        case WRCARDRAM:  /* $C005 */
            if (!ctx->memory.write_aux) {
                ctx->memory.write_aux = true;
                changed = true;
            }
            break;

        case SETINTCXROM:  /* $C006 */
            if (!ctx->memory.int_cxrom) {
                ctx->memory.int_cxrom = true;
                changed = true;
            }
            break;

        case SETSLOTCXROM:  /* $C007 */
            if (ctx->memory.int_cxrom) {
                ctx->memory.int_cxrom = false;
                changed = true;
            }
            break;

        case SETSTDZP:  /* $C008 */
            if (ctx->memory.altzp) {
                ctx->memory.altzp = false;
                changed = true;
            }
            break;

        case SETALTZP:  /* $C009 */
            if (!ctx->memory.altzp) {
                ctx->memory.altzp = true;
                changed = true;
            }
            break;

        case SETINTC3ROM:  /* $C00A */
            if (ctx->memory.slotc3rom) {
                ctx->memory.slotc3rom = false;
                changed = true;
            }
            break;

        case SETSLOTC3ROM:  /* $C00B */
            if (!ctx->memory.slotc3rom) {
                ctx->memory.slotc3rom = true;
                changed = true;
            }
            break;

        /* Language card switches */
        case LCBANK2_RDRAM:   /* $C080 */
        case LCBANK2_RDROM:   /* $C081 */
        case LCBANK2_RDROM2:  /* $C082 */
        case LCBANK2_RWRAM:   /* $C083 */
            ctx->memory.lc_bank2 = true;
            hwctx_update_lc_state(ctx, addr);
            changed = true;
            break;

        case LCBANK1_RDRAM:   /* $C088 */
        case LCBANK1_RDROM:   /* $C089 */
        case LCBANK1_RDROM2:  /* $C08A */
        case LCBANK1_RWRAM:   /* $C08B */
            ctx->memory.lc_bank2 = false;
            hwctx_update_lc_state(ctx, addr);
            changed = true;
            break;
    }

    return changed;
}

/* Helper to update language card read/write state */
static void hwctx_update_lc_state(hw_context_t *ctx, uint16_t addr) {
    uint8_t mode = addr & 0x03;

    switch (mode) {
        case 0:  /* Read RAM, no write */
            ctx->memory.lc_read_ram = true;
            if (ctx->memory.lc_prewrite) {
                ctx->memory.lc_write_ram = false;
            }
            ctx->memory.lc_prewrite = false;
            break;

        case 1:  /* Read ROM, write RAM (first access arms) */
            ctx->memory.lc_read_ram = false;
            if (ctx->memory.lc_prewrite) {
                ctx->memory.lc_write_ram = true;
            }
            ctx->memory.lc_prewrite = true;
            break;

        case 2:  /* Read ROM, no write */
            ctx->memory.lc_read_ram = false;
            ctx->memory.lc_write_ram = false;
            ctx->memory.lc_prewrite = false;
            break;

        case 3:  /* Read/write RAM (first access arms) */
            ctx->memory.lc_read_ram = true;
            if (ctx->memory.lc_prewrite) {
                ctx->memory.lc_write_ram = true;
            }
            ctx->memory.lc_prewrite = true;
            break;
    }
}

/*===========================================================================
 * Video State Update
 *===========================================================================*/

bool hwctx_update_video(hw_context_t *ctx, uint16_t addr, uint8_t value, bool is_write) {
    if (!ctx) return false;
    bool changed = false;

    switch (addr) {
        case CLR80VID:  /* $C00C */
            if (ctx->video.col80) {
                ctx->video.col80 = false;
                changed = true;
            }
            break;

        case SET80VID:  /* $C00D */
            if (!ctx->video.col80) {
                ctx->video.col80 = true;
                changed = true;
            }
            break;

        case CLRALTCHAR:  /* $C00E */
            if (ctx->video.altchar) {
                ctx->video.altchar = false;
                changed = true;
            }
            break;

        case SETALTCHAR:  /* $C00F */
            if (!ctx->video.altchar) {
                ctx->video.altchar = true;
                changed = true;
            }
            break;

        case TBCOLOR:  /* $C022 - Text color */
            if (is_write) {
                ctx->video.text_fg = (value >> 4) & 0x0F;
                ctx->video.text_bg = value & 0x0F;
                changed = true;
            }
            break;

        case NEWVIDEO:  /* $C029 - NEWVIDEO */
            if (is_write) {
                ctx->video.super_hires = (value & 0x80) != 0;
                /* Ledger DSM-15.  `shr_640 = value & 0x01` was wrong twice over.
                 * IO_REGISTER_REFERENCE.md:105-115, marked VERIFIED against the
                 * Apple IIGS Hardware Reference, gives bit 0 as the BANK LATCH
                 * INHIBIT -- and 320/640 is not a register bit at all: it is
                 * per-scanline in the SCB (shr_regs.h SCB_640_MODE 0x80).  So a
                 * program that set the bank latch was reported as 640 mode, and
                 * one in real 640 mode was reported as 320.  There is nothing at
                 * $C029 to read it from; leave the field alone rather than
                 * setting it from an unrelated bit. */
                ctx->video.linear_shr = (value & 0x40) != 0;
                changed = true;
            }
            break;

        case BORDCOLOR:  /* $C034 - Border color */
            if (is_write) {
                ctx->video.border = value & 0x0F;
                changed = true;
            }
            break;

        case TXTCLR:  /* $C050 - Graphics mode */
            if (ctx->video.text) {
                ctx->video.text = false;
                changed = true;
            }
            break;

        case TXTSET:  /* $C051 - Text mode */
            if (!ctx->video.text) {
                ctx->video.text = true;
                changed = true;
            }
            break;

        case MIXCLR:  /* $C052 - Full screen */
            if (ctx->video.mixed) {
                ctx->video.mixed = false;
                changed = true;
            }
            break;

        case MIXSET:  /* $C053 - Mixed mode */
            if (!ctx->video.mixed) {
                ctx->video.mixed = true;
                changed = true;
            }
            break;

        case LOWSCR:  /* $C054 - Page 1 */
            if (ctx->video.page2) {
                ctx->video.page2 = false;
                changed = true;
            }
            break;

        case HISCR:  /* $C055 - Page 2 */
            if (!ctx->video.page2) {
                ctx->video.page2 = true;
                changed = true;
            }
            break;

        case LORES:  /* $C056 - Lo-res */
            if (ctx->video.hires) {
                ctx->video.hires = false;
                changed = true;
            }
            break;

        case HIRES:  /* $C057 - Hi-res */
            if (!ctx->video.hires) {
                ctx->video.hires = true;
                changed = true;
            }
            break;

        case DHIRESCLR:  /* $C05E - Double hi-res off */
            if (ctx->video.double_res) {
                ctx->video.double_res = false;
                changed = true;
            }
            break;

        case DHIRESSET:  /* $C05F - Double hi-res on */
            if (!ctx->video.double_res) {
                ctx->video.double_res = true;
                changed = true;
            }
            break;
    }

    if (changed) {
        ctx->video.mode = hwctx_compute_video_mode(&ctx->video);
    }

    return changed;
}

/*===========================================================================
 * Disk State Update
 *===========================================================================*/

bool hwctx_update_disk(hw_context_t *ctx, uint16_t addr, bool is_write) {
    if (!ctx) return false;
    bool changed = false;
    (void)is_write;  /* All IWM accesses are strobes */

    switch (addr) {
        /* Phase control */
        case IWM_PH0OFF:  /* $C0E0 */
            if (ctx->disk.phase_bits & 0x01) {
                ctx->disk.phase_bits &= ~0x01;
                changed = true;
            }
            break;
        case IWM_PH0ON:  /* $C0E1 */
            if (!(ctx->disk.phase_bits & 0x01)) {
                ctx->disk.phase_bits |= 0x01;
                changed = true;
            }
            break;
        case IWM_PH1OFF:  /* $C0E2 */
            if (ctx->disk.phase_bits & 0x02) {
                ctx->disk.phase_bits &= ~0x02;
                changed = true;
            }
            break;
        case IWM_PH1ON:  /* $C0E3 */
            if (!(ctx->disk.phase_bits & 0x02)) {
                ctx->disk.phase_bits |= 0x02;
                changed = true;
            }
            break;
        case IWM_PH2OFF:  /* $C0E4 */
            if (ctx->disk.phase_bits & 0x04) {
                ctx->disk.phase_bits &= ~0x04;
                changed = true;
            }
            break;
        case IWM_PH2ON:  /* $C0E5 */
            if (!(ctx->disk.phase_bits & 0x04)) {
                ctx->disk.phase_bits |= 0x04;
                changed = true;
            }
            break;
        case IWM_PH3OFF:  /* $C0E6 */
            if (ctx->disk.phase_bits & 0x08) {
                ctx->disk.phase_bits &= ~0x08;
                changed = true;
            }
            break;
        case IWM_PH3ON:  /* $C0E7 */
            if (!(ctx->disk.phase_bits & 0x08)) {
                ctx->disk.phase_bits |= 0x08;
                changed = true;
            }
            break;

        /* Motor control */
        case IWM_MOTOR_OFF:  /* $C0E8 */
            if (ctx->disk.motor_on) {
                ctx->disk.motor_on = false;
                changed = true;
            }
            break;
        case IWM_MOTOR_ON:  /* $C0E9 */
            if (!ctx->disk.motor_on) {
                ctx->disk.motor_on = true;
                changed = true;
            }
            break;

        /* Drive select */
        case IWM_DRIVE1:  /* $C0EA */
            if (ctx->disk.drive != 0) {
                ctx->disk.drive = 0;
                changed = true;
            }
            break;
        case IWM_DRIVE2:  /* $C0EB */
            if (ctx->disk.drive != 1) {
                ctx->disk.drive = 1;
                changed = true;
            }
            break;

        /* Q6/Q7 latches */
        case IWM_Q6L:  /* $C0EC */
            if (ctx->disk.q6) {
                ctx->disk.q6 = false;
                changed = true;
            }
            break;
        case IWM_Q6H:  /* $C0ED */
            if (!ctx->disk.q6) {
                ctx->disk.q6 = true;
                changed = true;
            }
            break;
        case IWM_Q7L:  /* $C0EE */
            if (ctx->disk.q7) {
                ctx->disk.q7 = false;
                changed = true;
            }
            break;
        case IWM_Q7H:  /* $C0EF */
            if (!ctx->disk.q7) {
                ctx->disk.q7 = true;
                changed = true;
            }
            break;
    }

    /* Update write mode based on Q6/Q7 */
    ctx->disk.write_mode = (!ctx->disk.q6 && ctx->disk.q7);

    return changed;
}

/*===========================================================================
 * Audio State Update
 *===========================================================================*/

void hwctx_update_audio(hw_context_t *ctx, uint16_t addr, uint8_t value, bool is_write) {
    if (!ctx) return;

    switch (addr) {
        case SPKR:  /* $C030 */
            ctx->audio.speaker_toggled = true;
            ctx->audio.speaker_count++;
            break;

        case SOUNDCTL:  /* $C03C */
            if (is_write) {
                ctx->audio.doc_volume = value & 0x0F;
                ctx->audio.doc_ram_access = (value & 0x80) != 0;
            } else {
                ctx->audio.doc_busy = (value & 0x40) != 0;
            }
            break;

        case SOUNDDATA:  /* $C03D */
            ctx->audio.doc_enabled = true;
            break;

        case SOUNDADRL:  /* $C03E */
            if (is_write) {
                ctx->audio.doc_addr = (ctx->audio.doc_addr & 0xFF00) | value;
            }
            break;

        case SOUNDADRH:  /* $C03F */
            if (is_write) {
                ctx->audio.doc_addr = (ctx->audio.doc_addr & 0x00FF) | ((uint16_t)value << 8);
            }
            break;
    }
}

/*===========================================================================
 * ADB State Update
 *===========================================================================*/

void hwctx_update_adb(hw_context_t *ctx, uint16_t addr, uint8_t value, bool is_write) {
    if (!ctx) return;

    switch (addr) {
        case KEYMODREG:  /* $C025 */
            if (!is_write) {
                ctx->adb.modifiers = value;
            }
            break;

        case KMSTATUS:  /* $C027 */
            ctx->adb.status = value;
            ctx->adb.mouse_down = (value & 0x40) != 0;
            ctx->adb.data_pending = (value & 0x80) != 0;
            break;
    }
}

/*===========================================================================
 * History Functions
 *===========================================================================*/

void hwctx_add_history(hw_context_t *ctx, uint32_t pc, uint16_t addr,
                       uint8_t value, bool is_write, uint8_t opcode) {
    if (!ctx) return;

    hw_access_t *entry = &ctx->history[ctx->history_head];
    entry->pc = pc;
    entry->addr = addr;
    entry->value = value;
    entry->is_write = is_write;
    entry->opcode = opcode;

    ctx->history_head = (ctx->history_head + 1) % HW_HISTORY_SIZE;
    if (ctx->history_count < HW_HISTORY_SIZE) {
        ctx->history_count++;
    }
}

const hw_access_t *hwctx_get_history(const hw_context_t *ctx, int index) {
    if (!ctx || index < 0 || index >= ctx->history_count) {
        return NULL;
    }

    /* Index 0 = most recent */
    int actual = (ctx->history_head - 1 - index + HW_HISTORY_SIZE) % HW_HISTORY_SIZE;
    return &ctx->history[actual];
}

void hwctx_clear_history(hw_context_t *ctx) {
    if (!ctx) return;
    ctx->history_head = 0;
    ctx->history_count = 0;
}

/*===========================================================================
 * Pattern Detection Functions
 *===========================================================================*/

bool hwctx_detect_keyread(const hw_context_t *ctx) {
    if (!ctx || ctx->history_count < 2) return false;

    const hw_access_t *h0 = hwctx_get_history(ctx, 0);
    const hw_access_t *h1 = hwctx_get_history(ctx, 1);

    if (!h0 || !h1) return false;

    /* Pattern: Read $C000 (KBD) then access $C010 (KBDSTRB) */
    return (h1->addr == 0xC000 && !h1->is_write &&
            h0->addr == 0xC010);
}

bool hwctx_detect_diskread(const hw_context_t *ctx) {
    if (!ctx) return false;

    /* Disk read: motor on, Q6=0, Q7=0 */
    return ctx->disk.motor_on && !ctx->disk.q6 && !ctx->disk.q7;
}

bool hwctx_detect_diskwrite(const hw_context_t *ctx) {
    if (!ctx) return false;

    /* Disk write: motor on, Q6=0, Q7=1 */
    return ctx->disk.motor_on && !ctx->disk.q6 && ctx->disk.q7;
}

bool hwctx_detect_sound_init(const hw_context_t *ctx) {
    if (!ctx || ctx->history_count < 3) return false;

    /* Look for DOC initialization: writes to $C03C, $C03E, $C03F */
    int doc_writes = 0;
    for (int i = 0; i < ctx->history_count && i < 10; i++) {
        const hw_access_t *h = hwctx_get_history(ctx, i);
        if (h && h->is_write && h->addr >= 0xC03C && h->addr <= 0xC03F) {
            doc_writes++;
        }
    }
    return doc_writes >= 3;
}

bool hwctx_detect_vbl_wait(const hw_context_t *ctx) {
    if (!ctx || ctx->history_count < 2) return false;

    /* Look for repeated VBL reads */
    int vbl_reads = 0;
    for (int i = 0; i < ctx->history_count && i < 5; i++) {
        const hw_access_t *h = hwctx_get_history(ctx, i);
        if (h && h->addr == 0xC019 && !h->is_write) {
            vbl_reads++;
        }
    }
    return vbl_reads >= 2;
}

bool hwctx_detect_video_mode_change(const hw_context_t *ctx) {
    if (!ctx || ctx->history_count < 2) return false;

    /* Look for video switch accesses */
    for (int i = 0; i < ctx->history_count && i < 5; i++) {
        const hw_access_t *h = hwctx_get_history(ctx, i);
        if (h && h->addr >= 0xC050 && h->addr <= 0xC05F) {
            return true;
        }
    }
    return false;
}

bool hwctx_detect_lc_setup(const hw_context_t *ctx) {
    if (!ctx || ctx->history_count < 2) return false;

    /* Look for language card switch accesses */
    int lc_accesses = 0;
    for (int i = 0; i < ctx->history_count && i < 5; i++) {
        const hw_access_t *h = hwctx_get_history(ctx, i);
        if (h && h->addr >= 0xC080 && h->addr <= 0xC08F) {
            lc_accesses++;
        }
    }
    return lc_accesses >= 2;
}

/*===========================================================================
 * State Query Functions
 *===========================================================================*/

bool hwctx_speaker_active(const hw_context_t *ctx) {
    return ctx ? ctx->audio.speaker_toggled : false;
}

void hwctx_clear_speaker(hw_context_t *ctx) {
    if (ctx) ctx->audio.speaker_toggled = false;
}

bool hwctx_disk_motor_on(const hw_context_t *ctx) {
    return ctx ? ctx->disk.motor_on : false;
}

int hwctx_disk_drive(const hw_context_t *ctx) {
    return ctx ? ctx->disk.drive : 0;
}

video_mode_t hwctx_get_video_mode(const hw_context_t *ctx) {
    return ctx ? ctx->video.mode : VIDEO_MODE_UNKNOWN;
}

const char *hwctx_video_mode_str(const hw_context_t *ctx) {
    if (!ctx) return "UNKNOWN";
    return hwctx_video_mode_name(ctx->video.mode);
}

int hwctx_memory_str(const hw_context_t *ctx, char *buf, size_t buflen) {
    if (!ctx || !buf || buflen == 0) return 0;

    return snprintf(buf, buflen,
        "80STORE=%d RAMRD=%d RAMWRT=%d ALTZP=%d LC_BANK=%d LC_RD=%d LC_WR=%d",
        ctx->memory.store_80,
        ctx->memory.read_aux,
        ctx->memory.write_aux,
        ctx->memory.altzp,
        ctx->memory.lc_bank2 ? 2 : 1,
        ctx->memory.lc_read_ram,
        ctx->memory.lc_write_ram);
}

bool hwctx_is_emulation_mode(const hw_context_t *ctx) {
    return ctx ? ctx->emulation_mode : true;
}

bool hwctx_is_fast_mode(const hw_context_t *ctx) {
    return ctx ? ctx->fast_mode : false;
}

/*===========================================================================
 * Utility Functions
 *===========================================================================*/

const char *hwctx_video_mode_name(video_mode_t mode) {
    if (mode >= 0 && mode < sizeof(video_mode_names) / sizeof(video_mode_names[0])) {
        return video_mode_names[mode];
    }
    return "UNKNOWN";
}

video_mode_t hwctx_compute_video_mode(const hw_video_state_t *video) {
    if (!video) return VIDEO_MODE_UNKNOWN;

    /* Super Hi-Res overrides all.  Ledger DSM-15: `shr_640` is no longer fed by
     * $C029 bit 0 (the bank latch inhibit), so an SHR program now reports
     * SHR_320 unless a caller has supplied the SCB.  That is a HONEST default:
     * before, the answer was 320 or 640 according to a bit that means neither. */
    if (video->super_hires) {
        return video->shr_640 ? VIDEO_MODE_SHR_640 : VIDEO_MODE_SHR_320;
    }

    /* Text mode */
    if (video->text) {
        return video->col80 ? VIDEO_MODE_TEXT80 : VIDEO_MODE_TEXT40;
    }

    /* Graphics modes */
    if (video->hires) {
        if (video->double_res && video->col80) {
            return VIDEO_MODE_DHIRES;
        }
        return VIDEO_MODE_HIRES;
    } else {
        if (video->double_res && video->col80) {
            return VIDEO_MODE_DLORES;
        }
        return VIDEO_MODE_LORES;
    }
}

uint32_t hwctx_get_subsys_count(const hw_context_t *ctx, iigs_subsystem_t subsys) {
    if (!ctx || subsys >= IIGS_SUBSYS_COUNT) return 0;
    return ctx->subsys_accesses[subsys];
}

int hwctx_format_summary(const hw_context_t *ctx, char *buf, size_t buflen) {
    if (!ctx || !buf || buflen == 0) return 0;

    return snprintf(buf, buflen,
        "Video: %s | Memory: 80STORE=%d RAMRD=%d RAMWRT=%d | "
        "Disk: Motor=%d Drive=%d | Audio: Spkr=%d DOC=%d | "
        "Speed: %s",
        hwctx_video_mode_str(ctx),
        ctx->memory.store_80,
        ctx->memory.read_aux,
        ctx->memory.write_aux,
        ctx->disk.motor_on,
        ctx->disk.drive,
        ctx->audio.speaker_toggled,
        ctx->audio.doc_enabled,
        ctx->fast_mode ? "FAST" : "SLOW");
}
