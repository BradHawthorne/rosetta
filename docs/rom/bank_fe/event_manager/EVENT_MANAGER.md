# Event Manager Documentation (Tool #06)

| Property | Value |
|----------|-------|
| Component | Event Manager Documentation (Tool #06) |
| Location | Bank $FE |
| Address Range | $FEBA00 - $FEC9FF |
| Size | 4,096 bytes |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/EVENTS/` |


> **Note:** This file contains ROM-level details. For the complete unified documentation, see [docs/api/toolbox/EVENT_MANAGER.md](../../../api/toolbox/EVENT_MANAGER.md).

Source: `GSToolbox/EVENTS/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0

## Overview

The Event Manager handles all user input and system events for Apple IIGS applications. Written primarily by Cheryl Ewy with contributions from multiple engineers, it provides the foundation for event-driven programming on the IIGS.

### Key Features

1. **Event queue** - Buffered event storage and retrieval
2. **Mouse tracking** - Position and button state monitoring
3. **Keyboard handling** - Key translation and buffering
4. **Interrupt-driven** - VBlank and keyboard interrupt handlers
5. **Journaling** - Event recording and playback support
6. **International keyboards** - Dead key support for accented characters

## Event Architecture

### Event Record

```
Event Record Structure (16 bytes):
┌─────────────────────────────────────────────────────────────────────┐
│ Offset │ Name      │ Size │ Description                            │
├────────┼───────────┼──────┼────────────────────────────────────────┤
│ $00    │ what      │ 2    │ Event code (type)                      │
│ $02    │ message   │ 4    │ Event-specific data                    │
│ $06    │ when      │ 4    │ Tick count when event occurred         │
│ $0A    │ where     │ 4    │ Mouse location (Y, X)                  │
│ $0E    │ modifiers │ 2    │ Modifier key and button state          │
└─────────────────────────────────────────────────────────────────────┘
```

### Event Types

| Code | Name | Message Contents |
|------|------|------------------|
| $00 | NullEvent | (none) |
| $01 | MouseDown | Button number |
| $02 | MouseUp | Button number |
| $03 | KeyDown | Keycode + modifiers |
| $05 | AutoKey | Keycode + modifiers (repeat) |
| $06 | Update | Window pointer |
| $08 | Activate | Window pointer + flags |
| $09 | Switch | (none) |
| $0A | DeskAccessory | (none) |

### Modifier Flags

```
Modifiers Word Bit Layout:
  Bit 0  = Command (Apple) key
  Bit 1  = Shift key
  Bit 2  = Caps Lock
  Bit 3  = Option key
  Bit 4  = Control key
  Bit 5  = Keypad key
  Bit 6  = Button 1 up
  Bit 7  = Button 0 up
  Bit 11 = Repeat bit (AutoKey)
  Bit 13 = Mouse moved since interrupt
```

## Event Queue

### Queue Structure

```
Queue Management:
  QHandle   - Handle to queue memory
  QPtr      - Dereferenced queue pointer
  QSize     - Maximum events in queue (default 20)
  QHead     - Link to first element
  QTail     - Link to last element

Queue Element: 18 bytes
  Word: Link to next element
  Event record: 16 bytes
```

### Queue Operations

| Operation | Description |
|-----------|-------------|
| EnQueue | Add event to queue tail |
| DeQueue | Remove event from queue |
| LockQ | Lock queue handle |
| UnLockQ | Unlock queue handle |

### Event Retrieval Flow

```
GetNextEvent Algorithm:
  1. Check for activate events (FlgActive, FlgDeActive)
  2. Check for switch events (GotSwitchCall)
  3. Check event queue (GetOSEvent)
  4. Check for update events (via Window Manager)
  5. Return null event if nothing found
  6. Call SystemEvent for desk accessory handling

EventAvail:
  Same as GetNextEvent but doesn't remove event

GetOSEvent:
  Direct queue access without activate/update checking
```

## Interrupt Handlers

### Keyboard Handler (Vector $0F)

```
Keyboard Interrupt Flow:
1. Read key from KeyLatch ($C000)
2. Clear keyboard strobe ($C010)
3. Read modifier keys from ModLatch ($C025)
4. Apply key translation (ktrans) if enabled
5. Post KeyDown or AutoKey event

Key Translation:
  - ktransRef holds handle to translation table
  - kTransFlag holds dead key state
  - Supports international keyboard layouts
  - Dead key combinations for accented characters
```

### Mouse Handler (Vector $0D)

```
Mouse Interrupt Flow:
1. Call _ServeMouse
2. Read mouse position via _ReadMouse2
3. Store position in EMXPos, EMYPos, EMBStat
4. Update cursor position via CUpdate
5. Post MouseDown/MouseUp events on button change
```

### VBlank Handler (Vector $0C)

```
VBlank Interrupt:
  Routes to IRQ_Heart
  Increments TickCnt every 1/60th second
  Drives heartbeat task queue
  Updates cursor blink
```

## Startup Sequence

```
EMStartUp Flow:
1. Clear zero page
2. Allocate event queue (QSize * 18 bytes)
3. Initialize queue elements as free ($FFFF)
4. Save original interrupt vectors
5. Install EM interrupt handlers:
   - Mouse ($0D) → Mouse
   - Keyboard ($0F) → KeyBoard
   - DeskAccessory ($12) → DeskAcc
   - FlushBuffer ($13) → FlushBuf
   - VBL ($0C) → IRQ_Heart
6. Enable keyboard buffering if not already on
7. Enable VBL and keyboard interrupts
8. Initialize mouse (_InitMouse)
9. Set mouse/absolute device clamps
10. Home mouse
11. Update cursor position
12. Load key translation table
13. Enable interrupts
```

## Key Translation Tables

### Dead Key Support

Dead keys allow typing accented characters through two-key sequences (e.g., Option+E followed by E produces é).

```
Translation Process:
1. If option key pressed, add 128 to keycode
2. Look up in substitution array
3. If result is $FF, mark as dead key and don't post
4. On next keypress, combine dead key + current key
5. Look up combination in modifier table
6. Post resulting character
```

### Table Structure

```
kTransData:
  Bytes 0-255: Character substitution array
    - Index by keycode
    - Value = new keycode
    - $FF = dead key requiring second keypress

  Bytes 256+: Dead key table
    - Pairs of (keycode, offset)
    - Offset points to modifier table

  Modifier Tables:
    - Pairs of (keycode, result)
    - Combine dead key + modifier = result character
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| EMBootInit | $0106 | Boot-time initialization |
| EMStartUp | $0206 | Application startup |
| EMShutDown | $0306 | Application shutdown |
| EMVersion | $0406 | Get version ($0300) |
| EMReset | $0506 | Reset (returns error if active) |
| EMActive | $0606 | Check if active |

### Event Retrieval

| Call | Number | Parameters | Description |
|------|--------|------------|-------------|
| GetNextEvent | $0A06 | mask, eventPtr | Get and remove next event |
| EventAvail | $0B06 | mask, eventPtr | Peek at next event |
| GetOSEvent | $1606 | mask, eventPtr | Low-level get event |
| OSEventAvail | $1706 | mask, eventPtr | Low-level peek event |
| FlushEvents | $1506 | mask, stopMask | Remove matching events |

### Input State

| Call | Number | Description |
|------|--------|-------------|
| GetMouse | $0C06 | Get current mouse position |
| Button | $0D06 | Get button state |
| StillDown | $0E06 | Check if button still down |
| WaitMouseUp | $0F06 | Wait for button release |
| TickCount | $1006 | Get tick count (1/60 sec) |

### Timing

| Call | Number | Description |
|------|--------|-------------|
| GetDblTime | $1106 | Get double-click time |
| GetCaretTime | $1206 | Get cursor blink rate |

### Event Posting

| Call | Number | Description |
|------|--------|-------------|
| PostEvent | $1406 | Post event to queue |
| SetEventMask | $1806 | Set system event mask |
| SetSwitch | $1306 | Post switch event |
| FakeMouse | $1906 | Simulate mouse input |

### Configuration

| Call | Number | Description |
|------|--------|-------------|
| DoWindows | $0906 | Register Window Manager |
| SetAutoKeyLimit | $1A06 | Set auto-key limit |
| GetKeyTranslation | $1B06 | Get key translation table |
| SetKeyTranslation | $1C06 | Set key translation table |

## Journaling Support

The Event Manager supports recording and playback of user input for automated testing and demonstration purposes.

```
Journal Codes:
  0 = TickCount
  1 = GetMouse
  2 = Button
  4 = Event

When journaling active:
  - Events can be injected from journal
  - Real events can be recorded
  - Result pointers passed to JournalPtr
```

## Mouse Position Message

MessageCenter message #6 stores/restores mouse position across restarts:

```
Message Type 6 Format:
  Offset 6: Y position (word)
  Offset 8: X position (word)

UseCoolMousePos:
  - Called during EMStartUp
  - Reads message #6 if present
  - Positions mouse at stored location
  - Default: (26, 17) for 640 mode, (13, 17) for 320
```

## Error Handling

### Fatal Errors

Queue corruption results in system death via SysFailMgr:
- QError ($0681) - Queue structure corrupted
- HError ($0682) - Queue handle corrupted

### Recoverable Errors

- InitErr ($0601) - Already initialized
- ActiveErr ($0603) - Not active
- CodeErr ($0604) - Illegal event code (ignored, event not posted)
- BtnErr ($0605) - Illegal button number
- SizeErr ($0606) - Queue size too large
- MemErr ($0607) - Memory allocation failed

## Source Files

| File | Description |
|------|-------------|
| em.asm | Complete Event Manager source |
| em.KBDStuff | Keyboard handling code |
| em.loader.asm | Loader segment |

## Version History

| Date | Author | Change |
|------|--------|--------|
| Summer 86 | Cheryl Ewy | Initial version 2.0 |
| Dec 23, 1986 | SEG | Byte-saving optimizations |
| Feb 27, 1987 | Cheryl Ewy | AutoKey only when queue empty |
| Jun 13, 1988 | Joe Bo | Battery RAM location changes, ADB mouse |
| Jun 29, 1988 | Steven Glass | TickCount interrupt fix |
| Jun 30, 1988 | SEG & CE | AutoKeyLimit support |
| Jan 21, 1989 | Mensch | kTrans table support |
| Feb 7, 1989 | Mensch | Get/SetKeyTranslation calls |
| Feb 24, 1991 | Dave Lyons | UseCoolMousePos |
| Jun 3, 1992 | Dave Lyons | Default mouse position |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Window Manager | Activate/update events, DoWindows |
| Desk Manager | SystemEvent, desk accessory events |
| ADB Manager | Keyboard/mouse hardware |
| Misc Tools | Interrupt vectors |
| QuickDraw | Cursor updates (CUpdate) |
| Memory Manager | Queue allocation |

## References

- GSToolbox/EVENTS/em.asm
- Apple IIGS Toolbox Reference Volume 1