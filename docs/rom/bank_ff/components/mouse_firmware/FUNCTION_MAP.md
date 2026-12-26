# Slot 4 Mouse Firmware Function Map

| Property | Value |
|----------|-------|
| Component | Slot 4 Mouse Firmware Function Map |
| Location | Bank $FF |
| Address Range | $FFC400 - $FFC4FF |
| Size | 256 bytes |
| Source | Apple IIGS Monitor ROM mouse firmware |

**Source:** Apple IIGS Monitor ROM mouse firmware
**ROM Location:** Bank $FF ($FFC400-$FFC4FF + dispatch routines)

---

## $C400-$C4FF: Slot ROM Space

### Entry Points ($C400-$C420)

| Address | Label | Description |
|---------|-------|-------------|
| $C400 | BASICSTART | Main entry (BRA to OENTBAS) |
| $C401 | (signature) | $C6,$C1,$C2 signature bytes |
| $C405 | IENTBAS | BASIC input entry (SEC, skip CLC) |
| $C407 | OENTBAS | BASIC output entry (CLC, BRA @1) |
| $C409 | (P11 header) | Pascal 1.1 protocol header |
| $C410 | (offsets) | Mouse function offset table |

### Protocol Header ($C409-$C41C)

| Address | Label | Description |
|---------|-------|-------------|
| $C409 | (generic) | $01 - Generic signature |
| $C40A | (device) | $20 - Pointing device type |
| $C40B | PERROR offset | Pascal INIT (returns error) |
| $C40C | PERROR offset | Pascal READ (returns error) |
| $C40D | PERROR offset | Pascal WRITE (returns error) |
| $C40E | PERROR offset | Pascal STATUS (returns error) |
| $C40F | (zero) | $00 required byte |
| $C410 | TSETMOUSE | Offset to SETMOUSE |
| $C411 | SERVEMOUSE | Offset to SERVEMOUSE |
| $C412 | TREADMOUSE | Offset to READMOUSE |
| $C413 | CLEARMOUSE | Offset to CLEARMOUSE |
| $C414 | POSMOUSE | Offset to POSMOUSE |
| $C415 | TCLAMPMOUSE | Offset to CLAMPMOUSE |
| $C416 | THOMEMOUSE | Offset to HOMEMOUSE |
| $C417 | TINITMOUSE | Offset to INITMOUSE |
| $C418 | CLRCRTS | Dummy (DIAGMOUSE) |
| $C419 | CLRCRTS | Dummy (COPYRIGHT) |
| $C41A | CLRCRTS | Dummy (TIMEDATA) |
| $C41B | CLRCRTS | Dummy (SETVBLCNTS) |
| $C41C | CLRCRTS | Dummy (OPTMOUSE) |

### Mouse Functions ($C420-$C4A0)

| Address | Label | Description |
|---------|-------|-------------|
| $C420 | @1 | BASIC entry continuation |
| $C430 | SERVEMOUSE | User entry - Service interrupt |
| $C460 | @1 | SERVEMOUSE interrupt check |
| $C470 | @2 | SERVEMOUSE button update |
| $C480 | TSETMOUSE | Set mouse mode |
| $C4A0 | PERROR | Pascal error return (X=$03) |
| $C4A8 | PERROR2 | Error exit (SEC, RTS) |
| $C4B0 | TINITMOUSE | Initialize mouse |
| $C4C0 | CLEARMOUSE | Clear mouse position |
| $C4E0 | POSMOUSE | Set mouse position |
| $C4F0 | CLRCRTS | Clear carry and return |

### More Functions ($C4xx continued)

| Address | Label | Description |
|---------|-------|-------------|
| $C4xx | TCLAMPMOUSE | Set clamp bounds |
| $C4xx | TREADMOUSE | Read mouse position |
| $C4xx | GODOMOUSE | Native mode wrapper |
| $C4xx | GETMDATA | Read raw KeyGlu data |
| $C4xx | THOMEMOUSE | Home mouse position |
| $C4xx | PRINTMSG8 | External print (8-bit) RTL |
| $C4xx | PRINTMSG16 | External print (16-bit) RTL |

### Identification ($C4FB-$C4FF)

| Address | Label | Description |
|---------|-------|-------------|
| $C4FB | (signature) | $D6,$C6,$C1,$C2 secondary signature |
| $C4FF | VERSION | $01 version number |

---

## Bank $FF Dispatch Routines (MOUSE.MISC.aii)

### Dispatcher

| Address | Label | Description |
|---------|-------|-------------|
| MOUSE_DISPATCHER | — | CLD, JMP (MOUSE_RTNES,X) |
| MOUSE_RTNES | — | Function address table |

### Function Table (MOUSE_RTNES)

| Index | Address | Label | Description |
|-------|---------|-------|-------------|
| $00 | DC.W | INITMOUSE | Initialize mouse |
| $02 | DC.W | CLAMPMOUSE | Set clamp bounds |
| $04 | DC.W | READMOUSE | Read position/status |
| $06 | DC.W | MOUSEBASIC | BASIC I/O handler |
| $08 | DC.W | HOMEMOUSE | Home mouse position |
| $0A | DC.W | SETMOUSE | Set mouse mode |

### Native Mode Functions

| Address | Label | Description |
|---------|-------|-------------|
| — | SETMOUSE | Call _SetMouse ($1903) |
| — | MOUSEBASIC | BASIC I/O with decimal conversion |
| — | HOMEMOUSE | Copy clamps to position, call $1A03 |
| — | READMOUSE | Sync holes, call $1703, update holes |
| — | INITMOUSE | Call _InitMouse ($1803) with slot=4 |
| — | CLAMPMOUSE | Sync mode/info, call $1C03, update |

### Utility Routines

| Address | Label | Description |
|---------|-------|-------------|
| — | MHEXTODEC | Convert hex to decimal ASCII |
| — | HEXDEC2 | Decimal conversion inner loop |

---

## Function Calling Conventions

### From Emulation Mode (Apple Mouse II Compatible)

```asm
; Standard calling convention:
; X = don't care (except BASIC calls)
; Y = don't care (except BASIC calls)
; A = parameter for some functions

; Example: Initialize mouse
        LDY #$17            ; INITMOUSE offset from table
        JSR CALL_MOUSE      ; JSR ($C400),Y equivalent

; Example: Set mode
        LDA #$03            ; Mode = on + movement interrupts
        LDY #$10            ; TSETMOUSE offset
        JSR CALL_MOUSE

; Helper routine:
CALL_MOUSE:
        JMP ($C400),Y       ; Indirect indexed jump
```

### INITMOUSE

**Input:** None (A, X, Y don't care)
**Output:** C=0 on success

```asm
TINITMOUSE:
        LDX #$00            ; Index for INITMOUSE in dispatch
        JSR GODOMOUSE       ; → INITMOUSE
        ; Falls through to CLEARMOUSE
```

### SETMOUSE

**Input:** A = Mode byte (0-$0F)
**Output:** C=0 on success, C=1 if mode ≥ $10

```asm
TSETMOUSE:
        CMP #$10            ; Validate mode
        BCS PERROR2         ; Error if >= $10
        LDX #$0A            ; Index for SETMOUSE
        JSR GODOMOUSE       ; → SETMOUSE
        LDA >MSEMODE        ; Get bank $E1 mode
        STA MOUSMODE        ; Update screen hole
        CLC
        RTS
```

### SERVEMOUSE

**Input:** None
**Output:** C=0 if mouse interrupt, C=1 if not

```asm
SERVEMOUSE:
        LDA #$0E            ; Reset bits 1,2,3
        TRB BUTTON
        LDA >IRQ_INTFLAG    ; Check VBL
        ; ... VBL handling ...
        BIT KMSTATUS        ; Check KeyGlu
        BVC @2              ; Interrupts not enabled
        BPL @2              ; No interrupt pending
        LDA #$E             ; Set interrupt bits
        TAY
        TSB BUTTON
@2:     LDA BUTTON
        STA MSESTAT         ; Update bank $E1
        TYA
        BEQ PERROR2         ; Y=0: not mouse interrupt
        CLC                 ; C=0: was mouse interrupt
        RTS
```

### READMOUSE

**Input:** None
**Output:** Screen holes updated, C=0 on success

```asm
TREADMOUSE:
        LDX #$04            ; Index for READMOUSE
        ; Falls through to GODOMOUSE
```

### CLEARMOUSE

**Input:** None
**Output:** C=0 on success

```asm
CLEARMOUSE:
        STZ HI              ; Clear screen holes
        STZ LO
        STZ HI+$80
        STZ LO+$80
        STZ BUTTON
        LDX #$03            ; Clear bank $E1 too
        LDA #$00
@1:     STA >LowAbsX,X
        DEX
        BPL @1
        STA >MseStat
        ; Falls through to POSMOUSE
```

### POSMOUSE

**Input:** None (uses current screen hole values)
**Output:** C=0 on success

```asm
POSMOUSE:
        PHP                 ; Disable interrupts
        SEI
        JSR GETMDATA        ; Clear pending KeyGlu data
        PLP
CLRCRTS:
        CLC
        RTS
```

### CLAMPMOUSE

**Input:** A=0 for X clamps, A=1 for Y clamps
**Input:** Slot 0 screen holes set with min/max values
**Output:** C=0 on success

```asm
TCLAMPMOUSE:
        LDX #$02            ; Index for CLAMPMOUSE
        JSR GODOMOUSE
        ; Returns to caller
```

### HOMEMOUSE

**Input:** None
**Output:** Screen holes updated with center position, C=0

```asm
THOMEMOUSE:
        LDX #$08            ; Index for HOMEMOUSE
        JSR GODOMOUSE
        BRA POSMOUSE        ; Exit via POSMOUSE
```

---

## Native Mode Wrapper

```asm
GODOMOUSE:
        PHP                 ; Save carry/overflow
        CLC                 ; Native mode
        XCE
        PLP                 ; Restore c/v
        XBA                 ; Preserve A
        LDA CYAREG          ; Save speed
        PHA
        ORA #$80            ; High speed
        STA CYAREG
        XBA                 ; Restore A
        JSL >MOUSE_DISPATCHER
        PHP                 ; Save carry
        SEC                 ; Emulation mode
        XCE
        PLP                 ; Restore carry
        XBA                 ; Preserve A
        PLA                 ; Restore speed
        STA CYAREG
        XBA                 ; Restore A
        RTS
```

---

## GETMDATA (KeyGlu Read)

Reads raw mouse data from KeyGlu hardware.

**Output:**
- X = X data (bit7=BTN1, bit6=sign, bits0-5=delta)
- Y = Y data (bit7=BTN0, bit6=sign, bits0-5=delta)
- C = 0 if valid, 1 if contaminated/unavailable

```asm
GETMDATA:
        LDA KMSTATUS        ; Check data ready
        BPL PERROR2         ; Bit 7=0: no data
        ROR A               ; Check contamination
        ROR A               ; Bit 1 → carry
        LDA MOUSEDATA       ; Read X data
        TAX                 ; Save in X
        BCS PERROR2         ; C=1: contaminated
        LDA KMSTATUS        ; Verify Y ready
        AND #$02            ; Bit 1 should be set
        BEQ PERROR2         ; Not ready
        LDA MOUSEDATA       ; Read Y data
        TAY                 ; Save in Y
        CLC                 ; Success
        RTS
```

---

## BASIC I/O Handler (MOUSEBASIC)

Handles IN#4 and PR#4 from BASIC.

```asm
MOUSEBASIC:
        TYX                 ; Restore X from Y
        BCS @11             ; C=1: input request
        ; Output handling (PR#4):
        LDY #>OENTBAS
        CPY KSWH            ; Check if input hook set
        ; ...
        ; Initialize mouse from A parameter (0 or 1)
        ; ...
        BRA MBASICOUT4

@11:    ; Input handling (IN#4):
        ; Restore flashing cursor
        ; Set input hook to IENTBAS
        JSL >READMOUSE
        ; Convert X position to ASCII
        LDA LO
        LDX HI
        LDY #$05
        JSR MHEXTODEC
        ; Convert Y position to ASCII
        LDA LO+$80
        LDX HI+$80
        LDY #$0C
        JSR MHEXTODEC
        ; Check keyboard and button
        ; Convert to status code
        ; Store in input buffer with CR
        LDX #$11            ; Buffer length
        ; ...
MBASICOUT4:
        RTL
```

---

## Decimal Conversion (MHEXTODEC)

Converts 16-bit hex to ASCII decimal string.
Written by Rich Williams.

**Input:**
- A = Low byte of number
- X = High byte of number
- Y = Position of ones digit in buffer

**Output:**
- IN+Y..IN+Y-5 = ASCII decimal string
- Sign character placed before number

```asm
MHEXTODEC:
        CPX #$80            ; Negative?
        BCC HEXDEC2
        ; Two's complement for negative
        EOR #$FF
        ADC #$00
        ; ... X likewise ...
        SEC                 ; Flag negative
HEXDEC2:
        STA IN+$21          ; Store number
        STX IN+$20
        LDA #$AB            ; '+' default
        BCC @1
        LDA #$AD            ; '-' if negative
@1:     PHA                 ; Save sign
        LDA #$AC            ; Store comma
        STA IN+1,Y
        JSR @2              ; Convert
        PLA
        STA IN,Y            ; Store sign
        RTS
@2:     ; Divide by 10 loop
        LDX #16+1
        LDA #$00
        CLC
@3:     ROL A
        CMP #10
        BCC @4
        SBC #10
@4:     ROL IN+$21
        ROL IN+$20
        DEX
        BNE @3
        ORA #$B0            ; Make ASCII
        STA IN,Y
        DEY
        ; Check for end positions
        BNE @2
        RTS
```

---

## Tool Call Wrappers

### SETMOUSE (Native)

```asm
SETMOUSE:
        REP #$30            ; 16-bit mode
        PHA                 ; Push mode
        LDX #$1903          ; _SetMouse
        JSL >DISPATCH1
        RTL
```

### INITMOUSE (Native)

```asm
INITMOUSE:
        REP #$30            ; 16-bit mode
        LDA #$0004          ; MouseSlot = 4
        PHA
        LDX #$1803          ; _InitMouse
        JSL >DISPATCH1
        SEP #$30            ; 8-bit mode
        RTL
```

### READMOUSE (Native)

```asm
READMOUSE:
        PHP                 ; Disable interrupts
        SEI
        ; Sync screen holes → bank $E1
        LDA MOUSMODE
        STA >MSEMODE
        ; ... other parameters ...
        REP #$30            ; 16-bit mode
        PHA                 ; Space for results (6 bytes)
        PHA
        PHA
        LDX #$1703          ; _ReadMouse
        JSL >DISPATCH1
        SEP #$30            ; 8-bit mode
        ; Pull results and update screen holes
        PLA                 ; Mode
        STA MOUSMODE
        PLA                 ; Button
        STA BUTTON
        ; ... position bytes ...
        PLP
        CLC
        RTL
```

### HOMEMOUSE (Native)

```asm
HOMEMOUSE:
        ; Copy clamp centers to position screen holes
        LDX #4
@11:    LDA >LOWXCLAMP-1,X
        PHA
        DEX
        BNE @11
@12:    PLA
        STA LO,X            ; X=0 for X, X=$80 for Y
        ; ...
        REP #$30
        LDX #$1A03          ; _HomeMouse
        JSL >DISPATCH1
        SEP #$30
        RTL
```

### CLAMPMOUSE (Native)

```asm
CLAMPMOUSE:
        PHA                 ; Save A (0=X, 1=Y)
        ; Sync mode and info
        LDA MOUSMODE
        STA >MSEMODE
        LDA INFO
        STA >MSEINFO
        PLA
        AND #$01
        TAX
        BNE @1              ; Y clamps
        ; X clamps: push user values, get Y clamps from bank $E1
        ; ...
@1:     ; Y clamps: push user values, get X clamps from bank $E1
        ; ...
@2:     REP #$30
        LDX #$1C03          ; _ClampMouse
        JSL >DISPATCH1
        SEP #$30
        ; Update screen holes from bank $E1
        LDA >MSEMODE
        STA MOUSMODE
        LDA >MSEINFO
        STA INFO
        RTL
```

---

## Address Summary

### Slot ROM Functions

| Address | Label | Type |
|---------|-------|------|
| $C400 | BASICSTART | Entry |
| $C405 | IENTBAS | Entry |
| $C407 | OENTBAS | Entry |
| $C430 | SERVEMOUSE | User callable |
| $C480 | TSETMOUSE | User callable |
| $C4B0 | TINITMOUSE | User callable |
| $C4C0 | CLEARMOUSE | User callable |
| $C4E0 | POSMOUSE | User callable |
| $C4xx | TCLAMPMOUSE | User callable |
| $C4xx | TREADMOUSE | User callable |
| $C4xx | THOMEMOUSE | User callable |

### Internal Helpers

| Address | Label | Type |
|---------|-------|------|
| $C4xx | GODOMOUSE | Wrapper |
| $C4xx | GETMDATA | Hardware I/O |
| $C4A0 | PERROR | Error handler |
| $C4F0 | CLRCRTS | Exit routine |

### Native Mode Dispatch

| Address | Label | Type |
|---------|-------|------|
| (Bank $FF) | MOUSE_DISPATCHER | Dispatcher |
| (Bank $FF) | MOUSE_RTNES | Jump table |
| (Bank $FF) | SETMOUSE | Tool wrapper |
| (Bank $FF) | READMOUSE | Tool wrapper |
| (Bank $FF) | INITMOUSE | Tool wrapper |
| (Bank $FF) | CLAMPMOUSE | Tool wrapper |
| (Bank $FF) | HOMEMOUSE | Tool wrapper |
| (Bank $FF) | MOUSEBASIC | BASIC handler |
| (Bank $FF) | MHEXTODEC | Utility |

---

## References

- Slot 4 mouse slot-ROM firmware
- Mouse dispatch routines
- Mouse variable documentation
- Apple IIGS Firmware Reference, Chapter 8