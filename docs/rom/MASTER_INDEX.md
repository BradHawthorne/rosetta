# ROM Knowledge Base - Master Index

**Version:** System 6.0.1
**Last Updated:** 2026-02-03

---

## Quick Navigation

| Section | Description |
|---------|-------------|
| [By ROM Address](#index-by-rom-address) | Find documentation by address |
| [By Tool Number](#index-by-tool-number) | Find tools by their number |
| [By Function Name](#index-by-function-name) | Alphabetical function listing |
| [By Topic](#index-by-topic) | Grouped by functionality |
| [System Documents](#system-level-documents) | Architecture overviews |

---

## Index by ROM Address

### Bank $FC ($FC0000-$FCFFFF)

| Address Range | Component | Documentation |
|---------------|-----------|---------------|
| $FC0000-$FC1FFF | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| $FC2000-$FC3FFF | ADB Manager | [ADB_MANAGER.md](bank_fc/adb_manager/ADB_MANAGER.md) |
| $FC4000-$FC5FFF | SANE | [SANE.md](bank_fc/sane/SANE.md) |
| $FC6000-$FC6FFF | LineEdit | [LINE_EDIT.md](bank_fc/lineedit/LINE_EDIT.md) |
| $FC7000-$FC7FFF | Scrap Manager | [SCRAP_MANAGER.md](bank_fc/scrap_manager/SCRAP_MANAGER.md) |
| $FC8000-$FC8FFF | Scheduler | [SCHEDULER.md](bank_fc/scheduler/SCHEDULER.md) |
| $FC9000-$FC9FFF | Dialog Manager | [DIALOG_MANAGER.md](bank_fc/dialog_manager/DIALOG_MANAGER.md) |
| $FCA000-$FCAFFF | Font Manager | [FONT_MANAGER.md](bank_fc/font_manager/FONT_MANAGER.md) |
| $FCB000-$FCBFFF | List Manager | [LIST_MANAGER.md](bank_fc/list_manager/LIST_MANAGER.md) |
| $FCC000-$FCFFFF | Sound Manager | [SOUND_MANAGER.md](bank_fc/sound_manager/SOUND_MANAGER.md) |

### Bank $FD ($FD0000-$FDFFFF)

| Address Range | Component | Documentation |
|---------------|-----------|---------------|
| $FD0000-$FD3FFF | QuickDraw | [QUICKDRAW.md](bank_fd/quickdraw/QUICKDRAW.md) |
| $FD4000-$FD5FFF | QDAux | [QDAUX.md](bank_fd/qdaux/QDAUX.md) |
| $FD6000-$FD7FFF | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |
| $FD8000-$FD9FFF | Menu Manager | [MENU_MANAGER.md](bank_fd/menu_manager/MENU_MANAGER.md) |
| $FDA000-$FDAFFF | Control Manager | [CONTROL_MANAGER.md](bank_fd/control_manager/CONTROL_MANAGER.md) |
| $FDB000-$FDBFFF | Event Manager | [EVENT_MANAGER.md](bank_fd/event_manager/EVENT_MANAGER.md) |
| $FDC000-$FDCFFF | Desk Manager | [DESK_MANAGER.md](bank_fd/desk_manager/DESK_MANAGER.md) |
| $FDD000-$FDDFFF | Resource Manager | [RESOURCE_MANAGER.md](bank_fd/resource_manager/RESOURCE_MANAGER.md) |
| $FDE000-$FDEFFF | TextEdit | [TEXTEDIT.md](bank_fd/textedit/TEXTEDIT.md) |
| Various | Animation | [ANIMATION.md](bank_fd/animation/ANIMATION.md) |
| Various | Note Synth | [NOTE_SYNTH.md](bank_fd/note_synth/NOTE_SYNTH.md) |
| Various | MIDI Synth | [MIDI_SYNTH.md](bank_fd/midi_synth/MIDI_SYNTH.md) |
| Various | Misc Tools | [MISC_TOOLS.md](bank_fd/misc_tools/MISC_TOOLS.md) |

### Bank $FE ($FE0000-$FEFFFF)

| Address Range | Component | Documentation |
|---------------|-----------|---------------|
| $FE0000-$FE1FFF | Tool Locator | [TOOL_LOCATOR.md](bank_fe/tool_locator/TOOL_LOCATOR.md) |
| $FEFF49-$FEFFEE | Common Routines | [EQUATES.md](bank_fe/common_routines/EQUATES.md) |

### Bank $FF ($FF0000-$FFFFFF)

| Address Range | Component | Documentation |
|---------------|-----------|---------------|
| $FF0000-$FF0FFF | Serial Driver | [Serial.md](bank_ff/components/Serial/Serial.md) |
| $FF3400-$FF55FF | AppleDisk 3.5 | [AD3.5Driver.md](bank_ff/components/AD3.5Driver/AD3.5Driver.md) |
| $FF5600-$FF63FF | SmartPort | [SmartPort.md](bank_ff/components/SmartPort/SmartPort.md) |
| $FF6400-$FF75FF | Applesoft | [Applesoft.md](bank_ff/components/Applesoft/Applesoft.md) |
| $FF7600-$FF8FFF | Monitor | [Monitor.md](bank_ff/components/Monitor/Monitor.md) |
| $FFC300-$FFC3FF | Video Firmware | [VIDEO_FIRMWARE.md](bank_ff/components/video_firmware/VIDEO_FIRMWARE.md) |
| $FFC400-$FFC4FF | Mouse Firmware | [MOUSE_FIRMWARE.md](bank_ff/components/mouse_firmware/MOUSE_FIRMWARE.md) |
| $FFF800-$FFFFE3 | Diagnostics | [Diagnostics.md](bank_ff/components/Diagnostics/Diagnostics.md) |
| $FFFFE4-$FFFFFF | CPU Vectors | [CPU_VECTORS.md](bank_ff/components/cpu_vectors/CPU_VECTORS.md) |

---

## Index by Tool Number

| Tool # | Name | Bank | Documentation |
|--------|------|------|---------------|
| $01 | Tool Locator | $FE | [TOOL_LOCATOR.md](bank_fe/tool_locator/TOOL_LOCATOR.md) |
| $02 | Memory Manager | $FC | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| $03 | Misc Tools | $FD | [MISC_TOOLS.md](bank_fd/misc_tools/MISC_TOOLS.md) |
| $04 | QuickDraw | $FD | [QUICKDRAW.md](bank_fd/quickdraw/QUICKDRAW.md) |
| $05 | Desk Manager | $FD | [DESK_MANAGER.md](bank_fd/desk_manager/DESK_MANAGER.md) |
| $06 | Event Manager | $FD | [EVENT_MANAGER.md](bank_fd/event_manager/EVENT_MANAGER.md) |
| $07 | Scheduler | $FC | [SCHEDULER.md](bank_fc/scheduler/SCHEDULER.md) |
| $08 | Sound Manager | $FC | [SOUND_MANAGER.md](bank_fc/sound_manager/SOUND_MANAGER.md) |
| $09 | ADB Manager | $FC | [ADB_MANAGER.md](bank_fc/adb_manager/ADB_MANAGER.md) |
| $0A | SANE | $FC | [SANE.md](bank_fc/sane/SANE.md) |
| $0E | Window Manager | $FD | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |
| $0F | Menu Manager | $FD | [MENU_MANAGER.md](bank_fd/menu_manager/MENU_MANAGER.md) |
| $10 | Control Manager | $FD | [CONTROL_MANAGER.md](bank_fd/control_manager/CONTROL_MANAGER.md) |
| $12 | QDAux | $FD | [QDAUX.md](bank_fd/qdaux/QDAUX.md) |
| $13 | Print Manager | $FD | [PRINT_MANAGER.md](bank_fd/print_manager/PRINT_MANAGER.md) |
| $14 | LineEdit | $FC | [LINE_EDIT.md](bank_fc/lineedit/LINE_EDIT.md) |
| $15 | Dialog Manager | $FC | [DIALOG_MANAGER.md](bank_fc/dialog_manager/DIALOG_MANAGER.md) |
| $16 | Scrap Manager | $FC | [SCRAP_MANAGER.md](bank_fc/scrap_manager/SCRAP_MANAGER.md) |
| $19 | Note Synth | $FD | [NOTE_SYNTH.md](bank_fd/note_synth/NOTE_SYNTH.md) |
| $1A | Note Seq | $FD | [NOTE_SEQ.md](bank_fd/note_seq/NOTE_SEQ.md) |
| $1B | Font Manager | $FC | [FONT_MANAGER.md](bank_fc/font_manager/FONT_MANAGER.md) |
| $1C | List Manager | $FC | [LIST_MANAGER.md](bank_fc/list_manager/LIST_MANAGER.md) |
| $1E | Resource Manager | $FD | [RESOURCE_MANAGER.md](bank_fd/resource_manager/RESOURCE_MANAGER.md) |
| $20 | MIDI Tools | $FD | [MIDI_TOOLS.md](bank_fd/midi_tools/MIDI_TOOLS.md) |
| $22 | TextEdit | $FD | [TEXTEDIT.md](bank_fd/textedit/TEXTEDIT.md) |
| $23 | Text Tools | $FD | [TEXT_TOOLS.md](bank_fd/text_tools/TEXT_TOOLS.md) |
| $24 | Integer Math | $FD | [INTEGER_MATH.md](bank_fd/integer_math/INTEGER_MATH.md) |
| $25 | Animation | $FD | [ANIMATION.md](bank_fd/animation/ANIMATION.md) |
| $26 | MIDI Synth | $FD | [MIDI_SYNTH.md](bank_fd/midi_synth/MIDI_SYNTH.md) |
| $27 | ACE | $FD | [ACE.md](bank_fd/ace/ACE.md) |
| $29 | Media Control | $FD | [MEDIA_CONTROL.md](bank_fd/media_control/MEDIA_CONTROL.md) |
| $2E | Standard File | $FD | [STANDARD_FILE.md](bank_fd/standard_file/STANDARD_FILE.md) |

---

## Index by Function Name

### A

| Function | Tool | Documentation |
|----------|------|---------------|
| AddToQueue | Misc Tools | [MISC_TOOLS.md](bank_fd/misc_tools/MISC_TOOLS.md) |
| ADBBootInit | ADB Manager | [ADB_MANAGER.md](bank_fc/adb_manager/ADB_MANAGER.md) |
| AllocGen | Note Synth | [NOTE_SYNTH.md](bank_fd/note_synth/NOTE_SYNTH.md) |
| AllNotesOff | Note Synth | [NOTE_SYNTH.md](bank_fd/note_synth/NOTE_SYNTH.md) |

### B

| Function | Tool | Documentation |
|----------|------|---------------|
| BeginUpdate | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |
| BringToFront | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |

### C

| Function | Tool | Documentation |
|----------|------|---------------|
| CloseDialog | Dialog Manager | [DIALOG_MANAGER.md](bank_fc/dialog_manager/DIALOG_MANAGER.md) |
| CloseWindow | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |
| CompactMem | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| CreateList | List Manager | [LIST_MANAGER.md](bank_fc/list_manager/LIST_MANAGER.md) |

### D

| Function | Tool | Documentation |
|----------|------|---------------|
| DeallocGen | Note Synth | [NOTE_SYNTH.md](bank_fd/note_synth/NOTE_SYNTH.md) |
| DeleteFromQueue | Misc Tools | [MISC_TOOLS.md](bank_fd/misc_tools/MISC_TOOLS.md) |
| DereferenceHandle | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| DisposeHandle | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| DrawControls | Control Manager | [CONTROL_MANAGER.md](bank_fd/control_manager/CONTROL_MANAGER.md) |
| DrawMenuBar | Menu Manager | [MENU_MANAGER.md](bank_fd/menu_manager/MENU_MANAGER.md) |

### E

| Function | Tool | Documentation |
|----------|------|---------------|
| EMStartUp | Event Manager | [EVENT_MANAGER.md](bank_fd/event_manager/EVENT_MANAGER.md) |
| EndUpdate | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |

### F

| Function | Tool | Documentation |
|----------|------|---------------|
| FFStartSound | Sound Manager | [SOUND_MANAGER.md](bank_fc/sound_manager/SOUND_MANAGER.md) |
| FindControl | Control Manager | [CONTROL_MANAGER.md](bank_fd/control_manager/CONTROL_MANAGER.md) |
| FindWindow | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |
| FlushEvents | Event Manager | [EVENT_MANAGER.md](bank_fd/event_manager/EVENT_MANAGER.md) |
| FrontWindow | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |

### G

| Function | Tool | Documentation |
|----------|------|---------------|
| GetCtlValue | Control Manager | [CONTROL_MANAGER.md](bank_fd/control_manager/CONTROL_MANAGER.md) |
| GetHandleSize | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| GetMouse | Event Manager | [EVENT_MANAGER.md](bank_fd/event_manager/EVENT_MANAGER.md) |
| GetNextEvent | Event Manager | [EVENT_MANAGER.md](bank_fd/event_manager/EVENT_MANAGER.md) |
| GetPort | QuickDraw | [QUICKDRAW.md](bank_fd/quickdraw/QUICKDRAW.md) |
| GetResource | Resource Manager | [RESOURCE_MANAGER.md](bank_fd/resource_manager/RESOURCE_MANAGER.md) |

### H

| Function | Tool | Documentation |
|----------|------|---------------|
| HideWindow | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |
| HiliteMenu | Menu Manager | [MENU_MANAGER.md](bank_fd/menu_manager/MENU_MANAGER.md) |

### I-L

| Function | Tool | Documentation |
|----------|------|---------------|
| InsertMenu | Menu Manager | [MENU_MANAGER.md](bank_fd/menu_manager/MENU_MANAGER.md) |
| InvalRect | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |
| LEClick | LineEdit | [LINE_EDIT.md](bank_fc/lineedit/LINE_EDIT.md) |
| LEKey | LineEdit | [LINE_EDIT.md](bank_fc/lineedit/LINE_EDIT.md) |
| LoadOneTool | Tool Locator | [TOOL_LOCATOR.md](bank_fe/tool_locator/TOOL_LOCATOR.md) |
| LoadResource | Resource Manager | [RESOURCE_MANAGER.md](bank_fd/resource_manager/RESOURCE_MANAGER.md) |
| LoadTools | Tool Locator | [TOOL_LOCATOR.md](bank_fe/tool_locator/TOOL_LOCATOR.md) |
| LockHandle | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |

### M

| Function | Tool | Documentation |
|----------|------|---------------|
| MaxBlock | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| MenuSelect | Menu Manager | [MENU_MANAGER.md](bank_fd/menu_manager/MENU_MANAGER.md) |
| MMBootInit | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| ModalDialog | Dialog Manager | [DIALOG_MANAGER.md](bank_fc/dialog_manager/DIALOG_MANAGER.md) |
| MoveWindow | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |

### N

| Function | Tool | Documentation |
|----------|------|---------------|
| NewControl | Control Manager | [CONTROL_MANAGER.md](bank_fd/control_manager/CONTROL_MANAGER.md) |
| NewHandle | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| NewMenu | Menu Manager | [MENU_MANAGER.md](bank_fd/menu_manager/MENU_MANAGER.md) |
| NewModalDialog | Dialog Manager | [DIALOG_MANAGER.md](bank_fc/dialog_manager/DIALOG_MANAGER.md) |
| NewWindow | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |
| NoteOff | Note Synth | [NOTE_SYNTH.md](bank_fd/note_synth/NOTE_SYNTH.md) |
| NoteOn | Note Synth | [NOTE_SYNTH.md](bank_fd/note_synth/NOTE_SYNTH.md) |

### O-P

| Function | Tool | Documentation |
|----------|------|---------------|
| OpenResourceFile | Resource Manager | [RESOURCE_MANAGER.md](bank_fd/resource_manager/RESOURCE_MANAGER.md) |
| PostEvent | Event Manager | [EVENT_MANAGER.md](bank_fd/event_manager/EVENT_MANAGER.md) |
| PurgeMem | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| PutScrap | Scrap Manager | [SCRAP_MANAGER.md](bank_fc/scrap_manager/SCRAP_MANAGER.md) |

### Q-R

| Function | Tool | Documentation |
|----------|------|---------------|
| QDStartUp | QuickDraw | [QUICKDRAW.md](bank_fd/quickdraw/QUICKDRAW.md) |
| ReadRamBlock | Sound Manager | [SOUND_MANAGER.md](bank_fc/sound_manager/SOUND_MANAGER.md) |
| ReallocHandle | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| ReleaseResource | Resource Manager | [RESOURCE_MANAGER.md](bank_fd/resource_manager/RESOURCE_MANAGER.md) |

### S

| Function | Tool | Documentation |
|----------|------|---------------|
| SelectWindow | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |
| SetCtlValue | Control Manager | [CONTROL_MANAGER.md](bank_fd/control_manager/CONTROL_MANAGER.md) |
| SetHandleSize | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| SetHeartBeat | Misc Tools | [MISC_TOOLS.md](bank_fd/misc_tools/MISC_TOOLS.md) |
| SetMenuBar | Menu Manager | [MENU_MANAGER.md](bank_fd/menu_manager/MENU_MANAGER.md) |
| SetPort | QuickDraw | [QUICKDRAW.md](bank_fd/quickdraw/QUICKDRAW.md) |
| ShowWindow | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |
| SoundBootInit | Sound Manager | [SOUND_MANAGER.md](bank_fc/sound_manager/SOUND_MANAGER.md) |

### T

| Function | Tool | Documentation |
|----------|------|---------------|
| TaskMaster | Window Manager | [WINDOW_MANAGER.md](bank_fd/window_manager/WINDOW_MANAGER.md) |
| TEClick | TextEdit | [TEXTEDIT.md](bank_fd/textedit/TEXTEDIT.md) |
| TEKey | TextEdit | [TEXTEDIT.md](bank_fd/textedit/TEXTEDIT.md) |
| TLBootInit | Tool Locator | [TOOL_LOCATOR.md](bank_fe/tool_locator/TOOL_LOCATOR.md) |
| TLStartUp | Tool Locator | [TOOL_LOCATOR.md](bank_fe/tool_locator/TOOL_LOCATOR.md) |
| TotalMem | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| TrackControl | Control Manager | [CONTROL_MANAGER.md](bank_fd/control_manager/CONTROL_MANAGER.md) |

### U-Z

| Function | Tool | Documentation |
|----------|------|---------------|
| UnlockHandle | Memory Manager | [MEMORY_MANAGER.md](bank_fc/memory_manager/MEMORY_MANAGER.md) |
| UnloadOneTool | Tool Locator | [TOOL_LOCATOR.md](bank_fe/tool_locator/TOOL_LOCATOR.md) |
| WriteRamBlock | Sound Manager | [SOUND_MANAGER.md](bank_fc/sound_manager/SOUND_MANAGER.md) |
| ZeroScrap | Scrap Manager | [SCRAP_MANAGER.md](bank_fc/scrap_manager/SCRAP_MANAGER.md) |

---

## Index by Topic

### Memory Management
- [Memory Manager](bank_fc/memory_manager/MEMORY_MANAGER.md) - Handle operations
- [MEMORY_ARCHITECTURE.md](MEMORY_ARCHITECTURE.md) - System memory layout

### Graphics
- [QuickDraw](bank_fd/quickdraw/QUICKDRAW.md) - 2D drawing
- [QDAux](bank_fd/qdaux/QDAUX.md) - Extended graphics
- [Font Manager](bank_fc/font_manager/FONT_MANAGER.md) - Bitmap fonts

### User Interface
- [Window Manager](bank_fd/window_manager/WINDOW_MANAGER.md) - Windows
- [Menu Manager](bank_fd/menu_manager/MENU_MANAGER.md) - Menus
- [Control Manager](bank_fd/control_manager/CONTROL_MANAGER.md) - Buttons, scroll bars
- [Dialog Manager](bank_fc/dialog_manager/DIALOG_MANAGER.md) - Modal dialogs
- [List Manager](bank_fc/list_manager/LIST_MANAGER.md) - Scrollable lists
- [LineEdit](bank_fc/lineedit/LINE_EDIT.md) - Text fields
- [TextEdit](bank_fd/textedit/TEXTEDIT.md) - Multi-line editing

### Input/Events
- [Event Manager](bank_fd/event_manager/EVENT_MANAGER.md) - Event queue
- [ADB Manager](bank_fc/adb_manager/ADB_MANAGER.md) - Keyboard/mouse
- [INTERRUPT_ARCHITECTURE.md](INTERRUPT_ARCHITECTURE.md) - Interrupt handling

### Sound & Music
- [Sound Manager](bank_fc/sound_manager/SOUND_MANAGER.md) - Ensoniq DOC
- [Note Synth](bank_fd/note_synth/NOTE_SYNTH.md) - Polyphonic synthesis
- [Note Seq](bank_fd/note_seq/NOTE_SEQ.md) - MIDI sequencing
- [MIDI Synth](bank_fd/midi_synth/MIDI_SYNTH.md) - MIDI playback
- [MIDI Tools](bank_fd/midi_tools/MIDI_TOOLS.md) - MIDI I/O

### Resources & Data
- [Resource Manager](bank_fd/resource_manager/RESOURCE_MANAGER.md) - Resource files
- [Scrap Manager](bank_fc/scrap_manager/SCRAP_MANAGER.md) - Clipboard
- [ACE](bank_fd/ace/ACE.md) - Compression

### System Services
- [Tool Locator](bank_fe/tool_locator/TOOL_LOCATOR.md) - Tool dispatch
- [Misc Tools](bank_fd/misc_tools/MISC_TOOLS.md) - Queues, IDs
- [Scheduler](bank_fc/scheduler/SCHEDULER.md) - Task management
- [Desk Manager](bank_fd/desk_manager/DESK_MANAGER.md) - Desk accessories

### Math
- [SANE](bank_fc/sane/SANE.md) - Floating-point
- [Integer Math](bank_fd/integer_math/INTEGER_MATH.md) - Integer operations

### Firmware
- [Monitor](bank_ff/components/Monitor/Monitor.md) - 65816 monitor
- [SmartPort](bank_ff/components/SmartPort/SmartPort.md) - Block I/O
- [Serial](bank_ff/components/Serial/Serial.md) - SCC driver
- [AppleDisk 3.5](bank_ff/components/AD3.5Driver/AD3.5Driver.md) - Floppy driver
- [Applesoft](bank_ff/components/Applesoft/Applesoft.md) - BASIC interpreter
- [CPU Vectors](bank_ff/components/cpu_vectors/CPU_VECTORS.md) - Interrupt vectors

---

## System-Level Documents

| Document | Description |
|----------|-------------|
| [ROM_MEMORY_MAP.md](ROM_MEMORY_MAP.md) | Complete ROM bank layout |
| [TOOL_NUMBERING.md](TOOL_NUMBERING.md) | Tool numbers and organization |
| [INTERRUPT_ARCHITECTURE.md](INTERRUPT_ARCHITECTURE.md) | Interrupt handling system |
| [MEMORY_ARCHITECTURE.md](MEMORY_ARCHITECTURE.md) | Memory map and management |
| [BOOT_SEQUENCE.md](BOOT_SEQUENCE.md) | System initialization |

---

## Documentation Standards

Each component includes:
- **COMPONENT.md** - Main reference with overview, data structures, API
- **EQUATES.md** - Constants, addresses, bit flags
- **FUNCTION_MAP.md** - ROM addresses for each function

---

## Statistics

| Bank | Components | Total Lines |
|------|------------|-------------|
| $FC | 10 | ~6,500 |
| $FD | 30 | ~21,000 |
| $FE | 3 | ~2,500 |
| $FF | 12 | ~9,000 |
| System | 5 | ~2,000 |
| **Total** | **60** | **~41,000** |

---

## See Also

- [DOCUMENTATION_IMPROVEMENT_PLAN.md](DOCUMENTATION_IMPROVEMENT_PLAN.md) - Project status
- [README.md](README.md) - Knowledge base overview
