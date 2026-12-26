# Bank $FE Common Routines Equates

| Property | Value |
|----------|-------|
| Component | Bank $FE Common Routines Equates |
| Location | Bank $FE |
| Address Range | $FED200 - $FED5FF |
| Size | 1,024 bytes |


**Sources:** `GSToolbox/common/common.asm`, `GSToolbox/Patch/Patch2/strip.asm`, `GSToolbox/sys.equs.asm`, `GSToolbox/Scheduler/scheduler.asm`
**ROM Location:** Bank $FE ($FEFF49-$FEFFEE)

---

## Bank $E1 Vectors

### Busy Flag Control

| Equate | Address | Description |
|--------|---------|-------------|
| IncBusyFlg | $E10064 | Increment busy flag (JSL entry) |
| DecBusyFlg | $E10068 | Decrement busy flag, run tasks if zero |

### Strip Vectors

| Equate | Address | Description |
|--------|---------|-------------|
| ToBusyStrip | $E10180 | JSL DecBusyFlg; JML oErrOut |
| ToStrip | $E10184 | JML oErrOut (skip busy flag) |

---

## Bank $E0/E1 Variables

### Busy Flag and Scheduler

| Equate | Address | Size | Description |
|--------|---------|------|-------------|
| BusyFlag | $E100FD | 2 | System busy counter (word) |
| schActive | $E01DDE | 1 | Scheduler active flag |
| taskque | $E01DDF | 16 | Task queue (4 x 4-byte pointers) |
| offset | $E01DEF | 1 | Task queue index (0-3, or $FF if empty) |

---

## Strip Routine Addresses - oBusyEC Family

These routines: Decrement busy flag, do NOT pull D, strip parameters.

### Without Direct Page Restore (O prefix)

| Equate | Address | Bytes to Strip | Description |
|--------|---------|----------------|-------------|
| OBUSYEC2 | $FEFF5F | 2 | oBusyEC, strip 2 bytes |
| OBUSYEC4 | $FEFF6A | 4 | oBusyEC, strip 4 bytes |
| OBUSYEC6 | $FEFF75 | 6 | oBusyEC, strip 6 bytes |
| OBUSYEC8 | $FEFF80 | 8 | oBusyEC, strip 8 bytes |
| OBUSYEC10 | $FEFF49 | 10 | oBusyEC, strip 10 bytes |
| OBUSYEC12 | $FEFF54 | 12 | oBusyEC, strip 12 bytes |

### With Direct Page Restore

| Equate | Address | Bytes to Strip | Description |
|--------|---------|----------------|-------------|
| BUSYEC2 | $FEFF60 | 2 | BusyEC, strip 2 bytes |
| BUSYEC4 | $FEFF6B | 4 | BusyEC, strip 4 bytes |
| BUSYEC6 | $FEFF76 | 6 | BusyEC, strip 6 bytes |
| BUSYEC8 | $FEFF81 | 8 | BusyEC, strip 8 bytes |
| BUSYEC10 | $FEFF4A | 10 | BusyEC, strip 10 bytes |
| BUSYEC12 | $FEFF55 | 12 | BusyEC, strip 12 bytes |

---

## Strip Routine Addresses - BusyErr Family

These routines: Decrement busy flag, return error code in X, strip parameters.

### Without Direct Page Restore (O prefix)

| Equate | Address | Bytes to Strip | Description |
|--------|---------|----------------|-------------|
| OBUSYERR2 | $FEFF64 | 2 | oBusyErr, strip 2 bytes |
| OBUSYERR4 | $FEFF6F | 4 | oBusyErr, strip 4 bytes |
| OBUSYERR6 | $FEFF7A | 6 | oBusyErr, strip 6 bytes |
| OBUSYERR8 | $FEFF85 | 8 | oBusyErr, strip 8 bytes |
| OBUSYERR10 | $FEFF4E | 10 | oBusyErr, strip 10 bytes |
| OBUSYERR12 | $FEFF59 | 12 | oBusyErr, strip 12 bytes |

### With Direct Page Restore

| Equate | Address | Bytes to Strip | Description |
|--------|---------|----------------|-------------|
| BUSYERR2 | $FEFF63 | 2 | BusyErr, strip 2 bytes |
| BUSYERR4 | $FEFF6E | 4 | BusyErr, strip 4 bytes |
| BUSYERR6 | $FEFF79 | 6 | BusyErr, strip 6 bytes |
| BUSYERR8 | $FEFF84 | 8 | BusyErr, strip 8 bytes |
| BUSYERR10 | $FEFF4D | 10 | BusyErr, strip 10 bytes |
| BUSYERR12 | $FEFF58 | 12 | BusyErr, strip 12 bytes |

---

## Strip Routine Addresses - oEndCall/EndCall Family

These routines: NO busy flag change, set X=0 for success, strip parameters.

### Without Direct Page Restore (O prefix)

| Equate | Address | Bytes to Strip | Description |
|--------|---------|----------------|-------------|
| OENDCALL2 | $FEFFB7 | 2 | oEndCall, strip 2 bytes |
| OENDCALL4 | $FEFFC2 | 4 | oEndCall, strip 4 bytes |
| OENDCALL6 | $FEFFCD | 6 | oEndCall, strip 6 bytes |
| OENDCALL8 | $FEFFD8 | 8 | oEndCall, strip 8 bytes |
| OENDCALL10 | $FEFF96 | 10 | oEndCall, strip 10 bytes |
| OENDCALL12 | $FEFFA1 | 12 | oEndCall, strip 12 bytes |
| OENDCALL14 | $FEFFAC | 14 | oEndCall, strip 14 bytes |
| OENDCALL16 | $FEFFE9 | 16 | oEndCall, strip 16 bytes |

### With Direct Page Restore

| Equate | Address | Bytes to Strip | Description |
|--------|---------|----------------|-------------|
| ENDCALL2 | $FEFFB8 | 2 | EndCall, strip 2 bytes |
| ENDCALL4 | $FEFFC3 | 4 | EndCall, strip 4 bytes |
| ENDCALL6 | $FEFFCE | 6 | EndCall, strip 6 bytes |
| ENDCALL8 | $FEFFD9 | 8 | EndCall, strip 8 bytes |
| ENDCALL10 | $FEFF97 | 10 | EndCall, strip 10 bytes |
| ENDCALL12 | $FEFFA2 | 12 | EndCall, strip 12 bytes |
| ENDCALL14 | $FEFFAD | 14 | EndCall, strip 14 bytes |
| ENDCALL16 | $FEFFEA | 16 | EndCall, strip 16 bytes |

---

## Strip Routine Addresses - ErrOut Family

These routines: NO busy flag change, return error code from X, strip parameters.

### Without Direct Page Restore (O prefix)

| Equate | Address | Bytes to Strip | Description |
|--------|---------|----------------|-------------|
| OERROUT2 | $FEFFBC | 2 | oErrOut, strip 2 bytes |
| OERROUT4 | $FEFFC7 | 4 | oErrOut, strip 4 bytes |
| OERROUT6 | $FEFFD2 | 6 | oErrOut, strip 6 bytes |
| OERROUT8 | $FEFFDD | 8 | oErrOut, strip 8 bytes |
| OERROUT10 | $FEFF9B | 10 | oErrOut, strip 10 bytes |
| OERROUT14 | $FEFFB1 | 14 | oErrOut, strip 14 bytes |
| OERROUT16 | $FEFFEE | 16 | oErrOut, strip 16 bytes |

### With Direct Page Restore

| Equate | Address | Bytes to Strip | Description |
|--------|---------|----------------|-------------|
| ERROUT2 | $FEFFBB | 2 | ErrOut, strip 2 bytes |
| ERROUT4 | $FEFFC6 | 4 | ErrOut, strip 4 bytes |
| ERROUT6 | $FEFFD1 | 6 | ErrOut, strip 6 bytes |
| ERROUT8 | $FEFFDC | 8 | ErrOut, strip 8 bytes |
| ERROUT10 | $FEFF9A | 10 | ErrOut, strip 10 bytes |
| ERROUT12 | $FEFFA5 | 12 | ErrOut, strip 12 bytes |
| ERROUT14 | $FEFFB0 | 14 | ErrOut, strip 14 bytes |
| ERROUT16 | $FEFFED | 16 | ErrOut, strip 16 bytes |

---

## Zero-Strip Routines (Bank $FE inline)

These are in common.asm, not at fixed ROM addresses. The addresses shown are symbolic.

| Equate | Description |
|--------|-------------|
| oEndCall0 | No strip, push D first, success |
| EndCall0 | No strip, restore D, success |
| ErrOut0 | No strip, restore D, error in X |
| oErrOut0 | No strip, no D handling, error in X |
| oBusyEC0 | No strip, push D, decrement busy, success |
| BusyEC0 | No strip, restore D, decrement busy, success |
| BusyErr0 | No strip, restore D, decrement busy, error in X |
| oBusyErr0 | No strip, no D handling, decrement busy, error in X |

---

## Core Strip Routines (Entry Points)

These are the main entry points that other routines jump to:

| Equate | Description |
|--------|-------------|
| Strip | Main strip routine (Bank $FE) |
| EndCall | X=0, PLD, then strip |
| ErrOut | PLD, then strip with error in X |
| oEndCall | X=0, strip without PLD |
| oErrOut | Strip without PLD, error in X |
| BusyEC | X=0, JSL DecBusyFlg, then EndCall |
| BusyErr | JSL DecBusyFlg, then ErrOut |
| oBusyEC | X=0, JSL DecBusyFlg, then oEndCall |
| oBusyErr | JSL DecBusyFlg, then oErrOut |

---

## Input Register Conventions

### For Variable-Strip Routines

| Register | Purpose |
|----------|---------|
| X | Error code (0 = success, non-zero = error) |
| Y | Number of bytes to strip from stack |

### For Fixed-Strip Routines

| Register | Purpose |
|----------|---------|
| X | Error code (only for ErrOut/BusyErr variants) |

---

## Output Conventions

| Register | Content |
|----------|---------|
| A | Error code (same as input X) |
| Carry | Clear if A=0 (success), Set if A>=1 (error) |

---

## Stack Layout Expectations

### At Strip Routine Entry

```
Stack (growing downward):
┌───────────────────┐ ← SP
│ Direct Page       │ 2 bytes (if using non-O variants)
├───────────────────┤
│ Return Address 1  │ 3 bytes (caller's RTL)
├───────────────────┤
│ Return Address 2  │ 3 bytes (dispatcher's RTL)
├───────────────────┤
│ Parameters        │ N bytes (to be stripped)
├───────────────────┤
│ Result Space      │ varies (caller allocated)
└───────────────────┘
```

### After Strip

```
Stack (growing downward):
┌───────────────────┐ ← SP
│ Return Address 1  │ 3 bytes (moved down)
├───────────────────┤
│ Return Address 2  │ 3 bytes (moved down)
├───────────────────┤
│ Result Space      │ (caller can now access)
└───────────────────┘
```

---

## Error Codes

### Standard Tool Errors

| Equate | Value | Description |
|--------|-------|-------------|
| NoError | $0000 | Success |
| BadTSNum | $0001 | Invalid tool set number |
| BadFuncNum | $0002 | Invalid function number |
| xBadTSNum | $0111 | Tool Locator: Bad tool set |
| xBadFuncNum | $0112 | Tool Locator: Bad function |
| xNoMemory | $0113 | Tool Locator: Out of memory |

### NotImp Return

| Equate | Value | Description |
|--------|-------|-------------|
| NotImplemented | $FFFF | Function not implemented |

---

## ROM Version Constants

| Equate | Value | Description |
|--------|-------|-------------|
| TLVersionNumber | $0300 | Tool Locator version 3.0 |

---

## Memory Constants

| Equate | Value | Description |
|--------|-------|-------------|
| TRUE | $FFFF | Boolean true |
| FALSE | $0000 | Boolean false |
| TLUserID | $9001 | Tool Locator user ID for memory allocation |
| TLAttributes | (locked+noSpec) | Memory attributes for TL allocations |

---

## Scheduler Constants

| Equate | Value | Description |
|--------|-------|-------------|
| offset initial | $00FF | Initial value (no tasks) |
| schActive flag | $01 | Set when running tasks |
| Max tasks | 4 | Maximum queued tasks |
| Task entry size | 4 | Bytes per task pointer |

---

## Address Map Summary

```
Bank $E0:
$E01DDE  schActive      (1 byte)
$E01DDF  taskque        (16 bytes, 4 tasks)
$E01DEF  offset         (1 byte)

Bank $E1:
$E10064  IncBusyFlg     (vector, 4 bytes)
$E10068  DecBusyFlg     (vector, 4 bytes)
$E100FD  BusyFlag       (2 bytes)
$E10180  ToBusyStrip    (vector, 7 bytes)
$E10184  ToStrip        (vector, 4 bytes)

Bank $FE:
$FEFF49  OBUSYEC10      (first strip routine)
   ...   (strip routine table)
$FEFFEE  OERROUT16      (last strip routine)
```