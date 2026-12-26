# LineEdit - Bank $FC Technical Reference

| Property | Value |
|----------|-------|
| Component | LineEdit - Bank $FC Technical Reference |
| Tool Number | $14 |
| Address Range | $FC5000 - $FC5FFF |
| Size | 4,096 bytes |
| ROM Versions | ROM 01/03/04 compatible |
| Source Files | `GSToolbox/LineEdit/le.asm` |


Source: `GSToolbox/LineEdit/le.asm`
ROM Address: $FC6000 - $FC6FFF (4KB)
Tool Number: $14
Version: ROM 01/03/04 compatible

## Overview

LineEdit provides single-line text editing capabilities for dialog boxes and simple input fields, handling cursor movement, text selection, clipboard operations, and keyboard input.

**Key Capabilities:**
- Single-line text editing with cursor
- Text selection and highlighting
- Cut, copy, paste via Scrap Manager
- Arrow key navigation and word jumps
- Configurable maximum length
- Password masking mode

## Historical Context: The Dialog Input Field (1986)

### Before LineEdit: Modal Prompts

Early computers used full-screen line input:

```
Apple II ProDOS:                      IIGS with LineEdit:
┌─────────────────────────┐           ┌─────────────────────────────┐
│                         │           │ ┌─────────────────────────┐ │
│ ENTER FILENAME:         │           │ │ Save document as:       │ │
│ >_                      │           │ ├─────────────────────────┤ │
│                         │           │ │ │My Document.txt      │ │ │
│                         │           │ │ └─────────────────────┘ │ │
│                         │           │ │  [ Cancel ] [ Save ]    │ │
└─────────────────────────┘           │ └─────────────────────────┘ │
   Full screen, no editing              GUI dialog, full editing
```

### Integration with Dialog Manager

LineEdit items are managed by the Dialog Manager but use the LineEdit tool for actual text editing:

```
Dialog Manager                LineEdit Tool
┌──────────────┐             ┌──────────────┐
│ Dialog Item  │──creates───►│ LE Record    │
│ type=$11     │             │ (text field) │
└──────────────┘             └──────────────┘
       │                            │
       │ events                     │ editing
       ▼                            ▼
┌──────────────┐             ┌──────────────┐
│ ModalDialog  │──delegates─►│ LEKey        │
│              │             │ LEClick      │
└──────────────┘             └──────────────┘
```

## LE Record Structure

Each LineEdit field is represented by a 32-byte record:

```
Offset  Size  Name         Description
------  ----  -----------  --------------------------------
$00     4     leNext       Pointer to next LE record (list)
$04     4     leHandle     Handle to text data
$08     4     leMaxChars   Maximum characters allowed
$0C     4     leRect       Bounding rectangle (4 words)
$14     2     leSelStart   Selection start offset
$16     2     leSelEnd     Selection end offset (=start if no selection)
$18     2     leLineHite   Line height in pixels
$1A     2     leFlags      LE flags (password, active, etc.)
$1C     4     lePort       GrafPort for drawing
```

## LE Flags

| Bit | Mask | Name | Description |
|-----|------|------|-------------|
| 0 | $0001 | leActive | Field is active (has focus) |
| 1 | $0002 | lePassword | Display bullets instead of text |
| 2 | $0004 | leReadOnly | Disallow editing |
| 3 | $0008 | leNoBorder | Don't draw 3D border |
| 4 | $0010 | leLeftJust | Left-justify text (default) |
| 5 | $0020 | leCenter | Center text |
| 6 | $0040 | leRightJust | Right-justify text |
| 7 | $0080 | leAutoScroll | Scroll when text exceeds width |

## API Reference

### Initialization

#### LEBootInit ($0114) - ROM-only
Initialize LineEdit during cold boot.
**Never call from applications.**

#### LEStartUp ($0214)
Initialize LineEdit for application use.
```
Input:  Stack - User ID (word)
               Direct page address (word)
Output: A = error code
```

#### LEShutDown ($0314)
Release LineEdit resources.
```
Input:  None
Output: A = error code
```

### Record Management

#### LENew ($0914)
Create a new LineEdit field.
```
Input:  Stack - Rectangle pointer (long)
               Max length (word)
               Initial text (long, Pascal string or NULL)
               Flags (word)
               GrafPort (long)
               Space for result (long)
Output: Stack - LE record handle (long)
        A = error code
```

#### LEDispose ($0A14)
Dispose of a LineEdit field.
```
Input:  Stack - LE record handle (long)
Output: A = error code
```

### Text Access

#### LEGetText ($0B14)
Get pointer to text data.
```
Input:  Stack - LE record handle (long)
               Space for result (long)
Output: Stack - Text handle (long)
```

#### LESetText ($0C14)
Set the field's text content.
```
Input:  Stack - LE record handle (long)
               Text (long, Pascal string)
Output: A = error code
```

#### LEGetTextLen ($0D14)
Get current text length.
```
Input:  Stack - LE record handle (long)
               Space for result (word)
Output: Stack - Length (word)
```

### Editing Operations

#### LEKey ($0E14)
Process a keystroke.
```
Input:  Stack - LE record handle (long)
               Key code (word)
               Modifiers (word)
Output: A = error code
```

#### LEClick ($0F14)
Process a mouse click.
```
Input:  Stack - LE record handle (long)
               Mouse point (long)
               Modifiers (word)
Output: A = error code
```

#### LECut ($1014)
Cut selection to scrap.
```
Input:  Stack - LE record handle (long)
Output: A = error code
```

#### LECopy ($1114)
Copy selection to scrap.
```
Input:  Stack - LE record handle (long)
Output: A = error code
```

#### LEPaste ($1214)
Paste from scrap.
```
Input:  Stack - LE record handle (long)
Output: A = error code
```

#### LEDelete ($1314)
Delete selection.
```
Input:  Stack - LE record handle (long)
Output: A = error code
```

### Selection Management

#### LESetSelect ($1414)
Set selection range.
```
Input:  Stack - LE record handle (long)
               Start offset (word)
               End offset (word)
Output: A = error code
```

#### LEGetSelect ($1514)
Get selection range.
```
Input:  Stack - LE record handle (long)
               Space for start (word)
               Space for end (word)
Output: Stack - Start, End offsets
```

### Display

#### LEActivate ($1614)
Activate field (show cursor).
```
Input:  Stack - LE record handle (long)
Output: A = error code
```

#### LEDeactivate ($1714)
Deactivate field (hide cursor).
```
Input:  Stack - LE record handle (long)
Output: A = error code
```

#### LEUpdate ($1814)
Redraw the field.
```
Input:  Stack - LE record handle (long)
Output: A = error code
```

#### LEIdle ($1914)
Blink cursor (call periodically).
```
Input:  Stack - LE record handle (long)
Output: A = error code
```

## Keyboard Handling

LineEdit responds to these keys:

| Key | Action |
|-----|--------|
| Left Arrow | Move cursor left |
| Right Arrow | Move cursor right |
| Option+Left | Move word left |
| Option+Right | Move word right |
| Command+Left | Move to start |
| Command+Right | Move to end |
| Backspace | Delete char before cursor |
| Delete | Delete char after cursor |
| Shift+Arrow | Extend selection |
| Command+A | Select all |
| Command+X | Cut |
| Command+C | Copy |
| Command+V | Paste |

## Common Usage Patterns

### Creating an Input Field

```asm
; Create a text input field
        PushLong #FieldRect     ; Bounding rectangle
        PushWord #64            ; Max 64 characters
        PushLong #InitialText   ; Initial text (or 0)
        PushWord #leLeftJust    ; Flags
        PushLong MyPort         ; GrafPort
        PushLong #0             ; Space for result
        _LENew
        PullLong MyLEHandle

; Activate it
        PushLong MyLEHandle
        _LEActivate
```

### Processing Events

```asm
; In your event loop
        LDA EventWhat
        CMP #keyDownEvt
        BNE @notKey
        PushLong MyLEHandle
        PushWord EventMessage   ; Key code
        PushWord EventModifiers
        _LEKey
        BRA @done

@notKey CMP #mouseDownEvt
        BNE @done
        PushLong MyLEHandle
        PushLong EventWhere     ; Mouse point
        PushWord EventModifiers
        _LEClick

@done
```

### Getting the Result

```asm
; Get entered text
        PushLong MyLEHandle
        PushLong #0             ; Space for handle
        _LEGetText
        PullLong TextHandle

; Dereference and use
        LDA [TextHandle]
        STA TextPtr
        LDY #2
        LDA [TextHandle],Y
        STA TextPtr+2
        ; TextPtr now points to Pascal string
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $1401 | leBadRec | Invalid LE record |
| $1402 | leNotActive | Field not active |
| $1403 | leTextFull | Maximum length reached |
| $1404 | leNoSelection | No text selected |

## Historical Notes

LineEdit was designed for simplicity:

1. **Single Line Only**: For multi-line, use TextEdit (Tool $22)
2. **Dialog Focus**: Optimized for dialog box use cases
3. **Scrap Integration**: Seamless clipboard support via Scrap Manager
4. **Resource Binding**: Dialog items can define LE fields declaratively