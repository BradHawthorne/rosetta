# Bank $FE Common Routines Function Map

| Property | Value |
|----------|-------|
| Component | Bank $FE Common Routines Function Map |
| Location | Bank $FE |
| Address Range | $FED200 - $FED5FF |
| Size | 1,024 bytes |


**Sources:** `GSToolbox/common/common.asm`, `GSToolbox/QD/QDAlone/strip.asm`, `GSToolbox/Scheduler/scheduler.asm`
**ROM Location:** Bank $FE ($FEFF49-$FEFFEE) + Bank $FD (Scheduler)

---

## Function Overview

The common routines provide standard exit paths for all toolbox functions. These routines handle:
1. Stack parameter cleanup ("stripping")
2. Direct page restoration
3. Busy flag management
4. Error code formatting
5. Carry flag setting

---

## Core Strip Routines

### oErrOut - Master Strip Routine

| Address | (varies, core routine) |
|---------|------------------------|
| **Entry** | X = error code, Y = bytes to strip |
| **Exit** | A = error, Carry = error flag |
| **Purpose** | Main stripping algorithm |

```
oErrOut:
    PHY             ; Save bytes-to-strip
    TSC             ; Get stack pointer
    CLC
    ADC 1,s         ; Calculate destination
    TAY             ; Y = dest position
    TSC             ; Source position
    PHX             ; Save error
    TAX             ; X = source position
    PHB             ; Save DBR
    PEA $0000
    PLB
    PLB             ; DBR = 0 for absolute addressing
    ; Move 6 bytes of return addresses
    LDA |3+4,X
    STA |3+4,Y
    LDA |3+2,X
    STA |3+2,Y
    LDA |3+0,X
    STA |3+0,Y
    PLB             ; Restore DBR
    PLX             ; Restore error
    TSC             ; Adjust SP
    CLC
    ADC 1,s
    ADC #2
    TCS             ; New SP
    TXA             ; Error to A
    CMP #1          ; Set carry
    RTL
```

**Algorithm Notes:**
- Uses absolute addressing (DBR=0) to access stack data
- Copies 6 bytes: 2 return addresses × 3 bytes each
- Final `CMP #1` elegantly sets carry when A >= 1

---

### ErrOut - Strip with D Restore

| Address | (varies) |
|---------|----------|
| **Entry** | D on stack, X = error, Y = bytes to strip |
| **Exit** | A = error, Carry = error flag, D restored |
| **Purpose** | Strip after pulling saved Direct page |

```
ErrOut:
    PLD             ; Restore direct register
    ; Fall through to oErrOut
```

---

### EndCall - Success Strip with D Restore

| Address | (varies) |
|---------|----------|
| **Entry** | D on stack, Y = bytes to strip |
| **Exit** | A = 0, Carry clear, D restored |
| **Purpose** | Successful return with stack cleanup |

```
EndCall:
    LDX #0          ; No error
    ; Fall through to ErrOut
```

---

### oEndCall - Success Strip without D

| Address | (varies) |
|---------|----------|
| **Entry** | Y = bytes to strip |
| **Exit** | A = 0, Carry clear |
| **Purpose** | Success return, no D handling |

```
oEndCall:
    LDX #0          ; No error
    BRA oErrOut     ; Use common strip
```

---

## Busy Flag Routines

### BusyErr - Busy + Error + D Restore

| Address | (varies) |
|---------|----------|
| **Entry** | D on stack, X = error, Y = bytes to strip |
| **Exit** | A = error, Carry set, D restored, BusyFlag decremented |
| **Purpose** | Error return after decrementing busy |

```
BusyErr:
    JSL DecBusyFlg  ; Decrement busy flag
    BRA ErrOut      ; Then normal error strip
```

---

### BusyEC - Busy + Success + D Restore

| Address | (varies) |
|---------|----------|
| **Entry** | D on stack, Y = bytes to strip |
| **Exit** | A = 0, Carry clear, D restored, BusyFlag decremented |
| **Purpose** | Success return after decrementing busy |

```
BusyEC:
    LDX #0          ; No error
    ; Fall through to BusyErr
```

---

### oBusyErr - Busy + Error, No D

| Address | (varies) |
|---------|----------|
| **Entry** | X = error, Y = bytes to strip |
| **Exit** | A = error, Carry set, BusyFlag decremented |
| **Purpose** | Error return, no D handling |

```
oBusyErr:
    JSL DecBusyFlg  ; Decrement busy flag
    BRA oErrOut     ; Then strip
```

---

### oBusyEC - Busy + Success, No D

| Address | (varies) |
|---------|----------|
| **Entry** | Y = bytes to strip |
| **Exit** | A = 0, Carry clear, BusyFlag decremented |
| **Purpose** | Success return, no D handling |

```
oBusyEC:
    LDX #0          ; No error
    ; Fall through to oBusyErr
```

---

## Zero-Strip Optimized Routines

### oErrOut0 - Zero Strip, Error

| Address | (inline) |
|---------|----------|
| **Entry** | X = error code |
| **Exit** | A = error, Carry = error flag |
| **Purpose** | Fast path for no-parameter error return |

```
oErrOut0:
    TXA             ; Error to A
    CMP #1          ; Set carry
    RTL
```

---

### ErrOut0 - Zero Strip, Error + D

| Address | (inline) |
|---------|----------|
| **Entry** | D on stack, X = error code |
| **Exit** | A = error, Carry = error flag, D restored |
| **Purpose** | Fast no-parameter error with D restore |

```
ErrOut0:
    PLD             ; Restore D
oErrOut0:
    TXA
    CMP #1
    RTL
```

---

### EndCall0 - Zero Strip, Success + D

| Address | (inline) |
|---------|----------|
| **Entry** | D on stack |
| **Exit** | A = 0, Carry clear, D restored |
| **Purpose** | Fast no-parameter success |

```
EndCall0:
    LDX #0
    ; Fall through to ErrOut0
```

---

### oEndCall0 - Zero Strip, Success

| Address | (inline) |
|---------|----------|
| **Entry** | (none) |
| **Exit** | A = 0, Carry clear |
| **Purpose** | Fastest success return path |

```
oEndCall0:
    PHD             ; Push dummy D for uniformity
EndCall0:
    LDX #0
ErrOut0:
    PLD
oErrOut0:
    TXA
    CMP #1
    RTL
```

---

### oBusyErr0 - Zero Strip, Busy + Error

| Address | (inline) |
|---------|----------|
| **Entry** | X = error code |
| **Exit** | A = error, Carry set, BusyFlag decremented |
| **Purpose** | Fast busy error, no params |

```
oBusyErr0:
    TXA
    CMP #1
    JSL DecBusyFlg
    RTL
```

---

## Fixed-Strip Entry Points

### 2-Byte Strip Family

| Routine | Address | Description |
|---------|---------|-------------|
| oEndCall2 | $FEFFB7 | Success, no D, strip 2 |
| EndCall2 | $FEFFB8 | Success, restore D, strip 2 |
| oErrOut2 | $FEFFBC | Error, no D, strip 2 |
| ErrOut2 | $FEFFBB | Error, restore D, strip 2 |
| oBusyEC2 | $FEFF5F | Busy+success, no D, strip 2 |
| BusyEC2 | $FEFF60 | Busy+success, restore D, strip 2 |
| oBusyErr2 | $FEFF64 | Busy+error, no D, strip 2 |
| BusyErr2 | $FEFF63 | Busy+error, restore D, strip 2 |

All 2-byte routines:
```
    LDY #2
    JML <core routine>
```

---

### 4-Byte Strip Family

| Routine | Address | Description |
|---------|---------|-------------|
| oEndCall4 | $FEFFC2 | Success, no D, strip 4 |
| EndCall4 | $FEFFC3 | Success, restore D, strip 4 |
| oErrOut4 | $FEFFC7 | Error, no D, strip 4 |
| ErrOut4 | $FEFFC6 | Error, restore D, strip 4 |
| oBusyEC4 | $FEFF6A | Busy+success, no D, strip 4 |
| BusyEC4 | $FEFF6B | Busy+success, restore D, strip 4 |
| oBusyErr4 | $FEFF6F | Busy+error, no D, strip 4 |
| BusyErr4 | $FEFF6E | Busy+error, restore D, strip 4 |

---

### 6-Byte Strip Family

| Routine | Address | Description |
|---------|---------|-------------|
| oEndCall6 | $FEFFCD | Success, no D, strip 6 |
| EndCall6 | $FEFFCE | Success, restore D, strip 6 |
| oErrOut6 | $FEFFD2 | Error, no D, strip 6 |
| ErrOut6 | $FEFFD1 | Error, restore D, strip 6 |
| oBusyEC6 | $FEFF75 | Busy+success, no D, strip 6 |
| BusyEC6 | $FEFF76 | Busy+success, restore D, strip 6 |
| oBusyErr6 | $FEFF7A | Busy+error, no D, strip 6 |
| BusyErr6 | $FEFF79 | Busy+error, restore D, strip 6 |

---

### 8-Byte Strip Family

| Routine | Address | Description |
|---------|---------|-------------|
| oEndCall8 | $FEFFD8 | Success, no D, strip 8 |
| EndCall8 | $FEFFD9 | Success, restore D, strip 8 |
| oErrOut8 | $FEFFDD | Error, no D, strip 8 |
| ErrOut8 | $FEFFDC | Error, restore D, strip 8 |
| oBusyEC8 | $FEFF80 | Busy+success, no D, strip 8 |
| BusyEC8 | $FEFF81 | Busy+success, restore D, strip 8 |
| oBusyErr8 | $FEFF85 | Busy+error, no D, strip 8 |
| BusyErr8 | $FEFF84 | Busy+error, restore D, strip 8 |

---

### 10-Byte Strip Family

| Routine | Address | Description |
|---------|---------|-------------|
| oEndCall10 | $FEFF96 | Success, no D, strip 10 |
| EndCall10 | $FEFF97 | Success, restore D, strip 10 |
| oErrOut10 | $FEFF9B | Error, no D, strip 10 |
| ErrOut10 | $FEFF9A | Error, restore D, strip 10 |
| oBusyEC10 | $FEFF49 | Busy+success, no D, strip 10 |
| BusyEC10 | $FEFF4A | Busy+success, restore D, strip 10 |
| oBusyErr10 | $FEFF4E | Busy+error, no D, strip 10 |
| BusyErr10 | $FEFF4D | Busy+error, restore D, strip 10 |

---

### 12-Byte Strip Family

| Routine | Address | Description |
|---------|---------|-------------|
| oEndCall12 | $FEFFA1 | Success, no D, strip 12 |
| EndCall12 | $FEFFA2 | Success, restore D, strip 12 |
| ErrOut12 | $FEFFA5 | Error, restore D, strip 12 |
| oBusyEC12 | $FEFF54 | Busy+success, no D, strip 12 |
| BusyEC12 | $FEFF55 | Busy+success, restore D, strip 12 |
| oBusyErr12 | $FEFF59 | Busy+error, no D, strip 12 |
| BusyErr12 | $FEFF58 | Busy+error, restore D, strip 12 |

---

### 14-Byte Strip Family

| Routine | Address | Description |
|---------|---------|-------------|
| oEndCall14 | $FEFFAC | Success, no D, strip 14 |
| EndCall14 | $FEFFAD | Success, restore D, strip 14 |
| oErrOut14 | $FEFFB1 | Error, no D, strip 14 |
| ErrOut14 | $FEFFB0 | Error, restore D, strip 14 |

Note: 14-byte variants without Busy flag handling exist in ROM 3.0+.

---

### 16-Byte Strip Family

| Routine | Address | Description |
|---------|---------|-------------|
| oEndCall16 | $FEFFE9 | Success, no D, strip 16 |
| EndCall16 | $FEFFEA | Success, restore D, strip 16 |
| oErrOut16 | $FEFFEE | Error, no D, strip 16 |
| ErrOut16 | $FEFFED | Error, restore D, strip 16 |

---

## Scheduler Routines (Bank $FD)

### IncBusy - Increment Busy Flag

| Address | $E10064 (vector) |
|---------|------------------|
| **Entry** | Native mode |
| **Exit** | All registers preserved |
| **Purpose** | Increment BusyFlag to block task execution |

```
IncBusy:
    PHP             ; Save interrupt state
    SEI             ; Disable interrupts
    PHA             ; Save A
    LDA >BusyFlag
    INC A
    STA >BusyFlag
    PLA             ; Restore A
    PLP             ; Restore interrupts
    RTL
```

---

### DecBusy - Decrement Busy Flag

| Address | $E10068 (vector) |
|---------|------------------|
| **Entry** | Native mode |
| **Exit** | All registers preserved, tasks may execute |
| **Purpose** | Decrement BusyFlag, run tasks if zero |

```
DecBusy:
    PHP
    SEI
    PHA
    LDA >BusyFlag
    DEC A
    STA >BusyFlag
    BEQ alreadyZero     ; Check for queued tasks
    BMI setZero         ; Clamp to zero
exitBusy:
    PLA
    PLP
    RTL

setZero:
    LDA #$0000
    STA >BusyFlag

alreadyZero:
    LDA >schActive
    AND #$00FF
    BNE exitBusy        ; Already running tasks
    LDA >offset-1
    BPL TasksToRun      ; Tasks waiting
    PLA
    PLP
    RTL

TasksToRun:
    ; Save all registers
    PHX
    PHY
    SEP #$20
    PHB
    LDA #$E0
    PHA
    PLB                 ; DBR = $E0
    LDA #$01
    STA |schActive      ; Mark active

doNextTask:
    PHK
    PER @return-1
    LDA |firstTask+2
    PHA
    REP #$30
    LDA |firstTask
    DEC A
    PHA
    RTL                 ; Call task

@return:
    REP #$30
    PEA $E0E0
    PLB
    PLB
    SEI
    ; Move remaining tasks up
    LDX #0
@loop:
    LDA |secondTask,X
    STA |firstTask,X
    INX
    INX
    CPX #$000E
    BLT @loop
    SEP #$20
    DEC |offset
    BPL doNextTask
    STZ |schActive
    REP #$20
    PLB
    PLY
    PLX
    BRA exitBusy
```

**Key Features:**
- Tasks run with interrupts disabled (task may re-enable)
- DBR set to $E0 when task runs
- Tasks return via RTL
- Queue holds up to 4 tasks
- Tasks run in FIFO order

---

## NotImp - Not Implemented Stub

| Address | (varies) |
|---------|----------|
| **Entry** | Any |
| **Exit** | A = $FFFF, Carry set |
| **Purpose** | Placeholder for unimplemented functions |

```
NotImp:
    LDX #$FFFF      ; "Not implemented" error
    JMP oErrOut0    ; Return error
```

---

## ToBusyStrip Vector

| Address | $E10180 |
|---------|---------|
| **Entry** | X = error, Y = bytes to strip |
| **Exit** | A = error, Carry = error flag |
| **Purpose** | Combined busy decrement + strip |

```
ToBusyStrip:
    JSL DecBusyFlg
    JML oErrOut
```

Installed by Tool Locator SpecialInit from this template:
```
EndCallVector:
    JSL DecBusyFlg
    JML oErrOut
```

---

## Usage Examples

### Simple Tool Function (4 bytes params, no busy flag)

```
MyToolFunc:
    ; Entry: 4 bytes of parameters on stack
    PHD             ; Save caller's D
    TSC             ; Stack to D for local access
    TCD

    ; ... do work ...

    LDX #0          ; Success (or LDX #errorCode)
    JMP ErrOut4     ; Strip 4 bytes, restore D, return
```

### Tool Function with Busy Flag

```
MyBusyFunc:
    PHD
    TSC
    TCD
    JSL IncBusyFlg  ; Increment busy (prevent re-entry)

    ; ... do work that shouldn't be interrupted ...

    JMP BusyEC6     ; Decrement busy, strip 6, return
```

### Error Return Example

```
CheckInput:
    LDA paramValue
    BEQ @error
    ; ... process valid input ...
    JMP EndCall4    ; Success

@error:
    LDX #$1234      ; Tool-specific error code
    JMP ErrOut4     ; Error return
```

### Variable Strip with Busy Flag

```
VarParamFunc:
    ; Y already contains bytes to strip
    ; X already contains error code
    JML ToBusyStrip ; Use the E1 vector
```

---

## Call Flow Diagram

```
Tool Function                Strip Routine              To Caller
     │                             │                        │
     │ JMP EndCall4 ──────────────►│                        │
     │                             │ LDX #0                 │
     │                             │ PLD                    │
     │                             │ PHY (#4)               │
     │                             │ Calculate dest        │
     │                             │ Move RTL addresses    │
     │                             │ Adjust SP             │
     │                             │ TXA                    │
     │                             │ CMP #1                 │
     │                             │ RTL ──────────────────►│
     │                             │                        │ A=0, C=0
```

---

## Memory Layout at $FEFF49-$FEFFEE

The strip routines are densely packed at the end of Bank $FE:

```
$FEFF49: oBusyEC10, BusyEC10, BusyErr10, oBusyErr10
$FEFF54: oBusyEC12, BusyEC12, BusyErr12, oBusyErr12
$FEFF5F: oBusyEC2, BusyEC2, BusyErr2, oBusyErr2
$FEFF6A: oBusyEC4, BusyEC4, BusyErr4, oBusyErr4
$FEFF75: oBusyEC6, BusyEC6, BusyErr6, oBusyErr6
$FEFF80: oBusyEC8, BusyEC8, BusyErr8, oBusyErr8
$FEFF96: oEndCall10, EndCall10, ErrOut10, oErrOut10
$FEFFA1: oEndCall12, EndCall12, ErrOut12
$FEFFAC: oEndCall14, EndCall14, ErrOut14, oErrOut14
$FEFFB7: oEndCall2, EndCall2, ErrOut2, oErrOut2
$FEFFC2: oEndCall4, EndCall4, ErrOut4, oErrOut4
$FEFFCD: oEndCall6, EndCall6, ErrOut6, oErrOut6
$FEFFD8: oEndCall8, EndCall8, ErrOut8, oErrOut8
$FEFFE9: oEndCall16, EndCall16, ErrOut16, oErrOut16
```

Each entry point is a short stub that loads Y with the byte count and jumps to the shared implementation.