# DEBUG.aii -- Apple IIGS Monitor Debug Routines

| Property | Value |
|----------|-------|
| Component | DEBUG.aii -- Apple IIGS Monitor Debug Routines |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

This file implements the core memory manipulation and block-move commands for the
Apple IIGS built-in ROM monitor (resident at bank $FF). It provides the backend
for the monitor's `Z` (zap/fill), `M` (move), `V` (verify), and `S` (search)
commands, as well as the general-purpose MEMMOVER engine used by the OS for
block memory transfers across the 65816's full 24-bit address space.

The monitor operates in 8-bit emulation-compatible mode but manipulates the
full 24-bit address space by managing source/destination bank registers
(BANKS/BANKD at $E10148/$E10149) and using the IIgs State Register ($C068)
to control memory mapping (Language Card bank selection, ROM overlay, etc.).

Authors: Fern Bachman (1985-1987), Joe Bo (1987-1989)
Copyright Apple Computer, Inc. 1985-1989.

## Key Routines

| Routine | Entry | Description |
|---------|-------|-------------|
| ZMEMORY | Monitor 'Z' cmd | Fill memory range with a constant byte using overlapping-move trick |
| XMOVE1 | Monitor 'M' cmd | Block move memory across banks; sets up MEMMOVER parameters on stack |
| MEMMOVER | JSL entry | General-purpose memory mover with 10 src/dst increment modes |
| MSINCDINC | Internal | Fastest move mode (2.78 us/byte): forward copy using MVN hardware |
| MSDECDDEC | Internal | Backward copy using MVP hardware (2.78 us/byte) |
| MSCONDCON | Internal | Constant src + constant dst (port-to-port, 7.36 us/byte) |
| MSINCDCON | Internal | Incrementing src, constant dst (stream to port, 9.30 us/byte) |
| MSDECDCON | Internal | Decrementing src, constant dst (10.48 us/byte) |
| MSCONDINC | Internal | Constant src, incrementing dst (fill from port, 9.30 us/byte) |
| MSDECDINC | Internal | Decrementing src, incrementing dst (reverse copy, 18.20 us/byte) |
| MSINCDDEC | Internal | Incrementing src, decrementing dst (18.20 us/byte) |
| MSCONDDEC | Internal | Constant src, decrementing dst (10.48 us/byte) |
| XVFY | Monitor 'V' cmd | Verify (compare) two memory blocks byte-by-byte |
| READBYTE | Utility | Read a byte from any bank (handles bank switching) |
| STORBYTE | Utility | Write a byte to any bank (handles bank switching) |
| MEMEXIT | Utility | Restore memory state (STATEREG) after bank-crossing access |
| SETPTRN | Utility | Set up a byte pattern buffer for memory search |
| XSEARCH | Monitor 'S' cmd | Search memory for a byte pattern across banks |

## Data Flow

### Memory Fill (ZMEMORY)

```
User types: zz < bb/addr1.bb/addr2 Z
                |       |         |
                v       v         v
            fill_byte  range    command
                |
                v
  1. Store fill byte at A1L (start address) via STORBYTE
  2. Set A4L = A1L+1 (destination = start+1)
  3. Fall through to XMOVE1
  4. MEMMOVER uses MVN to propagate byte[0] -> byte[1..n]
     (classic overlapping-move fill technique)
```

### Block Move (XMOVE1 -> MEMMOVER)

```
  1. Save STATEREG, enable Language Card write access
  2. Switch data bank to $E1 for variable access
  3. Push onto stack (16-bit native mode):
     - Source pointer: [00:BANKS]:[A1H:A1L]
     - Dest pointer:   [00:BANKD]:[A4H:A4L]
     - Transfer count: [HIGHBANK-BANKS]:[A2L-A1L+1]
     - Command word:   $0805 (forward block move)
  4. JSL MEMMOVER
  5. Restore data bank, STATEREG via MEMEXIT
```

### MEMMOVER Internal Flow

```
  Entry (full native mode, parameters on stack):
    |
    v
  Build self-modifying code on stack:
    MVN dst_bank, src_bank / RTL   (4 bytes)
    |
    v
  TCD (stack becomes direct page for parameter access)
    |
    v
  Validate: high bytes of src/dest/count must be $00
    |
    v
  Fast-path check: MOVESINCDINC ($0805)?
    |-- Yes --> MSINCDINC (MVN hardware loop with bank-cross handling)
    |-- No  --> MOVESDECDDEC ($080A)?
    |              |-- Yes --> MSDECDDEC (MVP hardware loop)
    |              |-- No  --> Validate command, dispatch via MOVETABLE
    v
  MOVETABLE[low_nibble * 2] -> handler subroutine
    |
    v
  Handler loops: byte-at-a-time via [ptr],Y with bank-cross logic
    |
    v
  MMOVEFINISHED: relocate return address, clean stack, RTL
```

### Bank-Crossing in MSINCDINC

```
  For each iteration:
    1. Calculate min(bytes_to_src_boundary, bytes_to_dst_boundary, remaining)
    2. Execute MVN on stack (DOMVXONSTACK) for that chunk
    3. Check if X or Y wrapped to $0000 (bank boundary crossed)
    4. Update bank operands in the stack-resident MVN instruction
    5. Repeat until count exhausted (high word goes negative)
```

## Architecture Notes

### Self-Modifying Code on the Stack

MEMMOVER is ROM-resident and reentrant. Since MVN/MVP instructions require
hard-coded bank operands, the routine constructs a 4-byte code sequence
(MVN + 2 bank bytes + RTL) on the stack. The direct page register is
redirected to the stack frame (TCD after TSC), making parameter access
efficient via zero-page addressing modes.

### Two's Complement Counter Optimization

Rather than decrementing a 32-bit counter and comparing to zero (which requires
multi-byte comparisons), the count is negated (EOR #$FFFF / INY) and incremented
toward zero. A simple BNE after each increment detects completion without any
CMP instructions.

### Command Word Encoding

The MEMMOVER command word uses a structured bit-field:
- Bits 13-11: Move mode (001 = block move, others reserved)
- Bits 3-2: Destination mode (00=const, 01=inc, 10=dec)
- Bits 1-0: Source mode (00=const, 01=inc, 10=dec)

### Performance Characteristics

| Mode | Speed/byte | Speed/64KB | Method |
|------|-----------|-----------|--------|
| MSINCDINC | 2.78 us | 180.7 ms | MVN hardware |
| MSDECDDEC | 2.78 us | 180.8 ms | MVP hardware |
| MSCONDCON | 7.36 us | 485.8 ms | [ptr] loop |
| MSINCDCON | 9.30 us | 615.6 ms | [ptr],Y loop |
| MSCONDINC | 9.30 us | 615.6 ms | [ptr],Y loop |
| MSDECDCON | 10.48 us | 691.9 ms | [ptr],Y + DEY |
| MSCONDDEC | 10.48 us | 691.9 ms | [ptr],Y + DEY |
| MSDECDINC | 18.20 us | 1209.0 ms | PHY/PLY swap |
| MSINCDDEC | 18.20 us | 1209.0 ms | PHY/PLY swap |

### Zero-Page Locations

| Address | Name | Description |
|---------|------|-------------|
| $3C-$3D | A1L/A1H | Source/start address |
| $3E-$3F | A2L/A2H | End address |
| $40-$41 | A3L/A3H | General temp / store address |
| $42-$43 | A4L/A4H | Destination address |
| $3A-$3B | PCL/PCH | Program counter temp |

### Bank $E1 Variables

| Address | Name | Description |
|---------|------|-------------|
| $E10148 | BANKS | Source bank number (0-$FF) |
| $E10149 | BANKD | Destination bank number (0-$FF) |
| $E101A5 | HIGHBANK | Ending bank for cross-bank ops |
| $E1012D | LVAL | Language card bank select (0/1) |
| $E1012B | MVAL | Memory config for BRK/COP context |
| $E10190 | ORGMEMORY | Non-zero if special memory config active |

### Hardware Registers

| Address | Name | Description |
|---------|------|-------------|
| $C068 | STATEREG | IIgs State Register (memory mapping control) |
| $C083 | LCBANK2 | Language Card bank 2 select (double-read = write enable) |
| $C01C | RDPAGE2 | Read: bit 7 = text page 2 active |

## Cross-References

- **MONZ** (in main monitor source): Command parser that dispatches to ZMEMORY, XMOVE1, XVFY, XSEARCH
- **DISASM.MINIASM.aii**: Disassembler/mini-assembler invoked by 'L' and '!' commands
- **BRAM.INTR071.aii**: Interrupt handler that may preempt monitor operations
- **READBYTE/STORBYTE**: Used by the disassembler (READPCY) for instruction fetch
- **MEMMOVER**: Called by GS/OS memory manager and ProDOS 16 for block transfers
- **DBTOE1**: Utility at $F882 that sets Data Bank Register to $E1 (PEA $E1E1 / PLB / PLB / RTS)