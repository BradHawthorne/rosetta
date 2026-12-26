/**
 * @file shr_regs.h
 * @brief Apple IIgs Super Hi-Res Register Definitions
 *
 * Defines registers and constants for the IIgs Super Hi-Res
 * 320x200 and 640x200 graphics modes.
 *
 * Part of Rosetta v2 Phase 1: IIgs Hardware Foundation
 */

#ifndef SHR_REGS_H
#define SHR_REGS_H

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * NEWVIDEO Register ($C029)
 *===========================================================================*/

#define SHR_NEWVIDEO        0xC029  /* New video mode register */

/* NEWVIDEO bit definitions */
#define SHR_ENABLE          0x80    /* Super hi-res enable */
#define SHR_LINEARIZE       0x40    /* Linearize graphics memory */
#define SHR_BANK_SELECT     0x20    /* Graphics bank select */
#define SHR_DOUBLE_RES      0x01    /* 640 mode (vs 320) */

/*===========================================================================
 * Display Dimensions
 *===========================================================================*/

#define SHR_WIDTH_320       320     /* 320 mode width */
#define SHR_WIDTH_640       640     /* 640 mode width */
#define SHR_HEIGHT          200     /* Display height */
#define SHR_LINES           200     /* Number of scan lines */

/*===========================================================================
 * Memory Layout (Bank $01)
 *===========================================================================*/

#define SHR_GRAPHICS_BASE   0x2000  /* Graphics data start (in bank $01) */
#define SHR_GRAPHICS_SIZE   0x7D00  /* 32000 bytes (200 lines x 160 bytes) */
#define SHR_GRAPHICS_END    0x9CFF  /* Graphics data end */

#define SHR_SCB_START       0x9D00  /* Scan line control bytes */
#define SHR_SCB_SIZE        0x00C8  /* 200 bytes (one per line) */
#define SHR_SCB_END         0x9DC7  /* SCB end */

#define SHR_PALETTE_START   0x9E00  /* Palette data start */
#define SHR_PALETTE_SIZE    0x0200  /* 512 bytes */
#define SHR_PALETTE_END     0x9FFF  /* Palette data end */

/*===========================================================================
 * Scan Line Control Byte (SCB) Bits
 *===========================================================================*/

#define SCB_PALETTE_MASK    0x0F    /* Palette number (0-15) */
#define SCB_FILL_MODE       0x20    /* Fill mode enable */
#define SCB_INTERRUPT       0x40    /* Generate interrupt at this line */
#define SCB_640_MODE        0x80    /* 640 mode for this line */

/*===========================================================================
 * Palette Structure
 *===========================================================================*/

/* Each palette has 16 colors, each color is 2 bytes (12-bit RGB) */
#define SHR_PALETTE_COUNT   16      /* Number of palettes */
#define SHR_COLORS_PER_PAL  16      /* Colors per palette */
#define SHR_BYTES_PER_PAL   32      /* Bytes per palette (16 colors x 2) */

/* Color format: %0000RRRRGGGGBBBB */
#define SHR_COLOR_RED_MASK      0x0F00
#define SHR_COLOR_GREEN_MASK    0x00F0
#define SHR_COLOR_BLUE_MASK     0x000F
#define SHR_COLOR_RED_SHIFT     8
#define SHR_COLOR_GREEN_SHIFT   4
#define SHR_COLOR_BLUE_SHIFT    0

/*===========================================================================
 * Helper Macros
 *===========================================================================*/

/**
 * Calculate graphics memory address for a given line (320 mode)
 */
#define SHR_LINE_ADDR_320(line) (SHR_GRAPHICS_BASE + ((line) * 160))

/**
 * Calculate SCB address for a given line
 */
#define SHR_SCB_ADDR(line) (SHR_SCB_START + (line))

/**
 * Calculate palette base address for palette n
 */
#define SHR_PALETTE_ADDR(n) (SHR_PALETTE_START + ((n) * SHR_BYTES_PER_PAL))

/**
 * Make 12-bit SHR color from 4-bit R, G, B values
 */
#define SHR_MAKE_COLOR(r, g, b) \
    ((((r) & 0x0F) << SHR_COLOR_RED_SHIFT) | \
     (((g) & 0x0F) << SHR_COLOR_GREEN_SHIFT) | \
     (((b) & 0x0F) << SHR_COLOR_BLUE_SHIFT))

/**
 * Extract red component from SHR color
 */
#define SHR_GET_RED(c) (((c) >> SHR_COLOR_RED_SHIFT) & 0x0F)

/**
 * Extract green component from SHR color
 */
#define SHR_GET_GREEN(c) (((c) >> SHR_COLOR_GREEN_SHIFT) & 0x0F)

/**
 * Extract blue component from SHR color
 */
#define SHR_GET_BLUE(c) (((c) >> SHR_COLOR_BLUE_SHIFT) & 0x0F)

#ifdef __cplusplus
}
#endif

#endif /* SHR_REGS_H */
