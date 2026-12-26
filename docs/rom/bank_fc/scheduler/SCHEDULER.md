# Scheduler - Bank $FC Technical Reference

| Property | Value |
|----------|-------|
| Component | Scheduler - Bank $FC Technical Reference |
| Tool Number | $07 |
| Address Range | $FCD000 - $FCD7FF |
| Size | 2,048 bytes |
| ROM Versions | ROM 01/03/04 compatible |
| Source Files | `GSToolbox/Scheduler/scheduler.asm` |


Source: `GSToolbox/Scheduler/scheduler.asm`
ROM Address: $FC2000 - $FC27FF (2KB)
Tool Number: $07
Version: ROM 01/03/04 compatible

## Overview

The Scheduler provides cooperative multitasking capabilities for the Apple IIGS, enabling applications to install callback routines that execute at regular intervals during the system's heartbeat interrupt.

**Key Capabilities:**
- Heartbeat task scheduling (executed at 1/60th second intervals)
- Deferred task execution (run once after delay)
- System idle processing hooks
- Background task management for desk accessories

## Historical Context: Cooperative Multitasking (1986)

### Why Cooperative, Not Preemptive

In 1986, true preemptive multitasking required hardware support (MMU, timer interrupts with context switching) that would have significantly increased the IIGS cost. The Scheduler implements a practical compromise:

```
Preemptive (Unix, modern OS):          Cooperative (IIGS, Classic Mac):
┌─────────────────────────┐            ┌─────────────────────────┐
│ OS forces task switches │            │ Tasks yield voluntarily │
│ at any instruction      │            │ during GetNextEvent     │
│ Requires MMU protection │            │ No MMU required         │
│ True concurrency        │            │ Interleaved execution   │
└─────────────────────────┘            └─────────────────────────┘
```

### The Heartbeat Mechanism

The IIGS generates a VBL (Vertical Blank) interrupt 60 times per second. The Scheduler hooks this interrupt to run registered tasks:

```
VBL Interrupt (60Hz)
        │
        ▼
┌───────────────────┐
│ System Heartbeat  │
│ Handler           │
├───────────────────┤
│ Walk task list    │──┐
│ Decrement timers  │  │
│ Execute ready     │  │
│ tasks             │  │
└───────────────────┘  │
        │              │
        ▼              ▼
┌──────────┐    ┌──────────┐    ┌──────────┐
│ Task A   │    │ Task B   │    │ Task C   │
│ (ready)  │    │ (wait 5) │    │ (ready)  │
└──────────┘    └──────────┘    └──────────┘
     │                               │
     └───────────┬───────────────────┘
                 ▼
        Application continues
```

## Task Types

### Heartbeat Tasks

Execute every N heartbeats (1 heartbeat = 1/60 second ≈ 16.67ms):

| Period | Frequency | Use Case |
|--------|-----------|----------|
| 1 | 60 Hz | Animation, cursor blink |
| 10 | 6 Hz | Clock updates |
| 60 | 1 Hz | Auto-save triggers |
| 600 | 0.1 Hz | Idle timeout |

### Deferred Tasks

Execute once after a specified delay, then auto-remove:
- Sound effect completion
- Dialog timeout
- Delayed initialization

## Task Record Structure

Each scheduled task is represented by a 16-byte record:

```
Offset  Size  Name         Description
------  ----  -----------  --------------------------------
$00     4     taskNext     Pointer to next task (linked list)
$04     2     taskPeriod   Heartbeats between executions
$06     2     taskCount    Current countdown (0 = ready)
$08     4     taskProc     Pointer to task procedure
$0C     4     taskData     User data passed to procedure
```

## API Reference

### Initialization

#### SchBootInit ($0107) - ROM-only
Initialize Scheduler during cold boot.
**Never call from applications.**

#### SchStartUp ($0207)
Initialize Scheduler for application use.
```
Input:  None
Output: A = error code
```

#### SchShutDown ($0307)
Release Scheduler resources, remove all tasks for caller.
```
Input:  None
Output: A = error code
```

### Task Management

#### SchAddTask ($0907)
Add a task to the heartbeat queue.
```
Input:  Stack - Task record pointer (long)
Output: A = error code

Task record must be initialized:
  +$04: Period (heartbeats between calls)
  +$08: Procedure pointer (long)
  +$0C: User data (long)
```

#### SchDelTask ($0A07)
Remove a task from the heartbeat queue.
```
Input:  Stack - Task record pointer (long)
Output: A = error code
```

### Deferred Execution

#### SchDefer ($0B07)
Schedule a one-shot deferred task.
```
Input:  Stack - Delay (word, in heartbeats)
               Procedure pointer (long)
               User data (long)
Output: A = error code
```

## Task Procedure Requirements

Task procedures are called in interrupt context with restrictions:

```asm
; Task procedure prototype
; Input: A = low word of taskData
;        X = high word of taskData
;        Interrupts DISABLED
; Output: None (preserve all registers)

MyTask          PROC
                PHB             ; Save registers
                PHD
                PHA
                PHX
                PHY

                ; Task code here
                ; MUST be fast (<1ms)
                ; CANNOT call toolbox
                ; CANNOT allocate memory

                PLY
                PLX
                PLA
                PLD
                PLB
                RTL
                ENDP
```

### Critical Restrictions

1. **No Toolbox Calls**: Toolbox is not reentrant
2. **No Memory Allocation**: Memory Manager not interrupt-safe
3. **Time Limit**: Task must complete in <1ms to avoid audio glitches
4. **Register Preservation**: All registers must be preserved
5. **Bank Register**: DBR undefined, use PHB/PHK/PLB if needed

## Common Usage Patterns

### Cursor Blink Task

```asm
; Blink cursor every 30 heartbeats (0.5 sec)
CursorTask      DC.L 0              ; taskNext (filled by system)
                DC.W 30             ; taskPeriod
                DC.W 30             ; taskCount
                DC.L CursorBlink    ; taskProc
                DC.L CursorState    ; taskData

CursorBlink     PROC
                PHB
                PHK
                PLB
                LDA CursorVisible
                EOR #1
                STA CursorVisible
                PLB
                RTL
                ENDP
```

### Animation Timing

```asm
; Update animation every 2 heartbeats (30 fps)
AnimTask        DC.L 0
                DC.W 2              ; 30 fps
                DC.W 2
                DC.L AnimUpdate
                DC.L AnimFrame

AnimUpdate      PROC
                ; Increment frame counter
                ; Set flag for main loop to redraw
                RTL
                ENDP
```

## Integration with Event Manager

The Scheduler and Event Manager work together:

```
Application Main Loop:
┌────────────────────────────┐
│ GetNextEvent (Event Mgr)   │◄─────┐
├────────────────────────────┤      │
│ - Calls SystemTask         │      │
│ - Runs heartbeat tasks     │      │
│ - Updates mouse, keyboard  │      │
└────────────┬───────────────┘      │
             │                       │
             ▼                       │
┌────────────────────────────┐      │
│ Process Event              │      │
│ (application-specific)     │      │
└────────────┬───────────────┘      │
             │                       │
             └───────────────────────┘
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0701 | schBadTask | Invalid task record |
| $0702 | schNotFound | Task not in queue |
| $0703 | schQueueFull | Too many tasks scheduled |

## Historical Notes

The Scheduler's cooperative design influenced how IIGS applications were written:

1. **GetNextEvent Requirement**: Applications must call GetNextEvent regularly to give background tasks CPU time
2. **Desk Accessory Support**: NDAs run via Scheduler during application idle time
3. **Finder Background**: Finder uses Scheduler for disk activity animation
4. **No True Multitasking**: Unlike contemporaneous Amiga (1985, preemptive), IIGS remained cooperative throughout its life