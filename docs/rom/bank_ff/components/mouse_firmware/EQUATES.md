# Slot 4 Mouse Firmware Equates

| Property | Value |
|----------|-------|
| Component | Slot 4 Mouse Firmware Equates |
| Location | Bank $FF |
| Address Range | $FFC400 - $FFC4FF |
| Size | 256 bytes |
| Source | Apple IIGS Monitor ROM mouse firmware |

**Source:** Apple IIGS Monitor ROM mouse firmware
**ROM Location:** Bank $FF ($FFC400-$FFC4FF)

---

## Slot ROM Entry Points

| Equate | Address | Description |
|--------|---------|-------------|
| BASICSTART | $C400 | Entry point (BRA to OENTBAS) |
| IENTBAS | $C405 | BASIC input entry (IN#4) |
| OENTBAS | $C407 | BASIC output entry (PR#4) |

### Pascal 1.1 Protocol Header

| Equate | Address | Value | Description |
|--------|---------|-------|-------------|
| P11_GENERIC | $C409 | $01 | Generic device signature |
| P11_DEVICE | $C40A | $20 | Device type (pointing device) |
| P11_INIT | $C40B | offset | → PERROR (not supported) |
| P11_READ | $C40C | offset | → PERROR (not supported) |
| P11_WRITE | $C40D | offset | → PERROR (not supported) |
| P11_STATUS | $C40E | offset | → PERROR (not supported) |
| P11_ZERO | $C40F | $00 | Required zero byte |

### Mouse Function Offsets

| Equate | Address | Offset To | Description |
|--------|---------|-----------|-------------|
| TSETMOUSE | $C410 | SETMOUSE | Set mouse mode |
| SERVEMOUSE | $C411 | SERVEMOUSE | Service interrupt |
| TREADMOUSE | $C412 | READMOUSE | Read position/status |
| CLEARMOUSE | $C413 | CLEARMOUSE | Clear position |
| POSMOUSE | $C414 | POSMOUSE | Set position |
| TCLAMPMOUSE | $C415 | CLAMPMOUSE | Set clamp bounds |
| THOMEMOUSE | $C416 | HOMEMOUSE | Center position |
| TINITMOUSE | $C417 | INITMOUSE | Initialize mouse |
| (dummy) | $C418 | CLRCRTS | DIAGMOUSE (not implemented) |
| (dummy) | $C419 | CLRCRTS | COPYRIGHT (not implemented) |
| (dummy) | $C41A | CLRCRTS | TIMEDATA (not implemented) |
| (dummy) | $C41B | CLRCRTS | SETVBLCNTS (not implemented) |
| (dummy) | $C41C | CLRCRTS | OPTMOUSE (not implemented) |

### Identification

| Equate | Address | Value | Description |
|--------|---------|-------|-------------|
| SIG2 | $C4FB | $D6,$C6,$C1,$C2 | Secondary signature bytes |
| VERSION | $C4FF | $01 | Firmware version number |

---

## Slot 4 Screen Holes (Mouse State)

| Equate | Address | Description |
|--------|---------|-------------|
| LO | $047C | Low byte of absolute X position |
| LO+$80 | $04FC | Low byte of absolute Y position |
| HI | $057C | High byte of absolute X position |
| HI+$80 | $05FC | High byte of absolute Y position |
| INFO | $067C | Info byte (bits 6,7 for Y clamps) |
| SPARE | $06FC | Reserved as temporary storage |
| BUTTON | $077C | Button/interrupt status byte |
| MOUSMODE | $07FC | Mouse mode byte |

---

## Slot 0 Screen Holes (Clamp Parameters)

Used during CLAMPMOUSE calls:

| Equate | Address | Description |
|--------|---------|-------------|
| LOWLO | $0478 | Low byte of low clamp value |
| HIGHLO | $04F8 | Low byte of high clamp value |
| LOWHI | $0578 | High byte of low clamp value |
| HIGHHI | $05F8 | High byte of high clamp value |

---

## Bank $E1 Mouse Locations

These mirror the slot 4 screen holes:

| Equate | Address | Description |
|--------|---------|-------------|
| LowAbsX | $E10190 | Low byte of absolute X |
| LowAbsY | $E10191 | Low byte of absolute Y |
| HighAbsX | $E10192 | High byte of absolute X |
| HighAbsY | $E10193 | High byte of absolute Y |
| MseInfo | $E10194 | Info (Y clamp bits) |
| MseSpare | $E10195 | Spare (reserved) |
| MseStat | $E10196 | Button/status byte |
| MseMode | $E10197 | Mouse mode byte |

### Bank $E1 Clamp Values

| Equate | Address | Description |
|--------|---------|-------------|
| LowXClamp | $E101A0 | Low X clamp value (word) |
| HiXClamp | $E101A2 | High X clamp value (word) |
| LowYClamp | $E101A4 | Low Y clamp value (word) |
| HiYClamp | $E101A6 | High Y clamp value (word) |

---

## Button Status Byte Flags

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| BTN0_DOWN | $80 | 7 | Button 0 down now |
| BTN0_LAST | $40 | 6 | Button 0 state at last read |
| MOVED | $20 | 5 | X,Y moved since last read |
| BTN1_DOWN | $10 | 4 | Button 1 down now |
| VBL_INT | $08 | 3 | VBL interrupt occurred |
| BTN_INT | $04 | 2 | Button interrupt occurred |
| MOV_INT | $02 | 1 | Movement interrupt occurred |
| BTN1_LAST | $01 | 0 | Button 1 state at last read |

### Button Detection Patterns

| Condition | Test | Meaning |
|-----------|------|---------|
| Button 0 click | (BTN0_DOWN) AND NOT (BTN0_LAST) | Was up, now down |
| Button 0 release | NOT (BTN0_DOWN) AND (BTN0_LAST) | Was down, now up |
| Button 0 held | (BTN0_DOWN) AND (BTN0_LAST) | Still down |
| Any interrupt | (VBL_INT) OR (BTN_INT) OR (MOV_INT) | Check bits 1-3 |

---

## Mouse Mode Byte Flags

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| VBL_ENABLE | $08 | 3 | Enable VBL interrupts |
| BTN_ENABLE | $04 | 2 | Enable button change interrupts |
| MOV_ENABLE | $02 | 1 | Enable movement interrupts |
| MOUSE_ON | $01 | 0 | Mouse tracking enabled |

### Common Mode Values

| Equate | Value | Description |
|--------|-------|-------------|
| MODE_OFF | $00 | Mouse off |
| MODE_ON | $01 | Mouse on, no interrupts |
| MODE_MOV | $03 | Mouse on, movement interrupts |
| MODE_BTN | $05 | Mouse on, button interrupts |
| MODE_VBL | $09 | Mouse on, VBL interrupts |
| MODE_ALL | $0F | Mouse on, all interrupts |

---

## KeyGlu Hardware Registers

### Status Register ($C027)

| Equate | Address | Description |
|--------|---------|-------------|
| KMSTATUS | $C027 | KeyGlu status register |

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| KM_FULL | $80 | 7 | Mouse register full (data ready) |
| KM_INTEN | $40 | 6 | Mouse interrupt enable |
| KM_YREADY | $02 | 1 | Y position available (0=X, 1=Y) |

### Data Register ($C024)

| Equate | Address | Description |
|--------|---------|-------------|
| MOUSEDATA | $C024 | Mouse data register |

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| MD_BUTTON | $80 | 7 | Button status (1=down) |
| MD_SIGN | $40 | 6 | Delta sign (1=negative) |
| MD_DELTA | $3F | 0-5 | Delta magnitude (0-63) |

---

## Interrupt Control

| Equate | Address | Description |
|--------|---------|-------------|
| CLRVBLINT | $C023 | Clear VBL interrupt (write) |
| IRQ_INTFLAG | $E10084 | Interrupt flag register |

### IRQ_INTFLAG Bits

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| IRQ_VBL | $08 | 3 | VBL interrupt active |

---

## Mouse Tool Calls (Misc Tools $03)

| Equate | Value | Description |
|--------|-------|-------------|
| _ReadMouse | $1703 | Read mouse position and status |
| _InitMouse | $1803 | Initialize mouse |
| _SetMouse | $1903 | Set mouse mode |
| _HomeMouse | $1A03 | Center mouse in clamp region |
| _ClampMouse | $1C03 | Set clamp bounds |

---

## Speed Register

| Equate | Address | Description |
|--------|---------|-------------|
| CYAREG | $C036 | Speed/configuration register |
| SPEED_FAST | $80 | Fast mode bit (2.8MHz) |

---

## Error Codes

| Equate | Value | Description |
|--------|-------|-------------|
| ERR_BADMODE | $03 | Illegal mode (Pascal error) |

Error return convention: SEC (carry set) indicates error.

---

## BASIC Input Buffer

| Equate | Address | Description |
|--------|---------|-------------|
| IN | $0200 | BASIC input buffer |
| BASL | $28 | Screen base address low |
| KSWL | $38 | Input hook low byte |
| KSWH | $39 | Input hook high byte |

---

## Tool Locator

| Equate | Address | Description |
|--------|---------|-------------|
| DISPATCH1 | $E10000 | Tool Locator dispatch |

---

## Internal Dispatch

| Equate | Address | Description |
|--------|---------|-------------|
| MOUSE_DISPATCHER | (Bank $FF) | Native mode mouse dispatch |
| MOUSE_RTNES | (Bank $FF) | Function address table |

### Dispatch Indices

| Index | Function | Description |
|-------|----------|-------------|
| 0 | INITMOUSE | Initialize mouse |
| 2 | CLAMPMOUSE | Set clamp bounds |
| 4 | READMOUSE | Read position/status |
| 6 | MOUSEBASIC | BASIC I/O handler |
| 8 | HOMEMOUSE | Center position |
| $A | SETMOUSE | Set mode |

---

## Keyboard Hardware

| Equate | Address | Description |
|--------|---------|-------------|
| KBD | $C000 | Keyboard data |

Used during BASIC input to detect keypresses for the status return.

---

## Mouse Data Format (GETMDATA Return)

| Register | Content |
|----------|---------|
| X | X data: bit7=BTN1, bit6=sign, bits0-5=delta |
| Y | Y data: bit7=BTN0, bit6=sign, bits0-5=delta |
| Carry | 0=valid data, 1=contaminated/unavailable |

---

## BASIC Return Format

The IN#4 return string uses these character codes:

| Equate | Value | Description |
|--------|-------|-------------|
| PLUS_ASCII | $AB | '+' character (positive sign) |
| MINUS_ASCII | $AD | '-' character (negative sign) |
| COMMA_ASCII | $AC | ',' character (separator) |
| CR_ASCII | $8D | Carriage return (terminator) |
| DIGIT_BASE | $B0 | '0' character base for decimal |

---

## Slot Signature Bytes

| Address | Value | Purpose |
|---------|-------|---------|
| $C401 | $C6 | Part of slot identification |
| $C402 | $C1 | Part of slot identification |
| $C403 | $C2 | Part of slot identification |
| $C4FB | $D6 | Secondary signature |
| $C4FC | $C6 | Secondary signature |
| $C4FD | $C1 | Secondary signature |
| $C4FE | $C2 | Secondary signature |