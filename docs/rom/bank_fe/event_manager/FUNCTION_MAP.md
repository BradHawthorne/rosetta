# Event Manager Function Map (Tool #06)

| Property | Value |
|----------|-------|
| Component | Event Manager Function Map (Tool #06) |
| Tool Number | $06 |
| Address Range | $FEBA00 - $FEC9FF |
| Size | 4,096 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/EVENTS/em.asm` |


Source: `GSToolbox/EVENTS/em.asm`
Tool Number: $06
Version: 3.0

## Event Manager Call Table (EMCallTable)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0106 | EMBootInit | Boot-time initialization |
| 2 | $0206 | EMStartUp | Application startup |
| 3 | $0306 | EMShutDown | Application shutdown |
| 4 | $0406 | EMVersion | Get version number ($0300) |
| 5 | $0506 | EMReset | Reset (fails if active) |
| 6 | $0606 | EMActive | Get active status |
| 7 | $0706 | (spare) | Not implemented |
| 8 | $0806 | (spare) | Not implemented |
| 9 | $0906 | DoWindows | Register Window Manager |
| 10 | $0A06 | GetNextEvent | Get and remove next event |
| 11 | $0B06 | EventAvail | Peek at next event |
| 12 | $0C06 | GetMouse | Get mouse position |
| 13 | $0D06 | Button | Get button state |
| 14 | $0E06 | StillDown | Check button still down |
| 15 | $0F06 | WaitMouseUp | Wait for button release |
| 16 | $1006 | TickCount | Get system tick count |
| 17 | $1106 | GetDblTime | Get double-click time |
| 18 | $1206 | GetCaretTime | Get cursor blink rate |
| 19 | $1306 | SetSwitch | Post switch event |
| 20 | $1406 | PostEvent | Post event to queue |
| 21 | $1506 | FlushEvents | Remove events from queue |
| 22 | $1606 | GetOSEvent | Low-level get event |
| 23 | $1706 | OSEventAvail | Low-level peek event |
| 24 | $1806 | SetEventMask | Set system event mask |
| 25 | $1906 | FakeMouse | Simulate mouse input |
| 26 | $1A06 | SetAutoKeyLimit | Set auto-key limit |
| 27 | $1B06 | GetKeyTranslation | Get key translation table |
| 28 | $1C06 | SetKeyTranslation | Set key translation table |

## Internal Functions

### Initialization

| Label | Description |
|-------|-------------|
| EMBootInit | Empty boot init (jmp to EndCall0) |
| EMStartUp | Full initialization sequence |
| EMShutDown | Cleanup and resource release |
| EMVersion | Return $0300 |
| EMReset | Return error if active |
| EMActive | Return active status |

### Event Retrieval

| Label | Description |
|-------|-------------|
| GetNextEvent | Main event retrieval with activate/update check |
| GNECommon | Common code for GetNextEvent/EventAvail |
| EventAvail | Peek without remove |
| GetOSEvent | Direct queue access |
| GOSECommon | Common code for GetOSEvent/OSEventAvail |
| OSEventAvail | Direct queue peek |

### Event Retrieval Helpers

| Label | Description |
|-------|-------------|
| GetNullEvent | Return null event |
| CheckActivate | Check for pending activate events |
| CheckSwitch | Check for pending switch events |
| CheckQueue | Check event queue |
| CheckUpdate | Check for update events via Window Manager |
| GetEvent | Internal event retrieval |

### Queue Management

| Label | Description |
|-------|-------------|
| EnQueue | Add event to queue tail |
| DeQueue | Remove event from queue |
| LockQ | Lock queue handle |
| UnLockQ | Unlock queue handle |

### Input State

| Label | Description |
|-------|-------------|
| GetMouse | Get mouse position in local coords |
| Button | Get button state |
| StillDown | Check if button still down since click |
| WaitMouseUp | Wait for button release |
| GetGlobalLoc | Get mouse location in global coords |

### Timing

| Label | Description |
|-------|-------------|
| TickCount | Get tick count with journaling |
| GetDblTime | Read double-click time from battery RAM |
| GetCaretTime | Read flash rate from battery RAM |

### Event Posting

| Label | Description |
|-------|-------------|
| PostEvent | Post event to queue |
| SetSwitch | Set switch pending flag |
| SetEventMask | Set system event mask |
| FakeMouse | Simulate mouse movement/button |

### Interrupt Handlers

| Label | Description |
|-------|-------------|
| KeyBoard | Keyboard interrupt handler (vector $0F) |
| Mouse | Mouse interrupt handler (vector $0D) |
| Mouse2 | Mouse processing after ReadMouse2 |
| Mouse3 | Mouse processing entry for FakeMouse |
| DeskAcc | Desk accessory interrupt (vector $12) |
| FlushBuf | Flush buffer interrupt (vector $13) |
| MouseTask | Heartbeat task for external mouse |

### Key Translation

| Label | Description |
|-------|-------------|
| DoKTrans | Translate keycode via ktrans table |
| DoLoadKTrans | Load key translation table at startup |
| GetKeyTranslation | Get current ktrans handle |
| SetKeyTranslation | Set ktrans handle |
| DoOptionKey | Handle option key translation |
| DoNormalKey | Handle normal key translation |
| DoDeadKey1 | Handle first dead key press |
| DoDeadKey2 | Handle second key after dead key |

### Utility Functions

| Label | Description |
|-------|-------------|
| FillRecord | Fill when/where/modifiers in event |
| SetModBits | Build modifiers word from latch |
| DoJournal | Call journaling code if active |
| DoWindows | Register Window Manager zero page |

### Mouse Position Persistence

| Label | Description |
|-------|-------------|
| UseCoolMousePos | Read mouse position from MessageCenter |
| CreateMouseMessage | Save mouse position to MessageCenter |

## Call Conventions

### EMStartUp

```
Input:
  Push QSize (word) - Queue size (0 = default 20)
  Push XMax (word) - Maximum X position
  Push YMax (word) - Maximum Y position
  Push XMin (word) - Minimum X position
  Push YMin (word) - Minimum Y position
  Push ProgID (word) - Program user ID
  Push ZPToUse (word) - Direct page address
```

### GetNextEvent / EventAvail

```
Input:
  Push result space (2 bytes)
  Push EventMask (word)
  Push EventRecordPtr (long)

Output:
  Pop Result (word) - TRUE if event, FALSE if null
```

### GetOSEvent / OSEventAvail

```
Input:
  Push result space (2 bytes)
  Push EventMask (word)
  Push EventRecordPtr (long)

Output:
  Pop Result (word) - TRUE if event found
```

### PostEvent

```
Input:
  Push result space (2 bytes)
  Push EventCode (word)
  Push EventMessage (long)

Output:
  Pop Result (word) - 0 if success, 1 if error
```

### FlushEvents

```
Input:
  Push result space (2 bytes)
  Push EventMask (word) - Events to flush
  Push StopMask (word) - Stop when this event found

Output:
  Pop Result (word) - Event code of stopping event
```

### GetMouse

```
Input:
  Push WherePtr (long) - Pointer to Point

Output:
  Point filled with mouse position in local coords
```

### Button

```
Input:
  Push result space (2 bytes)
  Push ButtonNum (word) - 0 or 1

Output:
  Pop Result (word) - TRUE if down, FALSE if up
```

### StillDown / WaitMouseUp

```
Input:
  Push result space (2 bytes)
  Push ButtonNum (word) - 0 or 1

Output:
  Pop Result (word) - TRUE/FALSE
```

### TickCount

```
Input:
  Push result space (4 bytes)

Output:
  Pop TickCount (long) - Ticks since boot
```

### GetDblTime / GetCaretTime

```
Input:
  Push result space (4 bytes)

Output:
  Pop Time (long) - Time in ticks
```

### FakeMouse

```
Input:
  Push Flags (word) - Which values changed
  Push Modifiers (word)
  Push XPos (word)
  Push YPos (word)
  Push ButtonStatus (word)
```

### SetAutoKeyLimit

```
Input:
  Push NewLimit (word)
```

### DoWindows

```
Input:
  Push result space (2 bytes)

Output:
  Pop EMZeroPage (word) - Event Manager's zero page
```

## Interrupt Vector Assignments

| Vector | Handler | Description |
|--------|---------|-------------|
| $0C | IRQ_Heart | VBlank interrupt |
| $0D | Mouse | Mouse interrupt |
| $0F | KeyBoard | Keyboard interrupt |
| $12 | DeskAcc | Desk accessory |
| $13 | FlushBuf | Flush buffer |

## Data Tables

### BStatMask

Button status masks for checking button state:
- Button 0: %10000000
- Button 1: %00010000

### MaskTable

Event code to event mask bit conversion (16 entries).

### ModBitTable

Modifier key latch bit to modifiers word conversion.

### ClickTable

Double-click time values (5 entries: 50, 40, 30, 20, 10 ticks).

### FlashTable

Cursor flash rate values (5 entries: 0, 60, 30, 15, 10 ticks).

## Notes

1. **Event Queue Element** - First element ($EEEE marker) is never used for actual events.

2. **AutoKey Limiting** - Auto-key events only posted if queue has fewer elements than AutoKeyLimit.

3. **Dead Keys** - Key translation supports international keyboards with dead key sequences.

4. **Journaling** - When JournalFlag active, TickCount/GetMouse/Button/Events can be recorded/played back.

5. **Window Manager Integration** - DoWindows call registers WM zero page for activate/update event handling.

6. **Mouse Position** - Saved to MessageCenter message #6 for persistence across restarts.

## References

- GSToolbox/EVENTS/em.asm
- Apple IIGS Toolbox Reference Volume 1