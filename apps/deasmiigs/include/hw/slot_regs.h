/**
 * @file slot_regs.h
 * @brief Apple IIgs Slot I/O Space Definitions
 *
 * Defines addresses and constants for the Apple II slot-based
 * I/O space and peripheral card regions.
 *
 * Part of Rosetta v2 Phase 1: IIgs Hardware Foundation
 */

#ifndef SLOT_REGS_H
#define SLOT_REGS_H

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Slot I/O Space Overview
 *
 * $C080-$C08F: Slot 0 (Language Card)
 * $C090-$C09F: Slot 1
 * $C0A0-$C0AF: Slot 2
 * $C0B0-$C0BF: Slot 3
 * $C0C0-$C0CF: Slot 4
 * $C0D0-$C0DF: Slot 5
 * $C0E0-$C0EF: Slot 6 (IWM Disk)
 * $C0F0-$C0FF: Slot 7
 *
 * Slot ROM Space:
 * $C100-$C1FF: Slot 1 ROM
 * $C200-$C2FF: Slot 2 ROM
 * ...
 * $C700-$C7FF: Slot 7 ROM
 *
 * $C800-$CFFF: Shared peripheral ROM (banked by slot access)
 *===========================================================================*/

/*===========================================================================
 * Slot Base Addresses
 *===========================================================================*/

#define SLOT_IO_BASE(slot)  (0xC080 + ((slot) << 4))
#define SLOT_ROM_BASE(slot) (0xC000 + ((slot) << 8))

/* Individual slot I/O ranges */
#define SLOT0_IO_BASE       0xC080  /* Language card */
#define SLOT1_IO_BASE       0xC090
#define SLOT2_IO_BASE       0xC0A0
#define SLOT3_IO_BASE       0xC0B0
#define SLOT4_IO_BASE       0xC0C0
#define SLOT5_IO_BASE       0xC0D0
#define SLOT6_IO_BASE       0xC0E0  /* IWM disk controller */
#define SLOT7_IO_BASE       0xC0F0

/* Slot ROM ranges */
#define SLOT1_ROM_BASE      0xC100
#define SLOT2_ROM_BASE      0xC200
#define SLOT3_ROM_BASE      0xC300
#define SLOT4_ROM_BASE      0xC400
#define SLOT5_ROM_BASE      0xC500
#define SLOT6_ROM_BASE      0xC600
#define SLOT7_ROM_BASE      0xC700

/* Shared expansion ROM */
#define SLOT_EXP_ROM_BASE   0xC800
#define SLOT_EXP_ROM_END    0xCFFF
#define SLOT_EXP_ROM_SIZE   0x0800

/*===========================================================================
 * Slot 0: Language Card Switches
 *===========================================================================*/

/* Bank 2 controls */
#define LC2_RDRAM_NOWR      0xC080  /* Read RAM bank 2, no write */
#define LC2_RDROM_WRRAM     0xC081  /* Read ROM, write RAM bank 2 */
#define LC2_RDROM_NOWR      0xC082  /* Read ROM, no write */
#define LC2_RDRAM_WRRAM     0xC083  /* Read/write RAM bank 2 */

/* Bank 1 controls (same pattern, +8) */
#define LC1_RDRAM_NOWR      0xC088  /* Read RAM bank 1, no write */
#define LC1_RDROM_WRRAM     0xC089  /* Read ROM, write RAM bank 1 */
#define LC1_RDROM_NOWR      0xC08A  /* Read ROM, no write */
#define LC1_RDRAM_WRRAM     0xC08B  /* Read/write RAM bank 1 */

/*===========================================================================
 * Common Slot Peripheral Types
 *===========================================================================*/

typedef enum {
    SLOT_TYPE_EMPTY = 0,        /* No card installed */
    SLOT_TYPE_LANGUAGE_CARD,    /* Language card (slot 0 only) */
    SLOT_TYPE_SERIAL,           /* Serial/modem card (Super Serial) */
    SLOT_TYPE_PARALLEL,         /* Parallel printer interface */
    SLOT_TYPE_DISK_II,          /* Disk II controller */
    SLOT_TYPE_DISK_35,          /* 3.5" UniDisk controller */
    SLOT_TYPE_SCSI,             /* SCSI controller */
    SLOT_TYPE_RAM,              /* RAM expansion card */
    SLOT_TYPE_CLOCK,            /* Real-time clock card */
    SLOT_TYPE_NETWORK,          /* Network card (LocalTalk) */
    SLOT_TYPE_SOUND,            /* Sound card */
    SLOT_TYPE_VIDEO,            /* Video card */
    SLOT_TYPE_ACCELERATOR,      /* Accelerator card */
    SLOT_TYPE_UNKNOWN           /* Unidentified card */
} slot_card_type_t;

/*===========================================================================
 * Super Serial Card (common in slots 1, 2)
 *===========================================================================*/

/* SSC register offsets from slot base */
#define SSC_DATA            0x08    /* Data register */
#define SSC_STATUS          0x09    /* Status register */
#define SSC_COMMAND         0x0A    /* Command register */
#define SSC_CONTROL         0x0B    /* Control register */

/* SSC status register bits */
#define SSC_STATUS_PARITY   0x01    /* Parity error */
#define SSC_STATUS_FRAMING  0x02    /* Framing error */
#define SSC_STATUS_OVERRUN  0x04    /* Overrun error */
#define SSC_STATUS_RDRF     0x08    /* Receive data register full */
#define SSC_STATUS_TDRE     0x10    /* Transmit data register empty */
#define SSC_STATUS_DCD      0x20    /* Data carrier detect */
#define SSC_STATUS_DSR      0x40    /* Data set ready */
#define SSC_STATUS_IRQ      0x80    /* Interrupt occurred */

/*===========================================================================
 * SCSI Card (common in slot 7)
 *===========================================================================*/

/* SCSI register offsets from slot base */
#define SCSI_DATA           0x08    /* Data register */
#define SCSI_INIT_CMD       0x09    /* Initiator command register */
#define SCSI_MODE           0x0A    /* Mode register */
#define SCSI_TARGET_CMD     0x0B    /* Target command register */
#define SCSI_STATUS         0x0C    /* Status register */
#define SCSI_BUS_STATUS     0x0C    /* Bus and status register */
#define SCSI_INPUT_DATA     0x0D    /* Input data register */
#define SCSI_RESET          0x0E    /* Reset register */

/*===========================================================================
 * Slot Identification
 *===========================================================================*/

/* Bytes to check for card identification in ROM */
#define SLOT_ID_BYTE1       0x05    /* Offset of first ID byte */
#define SLOT_ID_BYTE2       0x07    /* Offset of second ID byte */
#define SLOT_ID_BYTE3       0x0B    /* Offset of third ID byte */

/* Expected values for common cards */
#define DISK_II_ID          0x20    /* Disk II controller */
#define SERIAL_ID           0x31    /* Serial card */
#define SCSI_ID             0x59    /* SCSI card */

/*===========================================================================
 * Slot ROM Select Register ($C02D)
 *===========================================================================*/

#define SLTROMSEL_SLOT1     0x02    /* Enable slot 1 ROM */
#define SLTROMSEL_SLOT2     0x04    /* Enable slot 2 ROM */
#define SLTROMSEL_SLOT3     0x08    /* Enable slot 3 ROM */
#define SLTROMSEL_SLOT4     0x10    /* Enable slot 4 ROM */
#define SLTROMSEL_SLOT5     0x20    /* Enable slot 5 ROM */
#define SLTROMSEL_SLOT6     0x40    /* Enable slot 6 ROM */
#define SLTROMSEL_SLOT7     0x80    /* Enable slot 7 ROM */

/*===========================================================================
 * Helper Macros
 *===========================================================================*/

/**
 * Get slot number from I/O address
 */
#define SLOT_FROM_IO_ADDR(addr) (((addr) >> 4) & 0x07)

/**
 * Get slot number from ROM address ($C100-$C7FF)
 */
#define SLOT_FROM_ROM_ADDR(addr) (((addr) >> 8) & 0x07)

/**
 * Check if address is in slot I/O space ($C080-$C0FF)
 */
#define IS_SLOT_IO_ADDR(addr) \
    (((addr) >= 0xC080) && ((addr) <= 0xC0FF))

/**
 * Check if address is in slot ROM space ($C100-$C7FF)
 */
#define IS_SLOT_ROM_ADDR(addr) \
    (((addr) >= 0xC100) && ((addr) <= 0xC7FF))

/**
 * Check if address is in expansion ROM space ($C800-$CFFF)
 */
#define IS_EXP_ROM_ADDR(addr) \
    (((addr) >= 0xC800) && ((addr) <= 0xCFFF))

/**
 * Build slot-relative I/O address
 */
#define SLOT_IO_ADDR(slot, offset) (SLOT_IO_BASE(slot) + (offset))

/**
 * Build slot-relative ROM address
 */
#define SLOT_ROM_ADDR(slot, offset) (SLOT_ROM_BASE(slot) + (offset))

#ifdef __cplusplus
}
#endif

#endif /* SLOT_REGS_H */
