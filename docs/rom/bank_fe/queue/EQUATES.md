# Queue Management Equates

| Property | Value |
|----------|-------|
| Component | Queue Management Equates |
| Location | Bank $FE |
| Address Range | $FED600 - $FEFDBB |
| Size | 10,172 bytes |
| Source Files | `GSToolbox/MISC.TOOLS/Queue.asm` |


Source: `GSToolbox/MISC.TOOLS/Queue.asm`
ROM Location: Bank $FE ($FED600-$FEFDBB)

## Entry Points

| Equate | Address | Description |
|--------|---------|-------------|
| AddToQueue | $FED600 | Add record to linked list |
| DeleteFromQueue | $FED700 | Remove record from linked list |
| FindMatch | $FED800 | Internal: search for record |

## Queue Record Header Offsets

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| HeaderLink | $00 | 4 | Pointer to next record (long) |
| HeaderSignature | $04 | 2 | Must be $A55A |
| HeaderUserData | $06 | ... | User data starts here |
| HeaderSize | $06 | - | Minimum header size (6 bytes) |

## Signature Constant

| Equate | Value | Description |
|--------|-------|-------------|
| QueueSignature | $A55A | Required record signature |

## Error Codes

| Equate | Value | Description |
|--------|-------|-------------|
| qBadSignature | $0303 | Signature word is not $A55A |
| qAlreadyInQueue | $0304 | Record already in the queue |
| qRecordNotFound | $0306 | Record not found in queue |

## Stack Frame - AddToQueue

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| aqRoutinePtr | $04 | 4 | Pointer to record to add |
| aqPtrToFirstPtr | $08 | 4 | Pointer to queue head pointer |

## Stack Frame - DeleteFromQueue

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| dqRoutinePtr | $04 | 4 | Pointer to record to remove |
| dqPtrToFirstPtr | $08 | 4 | Pointer to queue head pointer |

## Stack Frame - FindMatch (Internal)

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| fmResult | $04 | 4 | Space for result pointer |
| fmRoutinePtr | $08 | 4 | Pointer to record to find |
| fmPtrToFirstPtr | $0C | 4 | Pointer to queue head pointer |

## Return Values

| Equate | Value | Description |
|--------|-------|-------------|
| qSuccess | $0000 | Operation successful |
| qErrorFlag | C=1 | Carry set indicates error |

## Common Queue Users

| Equate | Queue Type | Description |
|--------|------------|-------------|
| HeartQueue | $E11400 | Heartbeat task queue (Misc Tools) |
| VBLQueue | $E11404 | VBL interrupt queue (Scheduler) |
| SRQQueue | $E11408 | ADB SRQ handler queue |

## Usage Notes

- All records must have $A55A at offset +4 before adding
- AddToQueue checks for duplicates and returns error if found
- Interrupts are disabled during link manipulation (SEI/CLI)
- Both routines exit via oErrOut8 (strip 8 bytes from stack)