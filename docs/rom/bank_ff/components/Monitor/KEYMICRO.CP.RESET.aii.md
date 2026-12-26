# KEYMICRO.CP.RESET.aii

| Property | Value |
|----------|-------|
| Component | KEYMICRO.CP.RESET.aii |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

This module handles communication with the ADB (Apple Desktop Bus) keyboard microcontroller (GLU - General Logic Unit) during system reset and Control Panel exit. It provides two primary entry points:

- **RESETFDB** -- Called during hardware RESET to fully initialize the keyboard microcontroller, detect power-up state, check for diagnostic entry, and configure all keyboard/mouse parameters from battery RAM preferences.
- **PANELFDB** -- Called on exit from the Control Panel desk accessory to reconfigure the keyboard microcontroller with updated user preferences while preserving system state.

The module also contains the low-level communication routines (CMDSEND, SENDDATA, RCVDATA) used throughout the firmware to exchange bytes with the keyuc hardware.

Authors: Peter & Fern (1985-1987), Joe Bo (1987-1989)

## Key Constants/Equates

| Name | Value | Description |
|------|-------|-------------|
| MICROPOWER | $A5 | Power-up signature byte stored in keyuc RAM at $0051 |
| DATAFULL | bit 5 | KMSTATUS mask for data-register-full flag |
| ERRCODE | $0911 | Fatal ADB communication error code for SYSDEATH |

### Keyuc Commands

| Command | Hex | Description |
|---------|-----|-------------|
| Set Modes | $04 | Set mode bits (caps lock, buffering, dual speed) |
| Clear Modes | $05 | Clear mode bits |
| Set Configuration | $06 | Set repeat rate, keyboard layout, character set |
| Synch | $07 | Full reset/initialize the keyuc |
| Write Memory | $08 | Write byte to keyuc internal RAM (addr_lo, addr_hi, data) |
| Read Memory | $09 | Read byte from keyuc internal RAM (addr_lo, addr_hi -> data) |
| Read Version | $0D | Returns keyuc firmware version byte |
| Set Kbd Mouse | $12 | Set keyboard-mouse emulation parameters |
| Set Disk Eject | $13 | Set disk eject option key assignments |
| Disable Mouse SRQ | $73 | Disable mouse service request (rev2 bug workaround) |
| Listen R3 Addr 3 | $B3 | Configure mouse ADB device handler/resolution |

### Hardware Registers

| Register | Address | Description |
|----------|---------|-------------|
| DATAREG | I/O | Data register for reading from keyuc |
| KMSTATUS | I/O | Status: bit 0=cmd reg full, bit 5=data available |
| CMDREG | I/O | Command/data register for writing to keyuc |
| CYAREG | $C036 | CYA register: bit 6=power-up, bit 7=speed |
| BUTN0 | I/O | Open Apple (Command) key button latch (bit 7) |
| BUTN1 | I/O | Closed Apple (Option) key button latch (bit 7) |
| KEYMODREG | I/O | Keyboard modifier register (bit 0=Shift) |
| STATEREG | $C068 | System state register |

### Battery RAM Preferences (Bank $E1)

| Variable | Description |
|----------|-------------|
| USERCAPS | Caps lock mode preference |
| USERKBUFF | Keyboard buffering on/off |
| USERDUAL | Dual speed keyboard option |
| USERFSPDE | Fast space/delete in dual speed mode |
| USERDISP | Character set (display language, 0-7) |
| USERLANG | Keyboard layout selection (0-9) |
| USERRDLY | Delay before key repeat starts (0-3) |
| USERRSPD | Key repeat speed/rate (0-9) |
| USERMDLY | Mouse delay-to-start (0-4) |
| USERHMR | Mouse tracking resolution / handler ID (0-4) |
| USERSPRT | Mouse acceleration rate (0-4) |
| USERMAXSP | Mouse maximum speed (0-4) |
| USERD1EJ | Internal disk 1 eject option key |
| USERD2EJ | Internal disk 2 eject option key |

## Data Structures

### Mode Byte (built by SETUPMODE)

Bit positions after shifting:

| Bit | Function |
|-----|----------|
| 6 | Caps Lock swap mode (from USERCAPS) |
| 4 | Keyboard buffering enable (from USERKBUFF) |
| 3 | Dual speed keyboard mode (from USERDUAL) |
| 2 | Include Space/Delete in dual speed (from USERFSPDE) |

### Configuration Bytes (sent by SETUPCNFG, 3 bytes)

| Byte | Content |
|------|---------|
| 1 | $32 fixed (timing/debounce parameters) |
| 2 | Character set (high nibble) OR Keyboard layout (low nibble) |
| 3 | Delay-to-repeat (high nibble) OR Repeat rate (low nibble) |

Repeat rate encoding differs by keyuc version:
- Old keyuc (version < $06): 3 bits, inverted (0=fastest, 7=slowest)
- New keyuc (version >= $06): 4 bits, non-inverted (0=slowest, 9=fastest)

### Keyboard-Mouse Parameters (sent by SETKBDMSE, 2 bytes)

| Byte | Content |
|------|---------|
| 1 | Mouse delay-to-start (high nibble) OR Mouse tracking (low nibble) |
| 2 | Acceleration (high nibble, inverted) OR Max speed (low nibble) |

### IRQ Vectors (6 bytes each, Bank $E1)

| Vector | Structure |
|--------|-----------|
| IRQ_FLUSH | $5C (JML opcode) + 16-bit address + bank byte |
| IRQ_MICRO | $5C (JML opcode) + 16-bit address + bank byte |

## Architecture Notes

### RESETFDB Execution Phases

1. **Drain** -- Read/discard pending data from keyuc (timeout ~30ms, 6000 iterations)
2. **Synch** -- Send command $07 to fully reset the keyuc
3. **Configure** -- Send preliminary mode, config, mouse, and disk eject settings
4. **Clear Flags** -- Zero STATUSTMP and FLAGS
5. **Wait** -- ~163ms delay for keyuc button state stabilization (timing-critical)
6. **Diagnostics Check** -- If both Apple keys held OR DIAGTYPE bit 7 set, enter DIAGS
7. **Boot Modifiers** -- Both Apple keys: force cold boot; +Shift: clear RAM disk
8. **Disable Mouse SRQ** -- Command $73 to fix rev2 keyuc spurious interrupt bug
9. **IRQ Vectors** -- Install JML-to-SECRTL at IRQ_FLUSH and IRQ_MICRO
10. **Machine Detection** -- Read keyuc version; CYA (>= $06) vs FPI (< $06) power-up detection
11. **Final Config** -- Re-send configuration with correct repeat rate encoding
12. **Layout Tables** -- Populate LAYOUTS (10 entries) and LANGS (8 entries) buffers

### Power-Up Detection

- **CYA machines** (keyuc >= $06): CYAREG bit 6 indicates first power-up. Also reads keyuc port 3 ($00E8) for GS model identification bits. TRB clears the power-up indicator.
- **FPI machines** (keyuc < $06): Reads keyuc RAM location $0051 for signature byte $A5. If absent, writes $A5 to mark power-on has occurred.

### Communication Protocol

The COMMSEND routine handles the hardware handshake:
1. Wait for KMSTATUS bit 0 = 0 (command register empty, up to 10 retries)
2. Write byte to CMDREG
3. Wait for KMSTATUS bit 0 = 0 again (keyuc acknowledged, timeout ~30ms)
4. On timeout: unwind stack and call SYSDEATH with error $0911

RCVDATA waits for KMSTATUS bit 5 = 1 (data available, timeout ~50ms), then reads DATAREG.

### Error Handling

Stack cleanup depth is tracked via the Carry flag:
- C=0 (from CMDSEND/SENDDATA): clean 4 bytes from stack
- C=1 (from SENDDATA0): clean 6 bytes from stack

All communication errors terminate at ADBERR, which displays the $0911 system death screen.

## Cross-References

| Symbol | File | Relationship |
|--------|------|--------------|
| DIAGS | Diagnostics ROM | Jump target when both Apple keys held |
| RAMVCTRS2 | (init routines) | Sets up bank $E1 interrupt vectors |
| SECRTL | (secondary RTL) | Default target for IRQ_FLUSH/IRQ_MICRO vectors |
| ADBSENDTL | ADB Toolbox | Direct tool entry for SendCommand (bypasses Tool Locator) |
| SYSDEATH | (error handler) | Fatal error display routine |
| SOFTEV/PWREDUP | Page $03 vectors | Warm start validation bytes |
| CP.MAIN | Control Panel | Calls PANELFDB on exit |
| SLOT.ARBITER | This directory | SETSPEED uses CYAREG for speed control |
| CP.EQUATES | This directory | Defines battery RAM preference field names |