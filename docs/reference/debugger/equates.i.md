# equates.i

**Lines:** 157

**Purpose:** Defines the direct page layout and system constants for the GSBug debugger.

## Direct Page Layout

The debugger uses its own direct page (address stored at xDEBUG_D in bank $E1):

```
  Direct Page Memory Map (at xDEBUG_D):
  ┌────────────────────────────────────────────────────────┐
  │ Offset │     Contents                                  │
  ├────────┼───────────────────────────────────────────────┤
  │  $00   │ PCL  │ PCH  │ PCK  │  Program Counter (24-bit)│
  │        │      │      │      │  Bank:Address of next    │
  │        │      │      │      │  instruction to execute  │
  ├────────┼──────┴──────┴──────┴──────────────────────────┤
  │  $03   │ BASL │  Screen base address for text output   │
  ├────────┼───────────────────────────────────────────────┤
  │  $04   │ T1   │ T2   │ T3   │ T4   │ T5   │ T6   │     │
  │  -$09  │ Temporary work variables (6 bytes)            │
  ├────────┼───────────────────────────────────────────────┤
  │  $0A   │ AR (low) │ AR (high) │  Accumulator (16-bit)  │
  │  -$0B  │                                               │
  ├────────┼───────────────────────────────────────────────┤
  │  $0C   │ XR (low) │ XR (high) │  X Register (16-bit)   │
  │  -$0D  │                                               │
  ├────────┼───────────────────────────────────────────────┤
  │  $0E   │ YR (low) │ YR (high) │  Y Register (16-bit)   │
  │  -$0F  │                                               │
  ├────────┼───────────────────────────────────────────────┤
  │  $10   │ PR   │  Processor Status (P register)         │
  ├────────┼───────────────────────────────────────────────┤
  │  $11   │ SR   │ SR+1 │ pad  │  Stack Pointer (3 bytes) │
  │  -$13  │ Padded for [d] indirect long addressing       │
  ├────────┼───────────────────────────────────────────────┤
  │  $14   │ eR   │  Emulation flag (bit 7 = emu mode)     │
  ├────────┼───────────────────────────────────────────────┤
  │  $15   │ DR   │ DR+1 │ pad  │  Direct Page Reg (3 bytes)│
  │  -$17  │ Padded for [d] indirect long addressing       │
  ├────────┼───────────────────────────────────────────────┤
  │  $18   │ BR   │  Data Bank Register                    │
  ├────────┼───────────────────────────────────────────────┤
  │  $19   │ MR   │  Machine State ($C068 shadow)          │
  ├────────┼───────────────────────────────────────────────┤
  │  $1A   │ QR   │  Speed[7] + Shadow[6:0] composite      │
  └────────┴───────────────────────────────────────────────┘
```

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | PCL | 1 | Program counter low byte |
| $01 | PCH | 1 | Program counter high byte |
| $02 | PCK | 1 | Program bank (K register) |
| $03 | BASL | 1 | Screen base address for output |
| $04-$09 | T1-T6 | 6 | Temporary work variables |
| $0A-$0B | AR | 2 | Accumulator (16-bit) |
| $0C-$0D | XR | 2 | X register (16-bit) |
| $0E-$0F | YR | 2 | Y register (16-bit) |
| $10 | PR | 1 | Processor status register |
| $11-$13 | SR | 3 | Stack pointer (padded for [d] addressing) |
| $14 | eR | 1 | Emulation flag (bit 7 = emulation mode) |
| $15-$17 | DR | 3 | Direct page register (padded for [d]) |
| $18 | BR | 1 | Data bank register |
| $19 | MR | 1 | Machine state register ($C068) |
| $1A | QR | 1 | CYA speed[7] + SHADOW register[6:0] composite |

## Bank $E1 System Addresses

| Address | Name | Purpose |
|---------|------|---------|
| $E0C01E | ALTCHR | Alternate character set flag (read) |
| $E0C00E | SETALTCHR | Set alternate character set (write) |
| $E0C00F | CLRALTCHR | Clear alternate character set (write) |
| $E0C036 | CYA | Speed register (bit 7: 0=1MHz, 1=2.8MHz) |
| $E0C035 | SHADOW | Shadow register (controls RAM shadowing) |
| $E0C068 | MSTATE | Machine state register |
| $E0C037 | P2STATE | Slot register / P2 state |

## Other Constants

- **xDEBUG_D**: Bank $E1 location storing debugger's direct page address
- **xDEBUG_S**: Bank $E1 location storing debugger's stack pointer
- **MLI_16**: GS/OS entry point (JSL target for inline calls)
- Screen layout constants for text display positioning

## Hardware Register Reference

The debugger accesses these hardware registers to save/restore system state:

```
  CYA Speed Register ($C036):
  ┌───┬───┬───┬───┬───┬───┬───┬───┐
  │ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
  └─┬─┴───┴───┴───┴───┴───┴───┴───┘
    │
    └── Speed: 0 = 1 MHz (slow), 1 = 2.8 MHz (fast)

  SHADOW Register ($C035):
  ┌───┬───┬───┬───┬───┬───┬───┬───┐
  │ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
  └───┴───┴───┴─┬─┴───┴───┴───┴───┘
                │
                └── Text Page 2 shadow (bit 5): 0=shadow, 1=no shadow

  MSTATE ($C068) - Machine State Register:
  ┌───┬───┬───┬───┬───┬───┬───┬───┐
  │ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │
  └─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┴─┬─┘
    │   │   │   │   │   │   │   └── INTCXROM (0=slot, 1=internal)
    │   │   │   │   │   │   └────── ROMBANK
    │   │   │   │   │   └────────── LCRAM
    │   │   │   │   └────────────── LCBNK2
    │   │   │   └────────────────── RAMWRT
    │   │   └────────────────────── RAMRD
    │   └────────────────────────── PAGE2
    └────────────────────────────── ALTZP
```

## Design Notes

- The 3-byte padding on SR and DR allows using [direct] addressing mode to access these as 24-bit pointers.
- QR combines speed (CYA bit 7) and shadow state into one byte for efficient save/restore.
- The register save area mirrors the complete 65816 programmer-visible state.

## Why the Debugger Needs Its Own Direct Page

The debugger must preserve the user program's entire CPU state, including its direct page contents. Rather than copying the user's direct page to a buffer (slow and memory-intensive), the debugger:

1. Switches to its own dedicated direct page (xDEBUG_D)
2. Stores the user's D register value in DR
3. All debugger workspace is isolated from user code
4. On exit, restores D register and user code resumes with unchanged direct page
