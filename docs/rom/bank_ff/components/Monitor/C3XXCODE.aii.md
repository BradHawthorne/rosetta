# C3XXCODE.aii - Slot 3 80-Column Text Card ROM Page

| Property | Value |
|----------|-------|
| Component | C3XXCODE.aii - Slot 3 80-Column Text Card ROM Page |
| Location | Bank $FF |
| Address Range | $FF7600 - $FFBFFF |
| Size | 18,944 bytes |


## Purpose

This file implements the 256-byte ROM page at $C300-$C3FF for the Apple IIgs
slot 3 internal firmware. It provides the 80-column text card interface used
by BASIC (PR#3/IN#3), the Pascal 1.1 Firmware Protocol, and the Apple IIe-
compatible 128K auxiliary memory support routines (MOVEC and XFER).

When any address in $C300-$C3FF is accessed, the IIgs hardware maps this
slot's expansion ROM into the shared $C800-$CFFF address space, displacing
any previously active card's expansion ROM. The actual 80-column display
driver code resides in that $C800 space; the $C3xx page serves as the
dispatcher and gateway.

Authors: R. Auricchio (1981), E. Beernink (1984), F. Bachman (1985-1987)

## Key Routines

| Address/Label   | Entry Point | Description |
|-----------------|-------------|-------------|
| $C300           | PR#3 init   | Sets V flag, branches to BASICENT for initialization |
| $C305 BASICIN   | IN#3 hook   | Sets carry (C=1 = input mode), skips to BASICENT |
| $C307 BASICOUT  | PR#3 hook   | Clears carry (C=0 = output mode), enters BASICENT |
| $C309-$C30E     | Pascal table| Generic sig ($01), device sig ($88), 4 routine offsets |
| $C311 JMP MOVEC | AUXMOVE     | Cross-bank memory copy (main <-> aux via MVN) |
| $C314 XFER      | Bank transfer| Cross-bank execution transfer via STATEREG |
| BASICENT        | Common path | Dispatches init/input/output to $C800 expansion ROM |
| SETC8           | C800 claim  | Stores slot ID in MSLOT, reads CLRROM ($CFFF) |
| JPINIT/JPREAD/JPWRITE/JPSTAT | Pascal I/O | Claim $C800, jump to Pascal drivers |
| FIXCURSHIFTER   | Cursor rate | Computes cursor flash countdown from USERFLASH preference |
| MOVEC           | Memory move | 65816 MVN-based block copy between banks $00 and $01 |

## Data Structures

### Pascal 1.1 Firmware Protocol Table ($C309-$C30E)
```
Offset $09: $01  - Generic signature (Pascal-compatible card)
Offset $0A: $88  - Device signature (80-col display, input+output capable)
Offset $0B: JPINIT offset  - Pascal INIT routine
Offset $0C: JPREAD offset  - Pascal READ routine
Offset $0D: JPWRITE offset - Pascal WRITE routine
Offset $0E: JPSTAT offset  - Pascal STATUS routine
```

### BASICENT Flag Encoding
```
Carry flag:    C=0 output, C=1 input
Overflow flag: V=1 initialization, V=0 normal I/O
```

### MOVEC Zero-Page Parameters
```
A1L/A1H ($3C/$3D): Source start address (16-bit)
A2L/A2H ($3E/$3F): Source end address (inclusive)
A4L/A4H ($42/$43): Destination start address
Carry: C=1 main->aux, C=0 aux->main
```

### XFER Protocol
```
$03ED/$03EE: Target execution address (in current bank)
Carry: C=1 transfer to aux RAM, C=0 transfer to main RAM
Overflow: V=0 standard ZP/stack, V=1 alternate ZP/stack
```

### Escape Character Table (ESCIN)
```
$88 = left arrow, $95 = right arrow, $8A = down arrow
$8B = up arrow, $86 = Ctrl-F (scroll right), $82 = Ctrl-B (scroll left)
```

## Architecture Notes

- The $C3xx page is limited to 256 bytes and must not be called by F8 ROM
  routines, since accessing it claims the $C800 space and can displace
  another card's expansion ROM mid-operation.
- MOVEC uses the 65816 MVN (Move Next) block transfer instruction, which
  requires native mode with 16-bit registers. The routine switches to fast
  speed (2.8 MHz) during the transfer for maximum throughput, then restores
  the original speed setting.
- XFER manipulates STATEREG bits 4-5 to switch between main and auxiliary
  64K RAM banks. It preserves the accumulator via the XBA (exchange B/A)
  trick, which swaps A with the hidden high byte of the 16-bit accumulator.
- The SETC8 protocol writes the slot's high address byte ($C3) into MSLOT
  ($07F8) and reads CLRROM ($CFFF) to deactivate other cards' $C800 ROMs.
- FIXCURSHIFTER converts a 3-bit user preference (0-7) into an odd-valued
  flash counter using the formula: ((pref XOR 7) - 3) * 2 + 1.

## Cross-References

- **C8BASIC** / **BASICINIT**: Actual 80-column I/O code in $C800 expansion ROM
- **KEYIN**: Monitor's keyboard input routine at $FD1B, used as fallback
- **STATEREG**: Soft switch at $C068 area controlling RAM bank selection
- **SETSTDZP** ($C008) / **SETALTZP** ($C009): Zero page/stack bank switches
- **CLRROM** ($CFFF): Reading this address releases any card's $C800 claim
- **CYAREG**: System speed register (bit 7 = fast 2.8 MHz mode)
- **USERFLASH** / **CURSHIFTER**: Battery RAM cursor flash rate preference