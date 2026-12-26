# Kidding - GS/OS Bug Patching Mechanism

## Overview

| Property | Value |
|----------|-------|
| Component | Kidding ("You've Got To Be Kidding") |
| Location | Bank $FF (ROM) |
| ROM Versions | ROM3 |
| Author | Steven Glass (Apple Computer, 1988) |
| Called By | QuickDraw Version call, InitTextDev |

## Purpose

The "Kidding" module is **not an Easter egg** - it's a critical bug patching mechanism that fixes issues in early versions of GS/OS (specifically version 2.0). The humorous name "You've Got To Be Kidding" reflects the programmers' reaction to discovering they needed to patch the OS from ROM.

## Historical Context

### The Problem

```
GS/OS 2.0 Device Driver Bug
════════════════════════════════════════════════════════════════

The Bug:
─────────────────────────────────────────────────────────────────
  GS/OS 2.0 incorrectly sets the hardware unit number for
  drive 2 in Device Information Blocks (DIBs).

  Expected: hw_unit_num = 2 (for drive 2)
  Actual:   hw_unit_num = 1 (WRONG!)

  This caused the second floppy drive to malfunction!

The Challenge:
─────────────────────────────────────────────────────────────────
  • Bug is in the OS, not the ROM
  • ROM shipped BEFORE the OS bug was discovered
  • Can't recall ROMs from customers
  • Must patch the OS... from the ROM!

The Solution:
─────────────────────────────────────────────────────────────────
  ROM code that detects GS/OS 2.0 and patches it at runtime.
  Called "You've Got To Be Kidding" because... well, seriously?
  Patching the OS from the ROM? You've got to be kidding!
```

### Why Called from QuickDraw Version?

```
Strategic Patch Timing
════════════════════════════════════════════════════════════════

Problem: When can ROM code patch the OS?
  • Too early: OS not loaded yet
  • Too late: Damage already done
  • Need: First opportunity after OS loads

Solution: Hook into a routine that's called early

QuickDraw's QDVersion call is perfect:
  1. Called early during system startup
  2. Called by most applications
  3. Guaranteed to execute before disk access
  4. Innocuous - nobody expects QDVersion to patch the OS!

┌─────────────────────────────────────────────────────────────┐
│  Application calls QDVersion                                 │
│         │                                                    │
│         ▼                                                    │
│  QuickDraw returns version...                               │
│         │                                                    │
│         └──► BUT ALSO calls YouveGotToBeKidding()           │
│                    │                                         │
│                    ▼                                         │
│              Check if GS/OS 2.0                             │
│                    │                                         │
│              If yes: Patch DIB table                        │
│                    │                                         │
│              Set "already patched" flag                     │
│                                                              │
│  Nobody suspects a thing! 🎭                                │
└─────────────────────────────────────────────────────────────┘
```

## Technical Details

### OS Flag Bits

```
OS_Flag ($E100xx) Bit Definitions
════════════════════════════════════════════════════════════════

Bit 0 - SpecialBit:
  Set when YouveGotToBeKidding has run at least once
  Prevents redundant patching

Bit 1 - PatchedOnceBit:
  Indicates patching has been attempted
  Used to handle ProDOS 8 ↔ GS/OS transitions

Bit 2 - BadOSBit:
  Set when GS/OS 2.0 (the buggy version) is detected
  Signals other routines that patches may be needed
```

### Detection Logic

```asm
; Pseudocode for OS detection
; ─────────────────────────────────────────────────────────────

YouveGotToBeKidding:
    ; Is any OS loaded?
    if OS_Entry != $5C (JML opcode):
        return  ; No OS present

    ; Have we already patched?
    if OS_Flag.SpecialBit set:
        return  ; Already done

    ; Is GS/OS active?
    if OS_Boot != 1 (ProDOS 16/GS/OS):
        return  ; Not our concern

    if OS_Kind != 1 AND OS_Kind != $FF:
        return  ; Not GS/OS

    ; Set "we've been here" flag
    set OS_Flag.SpecialBit
    set OS_Flag.PatchedOnceBit

    ; Check OS version
    call OS_Version
    if version != $0200:
        return  ; Not the buggy version

    ; It's GS/OS 2.0 - patch needed!
    set OS_Flag.BadOSBit
    call PatchDIBTable
```

### DIB Patching

```
Device Information Block Patching
════════════════════════════════════════════════════════════════

The code searches the DIB chain for entries matching:

CheckTable:
  dev_char     = $43EC    (specific device characteristics)
  slot_num     = $0005    (slot 5 - disk drive)
  dev_id_num   = $0003    (device ID)
  drvr_class   = $0002    (driver class)
  drvr_type    = $0001    (driver type)
  drvr_subtype = $00C0    (driver subtype)
  hw_unit_num  = $0001    (THE BUG: should be 2!)

When found:
  Change hw_unit_num from 1 to 2

DIB Structure Being Patched:
┌─────────────────────────────────────────────────────────────┐
│ link_ptr        │ Pointer to next DIB                       │
│ entry_ptr       │ Driver entry point                        │
│ dev_char        │ Device characteristics                    │
│ blk_cnt         │ Block count                               │
│ dev_name        │ Device name (32 bytes)                    │
│ slot_num        │ Slot number                               │
│ unit_num        │ Unit number                               │
│ ...             │                                           │
│ hw_unit_num     │ ← THE BUG: Was 1, should be 2            │
└─────────────────────────────────────────────────────────────┘
```

## Source Files

### Kidding.asm

| Section | Description |
|---------|-------------|
| Header | Copyright, author info |
| DIB Structures | DIBEntry, DibRecord definitions |
| YouveGotToBeKidding | Main entry point |
| OS Detection | Version checking logic |
| DIB Search | Find buggy DIB entries |
| Patching | Fix hw_unit_num field |
| CheckTable | Match criteria for buggy DIBs |

### MoreKidding.asm

Additional patches for other OS bugs discovered later.

## Integration Points

### Called From

| Routine | Why |
|---------|-----|
| QDVersion | First call after OS load |
| InitTextDev | After ProDOS 8 returns to GS/OS |
| DeskShutdown | Reset flags when switching to P8 |

### Flags Used

| Location | Purpose |
|----------|---------|
| OS_Flag | Track patching state |
| OS_Entry | Detect if OS present |
| OS_Boot | Which OS booted |
| OS_Kind | Current active OS |
| Drvr_Dib_Ptr | DIB chain pointer |

## Error Handling

The code is designed to be non-destructive:
- Returns silently if conditions not met
- Only patches when ALL criteria match
- Cannot patch same DIB twice
- Handles OS transitions gracefully

## Historical Significance

```
Lessons from "Kidding"
════════════════════════════════════════════════════════════════

1. ROM Updates Are Expensive
   Once ROMs ship, bugs are permanent (until next ROM revision)

2. OS/ROM Coordination Is Critical
   The OS and ROM ship separately - version mismatches happen

3. Creative Solutions Are Sometimes Necessary
   Patching the OS from ROM is unorthodox but effective

4. Programmer Humor Persists
   "You've Got To Be Kidding" - code comments as therapy

5. QA Is Important
   This bug made it through testing - it happens to everyone
```

## Version History

| Date | Change |
|------|--------|
| Nov 1988 | Initial version for ROM 3 |
| Nov 21, 1988 | Added check for OS not loaded |
| Jan 25, 1989 | Handle OS_Kind = $FF edge case |
| Nov 30, 1988 | DBR fix for old OS versions (K. Othmer) |

---

*Documentation Version: 1.0*
*Last Updated: 2026-02-01*
