# GS/OS Enhancement Roadmap Using Mac OS 7.1 Reference

This document maps Mac OS 7.1 source code to specific GS/OS System 6 components, providing a file-by-file enhancement guide while preserving backwards compatibility.

**Reference Archive:** a local Mac OS 7.1 source archive (not shipped here).
**GS/OS Documentation:** the GS/OS source/annotation tree of a checkout that
has one (`docs/source/`); absolute paths removed per ledger DOC-08.

---

## Backwards Compatibility Principles

Before enhancing any GS/OS component, follow these rules:

### 1. Preserve Existing Entry Points
```
; NEVER change existing tool call numbers or parameters
; Tool $0E, Function $0009 (NewWindow) must behave identically
; Add NEW function numbers for new features
```

### 2. Extend, Don't Replace Data Structures
```
; GS/OS Handle structure (20 bytes) - DO NOT MODIFY
; Add extension records AFTER existing structures
; Use version flags to detect extended features
```

### 3. Feature Detection Pattern
```asm
; Check for enhanced features before using them
        lda     #VersionSelector
        jsl     $E10000             ; GetVersion or Gestalt equivalent
        cmp     #MinVersionRequired
        bcc     UseBasicFeature
        ; Use enhanced feature
UseBasicFeature:
        ; Fall back to original behavior
```

### 4. New Tool Functions
```
; Add new functions at END of dispatch table
; Example: Window Manager has functions $0001-$0056
; New layer functions would be $0057+
```

---

## Tool-by-Tool Enhancement Guide

---

## Tool $0E: Window Manager
**GS/OS Source:** `GSToolbox/WindMgr/windmgr.asm` (10,244 lines)
**Mac OS Reference:** `_Modern/System7-main/src/WindowMgr/` + `_Canonical/Toolbox/WindowMgr/`

### Current GS/OS Capabilities
- Basic window creation/disposal
- Window drawing (title bar, close box, zoom box)
- Window dragging and resizing
- Window visibility and ordering
- Content region management

### Enhancement: Layer Manager (from Mac OS 7.1)

**Mac OS Source to Study:**
```
_Canonical/Toolbox/WindowMgr/LayerMgr.c    # Layer management algorithms
_Canonical/Toolbox/WindowMgr/WindowList.c  # Window list operations
_Modern/System7-main/src/WindowMgr/WindowMgr.c  # Readable C implementation
```

**New Functions to Add (starting at $0057):**
| Function | Name | Purpose |
|----------|------|---------|
| $0057 | NewLayer | Create a window layer |
| $0058 | DisposeLayer | Remove a layer |
| $0059 | GetWindowLayer | Get layer containing window |
| $005A | SetWindowLayer | Move window to layer |
| $005B | GetNextWindowInLayer | Iterate windows in layer |
| $005C | BringLayerToFront | Z-order layer manipulation |

**Implementation Strategy:**
```asm
; In windmgr.asm, add after existing dispatch table:
;
; Layer extension record (append to window record)
LayerExtOffset  equ     $xx         ; Offset past standard window record
LayerID         ds      2           ; Layer this window belongs to
LayerFlags      ds      2           ; Layer-specific flags

; New: Check if window has layer extension
HasLayerExt:
        lda     [WindowPtr],y       ; Check version/flags field
        and     #LayerExtMask
        rts
```

**Backwards Compatibility:**
- Existing windows without layer extensions default to "application layer"
- All existing NewWindow calls continue to work unchanged
- Layer functions return errors on pre-extension windows

**Files to Modify:**
- `windmgr.asm` - Add layer dispatch, extend window record
- `windmgr.equates.asm` - Add layer constants
- `windmgr.loader.asm` - Update tool version number

---

## Tool $0E: Window Manager - Floating Windows

**Mac OS Source to Study:**
```
_Canonical/ProcessMgr/Schedule.c           # Floating window scheduling
_Canonical/Toolbox/WindowMgr/LayerMgr.c    # applicationFloatKind, systemFloatKind
_Modern/System7-main/src/WindowMgr/        # C implementation
```

**New Window Kinds:**
```asm
; Add to windmgr.equates.asm
floatingDocKind     equ     $0006      ; Floating document window
applicationFloatKind equ    $0007      ; App-owned floating (palettes)
systemFloatKind     equ     $0008      ; System floating (toolbars)
```

**Key Concept from Mac OS:**
- Floating windows don't steal focus from document windows
- They float above all document windows in their layer
- System floats float above application floats

**Implementation Notes:**
```asm
; Modify SelectWindow to skip floating windows when clicking documents
; Modify BringToFront to keep floats above non-floats
; Add GetFrontFloatingWindow function
```

---

## Tool $0F: Menu Manager
**GS/OS Source:** `GSToolbox/MenuMgr/menumgr.asm` (12,683 lines)
**Mac OS Reference:** `_Modern/System7-main/src/MenuMgr/` + `_Canonical/Toolbox/MenuMgr/`

### Enhancement: Hierarchical Menus

**Mac OS Source to Study:**
```
_Canonical/Toolbox/MenuMgr/MenuMgr.a       # Hierarchical menu handling
_Canonical/Toolbox/MenuMgr/MenuMgrExtensions.a  # Submenu support
_Modern/System7-main/src/MenuMgr/MenuMgr.c # Readable implementation
```

**Current GS/OS:** Single-level menus only (no submenus)

**New Functions:**
| Function | Name | Purpose |
|----------|------|---------|
| $002A | InsertSubMenu | Attach submenu to menu item |
| $002B | GetSubMenu | Get submenu handle for item |
| $002C | SetSubMenuDelay | Set submenu popup delay |

**Menu Item Extension:**
```asm
; Extended menu item structure (after standard item)
SubMenuID       ds      2           ; ID of submenu (0 = none)
SubMenuHandle   ds      4           ; Cached submenu handle
```

**Key Algorithm from Mac OS:**
```
MenuSelect tracking with submenus:
1. Track mouse in menu bar
2. When mouse hovers on item with submenu arrow:
   - Start delay timer (configurable)
   - After delay, display submenu to right
3. Support "diagonal" mouse movement to submenu
4. Recursive tracking for nested submenus
```

**Backwards Compatibility:**
- Existing menus work unchanged (SubMenuID = 0)
- MenuSelect returns extended result for submenu selections
- Old apps ignore high bits of result

---

## Tool $04: QuickDraw II
**GS/OS Source:** `GSToolbox/QD/` (30+ files, regions.asm, text.asm, lines.asm, etc.)
**Mac OS Reference:** `_Canonical/QuickDraw/` + `_Modern/System7-main/src/QuickDraw/`

### Enhancement: Off-Screen Graphics Worlds (GWorld)

**Mac OS Source to Study:**
```
_Canonical/QuickDraw/Classic/GWorld.a      # 180KB - Off-screen drawing
_Canonical/QuickDraw/Classic/DeviceLoop.a  # Device-independent drawing
_Modern/System7-main/src/QuickDraw/QuickDraw.c
```

**Current GS/OS:** Drawing only to screen or printer ports

**New Functions:**
| Function | Name | Purpose |
|----------|------|---------|
| $01A0 | NewGWorld | Create off-screen graphics world |
| $01A1 | DisposeGWorld | Dispose off-screen world |
| $01A2 | GetGWorldDevice | Get GDevice for GWorld |
| $01A3 | SetGWorld | Set current port to GWorld |
| $01A4 | GetGWorld | Get current GWorld |
| $01A5 | LockPixels | Lock GWorld for drawing |
| $01A6 | UnlockPixels | Unlock GWorld |
| $01A7 | UpdateGWorld | Resize/reformat GWorld |

**GWorld Structure:**
```asm
; GWorld record
GWorldPort      ds      170         ; Standard GrafPort
GWorldDevice    ds      4           ; Pointer to GDevice
GWorldPixMap    ds      4           ; Pointer to pixel map
GWorldFlags     ds      2           ; State flags
GWorldBuffer    ds      4           ; Pointer to pixel buffer
```

**Key Benefits:**
- Double-buffering for smooth animation
- Off-screen compositing before display
- Format conversion between color depths

**Backwards Compatibility:**
- All existing drawing calls work unchanged
- GWorld is an extended GrafPort - SetPort works on it
- Old code drawing to screen is unaffected

---

### Enhancement: Palette Manager

**Mac OS Source to Study:**
```
_Canonical/QuickDraw/Classic/PaletteMgr.a  # 237KB - Palette animation
_Canonical/QuickDraw/Classic/ColorMgr.a    # Color management
```

**Current GS/OS:** Direct CLUT manipulation only

**New Tool:** Palette Manager (new tool number $27 or add to QD Aux)

| Function | Name | Purpose |
|----------|------|---------|
| $0001 | NewPalette | Create palette |
| $0002 | DisposePalette | Dispose palette |
| $0003 | SetPalette | Attach palette to window |
| $0004 | GetPalette | Get window's palette |
| $0005 | ActivatePalette | Make palette active |
| $0006 | AnimatePalette | Animate palette entries |
| $0007 | SetEntryUsage | Set entry usage flags |

**Palette Entry Flags (from Mac OS):**
```asm
pmCourteous     equ     $0000       ; Use if available
pmTolerant      equ     $0002       ; Accept close match
pmAnimated      equ     $0004       ; Entry can animate
pmExplicit      equ     $0008       ; Use exact index
```

---

## Tool $06: Event Manager
**GS/OS Source:** `GSToolbox/EVENTS/` (3,000+ lines)
**Mac OS Reference:** `_Canonical/Toolbox/ToolboxEventMgr/` + `_Canonical/ProcessMgr/EventMgrPatches.c`

### Enhancement: WaitNextEvent with Sleep

**Mac OS Source to Study:**
```
_Canonical/Toolbox/ToolboxEventMgr/ToolboxEventMgr.c
_Canonical/ProcessMgr/EventMgrPatches.c    # Per-process event routing
_Modern/System7-main/src/EventMgr/EventMgr.c
```

**Current GS/OS:** GetNextEvent only (polling)

**New Function:**
| Function | Name | Purpose |
|----------|------|---------|
| $000B | WaitNextEvent | Sleep until event or timeout |

**WaitNextEvent Parameters:**
```asm
; Input:
;   eventMask - which events to return
;   eventRecord - pointer to event record
;   sleep - max ticks to sleep (0 = return immediately)
;   mouseRgn - region for mouse-moved events (0 = none)
; Output:
;   A = true if event returned, false if timeout
```

**Key Benefit:** CPU can sleep, saving power and allowing background tasks

**Implementation:**
```asm
WaitNextEvent:
        ; Check event queue first
        jsr     CheckEventQueue
        bne     GotEvent

        ; No event - sleep for specified time or until interrupt
        lda     SleepTicks
        beq     NoSleep
        jsr     SleepUntilEvent     ; New: yield to scheduler
NoSleep:
        ; Check again after sleep
        jsr     CheckEventQueue
        bne     GotEvent

        ; Return null event
        stz     EventWhat
        lda     #0
        rts

GotEvent:
        lda     #1
        rts
```

**Backwards Compatibility:**
- GetNextEvent unchanged (calls WaitNextEvent with sleep=0)
- Apps using GetNextEvent continue to work
- New apps can use WaitNextEvent for better behavior

---

## Tool $07: Scheduler
**GS/OS Source:** `GSToolbox/Scheduler/scheduler.asm` (362 lines)
**Mac OS Reference:** `_Canonical/ProcessMgr/` (67 files)

### Enhancement: Cooperative Multitasking

**Mac OS Source to Study:**
```
_Canonical/ProcessMgr/Processes.c          # 65KB - Process table
_Canonical/ProcessMgr/Switch.c             # Context switching
_Canonical/ProcessMgr/Switch.a             # Low-level switch
_Canonical/ProcessMgr/Schedule.c           # Scheduler
_Modern/NanoKernel-master/                 # Kernel concepts
```

**Current GS/OS:** Very limited - only heartbeat tasks and desk accessories

**Enhancement Approach:**

This is the largest enhancement and requires careful design. Study Mac OS Process Manager to understand:

1. **Process Table Structure:**
```asm
; Process record (from Mac OS, adapted for GS/OS)
ProcessSerialNum    ds      4       ; Unique process ID
ProcessType         ds      2       ; Application, DA, etc.
ProcessState        ds      2       ; Running, sleeping, etc.
ProcessA5World      ds      4       ; GS/OS: Direct page pointer
ProcessHeap         ds      4       ; Process heap handle
ProcessStackBase    ds      4       ; Stack base
ProcessStackPtr     ds      4       ; Saved stack pointer
ProcessEventMask    ds      2       ; Events this process wants
ProcessNextProcess  ds      4       ; Linked list pointer
```

2. **Context Switch (Critical):**
```asm
; Save current process state
SwitchProcess:
        php                         ; Save processor status
        rep     #$30
        pha                         ; Save registers
        phx
        phy
        phb
        phd

        ; Save stack pointer to current process record
        tsc
        sta     [CurrentProcess],y  ; y = ProcessStackPtr offset

        ; Load new process state
        lda     NextProcess
        sta     CurrentProcess

        ; Restore new process stack pointer
        lda     [CurrentProcess],y
        tcs

        ; Restore registers
        pld
        plb
        ply
        plx
        pla
        plp
        rtl
```

3. **New Functions:**
| Function | Name | Purpose |
|----------|------|---------|
| $0010 | LaunchApplication | Start new process |
| $0011 | GetCurrentProcess | Get current PSN |
| $0012 | GetNextProcess | Iterate processes |
| $0013 | GetProcessInfo | Get process details |
| $0014 | SetFrontProcess | Bring process to front |
| $0015 | WakeUpProcess | Wake sleeping process |
| $0016 | YieldToAnyProcess | Yield time slice |

**Backwards Compatibility:**
- Single-app mode still works (one process)
- Existing heartbeat tasks become part of system process
- NDAs continue to work as sub-tasks

---

## Tool $02: Memory Manager
**GS/OS Source:** `GSToolbox/MM/mm.asm` (5,800+ lines)
**Mac OS Reference:** `_Canonical/OS/MemoryMgr/` + `_Modern/System7-main/src/MemoryMgr/`

### Enhancement: Memory Zones

**Mac OS Source to Study:**
```
_Canonical/OS/MemoryMgr/MemMgr.c           # 113KB implementation
_Canonical/ProcessMgr/Zone.h               # Zone definitions
_Modern/System7-main/src/MemoryMgr/        # Readable implementation
```

**Current GS/OS:** Single heap, 20-byte handle structure

**Enhancement: Per-Application Zones**
```asm
; Zone header (prepended to each zone)
ZoneStart       ds      4           ; Start of zone
ZoneLimit       ds      4           ; End of zone
ZoneBkLim       ds      4           ; Current end of allocated space
ZoneGrowZone    ds      4           ; GrowZone callback
ZonePurgePtr    ds      4           ; Purge callback
ZoneMoreMast    ds      2           ; Master pointers to allocate
ZoneFlags       ds      2           ; Zone flags
ZoneCheckSum    ds      2           ; Header checksum
```

**New Functions:**
| Function | Name | Purpose |
|----------|------|---------|
| $2A00 | InitZone | Initialize memory zone |
| $2B00 | GetZone | Get current zone |
| $2C00 | SetZone | Set current zone |
| $2D00 | SystemZone | Get system zone |
| $2E00 | ApplicationZone | Get app zone |

**Backwards Compatibility:**
- Existing NewHandle/DisposeHandle work on current zone
- System starts with single zone (existing behavior)
- Multi-process apps can create per-process zones

---

## Tool $1B: Font Manager
**GS/OS Source:** `GSToolbox/FontMgr/fm.asm` (8,449 lines)
**Mac OS Reference:** `_Canonical/Toolbox/FontMgr/` + `_Canonical/QuickDraw/Classic/DrawText.a`

### Enhancement: TrueType Support

**Mac OS Source to Study:**
```
_Canonical/QuickDraw/Classic/DrawText.a    # 228KB - Text rendering
_Canonical/Toolbox/FontMgr/Library/        # Font caching
_Canonical/Toolbox/FontMgr/DiskCache/      # Disk font cache
```

**Current GS/OS:** Bitmap fonts only (NFNT resources)

**TrueType Implementation Path:**

1. **Font Resource Support:**
```asm
; Add sfnt resource type handling
; sfnt = TrueType font data
; Parse: head, cmap, glyf, loca tables
```

2. **Glyph Scaling:**
```asm
; TrueType uses quadratic Bezier curves
; Scale from font units to pixels
; Rasterize to bitmap for display
```

3. **New Functions (proposed):**

Font Manager call numbers are `$nn1B` (function in the high byte, tool $1B
in the low byte). The 6.0.1 Font Manager's last call is NewInstallWithStats,
`$1C1B`, entry 28 of `FMCallTable` after FamNum2ItemID `$1B1B`
(`GSToolbox/FontMgr/fm.asm`, the call table at lines 736-768), so the first
free numbers are `$1D1B` onward. The earlier `$1D00`-`$1F00` numbers had the
right function bytes but named tool 0.

| Function | Name | Purpose |
|----------|------|---------|
| $1D1B | GetOutline | Get glyph outline |
| $1E1B | OutlineMetrics | Get scaled metrics |
| $1F1B | SetOutlinePreferred | Prefer outline fonts |

**Backwards Compatibility:**
- Existing bitmap fonts continue to work
- FMSwapFont returns bitmap or renders from outline
- Apps don't need to know font format

---

## Tool $15: Dialog Manager
**GS/OS Source:** `GSToolbox/DialogMgr/dialog.asm` (9,446 lines)
**Mac OS Reference:** `_Canonical/Toolbox/DialogMgr/` + `_Modern/System7-main/src/DialogMgr/`

### Enhancement: Movable Modal Dialogs

**Mac OS Source to Study:**
```
_Canonical/Toolbox/DialogMgr/DialogMgr.a
_Canonical/Toolbox/DialogMgr/DialogDispatch.a
_Modern/System7-main/src/DialogMgr/DialogMgr.c
```

**Current GS/OS:** Fixed modal dialogs only

**New Dialog Type:**
```asm
movableDBoxProc     equ     5       ; Movable modal dialog
```

**Behavior:**
- Has title bar (can be dragged)
- Still modal (blocks other windows)
- User can reposition during display
- Can switch to other apps (if multitasking enabled)

**Implementation:**
```asm
; In dialog event loop, handle drag:
IsMovableModal:
        lda     DialogKind
        cmp     #movableDBoxProc
        bne     NotMovable

        ; Allow dragging in title bar
        jsr     DragWindow
        bra     DialogEventLoop

NotMovable:
        ; Standard modal behavior
```

---

## GS.OS Kernel Enhancements

### File System: HFS Improvements
**GS/OS Source:** `GS.OS/FSTs/HFS.FST/`
**Mac OS Reference:** `_Modern/hfs-main/` + `_Canonical/OS/HFS/`

**Study:**
```
_Modern/hfs-main/core/BTree.c              # B-tree implementation
_Modern/hfs-main/core/BTreeAllocate.c      # Node allocation
_Modern/hfs-main/core/CatalogUtilities.c   # Catalog operations
```

**Enhancement Areas:**
1. **Better B-tree caching** - Study hfs-main cache algorithms
2. **Extent optimization** - Reduce fragmentation
3. **Catalog search** - Faster file lookup

### Device Dispatcher
**GS/OS Source:** `GS.OS/OS/Device.Dispatcher.Src`
**Mac OS Reference:** `_Canonical/OS/` (Device Manager concepts)

**Study Mac OS driver model for:**
- Async I/O patterns
- Driver chaining
- Error handling improvements

---

## Implementation Priority

### Phase 1: Core UI (High Impact, Moderate Effort)
1. **WaitNextEvent** in Event Manager - Better app behavior
2. **Floating windows** in Window Manager - Tool palettes
3. **Hierarchical menus** in Menu Manager - Submenus

### Phase 2: Graphics (High Impact, High Effort)
4. **GWorld** off-screen drawing - Double buffering
5. **Palette Manager** - Color animation
6. **TrueType fonts** - Scalable text

### Phase 3: System (Critical, Very High Effort)
7. **Layer Manager** - Window compositing
8. **Process Manager** - True multitasking
9. **Memory Zones** - Per-process memory

### Phase 4: Advanced
10. **Apple Events** - Inter-process communication
11. **Component Manager** - Extensibility
12. **Text Services** - Input methods

---

## Testing Strategy

### Backwards Compatibility Tests
```
For each enhancement:
1. Run existing test apps (unmodified)
2. Verify identical behavior
3. Test with old tool versions
4. Check error paths
```

### New Feature Tests
```
For each new function:
1. Unit test function in isolation
2. Integration test with existing functions
3. Stress test (memory, performance)
4. Test fallback for old apps
```

### Reference Comparison
```
Compare behavior with Mac OS 7.1:
1. Run Mini vMac with System 7.1
2. Test same scenario on enhanced GS/OS
3. Verify matching behavior
4. Document any intentional differences
```

---

## File Mapping Quick Reference

| GS/OS File | Mac OS Reference | Enhancement |
|------------|-----------------|-------------|
| `windmgr.asm` | `_Canonical/Toolbox/WindowMgr/LayerMgr.c` | Layer Manager |
| `windmgr.asm` | `_Canonical/ProcessMgr/Schedule.c` | Floating windows |
| `menumgr.asm` | `_Canonical/Toolbox/MenuMgr/MenuMgrExtensions.a` | Hierarchical menus |
| `QD/*.asm` | `_Canonical/QuickDraw/Classic/GWorld.a` | Off-screen drawing |
| `QD/*.asm` | `_Canonical/QuickDraw/Classic/PaletteMgr.a` | Palette Manager |
| `events.asm` | `_Canonical/Toolbox/ToolboxEventMgr/` | WaitNextEvent |
| `scheduler.asm` | `_Canonical/ProcessMgr/Processes.c` | Process Manager |
| `mm.asm` | `_Canonical/OS/MemoryMgr/MemMgr.c` | Memory Zones |
| `fm.asm` | `_Canonical/QuickDraw/Classic/DrawText.a` | TrueType |
| `dialog.asm` | `_Canonical/Toolbox/DialogMgr/` | Movable modals |
| `HFS.FST` | `_Modern/hfs-main/core/BTree.c` | B-tree improvements |

---

## Additional Resources

- **Readable C code:** `_Modern/System7-main/src/` - Start here for understanding
- **Original Apple ASM:** `_Canonical/` - Authoritative reference
- **Hardware emulation:** `_Modern/snow-master/` - CPU/hardware behavior
- **Kernel concepts:** `_Modern/NanoKernel-master/` - Context switching
- **B-tree algorithms:** `_Modern/hfs-main/core/` - File system
- **GS/OS Documentation:** the annotated GS/OS source tree
  (`docs/source/annotated/` in a checkout that has one; not shipped here)
