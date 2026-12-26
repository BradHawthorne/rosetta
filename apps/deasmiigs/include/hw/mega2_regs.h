/**
 * @file mega2_regs.h
 * @brief Apple IIgs Mega II Chip Definitions
 *
 * Defines registers and constants for the Mega II chip which provides
 * Apple IIe compatibility and some IIgs-specific control functions.
 *
 * Part of Rosetta v2 Phase 1: IIgs Hardware Foundation
 */

#ifndef MEGA2_REGS_H
#define MEGA2_REGS_H

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Video Control Registers
 *===========================================================================*/

#define MEGA2_MONOCOLOR     0xC021  /* Monochrome/color mode */
#define MEGA2_TBCOLOR       0xC022  /* Text foreground/background color */
#define MEGA2_VGC_INT       0xC023  /* VGC interrupt status */
#define MEGA2_NEWVIDEO      0xC029  /* New video mode register */
#define MEGA2_LANGSEL       0xC02B  /* Language select */
#define MEGA2_CHARROM       0xC02C  /* Character ROM bank select */
#define MEGA2_SLTROMSEL     0xC02D  /* Slot ROM select */
#define MEGA2_VERTCNT       0xC02E  /* Vertical line counter */
#define MEGA2_HORIZCNT      0xC02F  /* Horizontal position counter */
#define MEGA2_SPKR          0xC030  /* Speaker toggle */
#define MEGA2_DISKREG       0xC031  /* Disk mode/speed register */
#define MEGA2_SCANINT       0xC032  /* Scan line interrupt control */
#define MEGA2_CLOCKDATA     0xC033  /* Real-time clock data */
#define MEGA2_CLOCKCTL      0xC034  /* Clock control / Border color */
#define MEGA2_SHADOW        0xC035  /* Shadow register */
#define MEGA2_SPEED         0xC036  /* Speed control register */

/*===========================================================================
 * MONOCOLOR Register ($C021) Bits
 *===========================================================================*/

#define MONO_MONO_MODE      0x80    /* 1=Monochrome, 0=Color */

/*===========================================================================
 * TBCOLOR Register ($C022) Bits
 *===========================================================================*/

#define TBCOLOR_FG_MASK     0xF0    /* Foreground color (bits 4-7) */
#define TBCOLOR_BG_MASK     0x0F    /* Background color (bits 0-3) */
#define TBCOLOR_FG_SHIFT    4

/* Standard color values */
#define TBCOLOR_BLACK       0x00
#define TBCOLOR_DEEP_RED    0x01
#define TBCOLOR_DARK_BLUE   0x02
#define TBCOLOR_PURPLE      0x03
#define TBCOLOR_DARK_GREEN  0x04
#define TBCOLOR_DARK_GRAY   0x05
#define TBCOLOR_MEDIUM_BLUE 0x06
#define TBCOLOR_LIGHT_BLUE  0x07
#define TBCOLOR_BROWN       0x08
#define TBCOLOR_ORANGE      0x09
#define TBCOLOR_LIGHT_GRAY  0x0A
#define TBCOLOR_PINK        0x0B
#define TBCOLOR_GREEN       0x0C
#define TBCOLOR_YELLOW      0x0D
#define TBCOLOR_AQUA        0x0E
#define TBCOLOR_WHITE       0x0F

/*===========================================================================
 * VGC Interrupt Register ($C023) Bits
 *===========================================================================*/

#define VGC_INT_1SEC        0x20    /* 1-second interrupt flag */
#define VGC_INT_SCANLINE    0x40    /* Scanline interrupt flag */
#define VGC_INT_VBL         0x80    /* Vertical blank interrupt flag */

/* Interrupt enable bits (ORed with above for read) */
#define VGC_INT_1SEC_EN     0x04    /* 1-second interrupt enable */
#define VGC_INT_SCANLINE_EN 0x02    /* Scanline interrupt enable */
#define VGC_INT_VBL_EN      0x01    /* VBL interrupt enable */

/*===========================================================================
 * NEWVIDEO Register ($C029) Bits
 *===========================================================================*/

#define NEWVIDEO_SHR        0x80    /* Super hi-res mode enable */
#define NEWVIDEO_LINEAR     0x40    /* Linearize memory */
#define NEWVIDEO_BANK       0x20    /* Bank 1 for SHR */
#define NEWVIDEO_640        0x01    /* 640 mode (vs 320) */

/*===========================================================================
 * DISKREG Register ($C031) Bits
 *===========================================================================*/

#define DISK_35_SELECT      0x40    /* 3.5" drive select */
#define DISK_APPLE_MOTOR    0x80    /* Apple 5.25" motor on */

/*===========================================================================
 * SHADOW Register ($C035) Bits
 *===========================================================================*/

/* Shadow inhibit bits - 1 = inhibit shadowing */
#define SHADOW_IO           0x40    /* I/O space ($C000-$C0FF) */
#define SHADOW_LC_BANK2     0x20    /* Language card bank 2 */
#define SHADOW_LC_BANK1     0x10    /* Language card bank 1 */
#define SHADOW_HIRES2       0x08    /* Hi-res page 2 ($4000-$5FFF) */
#define SHADOW_HIRES1       0x04    /* Hi-res page 1 ($2000-$3FFF) */
#define SHADOW_TEXT2        0x02    /* Text page 2 ($0800-$0BFF) */
#define SHADOW_TEXT1        0x01    /* Text page 1 ($0400-$07FF) */

/* Shadow enable for auxiliary RAM */
#define SHADOW_AUX          0x80    /* Shadow auxiliary memory */

/*===========================================================================
 * SPEED Register ($C036) Bits
 *===========================================================================*/

#define SPEED_FAST          0x80    /* 1=Fast (2.8MHz), 0=Slow (1MHz) */
#define SPEED_ALL_SLOTS     0x10    /* Fast mode for all slots */
#define SPEED_SLOT7         0x08    /* Fast mode for slot 7 */
#define SPEED_SLOT6         0x04    /* Fast mode for slot 6 */
#define SPEED_SLOT5         0x02    /* Fast mode for slot 5 */
#define SPEED_SLOT4         0x01    /* Fast mode for slot 4 */

/* Mask for slot speed bits */
#define SPEED_SLOT_MASK     0x1F

/*===========================================================================
 * Clock Control Register ($C034) Bits
 *===========================================================================*/

#define CLOCK_BORDER_MASK   0x0F    /* Border color (same as TBCOLOR values) */
#define CLOCK_DATA          0x40    /* Clock data bit */
#define CLOCK_STROBE        0x80    /* Clock strobe */

/*===========================================================================
 * Scan Line Interrupt Register ($C032)
 *===========================================================================*/

#define SCANINT_LINE_MASK   0xFF    /* Scan line for interrupt (0-199) */

/*===========================================================================
 * State Register ($C068) Bits
 *===========================================================================*/

#define STATE_ALTZP         0x80    /* Alt zero page enabled */
#define STATE_PAGE2         0x40    /* Page 2 selected */
#define STATE_RAMRD         0x20    /* Read auxiliary RAM */
#define STATE_RAMWRT        0x10    /* Write auxiliary RAM */
#define STATE_INTCXROM      0x01    /* Internal C-ROM selected */

/*===========================================================================
 * Vertical/Horizontal Counters ($C02E/$C02F)
 *===========================================================================*/

/* Vertical counter range */
#define VERT_CNT_MIN        0x00    /* Start of frame */
#define VERT_CNT_VISIBLE    0xFA    /* Last visible line (250) */
#define VERT_CNT_MAX        0xFF    /* End of frame */

/* VBL detection */
#define VERT_CNT_VBL_START  0xC0    /* VBL starts at line 192 */

/*===========================================================================
 * Helper Macros
 *===========================================================================*/

/**
 * Make TBCOLOR value from foreground and background
 */
#define MAKE_TBCOLOR(fg, bg) ((((fg) & 0x0F) << 4) | ((bg) & 0x0F))

/**
 * Get foreground from TBCOLOR
 */
#define GET_TBCOLOR_FG(tb) (((tb) >> 4) & 0x0F)

/**
 * Get background from TBCOLOR
 */
#define GET_TBCOLOR_BG(tb) ((tb) & 0x0F)

/**
 * Check if in VBL based on vertical counter
 */
#define IS_IN_VBL(vc) ((vc) >= VERT_CNT_VBL_START)

/**
 * Check if running fast
 */
#define IS_FAST_MODE(speed) (((speed) & SPEED_FAST) != 0)

#ifdef __cplusplus
}
#endif

#endif /* MEGA2_REGS_H */
