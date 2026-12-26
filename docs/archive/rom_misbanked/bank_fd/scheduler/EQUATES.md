# Scheduler Equates (Tool #07)

| Property | Value |
|----------|-------|
| Component | Scheduler Equates (Tool #07) |
| Tool Number | $07 |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/Scheduler/scheduler.asm` |


Source: `GSToolbox/Scheduler/scheduler.asm`
Version: 3.0
Tool Number: $07

## Constants

| Name | Value | Description |
|------|-------|-------------|
| SchToolNum | $07 | Scheduler Tool number |
| SchVersion | $0300 | Version 3.0 |

## Bank E0 Variables

| Address | Name | Size | Description |
|---------|------|------|-------------|
| $E01DDE | schActive | 1 | Non-zero if tasks running |
| $E01DDF | taskque | 16 | Task queue (4 x 4-byte ptrs) |
| $E01DDF | firstTask | 4 | First task in queue |
| $E01DE3 | secondTask | 4 | Second task in queue |
| $E01DE7 | thirdTask | 4 | Third task in queue |
| $E01DEB | fourthTask | 4 | Fourth task in queue |
| $E01DEF | offset | 1 | Number of tasks - 1 ($FF=empty) |

## Bank E1 Vectors

| Address | Name | Description |
|---------|------|-------------|
| $E10064 | IncBusyFlg | Increment busy flag |
| $E10068 | DecBusyFlg | Decrement busy flag |

## Busy Flag

```
Busy Flag Behavior:
  - When > 0: System is busy, tasks deferred
  - When = 0: Idle, deferred tasks execute
  - Never goes negative (clamped at 0)
```

## Task Queue

```
Task Queue Structure:
  - Maximum 4 tasks
  - FIFO ordering
  - 4-byte addresses (long)
  - offset = $FF means empty

Adding Task:
  - If offset < 3: increment offset, store task
  - If offset >= 3: queue full, return FALSE

Executing Tasks:
  - Start at firstTask
  - Call each task in order
  - Shift remaining tasks up
  - Clear queue after completion
```

## Task Requirements

```
Task Routine:
  - Receives control in native mode
  - Interrupts disabled on entry
  - Data bank = $E0
  - Must return via RTL
  - Should be quick
```

## SchAddTask Return Values

| Value | Meaning |
|-------|---------|
| TRUE ($FFFF) | Task added successfully |
| FALSE ($0000) | Queue full, task not added |

## References

- GSToolbox/Scheduler/scheduler.asm
- Apple IIGS Toolbox Reference Volume 1