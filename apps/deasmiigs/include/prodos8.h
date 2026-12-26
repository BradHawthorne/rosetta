/**
 * @file prodos8.h
 * @brief ProDOS 8 and Apple II Compatibility Support
 *
 * Provides support for:
 * - ProDOS 8 MLI call detection and annotation
 * - DOS 3.3 RWTS and file manager support
 * - Apple II/IIe/IIc ROM entry points
 * - 6502 mode compatibility
 *
 * Part of the Project Rosetta Toolchain v2.0.0
 * Sprint 8.3 - ProDOS 8 Support
 */

#ifndef PRODOS8_H
#define PRODOS8_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * ProDOS 8 Constants
 *===========================================================================*/

/* ProDOS MLI entry point */
#define P8_MLI_ENTRY        0xBF00

/* ProDOS global page */
#define P8_GLOBAL_PAGE      0xBF00
#define P8_GLOBAL_PAGE_END  0xBFFF

/* ProDOS memory map */
#define P8_SYSTEM_BITMAP    0xBF58  /* System bit map */
#define P8_DATE             0xBF90  /* Date: mmmddddd yyyyyyym */
#define P8_TIME             0xBF92  /* Time: 000hhhhh 00mmmmmm */
#define P8_MACHID           0xBF98  /* Machine ID byte */
#define P8_SESSION          0xBF9A  /* Session info */
#define P8_KVERSION         0xBFFF  /* ProDOS kernel version */

/*===========================================================================
 * DOS 3.3 Constants
 *===========================================================================*/

/* DOS 3.3 entry points */
#define DOS33_RWTS          0xB7B5  /* RWTS entry (Read/Write Track/Sector) */
#define DOS33_LOCATE        0xB7E8  /* File manager: locate file */
#define DOS33_OPEN          0xB7F7  /* File manager: open file */
#define DOS33_CLOSE         0xAA5A  /* File manager: close file */
#define DOS33_READ          0xB793  /* File manager: read */
#define DOS33_WRITE         0xB7B5  /* File manager: write */

/* DOS 3.3 I/O control block (IOB) */
#define DOS33_IOB           0xB7E8  /* IOB address */

/*===========================================================================
 * Apple II ROM Entry Points
 *===========================================================================*/

/* Monitor ROM ($F800-$FFFF) */
#define ROM_MONITOR         0xF800  /* Monitor entry */
#define ROM_MONZ            0xFF69  /* Monitor cold entry */
#define ROM_MON_GETLN       0xFD6A  /* Get line of input */
#define ROM_MON_GETLNZ      0xFD67  /* Get line (alternate) */
#define ROM_MON_CROUT       0xFD8E  /* Output carriage return */
#define ROM_MON_COUT        0xFDED  /* Character output */
#define ROM_MON_COUT1       0xFDF0  /* Character output (raw) */
#define ROM_MON_RDKEY       0xFD0C  /* Read keyboard */
#define ROM_MON_KEYIN       0xFD1B  /* Keyboard input */
#define ROM_MON_HOME        0xFC58  /* Clear screen and home cursor */
#define ROM_MON_VTAB        0xFC22  /* Move to line in A */
#define ROM_MON_CLREOL      0xFC9C  /* Clear to end of line */
#define ROM_MON_CLREOP      0xFC42  /* Clear to end of page */
#define ROM_MON_WAIT        0xFCA8  /* Delay routine */
#define ROM_MON_BELL        0xFF3A  /* Ring bell */
#define ROM_MON_PRBL2       0xF94A  /* Print blanks */
#define ROM_MON_PREAD       0xFB1E  /* Read paddle */
#define ROM_MON_SETINV      0xFE80  /* Set inverse mode */
#define ROM_MON_SETNORM     0xFE84  /* Set normal mode */
#define ROM_MON_INIT        0xFB2F  /* Initialize text screen */
#define ROM_MON_SETVID      0xFE93  /* Set video output hook */
#define ROM_MON_SETKBD      0xFE89  /* Set keyboard input hook */

/* Applesoft BASIC ROM ($D000-$F7FF) */
#define ROM_BASIC_COLD      0xE000  /* Cold start Applesoft */
#define ROM_BASIC_WARM      0xE003  /* Warm start Applesoft */
#define ROM_BASIC_NEWSTT    0xD7D2  /* Execute statement */
#define ROM_BASIC_RUN       0xD912  /* RUN command */
#define ROM_BASIC_FRMEVL    0xDD7B  /* Evaluate expression */
#define ROM_BASIC_CHKCOM    0xDEBB  /* Check for comma */
#define ROM_BASIC_SYNCHR    0xDEC0  /* Sync on character */
#define ROM_BASIC_GETBYTE   0xE6F8  /* Get byte value */
#define ROM_BASIC_GETADR    0xE752  /* Get address */
#define ROM_BASIC_PTRGET    0xDFE3  /* Get variable pointer */
#define ROM_BASIC_GIVAYF    0xE2F2  /* Convert A/Y to float */
#define ROM_BASIC_AYINT     0xE10C  /* Convert A to integer */
#define ROM_BASIC_PRNTAX    0xED24  /* Print A/X as decimal */
#define ROM_BASIC_STROUT    0xDB3A  /* Print string */

/* Integer BASIC ROM (IIe: $F800, IIc: Slot ROM) */
#define ROM_INTBASIC        0xE000  /* Integer BASIC entry */

/*===========================================================================
 * Apple II Zero Page Locations
 *===========================================================================*/

/* Monitor zero page */
#define ZP_WNDLFT           0x20    /* Window left edge */
#define ZP_WNDWDTH          0x21    /* Window width */
#define ZP_WNDTOP           0x22    /* Window top edge */
#define ZP_WNDBTM           0x23    /* Window bottom edge */
#define ZP_CH               0x24    /* Cursor horizontal */
#define ZP_CV               0x25    /* Cursor vertical */
#define ZP_BASL             0x28    /* Base address low */
#define ZP_BASH             0x29    /* Base address high */
#define ZP_BAS2L            0x2A    /* Secondary base low */
#define ZP_BAS2H            0x2B    /* Secondary base high */
#define ZP_A1L              0x3C    /* General purpose A1 low */
#define ZP_A1H              0x3D    /* General purpose A1 high */
#define ZP_A2L              0x3E    /* General purpose A2 low */
#define ZP_A2H              0x3F    /* General purpose A2 high */
#define ZP_A3L              0x40    /* General purpose A3 low */
#define ZP_A3H              0x41    /* General purpose A3 high */
#define ZP_A4L              0x42    /* General purpose A4 low */
#define ZP_A4H              0x43    /* General purpose A4 high */

/* DOS 3.3 zero page */
#define ZP_DOS_TRACK        0x44    /* Current track */
#define ZP_DOS_SECTOR       0x45    /* Current sector */
#define ZP_DOS_DESSION      0x46    /* Destination buffer */
#define ZP_DOS_COMMAND      0x48    /* DOS command code */

/* ProDOS 8 zero page ($40-$4F reserved) */
#define ZP_P8_DESSION       0x40    /* ProDOS workspace */

/*===========================================================================
 * Machine Identification
 *===========================================================================*/

/**
 * Apple II machine types (from MACHID byte at $BF98)
 */
typedef enum {
    MACHINE_UNKNOWN     = 0x00,
    MACHINE_II          = 0x01,     /* Apple II */
    MACHINE_IIPLUS      = 0x02,     /* Apple II+ */
    MACHINE_IIE         = 0x03,     /* Apple IIe (unenhanced) */
    MACHINE_IIE_ENH     = 0x04,     /* Apple IIe (enhanced) */
    MACHINE_IIC         = 0x05,     /* Apple IIc */
    MACHINE_IIC_PLUS    = 0x06,     /* Apple IIc+ */
    MACHINE_IIGS        = 0x07      /* Apple IIgs */
} apple2_machine_t;

/**
 * Machine ID flags (bits in MACHID byte)
 */
#define MACHID_MACHINE_MASK 0x88    /* Machine type bits */
#define MACHID_48K          0x10    /* 48K or more memory */
#define MACHID_80COL        0x02    /* 80-column card */
#define MACHID_CLOCK        0x01    /* Clock card present */

/*===========================================================================
 * ProDOS 8 MLI Call Numbers
 *===========================================================================*/

/* Housekeeping calls ($40-$4F) */
#define P8_ALLOC_INTERRUPT      0x40
#define P8_DEALLOC_INTERRUPT    0x41

/* File system calls ($80-$8F) */
#define P8_READ_BLOCK           0x80
#define P8_WRITE_BLOCK          0x81
#define P8_GET_TIME             0x82

/* File operations ($C0-$CF) */
#define P8_CREATE               0xC0
#define P8_DESTROY              0xC1
#define P8_RENAME               0xC2
#define P8_SET_FILE_INFO        0xC3
#define P8_GET_FILE_INFO        0xC4
#define P8_ON_LINE              0xC5
#define P8_SET_PREFIX           0xC6
#define P8_GET_PREFIX           0xC7

/* File I/O ($C8-$D3) */
#define P8_OPEN                 0xC8
#define P8_NEWLINE              0xC9
#define P8_READ                 0xCA
#define P8_WRITE                0xCB
#define P8_CLOSE                0xCC
#define P8_FLUSH                0xCD
#define P8_SET_MARK             0xCE
#define P8_GET_MARK             0xCF
#define P8_SET_EOF              0xD0
#define P8_GET_EOF              0xD1
#define P8_SET_BUF              0xD2
#define P8_GET_BUF              0xD3

/* System ($65) */
#define P8_QUIT                 0x65

/*===========================================================================
 * Apple II ROM Entry Database
 *===========================================================================*/

/**
 * ROM entry point information
 */
typedef struct {
    uint16_t address;           /* Entry address */
    const char *name;           /* Symbol name */
    const char *description;    /* What it does */
    uint8_t category;           /* Category (monitor, basic, etc.) */
    bool is_routine;            /* true if subroutine, false if data */
} apple2_rom_entry_t;

/**
 * ROM entry categories
 */
typedef enum {
    ROM_CAT_MONITOR = 0,        /* Monitor ROM */
    ROM_CAT_BASIC,              /* Applesoft BASIC */
    ROM_CAT_INTBASIC,           /* Integer BASIC */
    ROM_CAT_DOS33,              /* DOS 3.3 */
    ROM_CAT_PRODOS,             /* ProDOS */
    ROM_CAT_FIRMWARE,           /* Slot firmware */
    ROM_CAT_COUNT
} rom_category_t;

/*===========================================================================
 * ProDOS 8 Context
 *===========================================================================*/

/**
 * ProDOS 8 analysis context
 */
typedef struct {
    /* Machine info */
    apple2_machine_t machine;   /* Detected machine type */
    uint8_t machid_byte;        /* Raw MACHID byte */
    bool is_6502_mode;          /* 6502 (not 65C02/65816) */
    bool is_prodos8;            /* ProDOS 8 detected */
    bool is_dos33;              /* DOS 3.3 detected */

    /* Statistics */
    int mli_calls;              /* Number of MLI calls */
    int dos33_calls;            /* Number of DOS 3.3 calls */
    int rom_calls;              /* Number of ROM calls */
} prodos8_context_t;

/*===========================================================================
 * API Functions
 *===========================================================================*/

/**
 * Initialize ProDOS 8 support
 */
void prodos8_init(void);

/**
 * Shutdown ProDOS 8 support
 */
void prodos8_shutdown(void);

/**
 * Create a new ProDOS 8 analysis context
 */
prodos8_context_t *prodos8_context_create(void);

/**
 * Free a ProDOS 8 analysis context
 */
void prodos8_context_free(prodos8_context_t *ctx);

/**
 * Detect if code is ProDOS 8 based
 */
bool prodos8_detect(const uint8_t *code, size_t size, prodos8_context_t *ctx);

/**
 * Detect if code is DOS 3.3 based
 */
bool dos33_detect(const uint8_t *code, size_t size, prodos8_context_t *ctx);

/*===========================================================================
 * ROM Lookup Functions
 *===========================================================================*/

/**
 * Look up Apple II ROM entry by address
 */
const apple2_rom_entry_t *prodos8_lookup_rom(uint16_t address);

/**
 * Get ROM entry name for address
 */
const char *prodos8_rom_name(uint16_t address);

/**
 * Look up ROM entry by name
 */
uint16_t prodos8_lookup_rom_by_name(const char *name);

/**
 * Get the ROM entry database
 */
const apple2_rom_entry_t *prodos8_get_rom_table(void);

/**
 * Get ROM entry count
 */
size_t prodos8_get_rom_count(void);

/*===========================================================================
 * MLI Analysis Functions
 *===========================================================================*/

/**
 * Analyze a ProDOS MLI call at the given offset
 *
 * @param code Code buffer
 * @param offset Offset to JSR $BF00
 * @param size Buffer size
 * @param call_num Output: MLI call number
 * @param param_addr Output: Parameter block address
 * @return true if valid MLI call detected
 */
bool prodos8_analyze_mli_call(const uint8_t *code, size_t offset,
                               size_t size, uint8_t *call_num,
                               uint16_t *param_addr);

/**
 * Format MLI call for annotation
 *
 * @param call_num MLI call number
 * @param param_addr Parameter block address
 * @param buf Output buffer
 * @param buflen Buffer size
 * @return Characters written
 */
int prodos8_format_mli_call(uint8_t call_num, uint16_t param_addr,
                            char *buf, size_t buflen);

/*===========================================================================
 * DOS 3.3 Analysis Functions
 *===========================================================================*/

/**
 * Analyze a DOS 3.3 RWTS call
 *
 * @param code Code buffer
 * @param offset Offset to RWTS call
 * @param size Buffer size
 * @param iob_addr Output: IOB address
 * @return true if valid RWTS call detected
 */
bool dos33_analyze_rwts(const uint8_t *code, size_t offset,
                        size_t size, uint16_t *iob_addr);

/**
 * Format DOS 3.3 call for annotation
 */
int dos33_format_call(const char *name, uint16_t iob_addr,
                      char *buf, size_t buflen);

/*===========================================================================
 * 6502 Compatibility Functions
 *===========================================================================*/

/**
 * Check if instruction is valid for 6502 (not 65C02/65816)
 *
 * @param opcode Instruction opcode
 * @return true if valid 6502 instruction
 */
bool prodos8_is_6502_valid(uint8_t opcode);

/**
 * Get 6502 compatibility warning for instruction
 *
 * @param opcode Instruction opcode
 * @return Warning message or NULL if no warning
 */
const char *prodos8_6502_warning(uint8_t opcode);

/*===========================================================================
 * Zero Page Analysis
 *===========================================================================*/

/**
 * Look up Apple II zero page location
 *
 * @param address Zero page address ($00-$FF)
 * @return Symbol name or NULL
 */
const char *prodos8_zp_name(uint8_t address);

/**
 * Get zero page description
 *
 * @param address Zero page address
 * @return Description or NULL
 */
const char *prodos8_zp_description(uint8_t address);

/*===========================================================================
 * Machine Identification
 *===========================================================================*/

/**
 * Parse MACHID byte
 *
 * @param machid MACHID byte from $BF98
 * @return Machine type
 */
apple2_machine_t prodos8_parse_machid(uint8_t machid);

/**
 * Get machine name string
 *
 * @param machine Machine type
 * @return Machine name
 */
const char *prodos8_machine_name(apple2_machine_t machine);

/**
 * Check if machine supports 65C02 instructions
 *
 * @param machine Machine type
 * @return true if 65C02 supported
 */
bool prodos8_machine_has_65c02(apple2_machine_t machine);

#ifdef __cplusplus
}
#endif

#endif /* PRODOS8_H */
