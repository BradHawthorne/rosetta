# Misc Tools Documentation (Tool #03)

| Property | Value |
|----------|-------|
| Component | Misc Tools Documentation (Tool #03) |
| Tool Number | $03 |
| Location | Bank $FE |
| Address Range | $FE9200 - $FEA1FF |
| Size | 4,096 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/MISC.TOOLS/` |


> **Note:** This file contains ROM-level details. For the complete unified documentation, see [docs/api/toolbox/MISC_TOOLS.md](../../../api/toolbox/MISC_TOOLS.md).

Source: `GSToolbox/MISC.TOOLS/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0
Tool Number: $03

## Overview

Misc Tools provides essential system utilities for Apple IIGS applications, including interrupt handling, queue management, ID tag allocation, and firmware task execution. This tool set serves as a foundation for other tools and applications requiring low-level system services.

### Key Features

1. **Interrupt management** - Enable/disable interrupt sources
2. **Queue operations** - Linked list queue management
3. **ID tag allocation** - Unique identifier management
4. **Heartbeat tasks** - Periodic task execution
5. **VBL handling** - Vertical blank interrupt control

## Queue Management

### Queue Structure

```
Queue Header Record:
  HeaderLink      (4) - Pointer to next record
  HeaderReserved  (2) - Reserved
  HeaderSignature (2) - Signature ($A55A)
  HeaderRoutine   (4) - Routine address

All queue records must have valid $A55A signature.
```

### Queue Algorithm

```
AddToQueue Algorithm:
  1. Verify signature word ($A55A)
  2. Search for existing entry (prevent duplicates)
  3. Disable interrupts
  4. Link new record at end
  5. Zero link field of new record
  6. Re-enable interrupts

DeleteFromQueue Algorithm:
  1. Verify signature word
  2. Search for matching record
  3. Disable interrupts
  4. Update prior record's link
  5. Re-enable interrupts
```

## Heartbeat Tasks

Heartbeat tasks are called periodically by the system, typically once per VBL (60 times per second).

```
Heartbeat Task Record:
  hbLink      (4) - Next task
  hbReserved  (2) - Reserved
  hbSignature (2) - $A55A
  hbRoutine   (4) - Task address
  hbCount     (2) - Current countdown
  hbReload    (2) - Reset value

Task is called when hbCount reaches 0.
hbCount is reloaded from hbReload.
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| MTBootInit | $0103 | Boot-time initialization |
| MTStartUp | $0203 | Application startup |
| MTShutDown | $0303 | Application shutdown |
| MTVersion | $0403 | Get version number |
| MTStatus | $0503 | Check if active |
| MTReset | $0603 | System reset handler |

### Interrupt Management

| Call | Number | Description |
|------|--------|-------------|
| IntSource | $0703 | Enable/disable interrupt source |

### Queue Operations

| Call | Number | Description |
|------|--------|-------------|
| AddToQueue | $0803 | Add record to queue |
| DeleteFromQueue | $0903 | Remove record from queue |

### Heartbeat Tasks

| Call | Number | Description |
|------|--------|-------------|
| SetHeartBeat | $0A03 | Install heartbeat task |
| ClrHeartBeat | $0B03 | Remove heartbeat task |

### System Addresses

| Call | Number | Description |
|------|--------|-------------|
| GetAddr | $0C03 | Get system address by selector |

### ID Tag Management

| Call | Number | Description |
|------|--------|-------------|
| GetIDTag | $0D03 | Allocate unique ID tag |
| ReleaseIDTag | $0E03 | Release allocated ID tag |

### Firmware Interface

| Call | Number | Description |
|------|--------|-------------|
| FWEntry | $0F03 | Entry point for firmware calls |

## Interrupt Sources

```
Interrupt Reference Numbers:
  $0001 = Scan line interrupt
  $0002 = Sound interrupt
  $0003 = VBL interrupt (most common)
  $0004 = Mouse interrupt
  $0005 = Quarter-second interrupt
```

## Usage Patterns

### Installing a Heartbeat Task

```
HeartbeatTask:
  dc.l  0           ; hbLink
  dc.w  0           ; hbReserved
  dc.w  $A55A       ; hbSignature
  dc.l  MyRoutine   ; hbRoutine
  dc.w  60          ; hbCount (1 second)
  dc.w  60          ; hbReload

; Install:
  pea   HeartbeatTask|-16
  pea   HeartbeatTask
  _SetHeartBeat
```

### Using Queue Operations

```
; Add to queue
  pea   MyRecord|-16
  pea   MyRecord
  pea   QueueHead|-16
  pea   QueueHead
  _AddToQueue

; Remove from queue
  pea   MyRecord|-16
  pea   MyRecord
  pea   QueueHead|-16
  pea   QueueHead
  _DeleteFromQueue
```

## Source Files

| File | Description |
|------|-------------|
| misc.tools.asm | Main implementation |
| mt.equates.asm | Error codes and structures |
| Queue.asm | Queue operations |
| InterruptState.asm | Interrupt management |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Tool Locator | Tool dispatch |
| Event Manager | Interrupt coordination |
| Scheduler | Task scheduling |
| All Tools | Queue/interrupt services |

## References

- GSToolbox/MISC.TOOLS/
- Apple IIGS Toolbox Reference Volume 1