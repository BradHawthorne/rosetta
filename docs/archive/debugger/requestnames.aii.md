# requestnames.aii

## Purpose

Maps Desk Manager request codes to human-readable names for display in the GSBug debugger. This file was added for GSBug 1.7dx as part of System 6.0.1 development, enabling the debugger to show meaningful names when Desk Manager requests are intercepted.

## What Are Desk Manager Requests?

The GS/OS Desk Manager coordinates Classic Desk Accessories (CDAs) and New Desk Accessories (NDAs) — small utilities that run alongside the main application. Requests are messages sent to desk accessories telling them to perform actions:

```
  Application                    Desk Manager                    NDA/CDA
  ═══════════                    ════════════                    ═══════
       │                              │                              │
       │  User opens Apple menu       │                              │
       │─────────────────────────────►│                              │
       │                              │  Request: OpenDA             │
       │                              │─────────────────────────────►│
       │                              │                              │
       │                              │  Request: RunDA (event loop) │
       │                              │─────────────────────────────►│
       │                              │                              │
       │  User closes DA              │                              │
       │─────────────────────────────►│                              │
       │                              │  Request: CloseDA            │
       │                              │─────────────────────────────►│
```

GSBug's request break feature (`RB` command) lets developers set breakpoints that trigger when specific Desk Manager requests occur — useful for debugging NDAs.

## Structure

### GetRequestName PROC

Performs forward lookup: given a request code, returns a pointer to the corresponding name CString.

- Uses the same table-lookup approach as `toolnames.aii`.
- Returns a pointer to `UnkStr` for unrecognized request codes.

### GetRequestNumber PROC

Performs reverse lookup: given a name string, returns the corresponding request code.

- Supports the `RB _RequestName` command syntax in GSBug (set a request break by symbolic name).

### Request Tables

Same format as the tool name tables: uses the `ToolCall` macro pattern for consistency across the debugger's name-lookup modules. Each table has a word-size count followed by word-size pointers to CStrings.

## Requests Covered

Complete list of Desk Manager requests:

| Code | Name | Description |
|------|------|-------------|
| $01 | OpenDA | Open the desk accessory window |
| $02 | CloseDA | Close the desk accessory (DA menu or app switch) |
| $03 | RunDA | Main event loop call (process user input) |
| $04 | PostDAEvent | Application posts an event to the DA |
| $05 | DAEvent | DA receives an event from the application |
| $06 | DiskInserted | Disk insertion notification |
| $07 | Preferences | User selected Preferences menu item |
| $08 | BringToFront | DA window being brought to front |
| $09 | SendBehind | DA window being sent behind others |
| $0A | DATicked | Periodic tick for background processing |
| $0B | DAScreenChanged | Screen mode or resolution changed |
| $0C | DAResumed | DA resumed after being suspended |
| $0D | DACopy | Copy selection to clipboard |
| $0E | DAPaste | Paste from clipboard |
| $0F | DAClear | Clear selection |
| $10 | DAAbout | Display About dialog |
| $11 | DAUndo | Undo last action |
| $12 | DACut | Cut selection to clipboard |

## Shared Resources

This file imports symbols from `toolnames.aii`:

- **UnkStr**: The shared "Unknown" CString used when a request code is not recognized.
- **UnknownStr**: Alternative reference to the same unknown string.

This avoids duplicating the "Unknown" string data across multiple name-lookup modules.

## Key Details

| Attribute | Value |
|-----------|-------|
| Created | 27-Mar-93 by JCM |
| Template | Based on `toolnames.aii` structure |
| GSBug version | 1.7dx (System 6.0.1) |
| Command syntax | `RB _RequestName` |

## Design Notes

- Created from `toolnames.aii` as a template, maintaining the same macro usage and table layout for consistency.
- By sharing `UnkStr` from `toolnames.aii` rather than defining its own, this module keeps the binary smaller and ensures a single canonical "Unknown" string.
- The `ToolCall` macro is reused even though these are not tool calls -- the macro simply generates labeled CStrings with an encoded numeric label, which works equally well for request codes.

## File Statistics

- Original: 593 lines
