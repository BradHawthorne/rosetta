/**
 * @file io_patterns.h
 * @brief Apple IIgs I/O Register Pattern Database
 *
 * Provides a comprehensive database of Apple IIgs I/O registers
 * with symbolic names, descriptions, access types, and pattern
 * matching for disassembly annotation.
 *
 * Part of Rosetta v2 Phase 1: IIgs Hardware Foundation
 */

#ifndef IO_PATTERNS_H
#define IO_PATTERNS_H

#include <stdint.h>
#include <stdbool.h>
#include "iigs_hardware.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * I/O Register Entry Structure
 *===========================================================================*/

/**
 * Access type flags for I/O registers
 */
typedef enum {
    IO_ACCESS_READ      = 0x01,     /* Register can be read */
    IO_ACCESS_WRITE     = 0x02,     /* Register can be written */
    IO_ACCESS_RW        = 0x03,     /* Read/write */
    IO_ACCESS_STROBE    = 0x04,     /* Access triggers action */
    IO_ACCESS_STATUS    = 0x08,     /* Returns status in bit 7 */
    IO_ACCESS_IIGS_ONLY = 0x10      /* IIgs-specific register */
} io_access_t;

/**
 * I/O register database entry
 */
typedef struct {
    uint16_t addr;                  /* Register address ($C0xx) */
    const char *name;               /* Primary symbolic name */
    const char *alt_name;           /* Alternative name (or NULL) */
    const char *description;        /* Human-readable description */
    io_access_t access;             /* Access type flags */
    iigs_subsystem_t subsystem;     /* Hardware subsystem */
} io_reg_entry_t;

/**
 * Bit field definition for detailed register annotation
 */
typedef struct {
    uint8_t mask;                   /* Bit mask */
    uint8_t shift;                  /* Bit position (0-7) */
    const char *name;               /* Field name */
    const char *description;        /* Field description */
} io_bit_field_t;

/**
 * Extended register info with bit fields
 */
typedef struct {
    uint16_t addr;                  /* Register address */
    const io_bit_field_t *fields;   /* Array of bit field definitions */
    uint8_t field_count;            /* Number of fields */
} io_reg_extended_t;

/*===========================================================================
 * Database Query Functions
 *===========================================================================*/

/**
 * Initialize the I/O patterns database
 * Must be called before using other functions
 */
void io_patterns_init(void);

/**
 * Shutdown and free resources
 */
void io_patterns_shutdown(void);

/**
 * Look up an I/O register by address
 *
 * @param addr The I/O address ($C000-$C0FF typically)
 * @return Pointer to register entry, or NULL if not found
 */
const io_reg_entry_t *io_patterns_lookup(uint16_t addr);

/**
 * Look up an I/O register by symbolic name
 *
 * @param name The symbolic name (case-insensitive)
 * @return Pointer to register entry, or NULL if not found
 */
const io_reg_entry_t *io_patterns_lookup_by_name(const char *name);

/**
 * Get the primary symbolic name for an I/O address
 *
 * @param addr The I/O address
 * @return The symbolic name, or NULL if unknown
 */
const char *io_patterns_get_name(uint16_t addr);

/**
 * Get the description for an I/O address
 *
 * @param addr The I/O address
 * @return The description, or NULL if unknown
 */
const char *io_patterns_get_description(uint16_t addr);

/**
 * Get the subsystem for an I/O address
 *
 * @param addr The I/O address
 * @return The subsystem identifier
 */
iigs_subsystem_t io_patterns_get_subsystem(uint16_t addr);

/**
 * Get extended register info with bit fields
 *
 * @param addr The I/O address
 * @return Pointer to extended info, or NULL if not available
 */
const io_reg_extended_t *io_patterns_get_extended(uint16_t addr);

/*===========================================================================
 * Pattern Matching Functions
 *===========================================================================*/

/**
 * I/O access pattern types
 */
typedef enum {
    IO_PATTERN_NONE = 0,            /* No pattern detected */
    IO_PATTERN_KEYBOARD_READ,       /* Reading keyboard */
    IO_PATTERN_KEYBOARD_STROBE,     /* Clearing keyboard strobe */
    IO_PATTERN_SPEAKER_TOGGLE,      /* Speaker beep/click */
    IO_PATTERN_VIDEO_MODE_SET,      /* Setting video mode */
    IO_PATTERN_VIDEO_MODE_READ,     /* Reading video mode */
    IO_PATTERN_PAGE_SWITCH,         /* Page 1/2 switching */
    IO_PATTERN_MEMORY_BANK,         /* Memory bank switching */
    IO_PATTERN_LANGUAGE_CARD,       /* Language card access */
    IO_PATTERN_DISK_ACCESS,         /* Disk controller access */
    IO_PATTERN_DISK_MOTOR,          /* Disk motor control */
    IO_PATTERN_DISK_PHASE,          /* Disk head movement */
    IO_PATTERN_JOYSTICK_READ,       /* Joystick/paddle read */
    IO_PATTERN_JOYSTICK_TRIGGER,    /* Paddle trigger */
    IO_PATTERN_DOC_ACCESS,          /* Ensoniq DOC access */
    IO_PATTERN_ADB_ACCESS,          /* ADB device access */
    IO_PATTERN_SHADOW_CONTROL,      /* Shadow register control */
    IO_PATTERN_SPEED_CONTROL,       /* CPU speed control */
    IO_PATTERN_VBL_WAIT,            /* Waiting for VBL */
    IO_PATTERN_IRQ_CONTROL,         /* Interrupt control */
    IO_PATTERN_SHR_CONTROL,         /* Super Hi-Res control */
    IO_PATTERN_SLOT_IO,             /* Generic slot I/O */
    IO_PATTERN_SMARTPORT             /* SmartPort access */
} io_pattern_type_t;

/**
 * Detected I/O pattern with context
 */
typedef struct {
    io_pattern_type_t type;         /* Pattern type */
    uint16_t primary_addr;          /* Primary address involved */
    uint16_t secondary_addr;        /* Secondary address (if any) */
    const char *description;        /* Pattern description */
    iigs_subsystem_t subsystem;     /* Primary subsystem */
} io_pattern_result_t;

/**
 * Detect I/O access pattern from a sequence of addresses
 *
 * @param addrs Array of I/O addresses accessed
 * @param count Number of addresses in array
 * @param result Output structure for detected pattern
 * @return true if a pattern was detected
 */
bool io_patterns_detect(const uint16_t *addrs, size_t count,
                        io_pattern_result_t *result);

/**
 * Detect I/O pattern from a single address
 *
 * @param addr The I/O address
 * @param is_write true if this is a write access
 * @param result Output structure for detected pattern
 * @return true if a pattern was detected
 */
bool io_patterns_detect_single(uint16_t addr, bool is_write,
                               io_pattern_result_t *result);

/**
 * Get human-readable name for a pattern type
 *
 * @param type The pattern type
 * @return Pattern name string
 */
const char *io_pattern_type_name(io_pattern_type_t type);

/*===========================================================================
 * Iteration Functions
 *===========================================================================*/

/**
 * Get total number of registered I/O entries
 */
size_t io_patterns_count(void);

/**
 * Get I/O entry by index (for iteration)
 *
 * @param index Entry index (0 to count-1)
 * @return Pointer to entry, or NULL if index out of range
 */
const io_reg_entry_t *io_patterns_get_by_index(size_t index);

/**
 * Iterate over all entries in a subsystem
 *
 * @param subsys The subsystem to filter by
 * @param callback Function called for each matching entry
 * @param context User context passed to callback
 */
typedef void (*io_entry_callback_t)(const io_reg_entry_t *entry, void *context);

void io_patterns_foreach_subsystem(iigs_subsystem_t subsys,
                                   io_entry_callback_t callback,
                                   void *context);

/*===========================================================================
 * Formatting Functions
 *===========================================================================*/

/**
 * Format an I/O address as a symbolic operand
 *
 * @param addr The I/O address
 * @param buf Output buffer
 * @param buf_size Size of output buffer
 * @param include_comment If true, include description as comment
 * @return Number of characters written (excluding null)
 */
int io_patterns_format_operand(uint16_t addr, char *buf, size_t buf_size,
                               bool include_comment);

/**
 * Format bit field value as symbolic description
 *
 * @param addr The register address
 * @param value The byte value
 * @param buf Output buffer
 * @param buf_size Size of output buffer
 * @return Number of characters written
 */
int io_patterns_format_value(uint16_t addr, uint8_t value,
                             char *buf, size_t buf_size);

/*===========================================================================
 * Utility Functions
 *===========================================================================*/

/**
 * Check if an address is in the I/O space
 */
static inline bool io_patterns_is_io_addr(uint32_t addr) {
    uint16_t offset = addr & 0xFFFF;
    return (offset >= 0xC000 && offset <= 0xC0FF);
}

/**
 * Check if an address is in the slot I/O space
 */
static inline bool io_patterns_is_slot_io(uint16_t addr) {
    return (addr >= 0xC080 && addr <= 0xC0FF);
}

/**
 * Get slot number from slot I/O address
 */
static inline int io_patterns_get_slot(uint16_t addr) {
    if (addr >= 0xC080 && addr <= 0xC0FF) {
        return (addr >> 4) & 0x07;
    }
    return -1;
}

#ifdef __cplusplus
}
#endif

#endif /* IO_PATTERNS_H */
