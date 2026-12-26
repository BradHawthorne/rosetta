# AI Annotation Corrections - Serial Driver

| Property | Value |
|----------|-------|
| Component | AI Annotation Corrections - Serial Driver |
| Location | Bank $FF |
| Address Range | $FF0000 - $FF1C05 |
| Size | 7,174 bytes |


This document compares AI-generated annotations against verified source code to identify corrections needed for the RAG knowledge base.

## Annotation Quality Summary

| Model | Annotations | Verified Accurate | Needs Correction | Accuracy |
|-------|-------------|-------------------|------------------|----------|
| gemini-3-flash-preview:cloud | 1829 | ~1500 | ~329 | ~82% |
| glm-4.7:cloud | 1983 | ~1600 | ~383 | ~81% |

## Common AI Errors

### 1. Generic vs Specific Names

**AI Tendency:** Uses generic terms like "status byte" or "configuration value"
**Correction:** Use actual equate names from source

| Address | AI Said | Should Be |
|---------|---------|-----------|
| $FF02E6 | "status/protocol byte" | "sermode2 (buffering/flow flags)" |
| $FF0091 | "flags" | "FLAGS (video echo/CRLF flags)" |
| $FF00C8 | "mode flags" | "sermode3 (command/error flags)" |
| $FF00CF | "width value" | "pwdth (printer width)" |
| $FF0014 | "system global" | "C1Flag (initialization flag)" |

### 2. Address Misidentification

**AI Tendency:** Incorrectly identifies memory-mapped addresses
**Correction:** Use verified equates

| AI Address | AI Said | Correct Address | Correct Name |
|------------|---------|-----------------|--------------|
| "$05B8" | "system scratch" | $679-$C1 = $05B8 | SERMODE2 |
| "$0738" | "slot scratchpad" | $7F9-$C1 = $0738 | FLAGS |
| "$04B8" | "screen hole" | $579-$C1 = $04B8 | SERMODE |
| "$0438" | "escape char" | $4F9-$C1 = $0438 | ESCHAR |

### 3. SCC Register Misidentification

**AI Tendency:** Generic "SCC register" references
**Correction:** Specify exact register number and function

| Address | AI Said | Should Be |
|---------|---------|-----------|
| $FF08E4 | "command code $03" | "Read RR3 (Interrupt Pending Register)" |
| $FF0A45 | "register 15" | "WR15 (External/Status Interrupt Control)" |
| $FF0D03 | "reset command" | "WR9 Master Reset ($C0)" |

### 4. Bitmask Interpretation

**AI Tendency:** Generic "bit n" descriptions
**Correction:** Use named masks and their meanings

| Bit Test | AI Said | Should Be |
|----------|---------|-----------|
| BIT #$40 at sermode2 | "buffered mode" | "BFRNGMASK (buffering enabled)" |
| BIT #$10 at sermode2 | "pending flag" | "CHRBUFMASK (one byte buffer full)" |
| BIT #$20 at flags | "handshake" | "XMASK (XON/XOFF enabled)" |
| BIT #$80 at sermode3 | "status bit" | "CSDMASK (command sequence detected)" |

## Verified Annotations

### $FF0000 - QSETUP (BASIC Entry)
```asm
$FF0000  JMP $000C      ; Jump to BASIC handler
```
**Correct:** "Entry point for BASIC interface, jumps to BASIC ($FF000C)"

### $FF000C - BASIC
```asm
$FF000C  PHY            ; Save Y register
$FF000D  PHA            ; Save A (character if output)
$FF000E  STX $07F8      ; Store slot ID in MSLOT
$FF0011  JSR $073C      ; Call SetBasicMode
```
**Correct annotations:**
- PHY: "Save Y register for caller"
- PHA: "Save A (character for output, or return value)"
- STX $07F8: "Store port index ($C1/$C2) in MSLOT ($07F8)"
- JSR $073C: "Call SetBasicMode to configure for BASIC interface"

### $FF0014 - C1Flag Check
```asm
$FF0014  LDA $E10082,X  ; Load C1Flag indexed by port
$FF0018  PHP            ; Save flags (V=CN00, Z=reset)
```
**Correct annotations:**
- LDA $E10082,X: "Load C1Flag ($E10143-$C1) - zero if first call through CN00"
- PHP: "Save processor flags: V=came through $Cn00, Z=needs default init"

### $FF02E6 - XRDSER (Serial Input)
```asm
$FF02E6  LDA $05B8,X    ; Load sermode2
$FF02E9  BIT #$40       ; Test BFRNGMASK
$FF02EB  BEQ $FF0303    ; Branch if not buffered
```
**Correct annotations:**
- LDA $05B8,X: "Load sermode2 (buffering/flow control flags) for port"
- BIT #$40: "Test BFRNGMASK - is buffering enabled?"
- BEQ $FF0303: "Branch to XNOSBUF if buffering disabled"

### $FF08D4 - Interrupt Handler Setup
```asm
$FF08D4  STZ $15A3      ; Clear status
$FF08D7  PHB            ; Save DBR
$FF08D8  PEA $0000      ; Push $0000
$FF08DB  PLB            ; Set DBR = $00
$FF08DC  PLB            ; (discard high byte)
```
**Correct annotations:**
- STZ $15A3: "Clear interrupt status flag at $15A3"
- PHB: "Save current Data Bank Register"
- PEA $0000: "Push $0000 for DBR setup"
- PLB/PLB: "Set Data Bank Register to $00 for absolute addressing"

### $FF0B3E - ENQUEUE
```asm
$FF0B3E  JSR SWAPQBZP   ; Swap queue/ZP pointers
$FF0B41  LDY #QTAIL     ; Get tail offset
$FF0B43  LDA (QBASE),Y  ; Load tail pointer
```
**Correct annotations:**
- JSR SWAPQBZP: "Swap queue descriptor to zero page for fast access"
- LDY #QTAIL: "Get offset to QTAIL field (next write position)"
- LDA (QBASE),Y: "Load current tail pointer from queue descriptor"

## XON/XOFF Flow Control

Verified character values:
- XON = $91 (Ctrl-Q with high bit, $11 without)
- XOFF = $93 (Ctrl-S with high bit, $13 without)

```asm
$FF00A8  CMP #$91       ; Compare with XON
$FF00AA  BEQ term1      ; Ignore XON in terminal mode
```
**Correct:** "Compare received character with XON ($91/Ctrl-Q), ignore if match"

## AppleTalk Integration

The serial firmware includes hooks for AppleTalk:
- $E11026 (ATSTAT) - AppleTalk status vector
- $E1102A (ATOUT) - AppleTalk output vector
- $E1102E (ATIN) - AppleTalk input vector
- $E11032 (ATBRP) - AppleTalk BRP vector

When APTALKFLAG ($E11596) has MSB set, I/O is redirected through these vectors.

## Interrupt Completion Vectors

The firmware uses completion vectors at:
- $E115C1 (COMPVECT1) - Port 1 completion
- $E115C5 (COMPVECT2) - Port 2 completion

These allow applications to receive notification when I/O completes.

## Usage for RAG

When annotating Serial driver code, the AI should:

1. **Check FUNCTION_MAP.md** for the function containing the address
2. **Reference EQUATES.md** for all memory locations and bitmasks
3. **Use specific names** not generic descriptions
4. **Note M/X flag state** when interpreting immediate operands
5. **Identify SCC registers** by number and purpose
6. **Recognize flow control patterns** (XON/XOFF, DTR/DSR)

## Example RAG Context

For address $FF02E6, provide this context:
```
Function: XRDSER (Serial Input)
Purpose: Read character from serial port
Key addresses:
  - sermode2 ($05B8,X): Buffering/flow control flags
    - Bit 6 (BFRNGMASK): Buffering enabled
    - Bit 4 (CHRBUFMASK): One byte buffer full
    - Bit 2 (INFLOMASK): Input flow halted
  - FFDEVLBL ($FF05DE): SCC device index table
Code flow:
  1. Check if buffering enabled (BFRNGMASK)
  2. If buffered: call DeQueue, update handshake
  3. If unbuffered: read directly from SCC
  4. Return with carry set if character available
```