/**
 * @file adb_regs.h
 * @brief Apple IIgs ADB (Apple Desktop Bus) Definitions
 *
 * Defines registers and constants for the Apple Desktop Bus
 * controller used for keyboard, mouse, and other input devices.
 *
 * Part of Rosetta v2 Phase 1: IIgs Hardware Foundation
 */

#ifndef ADB_REGS_H
#define ADB_REGS_H

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * ADB I/O Registers ($C024-$C027)
 *===========================================================================*/

#define ADB_MOUSE_DATA      0xC024  /* Mouse data register */
#define ADB_KEY_MOD         0xC025  /* Keyboard modifier register */
#define ADB_DATA_REG        0xC026  /* ADB data register */
#define ADB_STATUS_REG      0xC027  /* ADB status register */

/*===========================================================================
 * ADB Status Register ($C027) Bits
 *===========================================================================*/

#define ADB_STATUS_CMD_FULL     0x01    /* Command register full */
#define ADB_STATUS_MOUSE_IRQ    0x02    /* Mouse interrupt occurred */
#define ADB_STATUS_KEY_IRQ      0x04    /* Keyboard interrupt occurred */
#define ADB_STATUS_MOUSE_XY     0x08    /* Mouse X/Y data valid */
#define ADB_STATUS_CMD_IRQ      0x10    /* Command complete interrupt */
#define ADB_STATUS_SRQ          0x20    /* Service request pending */
#define ADB_STATUS_MOUSE_DOWN   0x40    /* Mouse button down */
#define ADB_STATUS_DATA_IRQ     0x80    /* Data interrupt occurred */

/*===========================================================================
 * Keyboard Modifier Register ($C025) Bits
 *===========================================================================*/

#define ADB_MOD_CAPS_LOCK   0x04    /* Caps Lock active */
#define ADB_MOD_CONTROL     0x08    /* Control key down */
#define ADB_MOD_SHIFT       0x10    /* Shift key down */
#define ADB_MOD_OPTION      0x20    /* Option key down */
#define ADB_MOD_OPEN_APPLE  0x40    /* Open Apple (Command) down */
#define ADB_MOD_ANY_KEY     0x80    /* Any key down */

/* Aliases for modern key names */
#define ADB_MOD_CMD         ADB_MOD_OPEN_APPLE
#define ADB_MOD_ALT         ADB_MOD_OPTION

/*===========================================================================
 * ADB Command Types
 *===========================================================================*/

/* Command register commands (written to $C026) */
#define ADB_CMD_SEND_RESET      0x00    /* Send reset to all devices */
#define ADB_CMD_FLUSH           0x01    /* Flush device buffer */
#define ADB_CMD_SET_MODES       0x03    /* Set ADB modes */
#define ADB_CMD_CLEAR_MODES     0x04    /* Clear ADB modes */
#define ADB_CMD_SET_CONFIG      0x05    /* Set configuration byte */
#define ADB_CMD_SYNC            0x06    /* Sync command */
#define ADB_CMD_WRITE_RAM       0x07    /* Write microcontroller RAM */
#define ADB_CMD_READ_CONFIG     0x08    /* Read configuration byte */
#define ADB_CMD_READ_MODES      0x09    /* Read current modes */
#define ADB_CMD_READ_RAM        0x0B    /* Read microcontroller RAM */
#define ADB_CMD_READ_VERSION    0x0D    /* Read ADB version */
#define ADB_CMD_ENABLE_SRQ      0x50    /* Enable device SRQ */
#define ADB_CMD_FLUSH_BUFFER    0x60    /* Flush buffer */
#define ADB_CMD_SET_REPEAT      0x70    /* Set key repeat rate */
#define ADB_CMD_DISABLE_SRQ     0x71    /* Disable device SRQ */

/*===========================================================================
 * ADB Device Addresses
 *===========================================================================*/

#define ADB_ADDR_KEYBOARD       0x02    /* Keyboard default address */
#define ADB_ADDR_MOUSE          0x03    /* Mouse default address */
#define ADB_ADDR_ABS_DEVICE     0x04    /* Absolute positioning device */
#define ADB_ADDR_RESERVED1      0x05    /* Reserved */
#define ADB_ADDR_RESERVED2      0x06    /* Reserved */
#define ADB_ADDR_MODEM          0x07    /* Modem */
#define ADB_ADDR_TABLET         0x08    /* Graphics tablet */
#define ADB_ADDR_JOYSTICK       0x09    /* Joystick */

/*===========================================================================
 * ADB Protocol Commands (device-level)
 *===========================================================================*/

#define ADB_TALK            0x0C    /* Talk register N */
#define ADB_LISTEN          0x08    /* Listen register N */

/* Register numbers */
#define ADB_REG_0           0x00    /* Primary data register */
#define ADB_REG_1           0x01    /* Device-specific */
#define ADB_REG_2           0x02    /* Device-specific */
#define ADB_REG_3           0x03    /* Device handler ID */

/*===========================================================================
 * Mouse Data Format
 *===========================================================================*/

/* Mouse data byte format (from MOUSE_DATA) */
#define ADB_MOUSE_BUTTON    0x80    /* Mouse button (0=down, 1=up) */
#define ADB_MOUSE_DELTA     0x7F    /* Movement delta mask */

/* Delta values are signed 7-bit */
#define ADB_MOUSE_MAX_DELTA     63      /* Maximum positive delta */
#define ADB_MOUSE_MIN_DELTA     (-64)   /* Maximum negative delta */

/*===========================================================================
 * Keyboard Key Codes
 *===========================================================================*/

/* Common Apple IIgs key codes */
#define ADB_KEY_A           0x00
#define ADB_KEY_S           0x01
#define ADB_KEY_D           0x02
#define ADB_KEY_F           0x03
#define ADB_KEY_H           0x04
#define ADB_KEY_G           0x05
#define ADB_KEY_Z           0x06
#define ADB_KEY_X           0x07
#define ADB_KEY_C           0x08
#define ADB_KEY_V           0x09
#define ADB_KEY_B           0x0B
#define ADB_KEY_Q           0x0C
#define ADB_KEY_W           0x0D
#define ADB_KEY_E           0x0E
#define ADB_KEY_R           0x0F
#define ADB_KEY_Y           0x10
#define ADB_KEY_T           0x11
#define ADB_KEY_1           0x12
#define ADB_KEY_2           0x13
#define ADB_KEY_3           0x14
#define ADB_KEY_4           0x15
#define ADB_KEY_6           0x16
#define ADB_KEY_5           0x17
#define ADB_KEY_EQUALS      0x18
#define ADB_KEY_9           0x19
#define ADB_KEY_7           0x1A
#define ADB_KEY_MINUS       0x1B
#define ADB_KEY_8           0x1C
#define ADB_KEY_0           0x1D
#define ADB_KEY_RBRACKET    0x1E
#define ADB_KEY_O           0x1F
#define ADB_KEY_U           0x20
#define ADB_KEY_LBRACKET    0x21
#define ADB_KEY_I           0x22
#define ADB_KEY_P           0x23
#define ADB_KEY_RETURN      0x24
#define ADB_KEY_L           0x25
#define ADB_KEY_J           0x26
#define ADB_KEY_QUOTE       0x27
#define ADB_KEY_K           0x28
#define ADB_KEY_SEMICOLON   0x29
#define ADB_KEY_BACKSLASH   0x2A
#define ADB_KEY_COMMA       0x2B
#define ADB_KEY_SLASH       0x2C
#define ADB_KEY_N           0x2D
#define ADB_KEY_M           0x2E
#define ADB_KEY_PERIOD      0x2F
#define ADB_KEY_TAB         0x30
#define ADB_KEY_SPACE       0x31
#define ADB_KEY_BACKQUOTE   0x32
#define ADB_KEY_DELETE      0x33
#define ADB_KEY_ESCAPE      0x35
#define ADB_KEY_CONTROL     0x36
#define ADB_KEY_COMMAND     0x37
#define ADB_KEY_SHIFT       0x38
#define ADB_KEY_CAPS_LOCK   0x39
#define ADB_KEY_OPTION      0x3A
#define ADB_KEY_LEFT        0x3B
#define ADB_KEY_RIGHT       0x3C
#define ADB_KEY_DOWN        0x3D
#define ADB_KEY_UP          0x3E

/* Key up flag */
#define ADB_KEY_UP_FLAG     0x80    /* Set when key released */

/*===========================================================================
 * Helper Macros
 *===========================================================================*/

/**
 * Check if a key code indicates key release
 */
#define ADB_IS_KEY_UP(code) (((code) & ADB_KEY_UP_FLAG) != 0)

/**
 * Get base key code (without up flag)
 */
#define ADB_KEY_CODE(code) ((code) & 0x7F)

/**
 * Build ADB protocol command
 */
#define ADB_MAKE_CMD(addr, cmd, reg) \
    (((addr) << 4) | (cmd) | (reg))

/**
 * Extract mouse X delta (signed)
 */
#define ADB_MOUSE_X_DELTA(data) \
    ((int8_t)(((data) & 0x7F) | (((data) & 0x40) ? 0x80 : 0)))

/**
 * Extract mouse Y delta (signed)
 */
#define ADB_MOUSE_Y_DELTA(data) \
    ((int8_t)((((data) >> 8) & 0x7F) | ((((data) >> 8) & 0x40) ? 0x80 : 0)))

#ifdef __cplusplus
}
#endif

#endif /* ADB_REGS_H */
