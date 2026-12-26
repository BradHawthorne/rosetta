# Apple IIGS Firmware Entry Points — Quick Reference

| Property | Value |
|----------|-------|
| Component | Apple IIGS Firmware Entry Points — Quick Reference |
| Location | Bank $FF |
| Address Range | $FF0000 - $FFFFFF |
| Size | 65,536 bytes |


## Purpose

This document provides a single-page reference for all firmware entry points in Bank $FF. Use this for quick lookups when developing, debugging, or analyzing ROM code.

**Authoritative Source**: Derived from component documentation in this directory.

## Entry Point Summary by Component

### Serial Driver ($FF0000)

| Address | Name | Convention | Purpose |
|---------|------|------------|---------|
| $FF0000 | BASIC_ENTRY | A=char, X=slot | BASIC PR#1/PR#2 character output |
| $FF0003 | PASCAL_ENTRY | A=cmd, X=slot | Pascal device protocol (Init/Read/Write/Status) |
| $FF0006 | EXT_ENTRY | A=func, XY=params | Extended interface (deprecated) |
| $FF0009 | ATDEQ_ENTRY | (internal) | AppleTalk dequeue coordination |
| $FF000C | MAIN_DISPATCH | (internal) | Main serial dispatch routine |

**Calling Convention**: Set X to slot number ($C1 or $C2), then JSR to entry point.

### SmartPort Driver ($FF5600)

| Address | Name | Convention | Purpose |
|---------|------|------------|---------|
| $FF5600 | SP_DISPATCH | Inline params | SmartPort main dispatch |
| $FF5603 | SP_STATUS | Inline params | SmartPort status call |
| $FF5606 | SP_READWRITE | Inline params | SmartPort read/write call |

**Calling Convention**: JSR to entry, followed by inline command byte and parameter pointer:
```asm
    JSR $FF5600
    DB  command_code
    DW  param_list_address
    ; Returns here with error in A, carry set on error
```

### Monitor ($FF7600)

| Address | Name | Convention | Purpose |
|---------|------|------------|---------|
| $FF7600 | MONITOR_ENTRY | None | Monitor cold start (interactive) |
| $FFC074 | IRQHANDLER | (interrupt) | Master interrupt dispatcher |
| $FFFA62 | RESET_HANDLER | (hardware) | Reset vector target |
| $FFFB00 | CONTROL_PANEL | (internal) | Control Panel desk accessory |

**Key Monitor Routines** (within Monitor code):
| Address | Name | Purpose |
|---------|------|---------|
| $FF7700 | GETLN | Get input line |
| $FF7800 | COUT | Character output |
| $FF7900 | RDKEY | Read keyboard |
| $FFA000 | PRNTAX | Print A and X as hex |

*Note: Internal routine addresses are approximate — use symbol table for exact values.*

### Slot ROMs ($FFC100-$FFC7FF)

Each slot ROM provides standard Apple II identification and entry points:

| Slot | Address | ID Byte | Device | Entry Point |
|------|---------|---------|--------|-------------|
| 1 | $FFC100 | $38 | Modem Port | $FFC105 (Pascal), $FFC10D (BASIC) |
| 2 | $FFC200 | $38 | Printer Port | $FFC205 (Pascal), $FFC20D (BASIC) |
| 3 | $FFC300 | $18 | 80-Column | $FFC305 (Init) |
| 4 | $FFC400 | $20 | Mouse | $FFC405 (ReadMouse), $FFC408 (ClearMouse) |
| 5 | $FFC500 | $20 | SmartPort | $FFC505 (ProDOS entry) |
| 6 | $FFC600 | — | Disk II Boot | $FFC600 (Boot entry) |
| 7 | $FFC700 | $24 | AppleTalk | $FFC705 (Init) |

**Slot ROM Standard Offsets**:
| Offset | Purpose |
|--------|---------|
| $Cn00 | First instruction (usually CLD or LDA) |
| $Cn05 | ProDOS/Pascal device entry |
| $Cn07 | ID byte location |
| $CnFB | Signature byte 1 ($xx) |
| $CnFC | Reserved |
| $CnFD | Signature byte 2 |
| $CnFE | Signature byte 3 |
| $CnFF | Signature byte 4 ($00 = SmartPort capable) |

### Applesoft BASIC ($FFD000)

| Address | Name | Convention | Purpose |
|---------|------|------------|---------|
| $FFD000 | APPLESOFT_COLD | None | Applesoft cold start |
| $FFD003 | APPLESOFT_WARM | None | Applesoft warm start (keep program) |

**Key Applesoft Entry Points**:
| Address | Name | Purpose |
|---------|------|---------|
| $FFD3D9 | CHRGET | Get next character from program |
| $FFD410 | NEWSTT | Execute next statement |
| $FFD56C | FRMEVL | Evaluate expression |
| $FFD7B0 | ERROR | Error handler |
| $FFD8BB | READY | Command prompt loop |
| $FFEB08 | FOUT | Float to string |
| $FFEBCE | FIN | String to float |
| $FFEA7E | FADD | Floating add |
| $FFEAD8 | FSUB | Floating subtract |
| $FFEAE0 | FMULT | Floating multiply |
| $FFEB63 | FDIV | Floating divide |

*Note: Addresses are for ROM 03. Earlier ROMs may differ slightly.*

### CPU Vectors ($FFFFE4-$FFFFFF)

| Address | Vector | Target | Mode | Purpose |
|---------|--------|---------------|------|---------|
| $FFFFE4 | COP | TBD | Native | COP instruction handler |
| $FFFFE6 | BRK | TBD | Native | BRK instruction handler |
| $FFFFEA | NMI | TBD | Native | Non-maskable interrupt |
| $FFFFEE | IRQ | TBD | Native | Interrupt request |
| $FFFFF4 | COP | TBD | Emulation | Emulation COP |
| $FFFFFA | NMI | TBD | Emulation | Emulation NMI |
| $FFFFFC | RESET | $FA62 | Emulation | Reset handler ($FFFA62) |
| $FFFFFE | IRQ | $C074 | Emulation | Master IRQ ($FFC074) |

**Vector Usage**:
- Reset: CPU fetches from $FFFFFC-$FFFFFD, jumps to $FFFA62
- IRQ: CPU fetches from $FFFFFE-$FFFFFF, jumps to $FFC074
- Both vectors contain 16-bit addresses in Bank $FF

## Entry Points by Address (Sorted)

| Address | Component | Name | Purpose |
|---------|-----------|------|---------|
| $FF0000 | Serial | BASIC_ENTRY | BASIC character I/O |
| $FF0003 | Serial | PASCAL_ENTRY | Pascal device protocol |
| $FF0006 | Serial | EXT_ENTRY | Extended interface |
| $FF0009 | Serial | ATDEQ_ENTRY | AppleTalk dequeue |
| $FF5600 | SmartPort | SP_DISPATCH | Main dispatch |
| $FF5603 | SmartPort | SP_STATUS | Status call |
| $FF5606 | SmartPort | SP_READWRITE | Read/write call |
| $FF6400 | Diagnostics | DIAG_ENTRY | POST entry point |
| $FF7600 | Monitor | MONITOR_ENTRY | Monitor cold start |
| $FFC074 | Monitor | IRQHANDLER | Master IRQ dispatcher |
| $FFC100 | Serial | C1XX_ENTRY | Slot 1 (Modem) ROM |
| $FFC200 | Serial | C2XX_ENTRY | Slot 2 (Printer) ROM |
| $FFC300 | Monitor | C3XX_ENTRY | Slot 3 (80-col) ROM |
| $FFC400 | Monitor | C4XX_ENTRY | Slot 4 (Mouse) ROM |
| $FFC500 | SmartPort | C5XX_ENTRY | Slot 5 (SmartPort) ROM |
| $FFC600 | SmartPort | C6XX_ENTRY | Slot 6 (Disk II) ROM |
| $FFC700 | ATALK | C7XX_ENTRY | Slot 7 (AppleTalk) ROM |
| $FFD000 | Applesoft | APPLESOFT_COLD | BASIC cold start |
| $FFFA62 | Monitor | RESET_HANDLER | Reset target |
| $FFFFFE | Vectors | EMU_IRQ | Emulation IRQ vector |

## Calling Convention Reference

### BASIC Interface (PR#/IN#)
```asm
    LDX #$Cn        ; Slot number ($C1 or $C2)
    LDA char        ; Character to output
    JSR $FF0000     ; BASIC entry
```

### Pascal Device Protocol
```asm
    LDX #$Cn        ; Slot number
    LDA #cmd        ; Command: 0=Init, 1=Read, 2=Write, 3=Status
    JSR $FF0003     ; Pascal entry
    ; Returns: carry clear = success, carry set = error
```

### SmartPort Protocol
```asm
    JSR $FF5600     ; SmartPort dispatch
    DB  $00         ; Command: $00=Status, $01=ReadBlock, $02=WriteBlock
    DW  param_list  ; Parameter list address
    BCS error       ; Carry set = error, A = error code
```

### Interrupt Handler Entry
```asm
    ; Called automatically by CPU on IRQ
    ; Handler at $FFC074 identifies source and dispatches
    ; User handlers registered via interrupt manager
```

## Quick Lookup Table

| Need to... | Use Address | Entry |
|------------|-------------|-------|
| Output character to serial | $FF0000 | BASIC_ENTRY |
| Initialize serial port | $FF0003 | PASCAL_ENTRY (cmd=0) |
| Read disk block | $FF5600 | SP_DISPATCH (cmd=$01) |
| Write disk block | $FF5600 | SP_DISPATCH (cmd=$02) |
| Get device status | $FF5600 | SP_DISPATCH (cmd=$00) |
| Enter ROM Monitor | $FF7600 | MONITOR_ENTRY |
| Run Applesoft | $FFD000 | APPLESOFT_COLD |
| Hook IRQ | $FFC074 | IRQHANDLER (via interrupt mgr) |

## Cross-References

- **Serial details**: `Serial/Serial.md`
- **SmartPort protocol**: `SmartPort/SmartPort.md`
- **Monitor internals**: `Monitor/Monitor.md`
- **Slot ROM format**: `Monitor/C3XXCODE.aii.md` (example)
- **Applesoft internals**: `Applesoft/Applesoft.md`
- **Interrupt handling**: `Monitor/interrupt.aii.md`

---
*Entry Points Reference Version: 1.0*
*Last Updated: 2026-01-25*
*Derived from component documentation*