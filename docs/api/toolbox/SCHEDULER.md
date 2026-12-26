# Scheduler Component Documentation

## Overview

| Property | Value |
|----------|-------|
| Component | Scheduler |
| Tool Number | $07 |
| Location | Bank $FD |
| ROM Versions | ROM01, ROM3 |

## Historical Context: Deferred Execution Without Threads

### The Problem of Nested Calls

```
Why Deferred Execution Matters:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   SCENARIO: Window resize triggers cascading updates               │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   User drags window corner to resize                        │   │
│   │   ↓                                                         │   │
│   │   Window Manager: SizeWindow called                         │   │
│   │   ↓                                                         │   │
│   │   Need to update scroll bars → Control Manager              │   │
│   │   ↓                                                         │   │
│   │   Scroll bar change → invalidate content area               │   │
│   │   ↓                                                         │   │
│   │   InvalRect → need to redraw                                │   │
│   │   ↓                                                         │   │
│   │   BeginUpdate... but we're STILL IN SizeWindow!             │   │
│   │                                                             │   │
│   │   PROBLEM: Deep nesting, stack overflow risk,               │   │
│   │            inconsistent state during updates                │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   SOLUTION: Defer secondary work until primary operation done       │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   SizeWindow:                                               │   │
│   │     IncBusy           ; Mark system busy                    │   │
│   │     ... resize logic ...                                    │   │
│   │     SchAddTask(UpdateScrollBars)  ; Defer this              │   │
│   │     SchAddTask(InvalidateContent) ; And this                │   │
│   │     DecBusy           ; Triggers deferred tasks NOW         │   │
│   │                                                             │   │
│   │   Result: Clean separation, shallow stack, consistent state │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### The Busy Flag Pattern

```
Critical Section Protection:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Without Busy Flag (Dangerous!):                                   │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   ModifyDataStructure:                                      │   │
│   │     lda ListHead       ; Start modification                 │   │
│   │     ...                                                     │   │
│   │     ─────── INTERRUPT FIRES! ───────                       │   │
│   │     │  VBL handler runs                                     │   │
│   │     │  Deferred task executes                               │   │
│   │     │  Task tries to read ListHead                          │   │
│   │     │  DATA STRUCTURE IS INCONSISTENT!                      │   │
│   │     │  CRASH or CORRUPTION                                  │   │
│   │     ──────────────────────────────                          │   │
│   │     sta ListHead       ; Finish modification                │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   With Busy Flag (Safe):                                            │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   ModifyDataStructure:                                      │   │
│   │     JSL >IncBusy       ; busyFlag = 1                       │   │
│   │     lda ListHead                                            │   │
│   │     ...                                                     │   │
│   │     ─────── INTERRUPT FIRES! ───────                       │   │
│   │     │  VBL handler runs                                     │   │
│   │     │  Deferred task WOULD execute...                       │   │
│   │     │  But busyFlag > 0, so task is SKIPPED                 │   │
│   │     │  Control returns to main code                         │   │
│   │     ──────────────────────────────                          │   │
│   │     sta ListHead                                            │   │
│   │     JSL >DecBusy       ; busyFlag = 0, NOW tasks run        │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Deferred tasks wait until it's SAFE to execute!                  │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Comparison to Modern Systems

```
Evolution of Deferred Execution:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Apple IIGS Scheduler (1986):                                      │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  • 4 task slots                                             │   │
│   │  • Execute when busy flag = 0                               │   │
│   │  • Single-threaded, cooperative                             │   │
│   │  • Simple but effective                                     │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                         │                                           │
│                         ▼                                           │
│   Windows 3.1 PostMessage (1992):                                   │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  • Queue-based message passing                              │   │
│   │  • More flexible, unlimited messages                        │   │
│   │  • Still cooperative multitasking                           │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                         │                                           │
│                         ▼                                           │
│   Modern Dispatch Queues (2009+):                                   │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  • Grand Central Dispatch (macOS/iOS)                       │   │
│   │  • Windows Thread Pool                                      │   │
│   │  • True preemptive multithreading                           │   │
│   │  • Same concept: defer work, execute when appropriate       │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   The IIGS Scheduler pioneered patterns still used today!           │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Purpose

The Scheduler provides deferred task execution:
- Task queue management (up to 4 tasks)
- Busy flag coordination
- Deferred routine execution when system becomes idle
- Interrupt-safe task queuing

## Architecture

### Task Queue System

The Scheduler maintains a queue of up to 4 task addresses. When the system busy flag decrements to zero, all queued tasks execute in sequence.

```
Task Queue Architecture:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Queue Memory Layout (Bank $E0):                                   │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │                                                             │   │
│   │   $E01DDE: schActive (1 byte)                               │   │
│   │            0 = idle, 1 = executing tasks                    │   │
│   │                                                             │   │
│   │   $E01DDF: taskque (16 bytes)                               │   │
│   │   ┌───────┬───────┬───────┬───────┐                         │   │
│   │   │ +$00  │ +$04  │ +$08  │ +$0C  │                         │   │
│   │   │Task 0 │Task 1 │Task 2 │Task 3 │                         │   │
│   │   │ addr  │ addr  │ addr  │ addr  │                         │   │
│   │   │(long) │(long) │(long) │(long) │                         │   │
│   │   └───────┴───────┴───────┴───────┘                         │   │
│   │                                                             │   │
│   │   $E01DEF: offset (1 byte)                                  │   │
│   │            $FF = empty                                      │   │
│   │            $00 = 1 task                                     │   │
│   │            $04 = 2 tasks                                    │   │
│   │            $08 = 3 tasks                                    │   │
│   │            $0C = 4 tasks (full)                             │   │
│   │                                                             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Adding a Task:                                                    │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  IF offset = $0C → queue full, return FALSE                 │   │
│   │  offset = offset + 4   (or $00 if was $FF)                  │   │
│   │  taskque[offset] = task address                             │   │
│   │  return TRUE                                                │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Executing Tasks (when busy = 0):                                  │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  schActive = 1                                              │   │
│   │  WHILE offset ≠ $FF:                                        │   │
│   │    task = taskque[0]                                        │   │
│   │    Shift remaining tasks up                                 │   │
│   │    offset = offset - 4                                      │   │
│   │    JSL task                                                 │   │
│   │  ENDWHILE                                                   │   │
│   │  schActive = 0                                              │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Busy Flag

The busy flag prevents tasks from executing during critical operations:
- `IncBusy` increments the flag (entering critical section)
- `DecBusy` decrements the flag (leaving critical section)
- Tasks execute only when flag reaches zero

```
Busy Flag State Machine:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│                        busyFlag = 0                                 │
│                    ┌────────────────────┐                           │
│                    │    IDLE STATE      │                           │
│                    │  Tasks can execute │                           │
│                    └─────────┬──────────┘                           │
│                              │ IncBusy                              │
│                              ▼                                      │
│                    ┌────────────────────┐                           │
│         IncBusy    │ busyFlag = 1       │  DecBusy                  │
│        ┌──────────►│    BUSY STATE      │◄──────────┐               │
│        │           │  Tasks deferred    │           │               │
│        │           └─────────┬──────────┘           │               │
│        │                     │ DecBusy              │               │
│        │                     ▼                      │ IncBusy       │
│   ┌────┴───────────────────────────────────────┐    │               │
│   │  busyFlag = 2, 3, ...                      │────┘               │
│   │  NESTED BUSY                               │                    │
│   │  Each IncBusy increments                   │                    │
│   │  Each DecBusy decrements                   │                    │
│   │  Tasks wait until flag = 0                 │                    │
│   └────────────────────────────────────────────┘                    │
│                                                                     │
│   Note: Nesting is REQUIRED for safety                              │
│   Inner routines call IncBusy without knowing outer already did     │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

### Task Execution

When tasks execute:
- Native 65816 mode
- Interrupts disabled (task may re-enable)
- Data bank register set to $E0
- Return via RTL instruction

```
Task Execution Environment:
┌─────────────────────────────────────────────────────────────────────┐
│                                                                     │
│   Register State on Entry to Task:                                  │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  P register:  Native mode, Interrupts DISABLED (SEI)        │   │
│   │               m = 0 (16-bit accumulator)                    │   │
│   │               x = 0 (16-bit index registers)                │   │
│   │                                                             │   │
│   │  DBR:         $E0 (bank $E0 = system data)                  │   │
│   │  D register:  Undefined (task should set if needed)         │   │
│   │  Stack:       System stack, ample space                     │   │
│   │                                                             │   │
│   │  Return:      RTL (must preserve DBR on return)             │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
│   Task Constraints:                                                 │
│   ┌─────────────────────────────────────────────────────────────┐   │
│   │  • MUST complete quickly (other tasks waiting)              │   │
│   │  • MAY enable interrupts with CLI if needed                 │   │
│   │  • MAY call other toolbox routines                          │   │
│   │  • SHOULD NOT call IncBusy/DecBusy (already in execution)   │   │
│   │  • MAY add a task via SchAddTask; the drain loop runs it    │   │
│   │  • MUST return with RTL                                     │   │
│   └─────────────────────────────────────────────────────────────┘   │
│                                                                     │
└─────────────────────────────────────────────────────────────────────┘
```

## Entry Points

| Address | Name | Purpose |
|---------|------|---------|
| $E10700 | SCHED_DISPATCH | Scheduler dispatch vector |
| $E10064 | IncBusyFlg | Increment busy flag |
| $E10068 | DecBusyFlg | Decrement busy flag |

## Function Reference

### Initialization

| Function | Number | Description |
|----------|--------|-------------|
| SchBootInit | $0107 | Boot-time initialization |
| SchStartup | $0207 | Application startup (no-op) |
| SchShutDown | $0307 | Application shutdown (no-op) |
| SchVersion | $0407 | Get version number |
| SchReset | $0507 | Reset scheduler |
| SchStatus | $0607 | Get scheduler status |

### Task Management

| Function | Number | Description |
|----------|--------|-------------|
| SchAddTask | $0907 | Add task to queue |
| SchFlush | $0A07 | Flush task queue |

## Function Details

### SchBootInit ($0107)

```
Input:  None
Output: Accumulator - Error code (always 0)
```

Initializes the scheduler at boot time:
- Clears busy flag to zero
- Clears active flag
- Sets offset to $FF (empty queue)
- Installs IncBusy/DecBusy vectors at $E10064/$E10068

### SchVersion ($0407)

```
Input:  None
Output: Stack - Version number (word)
```

Returns the scheduler version ($0300, version 3.0).

### SchAddTask ($0907)

```
Input:  Stack - Task address (long)
Output: Stack - Result (word): $00FF = success (TRUE), $0000 = queue full
```

Adds a task to the scheduler queue. The task will execute when the busy flag reaches zero.

**Limitations:**
- Maximum of 4 tasks in queue
- Returns FALSE ($0000) if queue is full
- Task must be a valid 24-bit address

**Task Requirements:**
- Must be reentrant-safe
- Should complete quickly
- Return with RTL
- May enable interrupts if needed
- May itself call SchAddTask: the new entry goes in behind the running task,
  and DecBusy's drain loop re-reads the queue count after each task returns,
  so the added task runs in the same drain (subject to the 4-entry limit).
  While tasks are draining, the active flag stops a nested DecBusy from
  starting a second drain.

### SchFlush ($0A07)

```
Input:  None
Output: Accumulator - Error code (always 0)
```

Clears all pending tasks from the scheduler queue.

### IncBusy (Vector $E10064)

```
Input:  None
Output: None (preserves all registers)
```

Increments the system busy flag. Call this before entering a critical section where deferred tasks should not execute.

**Usage:**
```asm
        JSL >$E10064        ; IncBusy
        ; ... critical code ...
        JSL >$E10068        ; DecBusy
```

### DecBusy (Vector $E10068)

```
Input:  None
Output: None (preserves all registers)
```

Decrements the system busy flag. When the flag reaches zero and tasks are queued, executes all pending tasks before returning.

**Important:** All queued tasks execute within this call when busy flag hits zero.

## Data Structures

### Scheduler Variables (Bank $E0)

| Address | Size | Name | Description |
|---------|------|------|-------------|
| $E01DDE | 1 | schActive | Active flag (prevents recursion) |
| $E01DDF | 16 | taskque | Task queue (4 x 4-byte addresses) |
| $E01DEF | 1 | offset | Task count - 1 ($FF = empty) |

### Task Queue Layout

| Offset | Size | Name |
|--------|------|------|
| $00-$03 | 4 | First task address |
| $04-$07 | 4 | Second task address |
| $08-$0B | 4 | Third task address |
| $0C-$0F | 4 | Fourth task address |

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $0000 | noError | No error |

The Scheduler has minimal error handling - SchAddTask returns FALSE if queue is full rather than setting an error code.

## Usage Examples

### Adding a Deferred Task

```asm
; Schedule a task to run when system is idle
        PushLong #MyDeferredTask
        _SchAddTask
        PullWord Result

        LDA Result
        BEQ @queueFull          ; FALSE = queue was full
        ; Task was queued successfully
        RTS

@queueFull:
        ; Handle queue full - execute immediately or retry
        RTS

; The deferred task
MyDeferredTask:
        ; This runs when busy flag hits zero
        ; DBR = $E0, native mode, interrupts off

        ; Do deferred work here
        ; ...

        RTL                     ; Must return with RTL
```

### Critical Section Protection

```asm
; Protect critical code from deferred task execution
        JSL >$E10064            ; IncBusy

        ; Critical section - no deferred tasks will run
        LDA SensitiveData
        STA WorkBuffer
        JSR ProcessData
        LDA WorkBuffer
        STA SensitiveData

        JSL >$E10068            ; DecBusy
        ; Any pending tasks may execute now
```

### Flushing Pending Tasks

```asm
; Clear all pending tasks before shutdown
        _SchFlush
        ; Queue is now empty
```

## Implementation Notes

### Task Execution Order

Tasks execute in FIFO order (first added, first executed). When DecBusy triggers task execution:
1. Active flag set to prevent recursion
2. First task executes
3. Remaining tasks shift up in queue
4. Repeat until queue empty
5. Active flag cleared

### Recursion Prevention

The `schActive` flag prevents nested task execution. If DecBusy is called while tasks are running, no additional tasks execute until the current batch completes.

### Interrupt Handling

- IncBusy/DecBusy disable interrupts during flag manipulation
- Tasks start with interrupts disabled
- Tasks may enable interrupts with CLI if needed
- Interrupts are disabled between task executions

## Cross-References

### Calls Made (External)

| Target | Purpose |
|--------|---------|
| oEndCall0 | Return without stack cleanup |
| oEndCall4 | Return with 4-byte stack cleanup |

### Tools That Use Scheduler

- Event Manager ($06) - Defers update tasks
- Window Manager ($0E) - Defers window updates
- Menu Manager ($0F) - Defers menu calculations
- All applications using deferred execution

### Related Tools

- Misc Tools ($03) - Heartbeat tasks (periodic, not deferred)

---
*Documentation Version: 2.0*
