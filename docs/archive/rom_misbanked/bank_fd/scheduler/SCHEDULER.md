# Scheduler Documentation (Tool #07)

| Property | Value |
|----------|-------|
| Component | Scheduler Documentation (Tool #07) |
| Tool Number | $07 |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/Scheduler/` |


Source: `GSToolbox/Scheduler/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0
Tool Number: $07

## Overview

The Scheduler provides deferred task execution for the Apple IIGS. Written by John Worthington (May 1986), it manages a queue of tasks that execute when the system busy flag reaches zero, enabling background processing without interrupting user interactions.

### Key Features

1. **Deferred execution** - Run tasks when system idle
2. **Busy flag** - Track system busy state
3. **Task queue** - Up to 4 pending tasks
4. **Interrupt-safe** - Proper interrupt handling
5. **Recursive protection** - Prevents re-entry

## Busy Flag Mechanism

### IncBusy

```
IncBusy ($E10064):
  Increments the system busy flag.
  Called before operations that shouldn't be interrupted.

Assembly:
  PHP           ; Save processor status
  SEI           ; Disable interrupts
  PHA           ; Save accumulator
  LDA >BusyFlag ; Load busy flag
  INC A         ; Increment
  STA >BusyFlag ; Store back
  PLA           ; Restore accumulator
  PLP           ; Restore status
  RTL           ; Return
```

### DecBusy

```
DecBusy ($E10068):
  Decrements the system busy flag.
  When flag reaches 0, executes pending tasks.

Flow:
  1. Decrement busy flag
  2. If flag > 0, return immediately
  3. If flag < 0, set to 0
  4. Check schActive (prevent recursion)
  5. If tasks pending and not active:
     a. Set schActive
     b. Execute each task in queue
     c. Clear task queue
     d. Clear schActive
  6. Return
```

## Task Queue

### Queue Structure

```
Task Queue ($E01DDF):
  ┌────────────────────────────────────────┐
  │ firstTask  (4 bytes) - Task 0 address  │
  │ secondTask (4 bytes) - Task 1 address  │
  │ thirdTask  (4 bytes) - Task 2 address  │
  │ fourthTask (4 bytes) - Task 3 address  │
  └────────────────────────────────────────┘

offset ($E01DEF):
  $FF = Queue empty
  $00 = 1 task pending
  $01 = 2 tasks pending
  $02 = 3 tasks pending
  $03 = 4 tasks pending (full)
```

### Task Execution

```
Task Processing:
  1. Save all registers
  2. Set schActive flag (prevent recursion)
  3. Call first task
  4. Shift remaining tasks up
  5. Decrement offset
  6. Repeat until offset < 0
  7. Clear schActive
  8. Restore registers
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| SchBootInit | $0107 | Initialize at boot |
| SchStartUp | $0207 | Application startup (no-op) |
| SchShutDown | $0307 | Application shutdown (no-op) |
| SchVersion | $0407 | Get version ($0300) |
| SchReset | $0507 | System reset handler |
| SchStatus | $0607 | Returns $FFFF (always active) |

### Task Management

| Call | Number | Description |
|------|--------|-------------|
| SchAddTask | $0907 | Add task to queue |
| SchFlush | $0A07 | Clear all tasks |

## Usage Pattern

### Application Code

```
Critical Operation:
  JSL IncBusy       ; Mark system busy
  ; ... do critical work ...
  JSL DecBusy       ; Allow deferred tasks
```

### Deferred Task

```
Registering Task:
  PushLong #MyDeferredTask
  _SchAddTask
  PLA               ; Get result (TRUE/FALSE)
  BEQ queue_full

MyDeferredTask:
  PHP
  REP #$30
  ; ... do deferred work ...
  PLP
  RTL
```

## Thread Safety

### Interrupt Protection

```
Protection Mechanisms:
  - IncBusy/DecBusy disable interrupts
  - schActive prevents recursive execution
  - Queue manipulation is atomic
```

### Re-entry Protection

```
If DecBusy called while tasks running:
  schActive is set
  Function exits immediately
  No recursion occurs
```

## Common Uses

| Use Case | Description |
|----------|-------------|
| Screen updates | After menu operations |
| Memory cleanup | After allocations |
| File sync | Disk operations |
| Network | Packet processing |
| Sound | Buffer refills |

## Source Files

| File | Description |
|------|-------------|
| scheduler.asm | Complete Scheduler source |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Misc Tools | Interrupt handling |
| Event Manager | Event processing |
| Desk Manager | DA scheduling |
| Window Manager | Update deferral |
| Memory Manager | Purge deferral |

## References

- GSToolbox/Scheduler/scheduler.asm
- Apple IIGS Toolbox Reference Volume 1