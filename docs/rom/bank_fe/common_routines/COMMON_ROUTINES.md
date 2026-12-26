# Bank $FE Common Routines

| Property | Value |
|----------|-------|
| Component | Bank $FE Common Routines |
| Location | Bank $FE |
| Address Range | $FED200 - $FED5FF |
| Size | 1,024 bytes |


**Sources:** Apple IIGS ROM (bank $FE common toolbox routines)
**ROM Location:** Bank $FE ($FEFF49-$FEFFEE)
**Authors:** Steven Glass, John Worthington, Dave Good, Konstantin Othmer
**Timeline:** 1985-1989

---

## Historical Context

### The Stack Discipline Problem

The Apple IIGS toolbox uses a stack-based calling convention similar to Pascal: parameters are pushed onto the stack before calling a tool function, and the function must clean up the stack before returning. This creates a challenging problem for the 65816 processor.

Consider a simple tool call:
```
    PushWord #someValue    ; Push parameter (2 bytes)
    _ToolCall              ; Call the tool
    ; After return, stack should be clean
```

The tool function receives the parameter above the return address on the stack. Before returning, it must:
1. Retrieve the return address
2. Remove the parameters
3. Put the return address back
4. Return to the caller

Doing this inline for every tool function would waste enormous amounts of ROM space. The solution: shared "strip" routines.

### Design Philosophy

Apple's engineers designed a family of strip routines that handle the common exit patterns for all tool calls. These routines are placed at fixed addresses in Bank $FE ROM, allowing any tool function to exit with a simple `JMP` or `JML` instruction.

The naming convention reveals the design:
- **EndCall** - Normal successful return (no error)
- **ErrOut** - Return with error code
- **BusyEC** - Decrement busy flag, then EndCall
- **BusyErr** - Decrement busy flag, then ErrOut
- **o-prefix** - "Other" variant that doesn't pull D register

---

## The Busy Flag System

### Why a Busy Flag?

The IIGS toolbox operates in a multi-interrupt environment. Heartbeat tasks, VBL routines, and desk accessories can interrupt normal application code. The busy flag prevents dangerous re-entry situations.

```
┌────────────────────────────────────────────────────────────────┐
│                    Application                                  │
│   ┌─────────────┐                                              │
│   │ Tool Call   │ ──→ IncBusyFlg (BusyFlag = 1)                │
│   │   ...       │                                              │
│   │ JSL DecBusy │ ──→ DecBusyFlg (BusyFlag = 0)                │
│   └─────────────┘      ↓                                       │
│                   if (BusyFlag == 0 && schActive)              │
│                        Run queued tasks                        │
└────────────────────────────────────────────────────────────────┘
```

When the busy flag is non-zero:
- Heartbeat tasks queue but don't execute immediately
- Desk accessories defer certain operations
- Event processing may be restricted

### Implementation

The busy flag routines are implemented in the Scheduler tool (Bank $FD) and installed into Bank $E1 vectors during boot:

```
IncBusyFlg ($E10064):
    PHP             ; Save interrupt status
    SEI             ; Disable interrupts
    PHA             ; Save A
    LDA >BusyFlag   ; Get current value
    INC A           ; Increment
    STA >BusyFlag   ; Store back
    PLA             ; Restore A
    PLP             ; Restore interrupts
    RTL

DecBusyFlg ($E10068):
    PHP
    SEI
    PHA
    LDA >BusyFlag   ; Get current value
    DEC A           ; Decrement
    STA >BusyFlag   ; Store back
    BEQ alreadyZero ; If zero, check for queued tasks
    BMI setZero     ; If negative, clamp to zero
exitBusy:
    PLA
    PLP
    RTL
```

The DecBusy routine is more complex because when the busy flag reaches zero, it checks if any tasks were queued during the busy period and executes them.

---

## Stack Strip Mechanism

### The Problem in Detail

The 65816's RTL instruction returns using the 3-byte address on top of the stack. But with parameters between the return address and the function, we can't simply RTL:

```
Stack Layout at Tool Function Entry:
┌───────────────────┐ ← SP
│  Return Address   │ 3 bytes (RTL1)
├───────────────────┤
│  Return Address   │ 3 bytes (RTL2) - from dispatcher
├───────────────────┤
│  Parameter 1      │ 2 bytes
├───────────────────┤
│  Parameter 2      │ 4 bytes
├───────────────────┤
│  Space for Result │ 2 bytes
└───────────────────┘

Stack Layout Needed for Return:
┌───────────────────┐ ← SP
│  Return Address   │ 3 bytes
├───────────────────┤
│  Space for Result │ 2 bytes (filled with result)
└───────────────────┘
```

The strip routine must:
1. Copy the return addresses down past the parameters
2. Adjust the stack pointer
3. Place the error/result code in the A register
4. Set carry based on error status
5. Return

### The Algorithm

The core strip algorithm (from `oErrOut`):

```
oErrOut:
    PHY             ; Save bytes-to-strip on stack
    TSC             ; Get stack pointer
    CLC
    ADC 1,s         ; Add bytes to strip
    TAY             ; Y = destination position
    TSC             ; Get original stack pointer
    PHX             ; Save error code
    TAX             ; X = source position

    ; Set data bank to 0 for absolute addressing
    PHB
    PEA $0000
    PLB
    PLB

    ; Move 6 bytes of RTL info (2 return addresses)
    LDA |3+4,X      ; Copy RTL high word
    STA |3+4,Y
    LDA |3+2,X      ; Copy RTL middle
    STA |3+2,Y
    LDA |3+0,X      ; Copy RTL low
    STA |3+0,Y

    PLB             ; Restore data bank
    PLX             ; Restore error code

    TSC             ; Adjust stack pointer
    CLC
    ADC 1,s         ; Add bytes to strip
    ADC #2          ; Plus the strip count itself
    TCS             ; New stack pointer

    TXA             ; Error into A
    CMP #1          ; Set carry: C=1 if error >= 1
    RTL
```

### The Direct Register Question

Many tool functions set up a temporary direct page using `PHD; TSC; TCD`. The strip routines come in two variants:

- **EndCall, ErrOut, BusyEC, BusyErr** - Pull D first (`PLD`), then strip
- **oEndCall, oErrOut, oBusyEC, oBusyErr** - Strip without touching D

The "o" prefix stands for "other" - these variants are for functions that manage their own direct page or don't use one.

---

## Strip Routine Variants

### Entry Points by Bytes to Strip

Each strip routine comes in variants for stripping 0, 2, 4, 6, 8, 10, 12, 14, or 16 bytes:

| Bytes | EndCall | ErrOut | BusyEC | BusyErr |
|-------|---------|--------|--------|---------|
| 0 | EndCall0 | ErrOut0 | BusyEC0 | BusyErr0 |
| 2 | EndCall2 | ErrOut2 | BusyEC2 | BusyErr2 |
| 4 | EndCall4 | ErrOut4 | BusyEC4 | BusyErr4 |
| 6 | EndCall6 | ErrOut6 | BusyEC6 | BusyErr6 |
| 8 | EndCall8 | ErrOut8 | BusyEC8 | BusyErr8 |
| 10 | EndCall10 | ErrOut10 | BusyEC10 | BusyErr10 |
| 12 | EndCall12 | ErrOut12 | BusyEC12 | BusyErr12 |
| 14 | EndCall14 | ErrOut14 | BusyEC14 | BusyErr14 |
| 16 | EndCall16 | ErrOut16 | BusyEC16 | BusyErr16 |

The same variants exist with the "o" prefix (oEndCall0, oEndCall2, etc.).

### Choosing the Right Variant

A tool function chooses based on:
1. **Total input parameter bytes** - how much to strip
2. **Direct page usage** - whether to use "o" variant
3. **Busy flag usage** - whether to use Busy variant
4. **Error handling** - EndCall for success, ErrOut for errors

Example decision tree:
```
Function takes 4 bytes of parameters
Function pushes D and uses stack as direct page
Function increments busy flag on entry
On success: JMP BusyEC4
On error:   LDX #errorCode; JMP BusyErr4
```

---

## The ToBusyStrip Vector

### Purpose

The Tool Locator initialization installs a vector at $E10180 that provides a shortcut for the common case:

```
ToBusyStrip ($E10180):
    JSL DecBusyFlg     ; Decrement busy flag
    JML oErrOut        ; Then do normal strip
```

This vector is installed by SpecialInit in the Tool Locator:

```
; In SpecialInit:
    LDX #6
LastLoop:
    LDA >EndCallVector,X
    STA >ToBusyStrip,X
    DEX
    DEX
    BPL LastLoop

EndCallVector:
    JSL DecBusyFlg
    JML oErrOut
```

### Usage

Tools can use this vector when they need to:
1. Decrement the busy flag
2. Strip a variable number of bytes (Y register)
3. Return an error code (X register)

```
; Example usage
    LDX #errorCode    ; Error code in X (or 0 for success)
    LDY #bytesToStrip ; Bytes to strip in Y
    JML ToBusyStrip   ; Exit through vector
```

---

## Zero-Strip Optimization

### The Special Case

When stripping zero bytes (no input parameters), the full strip algorithm is unnecessary. ROM 3.0 added optimized zero-strip routines:

```
oEndCall0:
    PHD             ; (If entering here, pushes dummy D)
EndCall0:
    LDX #0          ; No error
ErrOut0:
    PLD             ; Restore D
oErrOut0:
    TXA             ; Error to A
    CMP #1          ; Set carry
    RTL             ; Done!
```

In practice:
The zero-strip routines short-cut the process rather than falling through the common code, which saves cycles and restored UCSD Pascal compatibility.

---

## NotImp - Not Implemented

### Stub for Unimplemented Functions

The `NotImp` routine provides a standard response for tool functions that don't exist:

```
NotImp:
    LDX #$FFFF      ; Error code $FFFF
    JMP oErrOut0    ; Return with error
```

This returns error code $FFFF with carry set, indicating the function is not implemented.

---

## Relationship to Tool Dispatcher

### The Call Flow

When an application calls a tool:

```
Application                   Dispatcher               Tool Function
    │                             │                           │
    │ LDX #$xxxx                  │                           │
    │ JSL $E10000 ───────────────►│                           │
    │                             │ Look up function          │
    │                             │ Get WAP                   │
    │                             │ RTL ──────────────────────►│
    │                             │                           │
    │                             │                           │ Do work
    │                             │                           │ JMP EndCall4
    │                             │                           │     │
    │                             │◄────────────────────────────────┘
    │◄─────────────────────────────│
    │ A = result/error            │
    │ C = error flag              │
```

The dispatcher adds an RTL address to the stack, which is why strip routines handle two return addresses (RTL1 and RTL2).

### WAP (Work Area Pointer)

The dispatcher passes the tool's Work Area Pointer in A (low word) and Y (high word). Functions that need the WAP save it before using the stack as direct page.

---

## Memory Layout

### Bank $FE Strip Routine Addresses

The strip routines are located near the end of Bank $FE, organized for efficient access:

```
$FEFF49 - $FEFF8F: oBusyEC family (with busy flag decrement, no D pull)
$FEFF90 - $FEFFD6: BusyEC family (with busy flag decrement)
$FEFFD7 - $FEFFEE: EndCall/ErrOut family

Specific addresses (bank $FE):
┌──────────────────────────────────────────────────────────────┐
│ oBusyEC variants                                             │
│ $FEFF49 = OBUSYEC10    $FEFF4A = BUSYEC10                    │
│ $FEFF54 = OBUSYEC12    $FEFF55 = BUSYEC12                    │
│ $FEFF5F = OBUSYEC2     $FEFF60 = BUSYEC2                     │
│ $FEFF6A = OBUSYEC4     $FEFF6B = BUSYEC4                     │
│ $FEFF75 = OBUSYEC6     $FEFF76 = BUSYEC6                     │
│ $FEFF80 = OBUSYEC8     $FEFF81 = BUSYEC8                     │
├──────────────────────────────────────────────────────────────┤
│ BusyErr variants                                             │
│ $FEFF4D = BUSYERR10    $FEFF4E = OBUSYERR10                  │
│ $FEFF58 = BUSYERR12    $FEFF59 = OBUSYERR12                  │
│ $FEFF63 = BUSYERR2     $FEFF64 = OBUSYERR2                   │
│ $FEFF6E = BUSYERR4     $FEFF6F = OBUSYERR4                   │
│ $FEFF79 = BUSYERR6     $FEFF7A = OBUSYERR6                   │
│ $FEFF84 = BUSYERR8     $FEFF85 = OBUSYERR8                   │
├──────────────────────────────────────────────────────────────┤
│ oEndCall/EndCall variants                                    │
│ $FEFF96 = OENDCALL10   $FEFF97 = ENDCALL10                   │
│ $FEFFA1 = OENDCALL12   $FEFFA2 = ENDCALL12                   │
│ $FEFFAC = OENDCALL14   $FEFFAD = ENDCALL14                   │
│ $FEFFB7 = OENDCALL2    $FEFFB8 = ENDCALL2                    │
│ $FEFFC2 = OENDCALL4    $FEFFC3 = ENDCALL4                    │
│ $FEFFCD = OENDCALL6    $FEFFCE = ENDCALL6                    │
│ $FEFFD8 = OENDCALL8    $FEFFD9 = ENDCALL8                    │
│ $FEFFE9 = OENDCALL16   $FEFFEA = ENDCALL16                   │
├──────────────────────────────────────────────────────────────┤
│ ErrOut variants                                              │
│ $FEFF9A = ERROUT10     $FEFF9B = OERROUT10                   │
│ $FEFFA5 = ERROUT12     (no OERROUT12 in ROM)                 │
│ $FEFFB0 = ERROUT14     $FEFFB1 = OERROUT14                   │
│ $FEFFBB = ERROUT2      $FEFFBC = OERROUT2                    │
│ $FEFFC6 = ERROUT4      $FEFFC7 = OERROUT4                    │
│ $FEFFD1 = ERROUT6      $FEFFD2 = OERROUT6                    │
│ $FEFFDC = ERROUT8      $FEFFDD = OERROUT8                    │
│ $FEFFED = ERROUT16     $FEFFEE = OERROUT16                   │
└──────────────────────────────────────────────────────────────┘
```

### Bank $E1 Vectors

```
$E10064 = IncBusyFlg    ; Increment busy flag
$E10068 = DecBusyFlg    ; Decrement busy flag
$E10180 = ToBusyStrip   ; Combined decrement + strip vector
$E10184 = ToStrip       ; Strip without busy flag
```

---

## Calling Conventions Summary

### For Tool Functions

**On Entry:**
- A/Y contain WAP (Work Area Pointer)
- X contains tool/function number
- Stack has: [RTL1] [RTL2] [parameters...]
- Full 16-bit native mode

**On Exit (via strip routines):**
- A = error code (0 = success)
- Carry = error flag (clear = success, set = error)
- Stack cleaned of parameters
- D restored (if using non-"o" variant)

### Decision Matrix

| Condition | Use This |
|-----------|----------|
| Success, no params | JMP oEndCall0 |
| Success, 4 byte params, uses D | JMP EndCall4 |
| Error, 6 byte params, no D | LDX #err; JMP oErrOut6 |
| Success, uses busy flag, 8 byte params | JMP BusyEC8 |
| Variable strip, uses busy flag | LDY #bytes; LDX #err; JML ToBusyStrip |

---

## Performance Considerations

### Why Fixed Addresses?

The strip routines are at fixed ROM addresses so tools can use short JMP instructions rather than long JML. Since most toolbox code is in the same bank ($FE), this saves 1 byte and several cycles per call.

### Zero-Strip Optimization Impact

The zero-strip optimization (added for ROM 3.0) was specifically required for UCSD Pascal compatibility:



UCSD Pascal made many zero-parameter tool calls, and the overhead of the full strip algorithm was causing compatibility issues.

---

## Error Code Convention

The toolbox error convention:
- A = 0 and Carry clear: Success
- A = error code and Carry set: Error

The strip routines implement this with:
```
TXA         ; Error code from X to A
CMP #1      ; Compare to 1
            ; If X >= 1, carry set (error)
            ; If X = 0, carry clear (success)
RTL
```

This elegantly handles both the zero and non-zero cases in a single compare instruction.

---

## See Also

- [Tool Locator](../tool_locator/) - Dispatching mechanism
- Scheduler - Busy flag and task queue management
- [Memory Manager](../../bank_fc/memory_manager/) - Example tool using strip routines