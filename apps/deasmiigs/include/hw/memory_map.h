/**
 * @file memory_map.h
 * @brief Apple IIgs Memory Map Definitions
 *
 * Defines memory regions, bank addresses, and special areas
 * for the Apple IIgs 65816 address space.
 *
 * Part of Rosetta v2 Phase 1: IIgs Hardware Foundation
 */

#ifndef MEMORY_MAP_H
#define MEMORY_MAP_H

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Bank Definitions
 *===========================================================================*/

#define BANK_ZERO           0x00    /* Zero page, stack, main RAM */
#define BANK_ONE            0x01    /* Auxiliary RAM (128K) */
#define BANK_ROM_LOW        0xE0    /* ROM bank (low) */
#define BANK_ROM_HIGH       0xE1    /* ROM bank (high) */
#define BANK_IO             0xC0    /* I/O space pseudo-bank */

/*===========================================================================
 * Zero Page Special Locations
 *===========================================================================*/

#define ZP_START            0x0000  /* Start of zero page */
#define ZP_END              0x00FF  /* End of zero page */

/* ProDOS zero page locations */
#define PRODOS_MLI_PARAM    0x00    /* MLI parameter block pointer */

/*===========================================================================
 * Stack Area
 *===========================================================================*/

#define STACK_START         0x0100  /* Start of stack page */
#define STACK_END           0x01FF  /* End of stack page */

/*===========================================================================
 * Text/Lo-Res Page 1
 *===========================================================================*/

#define TEXT_PAGE1_START    0x0400  /* Text/Lo-res page 1 start */
#define TEXT_PAGE1_END      0x07FF  /* Text/Lo-res page 1 end */
#define TEXT_PAGE1_SIZE     0x0400  /* 1KB */

/*===========================================================================
 * Text/Lo-Res Page 2
 *===========================================================================*/

#define TEXT_PAGE2_START    0x0800  /* Text/Lo-res page 2 start */
#define TEXT_PAGE2_END      0x0BFF  /* Text/Lo-res page 2 end */
#define TEXT_PAGE2_SIZE     0x0400  /* 1KB */

/*===========================================================================
 * Hi-Res Page 1
 *===========================================================================*/

#define HIRES_PAGE1_START   0x2000  /* Hi-res page 1 start */
#define HIRES_PAGE1_END     0x3FFF  /* Hi-res page 1 end */
#define HIRES_PAGE1_SIZE    0x2000  /* 8KB */

/*===========================================================================
 * Hi-Res Page 2
 *===========================================================================*/

#define HIRES_PAGE2_START   0x4000  /* Hi-res page 2 start */
#define HIRES_PAGE2_END     0x5FFF  /* Hi-res page 2 end */
#define HIRES_PAGE2_SIZE    0x2000  /* 8KB */

/*===========================================================================
 * Super Hi-Res (IIgs)
 *===========================================================================*/

#define SHR_BASE            0x012000    /* SHR graphics base (bank $01) */
#define SHR_SIZE            0x8000      /* 32KB */
#define SHR_SCB_BASE        0x019D00    /* Scan line control bytes */
#define SHR_PALETTE_BASE    0x019E00    /* Color palette */
#define SHR_PALETTE_SIZE    0x0200      /* 512 bytes (16 palettes x 16 colors x 2 bytes) */

/*===========================================================================
 * I/O Space
 *===========================================================================*/

#define IO_START            0xC000  /* I/O space start */
#define IO_END              0xC0FF  /* Main I/O space end */
#define SLOT_IO_START       0xC100  /* Slot firmware space start */
#define SLOT_IO_END         0xC7FF  /* Slot firmware space end */
#define SLOT_ROM_START      0xC800  /* Shared slot ROM space start */
#define SLOT_ROM_END        0xCFFF  /* Shared slot ROM space end */

/*===========================================================================
 * ROM Areas
 *===========================================================================*/

#define ROM_START           0xD000  /* ROM start (when mapped) */
#define ROM_END             0xFFFF  /* ROM end */

/* Reset and interrupt vectors */
#define VEC_NMI             0xFFFA  /* NMI vector */
#define VEC_RESET           0xFFFC  /* Reset vector */
#define VEC_IRQ             0xFFFE  /* IRQ/BRK vector */

/* 65816 native mode vectors (bank $00) */
#define VEC_COP_N           0xFFE4  /* COP (native) */
#define VEC_BRK_N           0xFFE6  /* BRK (native) */
#define VEC_ABORT_N         0xFFE8  /* ABORT (native) */
#define VEC_NMI_N           0xFFEA  /* NMI (native) */
#define VEC_IRQ_N           0xFFEE  /* IRQ (native) */

/*===========================================================================
 * Toolbox Entry Points (IIgs)
 *===========================================================================*/

#define TOOLBOX_ENTRY       0xE10000    /* Toolbox dispatcher */
#define GSOS_ENTRY          0xE100A8    /* GS/OS entry point */

/*===========================================================================
 * ProDOS MLI Entry
 *===========================================================================*/

#define PRODOS_MLI          0xBF00  /* ProDOS MLI entry point */

/*===========================================================================
 * Inline Helper Functions
 *===========================================================================*/

/**
 * Check if address is in I/O space
 */
static inline int mem_is_io_addr(uint32_t addr) {
    uint16_t offset = addr & 0xFFFF;
    return (offset >= IO_START && offset <= IO_END);
}

/**
 * Check if address is in text page 1
 */
static inline int mem_is_text_page1(uint32_t addr) {
    uint16_t offset = addr & 0xFFFF;
    return (offset >= TEXT_PAGE1_START && offset <= TEXT_PAGE1_END);
}

/**
 * Check if address is in hi-res page 1
 */
static inline int mem_is_hires_page1(uint32_t addr) {
    uint16_t offset = addr & 0xFFFF;
    return (offset >= HIRES_PAGE1_START && offset <= HIRES_PAGE1_END);
}

/**
 * Check if address is in SHR area
 */
static inline int mem_is_shr(uint32_t addr) {
    return (addr >= SHR_BASE && addr < SHR_BASE + SHR_SIZE);
}

/**
 * Get bank number from 24-bit address
 */
static inline uint8_t mem_get_bank(uint32_t addr) {
    return (uint8_t)((addr >> 16) & 0xFF);
}

/**
 * Get offset within bank from 24-bit address
 */
static inline uint16_t mem_get_offset(uint32_t addr) {
    return (uint16_t)(addr & 0xFFFF);
}

/**
 * Make 24-bit address from bank and offset
 */
static inline uint32_t mem_make_addr(uint8_t bank, uint16_t offset) {
    return ((uint32_t)bank << 16) | offset;
}

#ifdef __cplusplus
}
#endif

#endif /* MEMORY_MAP_H */
