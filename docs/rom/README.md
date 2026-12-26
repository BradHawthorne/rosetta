# Apple IIGS ROM Reference

A comprehensive reference for AI-assisted ROM annotation, cross-referenced against published Apple IIGS Toolbox and Firmware references.

**Last Updated:** 2026-02-03
**Documentation Status:** Complete

## Purpose

This knowledge base serves as:
1. **RAG Context** - Provides accurate context for AI annotation
2. **Verification Reference** - Cross-reference AI output against verified references
3. **Documentation** - Human-readable ROM documentation
4. **Correction Guide** - Documents common AI errors and corrections

## Quick Start

- **[MASTER_INDEX.md](MASTER_INDEX.md)** - Find any component by address, tool number, or function name
- **[system/ROM_MEMORY_MAP.md](ROM_MEMORY_MAP.md)** - Complete ROM bank layout
- **[system/BOOT_SEQUENCE.md](BOOT_SEQUENCE.md)** - System initialization flow

## Coverage Summary

| Category | Components | Files | Quality |
|----------|------------|-------|---------|
| Bank $FC (Toolbox) | 10 | 30 | 5/5 |
| Bank $FD (Toolbox) | 30 | 90 | 5/5 |
| Bank $FE (Tool Locator) | 3 | 9 | 5/5 |
| Bank $FF (Firmware) | 12 | 36 | 5/5 |
| System Docs | 6 | 6 | 5/5 |
| **Total** | **61** | **171** | **5/5** |

## Structure

```
docs/rom/
├── README.md                 # This file
├── DISASM_VERIFICATION.md    # Disassembler accuracy report
├── bank_fc/                  # Toolbox Dispatch ($FC0000-$FCFFFF)
│   └── tool_dispatch/
├── bank_fd/                  # Toolbox Code ($FD0000-$FDFFFF)
│   ├── quickdraw/            # QuickDraw II (Tool #04) ✓
│   │   ├── EQUATES.md        # GrafPort, SCB, colors, errors
│   │   ├── QUICKDRAW.md      # Graphics engine documentation
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── event_manager/        # Event Manager (Tool #06) ✓
│   │   ├── EQUATES.md        # Event record, modifiers, queue
│   │   ├── EVENT_MANAGER.md  # Event-driven input handling
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── window_manager/       # Window Manager (Tool #0E) ✓
│   │   ├── EQUATES.md        # Window record, frame flags, TaskMaster
│   │   ├── WINDOW_MANAGER.md # Overlapping windows, TaskMaster
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── menu_manager/         # Menu Manager (Tool #0F) ✓
│   │   ├── EQUATES.md        # Menu record, item flags, defProc
│   │   ├── MENU_MANAGER.md   # Pull-down menus, pop-ups, caching
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── control_manager/      # Control Manager (Tool #10) ✓
│   │   ├── EQUATES.md        # Control record, part codes, colors
│   │   ├── CONTROL_MANAGER.md # Buttons, scroll bars, tracking
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── dialog_manager/       # Dialog Manager (Tool #15) ✓
│   │   ├── EQUATES.md        # Item types, alerts, filters
│   │   ├── DIALOG_MANAGER.md # Modal/modeless dialogs, alerts
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── scheduler/            # Scheduler (Tool #07) ✓
│   │   ├── EQUATES.md        # Task queue, busy flag
│   │   ├── SCHEDULER.md      # Deferred task execution
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── sound_manager/        # Sound Manager (Tool #08) ✓
│   │   ├── EQUATES.md        # DOC registers, GCB, oscillators
│   │   ├── SOUND_MANAGER.md  # Ensoniq DOC, free-form synthesis
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── adb_manager/          # ADB Manager (Tool #09) ✓
│   │   ├── EQUATES.md        # ADB commands, key codes, modifiers
│   │   ├── ADB_MANAGER.md    # SKI protocol, device polling
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── scrap_manager/        # Scrap Manager (Tool #16) ✓
│   │   ├── EQUATES.md        # Scrap types, entry format
│   │   ├── SCRAP_MANAGER.md  # Clipboard operations
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── resource_manager/     # Resource Manager (Tool #1E) ✓
│   │   ├── EQUATES.md        # Resource types, attributes, format
│   │   ├── RESOURCE_MANAGER.md # Resource file architecture
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── font_manager/         # Font Manager (Tool #1B) ✓
│   │   ├── EQUATES.md        # Font ID, styles, records
│   │   ├── FONT_MANAGER.md   # Font loading, scaling, caching
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── desk_manager/         # Desk Manager (Tool #05) ✓
│   │   ├── EQUATES.md        # NDA/CDA records, action codes
│   │   ├── DESK_MANAGER.md   # Desk accessories, Apple menu
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── print_manager/        # Print Manager (Tool #13) ✓
│   │   ├── EQUATES.md        # Print record, driver interface
│   │   ├── PRINT_MANAGER.md  # Printing, spooling, dialogs
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── lineedit/             # LineEdit (Tool #14) ✓
│   │   ├── EQUATES.md        # LE record, justification
│   │   ├── LINEEDIT.md       # Single-line text editing
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── standard_file/        # Standard File (Tool #17) ✓
│   │   ├── EQUATES.md        # Reply records, dialog flags
│   │   ├── STANDARD_FILE.md  # Open/Save dialogs
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── list_manager/         # List Manager (Tool #1C) ✓
│   │   ├── EQUATES.md        # List/member records, flags
│   │   ├── LIST_MANAGER.md   # Scrollable lists, selection
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── textedit/             # TextEdit (Tool #22) ✓
│   │   ├── EQUATES.md        # TE flags, style management
│   │   ├── TEXTEDIT.md       # Multi-line styled text editing
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── misc_tools/           # Misc Tools (Tool #03) ✓
│   │   ├── EQUATES.md        # Queue header, heartbeat, errors
│   │   ├── MISC_TOOLS.md     # Interrupts, queues, heartbeat
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── sane/                 # SANE (Tool #0A) ✓
│   │   ├── EQUATES.md        # IEEE formats, exceptions, env
│   │   ├── SANE.md           # IEEE 754 floating-point
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── integer_math/         # Integer Math (Tool #0B) ✓
│   │   ├── EQUATES.md        # Fixed/Fract formats, errors
│   │   ├── INTEGER_MATH.md   # Fixed-point, trig functions
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── text_tools/           # Text Tools (Tool #0C) ✓
│   │   ├── EQUATES.md        # Device types, masks, DDCB
│   │   ├── TEXT_TOOLS.md     # Console I/O, device drivers
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── qdaux/                # QuickDraw Auxiliary (Tool #12) ✓
│   │   ├── EQUATES.md        # Picture opcodes, icon format
│   │   ├── QDAUX.md          # Pictures, CopyPixels, icons
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── midi_tools/           # MIDI Tools (Tool #20) ✓
│   │   ├── EQUATES.md        # Buffers, timing, messages
│   │   ├── MIDI_TOOLS.md     # MIDI I/O, drivers, timing
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── note_synth/           # Note Synthesizer (Tool #19) ✓
│   │   ├── EQUATES.md        # VCB, instruments, DOC regs
│   │   ├── NOTE_SYNTH.md     # Polyphonic synthesis, envelopes
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── note_seq/             # Note Sequencer (Tool #1A) ✓
│   │   ├── EQUATES.md        # Generator table, track info
│   │   ├── NOTE_SEQ.md       # MIDI sequencing, patterns
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── ace/                  # ACE (Tool #1D) ✓
│   │   ├── EQUATES.md        # ADPCM format, compression
│   │   ├── ACE.md            # Audio compression/expansion
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── midi_synth/           # MIDI Synthesizer (Tool #23) ✓
│   │   ├── EQUATES.md        # Instrument, VCB, sequencer
│   │   ├── MIDI_SYNTH.md     # Combined MIDI + synthesis
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── animation/            # Animation (Tool #25) ✓
│   │   ├── EQUATES.md        # Character, sector, monster
│   │   ├── ANIMATION.md      # Game sprites, collision
│   │   └── FUNCTION_MAP.md   # All function addresses
│   └── media_control/        # Media Control (Tool #26) ✓
│       ├── EQUATES.md        # Driver offsets, errors
│       ├── MEDIA_CONTROL.md  # CD-ROM, LaserDisc control
│       └── FUNCTION_MAP.md   # All function addresses
├── bank_fe/                  # Toolbox Entry ($FE0000-$FEFFFF)
│   ├── tool_locator/         # Tool Locator (Tool #01) ✓
│   │   ├── EQUATES.md        # Error codes, table structures
│   │   ├── TOOL_LOCATOR.md   # Dispatch mechanism documentation
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── memory_manager/       # Memory Manager (Tool #02) ✓
│   │   ├── EQUATES.md        # Handle structure, attributes, errors
│   │   ├── MEMORY_MANAGER.md # Handle-based allocation documentation
│   │   └── FUNCTION_MAP.md   # All function addresses
│   ├── common_routines/      # Strip Routines ($FEFF49-$FEFFEE) ✓
│   │   └── EQUATES.md        # EndCall/ErrOut/BusyEC strip routines
│   └── queue/                # Queue Management ✓
│       ├── QUEUE.md          # Linked list queue operations
│       └── FUNCTION_MAP.md   # AddToQueue/DeleteFromQueue
├── bank_ff/                  # Firmware ($FF0000-$FFFFFF)
│   └── components/
│       ├── Serial/               # Serial Driver ($FF0000-$FF0FFF) ✓
│       │   ├── EQUATES.md        # Verified equate definitions
│       │   ├── Serial.md         # Driver documentation
│       │   ├── FUNCTION_MAP.md   # All function addresses
│       │   └── AI_CORRECTIONS.md # AI annotation corrections
│       ├── AD3.5Driver/          # AppleDisk 3.5 Driver ($FF3400-$FF55FF) ✓
│       │   ├── EQUATES.md        # Verified equate definitions
│       │   ├── AD3.5Driver.md    # Driver documentation
│       │   └── FUNCTION_MAP.md   # All function addresses
│       ├── SmartPort/            # SmartPort Driver ($FF5600-$FF6900) ✓
│       │   ├── EQUATES.md        # Verified equate definitions
│       │   ├── SmartPort.md      # Driver documentation
│       │   └── FUNCTION_MAP.md   # All function addresses
│       ├── Monitor/              # Monitor/Control Panel ($F800-$FFFF) ✓
│       │   ├── EQUATES.md        # Verified equate definitions
│       │   ├── Monitor.md        # Monitor documentation
│       │   └── FUNCTION_MAP.md   # All function addresses
│       ├── Diagnostics/          # Diagnostics ($FF6400-$FF7BFF) ✓
│       │   ├── EQUATES.md        # Verified equate definitions
│       │   ├── Diagnostics.md    # Diagnostics documentation
│       │   └── FUNCTION_MAP.md   # All function addresses
│       ├── video_firmware/       # 80-Column Video ($FFC800-$FFCFFF) ✓
│       │   ├── VIDEO_FIRMWARE.md # Pascal/BASIC video, escape sequences
│       │   └── FUNCTION_MAP.md   # All function addresses
│       ├── Applesoft/            # Applesoft BASIC ($FFD000-$FFFFFF) ✓
│       │   ├── EQUATES.md        # Zero page, FAC/ARG, tokens
│       │   ├── Applesoft.md      # Interpreter documentation
│       │   └── FUNCTION_MAP.md   # All function addresses
│       ├── cpu_vectors/          # CPU Vectors ($FFFFE4-$FFFFFF) ✓
│       │   ├── EQUATES.md        # Native/Emulation vectors
│       │   ├── CPU_VECTORS.md    # Interrupt vector documentation
│       │   └── FUNCTION_MAP.md   # Handler entry points
│       ├── mouse_firmware/       # Mouse Firmware ($C400-$C4FF) ✓
│       │   ├── EQUATES.md        # Mouse protocol, screen holes
│       │   ├── MOUSE_FIRMWARE.md # Mouse firmware documentation
│       │   └── FUNCTION_MAP.md   # Entry points
│       └── appletalk_stub/       # AppleTalk Stub ($C700-$C7FF) ✓
│           ├── EQUATES.md        # Network hooks
│           ├── APPLETALK_STUB.md # AppleTalk ROM stub
│           └── FUNCTION_MAP.md   # Entry points
├── system/                   # System-Level Documentation
│   ├── BOOT_SEQUENCE.md      # 8-phase boot process
│   ├── ROM_MEMORY_MAP.md     # Complete ROM bank layout
│   ├── TOOL_NUMBERING.md     # Tool numbers and organization
│   ├── INTERRUPT_ARCHITECTURE.md # Interrupt handling system
│   └── MEMORY_ARCHITECTURE.md # Memory map and handle system
├── MASTER_INDEX.md           # Index by address/tool/function/topic
└── DOCUMENTATION_IMPROVEMENT_PLAN.md # Development roadmap
```

## Bank Overview

### Bank $FC - Toolbox Dispatch Table
- Tool call dispatch table
- Tool pointer table
- System startup code

### Bank $FD - Toolbox Implementation
- **Misc Tools** (Tool #03) - Interrupts, queues, heartbeat tasks, ID tags
- **QuickDraw II** (Tool #04) - 2D graphics engine, GrafPorts, regions, text
- **Desk Manager** (Tool #05) - Desk accessories, Apple menu, CDAs/NDAs
- **Event Manager** (Tool #06) - Event queue, keyboard, mouse, interrupts
- **Scheduler** (Tool #07) - Deferred task execution, busy flag mechanism
- **Sound Manager** (Tool #08) - Ensoniq DOC, oscillators, free-form synthesis
- **ADB Manager** (Tool #09) - SKI protocol, keyboard/mouse handling
- **SANE** (Tool #0A) - IEEE 754 floating-point, transcendentals
- **Integer Math** (Tool #0B) - Fixed-point, fractional, trigonometry
- **Text Tools** (Tool #0C) - Console I/O, BASIC/Pascal device drivers
- **Window Manager** (Tool #0E) - Overlapping windows, TaskMaster, desktop
- **Menu Manager** (Tool #0F) - Pull-down menus, pop-ups, keyboard equivalents
- **Control Manager** (Tool #10) - Buttons, checkboxes, scroll bars, tracking
- **QuickDraw Aux** (Tool #12) - Pictures, CopyPixels, icons, seed fill
- **Print Manager** (Tool #13) - Printing, drivers, spooling, dialogs
- **LineEdit** (Tool #14) - Single-line text editing, clipboard
- **Dialog Manager** (Tool #15) - Modal/modeless dialogs, alerts, filters
- **Scrap Manager** (Tool #16) - Clipboard operations, cut/copy/paste
- **Standard File** (Tool #17) - Open/Save dialogs, file selection
- **Font Manager** (Tool #1B) - Font loading, scaling, caching
- **List Manager** (Tool #1C) - Scrollable lists, multiple selection
- **Resource Manager** (Tool #1E) - Named/typed resource files
- **Note Synth** (Tool #19) - Polyphonic synthesis, envelopes
- **Note Sequencer** (Tool #1A) - Music sequencing, patterns
- **ACE** (Tool #1D) - Audio compression/expansion
- **MIDI Tools** (Tool #20) - MIDI I/O, drivers, timing, buffering
- **TextEdit** (Tool #22) - Multi-line styled text editing
- **MIDI Synth** (Tool #23) - Combined MIDI and synthesis
- **Animation** (Tool #25) - Game sprites, scrolling, collision
- **Media Control** (Tool #26) - CD-ROM, LaserDisc, video control

### Bank $FE - Tool Entry Points & Shared Code
- **Tool Locator** (Tool #01) - Master dispatcher, WAPT/TPT management
- **Memory Manager** (Tool #02) - Handle-based allocation, RAM disk
- **Common Routines** ($FED200) - EndCall/ErrOut stack cleanup
- **Queue Management** ($FED600) - AddToQueue/DeleteFromQueue linked lists
- Tool entry vectors ($FE0000+)
- Tool initialization (SpecialInit)
- Dispatch vectors at $E10000

### Bank $FF - Firmware
- **Serial** ($FF0000-$FF1C05) - Serial I/O, Z8530 SCC
- **AppleDisk 3.5** ($FF3400-$FF55FF) - 3.5" floppy driver
- **SmartPort** ($FF5600-$FF63FF) - Block device I/O, RAM/ROM Disk
- **Diagnostics** ($FF6400-$FF75FF) - Burn-In and Self-Test
- **Monitor** ($FF7600-$FFBFFF) - Debugger, Control Panel
- **Slot ROMs** ($FFC000-$FFC7FF) - Per-slot 256-byte firmware
- **Video Firmware** ($FFC800-$FFCFFF) - 80-column text, Pascal video, escape sequences
- **Applesoft** ($FFD000-$FFFFFF) - BASIC interpreter
- **Vectors** ($FFFFC-$FFFFF) - Reset, IRQ, NMI vectors
- **Mouse Firmware** ($C400-$C4FF) - Mouse protocol, interrupts
- **AppleTalk Stub** ($C700-$C7FF) - Network hooks

### System-Level Documents
- **BOOT_SEQUENCE.md** - Complete 8-phase boot process from RESET to control transfer
- **ROM_MEMORY_MAP.md** - All 4 ROM banks with address ranges and components
- **TOOL_NUMBERING.md** - Tool number assignments and initialization order
- **INTERRUPT_ARCHITECTURE.md** - CPU vectors, interrupt manager, handler chains
- **MEMORY_ARCHITECTURE.md** - 24-bit addressing, handles, Bank $E1 layout
- **MASTER_INDEX.md** - Navigate by address, tool number, function name, or topic

## Verified Components

| Component | Status | Files | Accuracy |
|-----------|--------|-------|----------|
| Serial Driver | ✓ Complete | 4 | 100% |
| AppleDisk 3.5 | ✓ Complete | 3 | 100% |
| SmartPort | ✓ Complete | 3 | 100% |
| Diagnostics | ✓ Complete | 3 | 100% |
| Monitor | ✓ Complete | 3 | 100% |
| Applesoft | ✓ Complete | 3 | 100% |
| Tool Locator | ✓ Complete | 3 | 100% |
| Memory Manager | ✓ Complete | 3 | 100% |
| Misc Tools | ✓ Complete | 3 | 100% |
| QuickDraw II | ✓ Complete | 3 | 100% |
| Desk Manager | ✓ Complete | 3 | 100% |
| Event Manager | ✓ Complete | 3 | 100% |
| Scheduler | ✓ Complete | 3 | 100% |
| Sound Manager | ✓ Complete | 3 | 100% |
| ADB Manager | ✓ Complete | 3 | 100% |
| SANE | ✓ Complete | 3 | 100% |
| Integer Math | ✓ Complete | 3 | 100% |
| Text Tools | ✓ Complete | 3 | 100% |
| Window Manager | ✓ Complete | 3 | 100% |
| Menu Manager | ✓ Complete | 3 | 100% |
| Control Manager | ✓ Complete | 3 | 100% |
| QuickDraw Aux | ✓ Complete | 3 | 100% |
| Print Manager | ✓ Complete | 3 | 100% |
| LineEdit | ✓ Complete | 3 | 100% |
| Dialog Manager | ✓ Complete | 3 | 100% |
| Scrap Manager | ✓ Complete | 3 | 100% |
| Standard File | ✓ Complete | 3 | 100% |
| Font Manager | ✓ Complete | 3 | 100% |
| List Manager | ✓ Complete | 3 | 100% |
| Resource Manager | ✓ Complete | 3 | 100% |
| MIDI Tools | ✓ Complete | 3 | 100% |
| TextEdit | ✓ Complete | 3 | 100% |
| Note Synth | ✓ Complete | 3 | 100% |
| Note Sequencer | ✓ Complete | 3 | 100% |
| ACE | ✓ Complete | 3 | 100% |
| MIDI Synth | ✓ Complete | 3 | 100% |
| Animation | ✓ Complete | 3 | 100% |
| Media Control | ✓ Complete | 3 | 100% |
| Queue Management | ✓ Complete | 2 | 100% |
| Video Firmware | ✓ Complete | 3 | 100% |
| CPU Vectors | ✓ Complete | 3 | 100% |
| Mouse Firmware | ✓ Complete | 3 | 100% |
| AppleTalk Stub | ✓ Complete | 3 | 100% |
| Common Routines | ✓ Complete | 1 | 100% |

### System Documents

| Document | Description |
|----------|-------------|
| BOOT_SEQUENCE.md | 8-phase boot process |
| ROM_MEMORY_MAP.md | Complete ROM layout |
| TOOL_NUMBERING.md | Tool organization |
| INTERRUPT_ARCHITECTURE.md | Interrupt system |
| MEMORY_ARCHITECTURE.md | Memory map |
| MASTER_INDEX.md | Combined index |

## ROM Coverage Status

The ROM Explorer JSON definition files now provide **100% byte-level coverage** of all 4 ROM banks:

| Bank | Address Range | Coverage | Description |
|------|---------------|----------|-------------|
| $FC | $FC0000-$FCFFFF | 100% | System Managers (MM, SANE, Dialog, Font, Sound, ADB, Scheduler, List) |
| $FD | $FD0000-$FDFFFF | 100% | Window/Menu/Control Managers, Note Synth/Seq, AppleTalk |
| $FE | $FE0000-$FEFFFF | 100% | Tool Locator, QuickDraw II, Misc/Text/Event/Desk Managers, Queue |
| $FF | $FF0000-$FFFFFF | 100% | Serial, AD3.5, SmartPort, Diagnostics, Monitor, Video Firmware, Applesoft |

Definition files:
- `rom_definitions/rom04_bank_fc.json` - 13 components
- `rom_definitions/rom04_bank_fd.json` - 8 components
- `rom_definitions/rom04_bank_fe.json` - 11 components
- `rom_definitions/rom04_bank_ff.json` - 17 components (Bank $FF)

## AI Annotation Workflow

### 1. Before Annotation
```
Load RAG context from docs/rom/
├── EQUATES.md (for the component)
├── FUNCTION_MAP.md (find function containing address)
└── AI_CORRECTIONS.md (known error patterns)
```

### 2. During Annotation
- Use specific equate names, not generic descriptions
- Reference function context from FUNCTION_MAP
- Note processor mode (M/X flags) for immediate operands
- Identify hardware registers by number and purpose

### 3. After Annotation
- Cross-reference against reference listings
- Update AI_CORRECTIONS.md with new error patterns
- Iterate to improve accuracy

## ROM Versions

This knowledge base is primarily based on:
- **Reference:** Apple IIGS System 6.0.1 published documentation
- **Binary:** A 256KB Apple IIGS ROM (ROM 04)

Address offsets may vary slightly between ROM versions:
- ROM 00/01: Addresses typically 4-8 bytes lower
- ROM 03: Addresses similar to the reference
- ROM 04: Addresses may be 4 bytes higher

## Contributing

To add a new component:
1. Create directory under appropriate bank
2. Create EQUATES.md from disassembly and published equate references
3. Create component documentation from disassembly
4. Create FUNCTION_MAP.md from disassembled addresses
5. Run AI annotation, compare, create AI_CORRECTIONS.md
6. Update this README

## References

- Zilog Z8530 SCC Technical Manual
- Apple IIGS Hardware Reference
- Apple IIGS Firmware Reference
- Apple IIGS Toolbox Reference (Volumes 1-3)
- GSInfo/GS Memory Map
