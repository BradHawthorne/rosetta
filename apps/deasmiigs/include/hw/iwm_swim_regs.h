/**
 * @file iwm_swim_regs.h
 * @brief Apple IIgs IWM/SWIM Disk Controller Definitions
 *
 * Defines registers and constants for the Integrated Woz Machine (IWM)
 * and Apple Super Woz Integrated Machine (SWIM) disk controllers.
 *
 * Part of Rosetta v2 Phase 1: IIgs Hardware Foundation
 */

#ifndef IWM_SWIM_REGS_H
#define IWM_SWIM_REGS_H

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * IWM Base Addresses by Slot
 *===========================================================================*/

#define IWM_SLOT5_BASE  0xC0D0  /* Slot 5 (rare) */
#define IWM_SLOT6_BASE  0xC0E0  /* Slot 6 (standard) */
#define IWM_SLOT7_BASE  0xC0F0  /* Slot 7 (rare) */

/* Default slot for disk controller */
#define IWM_DEFAULT_BASE    IWM_SLOT6_BASE

/*===========================================================================
 * IWM Phase Control ($C0E0-$C0E7)
 *===========================================================================*/

/* Phase 0 */
#define IWM_PH0_OFF     0xC0E0  /* Phase 0 off */
#define IWM_PH0_ON      0xC0E1  /* Phase 0 on */

/* Phase 1 */
#define IWM_PH1_OFF     0xC0E2  /* Phase 1 off */
#define IWM_PH1_ON      0xC0E3  /* Phase 1 on */

/* Phase 2 */
#define IWM_PH2_OFF     0xC0E4  /* Phase 2 off */
#define IWM_PH2_ON      0xC0E5  /* Phase 2 on */

/* Phase 3 */
#define IWM_PH3_OFF     0xC0E6  /* Phase 3 off */
#define IWM_PH3_ON      0xC0E7  /* Phase 3 on */

/*===========================================================================
 * IWM Motor and Drive Control ($C0E8-$C0EB)
 *===========================================================================*/

#define IWM_MOTOR_OFF   0xC0E8  /* Turn motor off */
#define IWM_MOTOR_ON    0xC0E9  /* Turn motor on */
#define IWM_DRIVE_1     0xC0EA  /* Select drive 1 */
#define IWM_DRIVE_2     0xC0EB  /* Select drive 2 */

/*===========================================================================
 * IWM Data Access ($C0EC-$C0EF)
 *===========================================================================*/

#define IWM_Q6_OFF      0xC0EC  /* Q6 low - data register access */
#define IWM_Q6_ON       0xC0ED  /* Q6 high - status/handshake */
#define IWM_Q7_OFF      0xC0EE  /* Q7 low - read mode */
#define IWM_Q7_ON       0xC0EF  /* Q7 high - write mode */

/*===========================================================================
 * IWM Mode Register Bits (when Q6=1, Q7=1)
 *===========================================================================*/

#define IWM_MODE_LATCH      0x01  /* Latch mode (vs immediate) */
#define IWM_MODE_FAST       0x02  /* Fast mode (7MHz) */
#define IWM_MODE_TIMER      0x04  /* Timer enable */
#define IWM_MODE_ASYNC      0x08  /* Async handshake */
#define IWM_MODE_CLK_7MHZ   0x10  /* 7MHz clock (vs 8MHz) */
#define IWM_MODE_BITCELL    0x20  /* Bitcell timing */
#define IWM_MODE_TEST       0x40  /* Test mode */
#define IWM_MODE_MZ         0x80  /* MZ (reserved) */

/*===========================================================================
 * IWM Status Register Bits (when Q6=1, Q7=0)
 *===========================================================================*/

#define IWM_STATUS_WRITE_PROTECT    0x80  /* Disk is write protected */
#define IWM_STATUS_MOTOR_ON         0x20  /* Motor is running */
#define IWM_STATUS_DRIVE_ENABLED    0x10  /* Drive is enabled */

/*===========================================================================
 * SWIM Enhancements (IIgs)
 *===========================================================================*/

/* SWIM supports additional disk formats */
#define SWIM_MODE_IWM       0x00  /* IWM compatibility mode */
#define SWIM_MODE_ISM       0x01  /* ISM (Integrated Samsung Mode) */

/* SWIM parameter memory addresses */
#define SWIM_PARAM_BASE     0x00
#define SWIM_PARAM_SIZE     16

/*===========================================================================
 * Disk Timing Constants
 *===========================================================================*/

/* Motor spinup time in microseconds */
#define IWM_MOTOR_SPINUP_US     1000000     /* 1 second */

/* Track step time in microseconds */
#define IWM_STEP_TIME_US        12000       /* 12ms between steps */

/* Maximum tracks */
#define IWM_MAX_TRACKS_525      40          /* 5.25" drive */
#define IWM_MAX_TRACKS_35       80          /* 3.5" drive */

/*===========================================================================
 * SmartPort Constants
 *===========================================================================*/

/* SmartPort command codes */
#define SP_CMD_STATUS       0x00    /* Get device status */
#define SP_CMD_READ_BLOCK   0x01    /* Read block */
#define SP_CMD_WRITE_BLOCK  0x02    /* Write block */
#define SP_CMD_FORMAT       0x03    /* Format device */
#define SP_CMD_CONTROL      0x04    /* Control command */
#define SP_CMD_INIT         0x05    /* Initialize device */
#define SP_CMD_OPEN         0x06    /* Open (not used) */
#define SP_CMD_CLOSE        0x07    /* Close (not used) */
#define SP_CMD_READ_CHAR    0x08    /* Read character */
#define SP_CMD_WRITE_CHAR   0x09    /* Write character */

/* SmartPort status codes */
#define SP_STATUS_OK        0x00    /* No error */
#define SP_STATUS_IO_ERROR  0x27    /* I/O error */
#define SP_STATUS_NO_DEVICE 0x28    /* No device connected */
#define SP_STATUS_WP        0x2B    /* Write protected */
#define SP_STATUS_BAD_BLOCK 0x2D    /* Bad block */
#define SP_STATUS_NO_DISK   0x2E    /* No disk in drive */

/*===========================================================================
 * Helper Macros
 *===========================================================================*/

/**
 * Calculate IWM register address for a given slot
 */
#define IWM_REG(slot, offset) (0xC080 + ((slot) << 4) + (offset))

/**
 * Check if motor should be on based on IWM access sequence
 */
#define IWM_IS_READ_MODE(q6, q7) (!(q6) && !(q7))
#define IWM_IS_WRITE_MODE(q6, q7) (!(q6) && (q7))
#define IWM_IS_STATUS_MODE(q6, q7) ((q6) && !(q7))
#define IWM_IS_MODE_REG(q6, q7) ((q6) && (q7))

#ifdef __cplusplus
}
#endif

#endif /* IWM_SWIM_REGS_H */
