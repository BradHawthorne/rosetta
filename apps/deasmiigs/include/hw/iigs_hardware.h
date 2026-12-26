/**
 * @file iigs_hardware.h
 * @brief Apple IIgs Hardware Reference - Master Header
 *
 * This is the master header for Apple IIgs hardware definitions.
 * It includes all subsystem headers and provides the subsystem
 * classification API.
 *
 * Part of Rosetta v2 Phase 1: IIgs Hardware Foundation
 */

#ifndef IIGS_HARDWARE_H
#define IIGS_HARDWARE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Subsystem Classification
 *===========================================================================*/

/**
 * IIgs hardware subsystem identifiers
 */
typedef enum {
    IIGS_SUBSYS_UNKNOWN = 0,    /* Unknown/unclassified */
    IIGS_SUBSYS_KEYBOARD,       /* Keyboard and strobe */
    IIGS_SUBSYS_SPEAKER,        /* Built-in speaker */
    IIGS_SUBSYS_DOC,            /* Ensoniq DOC sound chip */
    IIGS_SUBSYS_VGC,            /* Video Graphics Controller */
    IIGS_SUBSYS_SHR,            /* Super Hi-Res specific */
    IIGS_SUBSYS_MEMORY,         /* Memory management/bank switching */
    IIGS_SUBSYS_IWM,            /* Integrated Woz Machine (disk) */
    IIGS_SUBSYS_SMARTPORT,      /* SmartPort interface */
    IIGS_SUBSYS_ADB,            /* Apple Desktop Bus */
    IIGS_SUBSYS_JOYSTICK,       /* Joystick/paddle */
    IIGS_SUBSYS_SERIAL,         /* Serial communications */
    IIGS_SUBSYS_CLOCK,          /* Real-time clock */
    IIGS_SUBSYS_INTERRUPT,      /* Interrupt control */
    IIGS_SUBSYS_SHADOW,         /* Shadow register control */
    IIGS_SUBSYS_MEGA2,          /* Mega II chip */
    IIGS_SUBSYS_SLOT,           /* Slot I/O space */
    IIGS_SUBSYS_ROM,            /* ROM control */
    IIGS_SUBSYS_VIDEO,          /* General video switches */
    IIGS_SUBSYS_LANGUAGE_CARD,  /* Language card switches */
    IIGS_SUBSYS_COUNT           /* Number of subsystems */
} iigs_subsystem_t;

/**
 * Get human-readable name for subsystem
 */
const char *iigs_subsystem_name(iigs_subsystem_t subsys);

/**
 * Classify an I/O address to its subsystem
 *
 * @param addr The I/O address (typically $C000-$C0FF)
 * @return The subsystem that owns this address
 */
iigs_subsystem_t iigs_classify_io_addr(uint16_t addr);

/*===========================================================================
 * I/O Register Flags
 *===========================================================================*/

#define IO_FLAG_READ        0x0001  /* Register can be read */
#define IO_FLAG_WRITE       0x0002  /* Register can be written */
#define IO_FLAG_STROBE      0x0004  /* Access triggers action (strobe) */
#define IO_FLAG_STATUS      0x0008  /* Returns status information */
#define IO_FLAG_AUDIO       0x0010  /* Audio-related register */
#define IO_FLAG_VIDEO       0x0020  /* Video-related register */
#define IO_FLAG_BANK_AFFECT 0x0040  /* Affects memory banking */
#define IO_FLAG_TIMING      0x0080  /* Timing-sensitive register */
#define IO_FLAG_ACTIVE_HIGH 0x0100  /* Bit 7 high = active/true */
#define IO_FLAG_ACTIVE_LOW  0x0200  /* Bit 7 low = active/true */
#define IO_FLAG_SHADOW      0x0400  /* Affected by shadowing */
#define IO_FLAG_IIGS_ONLY   0x0800  /* IIgs-specific (not on IIe) */

/*===========================================================================
 * Include Subsystem Headers
 *===========================================================================*/

#include "memory_map.h"
#include "softswitch_regs.h"
#include "shr_regs.h"
#include "iwm_swim_regs.h"
#include "doc_regs.h"
#include "adb_regs.h"
#include "mega2_regs.h"
#include "slot_regs.h"

/*===========================================================================
 * Inline Classification Function
 *===========================================================================*/

/**
 * Inline fast classification for common cases
 */
static inline iigs_subsystem_t iigs_classify_io_addr_fast(uint16_t addr) {
    /* Only handle $C0xx I/O space */
    if ((addr & 0xFF00) != 0xC000) {
        return IIGS_SUBSYS_UNKNOWN;
    }

    uint8_t reg = addr & 0xFF;

    /* Quick classification by address ranges */
    if (reg <= 0x0F) {
        /* $C000-$C00F: Keyboard/80COL switches */
        return (reg == 0x00 || reg == 0x10) ? IIGS_SUBSYS_KEYBOARD : IIGS_SUBSYS_MEMORY;
    }
    if (reg >= 0x10 && reg <= 0x1F) {
        /* $C010-$C01F: Keyboard strobe, various switches */
        return (reg == 0x10) ? IIGS_SUBSYS_KEYBOARD : IIGS_SUBSYS_VIDEO;
    }
    if (reg >= 0x20 && reg <= 0x2F) {
        /* $C020-$C02F: Tape, video, NEWVIDEO */
        if (reg == 0x29) return IIGS_SUBSYS_SHR;
        return IIGS_SUBSYS_VIDEO;
    }
    if (reg == 0x30) {
        /* $C030: Speaker */
        return IIGS_SUBSYS_SPEAKER;
    }
    if (reg >= 0x3C && reg <= 0x3F) {
        /* $C03C-$C03F: Ensoniq DOC */
        return IIGS_SUBSYS_DOC;
    }
    if (reg >= 0x50 && reg <= 0x5F) {
        /* $C050-$C05F: Video switches */
        return IIGS_SUBSYS_VIDEO;
    }
    if (reg >= 0x60 && reg <= 0x6F) {
        /* $C060-$C06F: Joystick/buttons */
        return IIGS_SUBSYS_JOYSTICK;
    }
    if (reg >= 0x70 && reg <= 0x7F) {
        /* $C070-$C07F: Paddle trigger, misc */
        return IIGS_SUBSYS_JOYSTICK;
    }
    if (reg >= 0x80 && reg <= 0x8F) {
        /* $C080-$C08F: Language card */
        return IIGS_SUBSYS_LANGUAGE_CARD;
    }
    if (reg >= 0xE0 && reg <= 0xEF) {
        /* $C0E0-$C0EF: IWM disk controller */
        return IIGS_SUBSYS_IWM;
    }

    /* Slot I/O ranges */
    if (reg >= 0x90 && reg <= 0x9F) return IIGS_SUBSYS_SLOT;  /* Slot 1 */
    if (reg >= 0xA0 && reg <= 0xAF) return IIGS_SUBSYS_SLOT;  /* Slot 2 */
    if (reg >= 0xB0 && reg <= 0xBF) return IIGS_SUBSYS_SLOT;  /* Slot 3 */
    if (reg >= 0xC0 && reg <= 0xCF) return IIGS_SUBSYS_SLOT;  /* Slot 4 */
    if (reg >= 0xD0 && reg <= 0xDF) return IIGS_SUBSYS_SLOT;  /* Slot 5 */
    if (reg >= 0xF0) return IIGS_SUBSYS_SLOT;  /* Slot 7 */

    return IIGS_SUBSYS_UNKNOWN;
}

#ifdef __cplusplus
}
#endif

#endif /* IIGS_HARDWARE_H */
