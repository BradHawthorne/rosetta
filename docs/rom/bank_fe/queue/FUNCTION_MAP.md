# Queue Management Function Map

| Property | Value |
|----------|-------|
| Component | Queue Management Function Map |
| Location | Bank $FE |
| Address Range | $FED600 - $FEFDBB |
| Size | 10,172 bytes |
| Source Files | `GSToolbox/MISC.TOOLS/Queue.asm` |


Source: `GSToolbox/MISC.TOOLS/Queue.asm`
ROM Location: Bank $FE ($FED600-$FEFDBB)

## Queue Routines

| Address | Name | Description |
|---------|------|-------------|
| $FED600 | AddToQueue | Add record to linked list |
| ~$FED700 | DeleteFromQueue | Remove record from linked list |
| ~$FED800 | FindMatch | Internal search routine |

## AddToQueue

```
Input:
  Push RoutinePtr (long) - Record to add
  Push PtrToFirstPtr (long) - Queue head pointer

Output:
  X = Error code
  Carry set if error

Errors:
  $0303 = BadSignature
  $0304 = AlreadyInQueue
```

## DeleteFromQueue

```
Input:
  Push RoutinePtr (long) - Record to remove
  Push PtrToFirstPtr (long) - Queue head pointer

Output:
  X = Error code
  Carry set if error

Errors:
  $0303 = BadSignature
  $0306 = RecordNotFound
```

## Queue Record Header

```
Offset  Size  Name
------  ----  ----------------
$00     4     HeaderLink (pointer to next)
$04     2     HeaderSignature (must be $A55A)
$06     ...   User data follows
```

## Constants

| Name | Value | Description |
|------|-------|-------------|
| QueueSignature | $A55A | Required header signature |
| BadSignature | $0303 | Invalid signature error |
| AlreadyInQueue | $0304 | Duplicate add error |
| RecordNotFound | $0306 | Not found error |

## Notes

1. **Thread safety** - Interrupts disabled during link manipulation.

2. **Exit path** - All routines exit via oErrOut8 (strip 8 bytes).

3. **Duplicate check** - AddToQueue scans queue to prevent duplicates.

## References

- GSToolbox/MISC.TOOLS/Queue.asm
- Apple IIGS Toolbox Reference Volume 1