# C4XXCODE.aii - Slot 4 Mouse Card ROM Page

| Property | Value |
|----------|-------|
| Component | C4XXCODE.aii - Slot 4 Mouse Card ROM Page |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

This file implements the 256-byte ROM page at $C400-$C4FF for the Apple IIgs
slot 4 mouse firmware. It emulates the AppleMouse II card protocol, allowing
ProDOS 8, BASIC, and Pascal applications to use the ADB (Apple Desktop Bus)
mouse through the standard Apple II mouse firmware interface.

On the IIgs, slot 4 is the dedicated "mouse port" -- there is no physical
card, but the firmware provides full AppleMouse II compatibility by
interfacing with the KeyGLU chip (which handles ADB mouse data) and
dispatching to Mouse Manager toolbox calls in bank $FF ROM.

Mouse state is maintained in two parallel locations: traditional slot 4
screen holes (for Apple II compatibility) and bank $E1 dedicated mouse
parameter storage ($E10190-$E10197). The slot 4 firmware synchronizes
between these when called.

Authors: Fern Bachman, Joe Bo (1984-1989)

## Key Routines

| Address/Label    | Entry Point | Description |
|------------------|-------------|-------------|
| $C400            | BRA OENTBAS | Skip over ID bytes to BASIC output entry |
| $C405 IENTBAS   | IN#4 hook   | BASIC input entry (SEC, C=1 = input mode) |
| $C407 OENTBAS   | PR#4 hook   | BASIC output entry (CLC, C=0 = output mode) |
| $C409-$C40E     | Pascal table| Generic sig ($01), device sig ($20), all -> PERROR |
| $C40F-$C41F     | Dispatch tbl| Byte offsets to mouse routine entry points |
| SERVEMOUSE      | ISR entry   | Mouse interrupt service; updates BUTTON byte |
| TSETMOUSE       | Set mode    | Validates mode 0-$0F, calls bank $FF SETMOUSE |
| TREADMOUSE      | Read mouse  | Calls bank $FF READMOUSE (dispatch index $04) |
| TCLAMPMOUSE     | Set clamps  | Sets X/Y position bounds via bank $FF |
| THOMEMOUSE      | Home mouse  | Moves to clamp minimums, syncs via POSMOUSE |
| TINITMOUSE      | Init mouse  | Calls bank $FF INITMOUSE, then CLEARMOUSE |
| CLEARMOUSE      | Clear state | Zeros all screen holes and bank $E1 positions |
| POSMOUSE        | Sync pos    | Flushes KeyGLU data via GETMDATA |
| GODOMOUSE       | Dispatcher  | Switches to native/fast mode, JSL to bank $FF |
| GETMDATA        | Read KeyGLU | Reads X/Y delta bytes from MOUSEDATA register |
| PERROR/PERROR2  | Error stubs | Pascal error (X=3,C=1) / generic error (C=1) |
| PRINTMSG8/16    | Print entry | Bank $FF callable message print with RTL return |

## Data Structures

### Mouse Parameter Memory Map
```
Description              Slot 4 Hole   Bank $E1
----------------------------------------------
Low byte of abs X        $047C (LO)    $E10190
Low byte of abs Y        $04FC (LO+80) $E10191
High byte of abs X       $057C (HI)    $E10192
High byte of abs Y       $05FC (HI+80) $E10193
Info (Y clamp bits 6,7)  $067C (INFO)  $E10194
Spare/temp               $06FC         $E10195
Button/status            $077C (BUTTON)$E10196
Mouse mode               $07FC         $E10197
```

### BUTTON Byte Layout ($077C)
```
Bit 7: Mouse button 0 (main) current state
Bit 6: Button 0 was previously down (latched)
Bit 3: VBL (Vertical Blank) interrupt occurred
Bits 1-3: Movement/interrupt status from KeyGLU
```

### Dispatch Table ($C40F-$C41F)
```
Offset 0: $00 (reserved)     Offset 5: POSMOUSE
Offset 1: TSETMOUSE          Offset 6: TCLAMPMOUSE
Offset 2: SERVEMOUSE         Offset 7: THOMEMOUSE
Offset 3: TREADMOUSE         Offset 8: TINITMOUSE
Offset 4: CLEARMOUSE         Offset 9-13: CLRCRTS (stubs)
```

### Card Signature Bytes ($C4FB-$C4FF)
```
$C4FB: $D6  $C4FC: $C6  $C4FD: $C1  $C4FE: $C2  $C4FF: $01
```
ProDOS detects a mouse card by checking $CnFB=$D6, $Cn05=$38, $Cn07=$18.

### GETMDATA KeyGLU Protocol
```
KMSTATUS bits: 7=data available, 6=interrupts enabled, 1=2nd byte ready, 0=contaminated
MOUSEDATA byte 1: bit7=button1, bit6=X direction, bits0-5=X delta
MOUSEDATA byte 2: bit7=button0, bit6=Y direction, bits0-5=Y delta
```

## Architecture Notes

- GODOMOUSE is the critical bridge between 6502 emulation mode (used by the
  $C4xx entry points) and 65816 native mode (required by bank $FF routines).
  It saves flags/speed, switches to native mode and fast speed, performs a
  JSL to MOUSE_DISPATCHER, then restores emulation mode and speed on return.
- The accumulator is preserved across GODOMOUSE using the XBA trick: the
  original A is swapped into the hidden B accumulator, the speed register is
  manipulated in A, then XBA restores the original value.
- SERVEMOUSE checks two interrupt sources: VBL via IRQ_INTFLAG bit 3, and
  mouse movement via KMSTATUS bits 7 (pending) and 6 (enabled). It returns
  C=0 if the mouse caused the interrupt, C=1 otherwise.
- GETMDATA must be called with interrupts disabled (SEI) because reading the
  two-byte mouse data sequence from MOUSEDATA is not atomic -- an interrupt
  between reads would corrupt the Y delta byte.
- Pascal I/O protocol is not supported for the mouse (all four Pascal entry
  points vector to PERROR returning X=3, C=1).
- PRINTMSG8 and PRINTMSG16 are utility entry points that allow bank $FF code
  to call the monitor's message printing routines with RTL return semantics.

## Cross-References

- **MOUSE_DISPATCHER** (MOUSE.MISC.aii): Bank $FF dispatch table target
- **MOUSE_RTNES** (MOUSE.MISC.aii): Jump table for INITMOUSE/READMOUSE/etc.
- **DISPATCH1**: Firmware toolbox gateway for tool calls ($1703, $1803, $1903, $1C03)
- **IRQ_INTFLAG**: Interrupt status register (VBL detection)
- **KMSTATUS** / **MOUSEDATA**: KeyGLU chip registers for ADB mouse data
- **CLRVBLINT**: Writing here acknowledges/clears VBL interrupt
- **CYAREG**: System speed register (bit 7 = 2.8 MHz fast mode)
- **COPYRIGHT.VCTRS.aii**: INTVTBL2 references PRINTMSG8/PRINTMSG16 vectors