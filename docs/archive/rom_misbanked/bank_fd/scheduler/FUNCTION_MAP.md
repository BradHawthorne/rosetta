# Scheduler Function Map (Tool #07)

| Property | Value |
|----------|-------|
| Component | Scheduler Function Map (Tool #07) |
| Tool Number | $07 |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/Scheduler/scheduler.asm` |


Source: `GSToolbox/Scheduler/scheduler.asm`
Tool Number: $07
Version: 3.0

## Scheduler Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0107 | SchBootInit | Boot-time initialization |
| 2 | $0207 | SchStartUp | Application startup (no-op) |
| 3 | $0307 | SchShutDown | Application shutdown (no-op) |
| 4 | $0407 | SchVersion | Get version ($0300) |
| 5 | $0507 | SchReset | System reset handler |
| 6 | $0607 | SchStatus | Returns $FFFF (always active) |
| 7 | $0707 | (spare) | Not implemented |
| 8 | $0807 | (spare) | Not implemented |

### Task Management ($09-$0A)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0907 | SchAddTask | Add task to queue |
| 10 | $0A07 | SchFlush | Clear all pending tasks |

## Bank E1 Entry Points

| Address | Name | Description |
|---------|------|-------------|
| $E10064 | IncBusyFlg | Increment busy flag |
| $E10068 | DecBusyFlg | Decrement busy flag |

## Call Conventions

### SchAddTask

```
Input:
  Push result space (2 bytes)
  Push TaskAddr (long) - Task routine address

Output:
  Pop Result (word):
    TRUE ($FFFF) = Task added
    FALSE ($0000) = Queue full
```

### SchFlush

```
Input:
  (none)

Output:
  All pending tasks cleared
  offset set to $FF
```

### IncBusyFlg

```
Input:
  (none - called via JSL)

Output:
  Busy flag incremented
  All registers preserved
```

### DecBusyFlg

```
Input:
  (none - called via JSL)

Output:
  Busy flag decremented
  If flag reaches 0:
    - All pending tasks executed
    - Task queue cleared
  All registers preserved
```

## Task Routine Interface

```
Task Routine:
  Entry:
    - Native mode (16-bit)
    - Interrupts disabled
    - Data bank = $E0

  Exit:
    - Must RTL
    - May modify registers

Example:
  MyTask:
    PHP
    REP #$30        ; 16-bit mode
    ; ... do work ...
    PLP
    RTL
```

## Internal Functions

| Label | Description |
|-------|-------------|
| do_tasks | Execute pending tasks |
| shift_queue | Shift tasks after execution |
| check_active | Check if already running |

## Notes

1. **Maximum 4 tasks** in queue.

2. **FIFO execution** - First in, first out.

3. **schActive flag** prevents recursion.

4. **Busy flag** never goes negative.

5. **Tasks execute atomically** - all or none.

6. **StartUp/ShutDown** are no-ops.

7. **Status always returns active** ($FFFF).

## References

- GSToolbox/Scheduler/scheduler.asm
- Apple IIGS Toolbox Reference Volume 1