# Queue Management Routines

| Property | Value |
|----------|-------|
| Component | Queue Management Routines |
| Location | Bank $FE |
| Address Range | $FED600 - $FEFDBB |
| Size | 10,172 bytes |
| Source Files | `GSToolbox/MISC.TOOLS/Queue.asm` |


Source: `GSToolbox/MISC.TOOLS/Queue.asm`
ROM Location: Bank $FE ($FED600-$FEFDBB)
Size: ~10KB

## Overview

The Queue Management routines provide generic linked-list queue operations for the Apple IIGS toolbox. These routines are used by various subsystems that need to maintain ordered lists of handler records, including:

- Heartbeat task queues (via Misc Tools)
- Interrupt handler chains
- Event notification queues
- Any application-defined queues

## Entry Points

| Address | Name | Description |
|---------|------|-------------|
| $FED600 | AddToQueue | Add a record to a linked list queue |
| ~$FED700 | DeleteFromQueue | Remove a record from a linked list queue |

## Queue Record Structure

All records managed by these routines must begin with a standard queue header:

```
Offset  Size  Name              Description
------  ----  ----------------  ----------------------------------
$00     4     HeaderLink        Pointer to next record (long)
$04     2     HeaderSignature   Must be $A55A (QueueSignature)
$06     ...   UserData          Application-specific data follows
```

## AddToQueue

Adds a record to the end of a linked list.

### Stack Frame

```
Input:
  Push RoutinePtr (long) - Pointer to record to add
  Push PtrToFirstPtr (long) - Pointer to queue head pointer

Output:
  X = Error code (0 = success)
  Carry set if error
```

### Operation

1. Validates the signature word at offset +4 of the record
2. Checks if record is already in the queue (returns error if so)
3. Walks the linked list to find the end
4. Links the new record at the end
5. Zeros the link field of the new record

### Errors

| Code | Name | Description |
|------|------|-------------|
| $0303 | BadSignature | Signature word is not $A55A |
| $0304 | AlreadyInQueue | Record is already in the queue |

## DeleteFromQueue

Removes a record from a linked list.

### Stack Frame

```
Input:
  Push RoutinePtr (long) - Pointer to record to remove
  Push PtrToFirstPtr (long) - Pointer to queue head pointer

Output:
  X = Error code (0 = success)
  Carry set if error
```

### Operation

1. Validates the signature word at offset +4 of the record
2. Searches the queue for the specified record
3. When found, updates the prior record's link to skip the removed record
4. Interrupts are disabled during the link manipulation

### Errors

| Code | Name | Description |
|------|------|-------------|
| $0303 | BadSignature | Signature word is not $A55A |
| $0306 | RecordNotFound | Record not found in queue |

## FindMatch (Internal)

Internal subroutine used by both AddToQueue and DeleteFromQueue.

### Stack Frame

```
Input:
  Space for result (long)
  Push RoutinePtr (long) - Pointer to record to find
  Push PtrToFirstPtr (long) - Pointer to queue head pointer

Output:
  Result = Pointer to record that points to match (or last record)
  Carry clear = match found
  Carry set = no match
```

## Interrupt Safety

Both AddToQueue and DeleteFromQueue disable interrupts (SEI) during the critical section when link pointers are being manipulated. This ensures queue integrity when handlers may be called from interrupt context.

## Usage Example

```asm
; Define a heartbeat task record
MyTask      DC.L    0               ; Link (filled by system)
            DC.W    $A55A           ; Signature (required)
            DC.W    $0001           ; Period (heartbeat ticks)
            DC.L    MyHandler       ; Handler address

; Add to heartbeat queue
            PushLong #MyTask        ; Record to add
            PushLong #HeartQueue    ; Queue head pointer
            _AddToQueue
            bcs     Error

; Remove from queue
            PushLong #MyTask
            PushLong #HeartQueue
            _DeleteFromQueue
```

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Misc Tools | Uses queues for heartbeat/interrupt handlers |
| Scheduler | Uses queues for VBL task management |
| Event Manager | Uses queues for event notification |
| Any Tool | May use for application-defined queues |

## Notes

1. **Signature validation** prevents corrupted or uninitialized records from being added.

2. **Duplicate detection** in AddToQueue prevents the same record from being added twice.

3. **SEI/CLI bracketing** ensures atomic pointer updates.

4. **Exit via oErrOut8** - Both routines exit through the Common Routines strip-8 error handler.

## References

- GSToolbox/MISC.TOOLS/Queue.asm (complete source)
- Apple IIGS Toolbox Reference, Volume 1 (Misc Tools chapter)