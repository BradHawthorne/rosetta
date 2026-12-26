# Dialog Manager - Bank $FC Technical Reference

| Property | Value |
|----------|-------|
| Component | Dialog Manager - Bank $FC Technical Reference |
| Tool Number | $15 |
| Address Range | $FC6000 - $FC7FFF |
| Size | 8,192 bytes |
| ROM Versions | ROM 01/03/04 compatible |
| Source Files | `GSToolbox/DialogMgr/dialog.asm` |


Source: `GSToolbox/DialogMgr/dialog.asm`
ROM Address: $FC7000 - $FC8FFF (8KB)
Tool Number: $15
Version: ROM 01/03/04 compatible

## Overview

The Dialog Manager provides facilities for creating and managing dialog boxes—modal and modeless windows containing controls, text, and user input fields for application-user interaction.

**Key Capabilities:**
- Modal and modeless dialog creation
- Standard dialog items (buttons, checkboxes, text, icons)
- Automatic event handling for modal dialogs
- LineEdit integration for text input
- Alert boxes (Stop, Note, Caution)
- Resource-based dialog templates

## Historical Context: The Dialog Box Revolution (1984-1986)

### Before Dialogs: Command-Line Prompts

Early computers used sequential prompts:

```
Apple II ProDOS (1983):              IIGS Dialog (1986):
┌─────────────────────────┐          ┌──────────────────────────────┐
│ PREFIX: /DISK1          │          │ ┌────────────────────────────┐│
│ DELETE FILE: MYFILE     │          │ │      ⚠ Warning            ││
│ ARE YOU SURE? (Y/N): _  │          │ │                            ││
│                         │          │ │ Delete "MyFile"?           ││
│                         │          │ │                            ││
│                         │          │ │   [ Cancel ] [ Delete ]    ││
│                         │          │ └────────────────────────────┘│
└─────────────────────────┘          └──────────────────────────────┘
   Sequential, no undo                  Visual, Cancel available
```

### The Modal vs Modeless Distinction

```
Modal Dialog:                        Modeless Dialog:
┌──────────────────────┐             ┌──────────────────────┐
│ Must be dismissed    │             │ Stays open           │
│ before continuing    │             │ while working        │
│                      │             │                      │
│ Example: "Save As"   │             │ Example: "Find"      │
│ Blocks application   │             │ Allows app access    │
└──────────────────────┘             └──────────────────────┘
```

## Dialog Architecture

### Dialog Record Structure

```
Offset  Size  Name         Description
------  ----  -----------  --------------------------------
$00     4     dlgWindow    Pointer to dialog's window
$04     4     dlgItems     Pointer to item list
$08     2     dlgDefItem   Default button item number
$0A     2     dlgCancelItem Cancel button item number (or 0)
$0C     4     dlgDrawProc  Custom draw procedure (or 0)
$0E     2     dlgFlags     Dialog flags
$10     4     dlgRefCon    Application-defined value
```

### Dialog Item Structure

Each item in the dialog has this structure:

```
Offset  Size  Name         Description
------  ----  -----------  --------------------------------
$00     4     itmNext      Pointer to next item
$04     8     itmRect      Item rectangle (4 words)
$0C     2     itmType      Item type code
$0E     2     itmValue     Current value (checkboxes, etc.)
$10     4     itmData      Type-specific data (text, icon, etc.)
$14     2     itmFlags     Item flags
```

## Item Types

| Code | Type | Description |
|------|------|-------------|
| $00 | userItem | Custom item (callback) |
| $04 | buttonItem | Push button |
| $05 | checkBox | Checkbox |
| $06 | radioButton | Radio button |
| $07 | ctrlItem | Generic control |
| $08 | resourceCtrl | Resource-defined control |
| $10 | statText | Static text label |
| $11 | editText | Editable text (LineEdit) |
| $12 | iconItem | Icon |
| $20 | picItem | Picture |
| $40 | disableFlag | OR with type to disable |
| $80 | itemDisable | Item is disabled |

## Alert Types

### Standard Alerts

```
Stop Alert (serious):     Note Alert (info):       Caution Alert (warning):
┌──────────────────┐     ┌──────────────────┐     ┌──────────────────┐
│  [X] Stop        │     │  📝 Note         │     │  ⚠ Caution      │
│                  │     │                  │     │                  │
│  The disk is     │     │  Your work has   │     │  Are you sure    │
│  full.           │     │  been saved.     │     │  you want to     │
│                  │     │                  │     │  quit?           │
│     [ OK ]       │     │     [ OK ]       │     │ [Cancel] [ OK ]  │
└──────────────────┘     └──────────────────┘     └──────────────────┘
```

## API Reference

### Initialization

#### DialogBootInit ($0115) - ROM-only
Initialize Dialog Manager during cold boot.
**Never call from applications.**

#### DialogStartUp ($0215)
Initialize Dialog Manager for application use.
```
Input:  Stack - User ID (word)
Output: A = error code
```

#### DialogShutDown ($0315)
Release Dialog Manager resources.
```
Input:  None
Output: A = error code
```

### Dialog Creation

#### NewModalDialog ($0915)
Create a modal dialog.
```
Input:  Stack - Bounding rect pointer (long)
               Visible (word)
               RefCon (long)
               Space for result (long)
Output: Stack - Dialog pointer (long)
        A = error code
```

#### NewModelessDialog ($0A15)
Create a modeless dialog.
```
Input:  Stack - Bounding rect pointer (long)
               Title (long, Pascal string)
               Visible (word)
               RefCon (long)
               Behind window (long)
               Space for result (long)
Output: Stack - Dialog pointer (long)
        A = error code
```

#### GetNewDialog ($0B15)
Create dialog from resource template.
```
Input:  Stack - Template resource ID (long)
               Space for result (long)
Output: Stack - Dialog pointer (long)
        A = error code
```

#### CloseDialog ($0C15)
Close and dispose a dialog.
```
Input:  Stack - Dialog pointer (long)
Output: A = error code
```

### Dialog Item Management

#### GetDItemValue ($0D15)
Get item value (checkbox state, etc.).
```
Input:  Stack - Dialog pointer (long)
               Item number (word)
               Space for result (word)
Output: Stack - Item value (word)
```

#### SetDItemValue ($0E15)
Set item value.
```
Input:  Stack - Dialog pointer (long)
               Item number (word)
               Value (word)
Output: A = error code
```

#### GetDItemText ($0F15)
Get text from editText or statText item.
```
Input:  Stack - Dialog pointer (long)
               Item number (word)
               Buffer pointer (long)
Output: A = error code
```

#### SetDItemText ($1015)
Set text for editText or statText item.
```
Input:  Stack - Dialog pointer (long)
               Item number (word)
               Text pointer (long, Pascal string)
Output: A = error code
```

### Modal Dialog Event Loop

#### ModalDialog ($1115)
Run modal dialog event loop.
```
Input:  Stack - Filter procedure (long, or 0)
               Space for result (word)
Output: Stack - Item number hit (word)
        A = error code

Returns when user clicks button or filter returns TRUE.
Default button: Return key, outlined
Cancel button: Esc/Cmd+. key
```

#### IsDialogEvent ($1215)
Check if event belongs to a dialog.
```
Input:  Stack - Event record pointer (long)
               Space for result (word)
Output: Stack - Boolean result (word)
```

#### DialogSelect ($1315)
Handle event for modeless dialog.
```
Input:  Stack - Event record pointer (long)
               Dialog pointer variable (long)
               Item number variable (long)
               Space for result (word)
Output: Stack - Event handled (word)
        Variables updated
```

### Alerts

#### Alert ($1415)
Display alert from template resource.
```
Input:  Stack - Alert template ID (word)
               Filter proc (long, or 0)
               Space for result (word)
Output: Stack - Item number hit (word)
```

#### StopAlert ($1515)
Display stop alert (serious error).
```
Input:  Stack - Alert template ID (word)
               Filter proc (long, or 0)
               Space for result (word)
Output: Stack - Item number hit (word)
```

#### NoteAlert ($1615)
Display note alert (information).
```
Input:  Stack - Alert template ID (word)
               Filter proc (long, or 0)
               Space for result (word)
Output: Stack - Item number hit (word)
```

#### CautionAlert ($1715)
Display caution alert (warning).
```
Input:  Stack - Alert template ID (word)
               Filter proc (long, or 0)
               Space for result (word)
Output: Stack - Item number hit (word)
```

## Filter Procedure

Modal dialogs can have a filter procedure to intercept events:

```asm
; Filter procedure prototype
; Input: A = Event record pointer (low)
;        X = Event record pointer (high)
;        Y = Dialog pointer (pushed)
; Output: A = item number if handled (0 = not handled)
;         Carry set if event consumed

MyFilter        PROC
                PHY
                PHX
                PHA
                ; Check event type
                LDA [EventPtr]      ; EventWhat
                CMP #keyDownEvt
                BNE @notKey

                ; Handle special keys...

@notKey         LDA #0              ; Not handled
                CLC
                PLX
                PLY
                RTL
                ENDP
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $1501 | dlgBadDialog | Invalid dialog pointer |
| $1502 | dlgBadItem | Invalid item number |
| $1503 | dlgNoItem | Item not found |
| $1504 | dlgNoDialog | No dialog open |

## Common Usage Patterns

### Simple Modal Dialog

```asm
; Create and run a modal dialog
        PushLong #DialogRect
        PushWord #TRUE          ; Visible
        PushLong #0             ; RefCon
        PushLong #0             ; Space for result
        _NewModalDialog
        PullLong DialogPtr

; Add items (usually via resource)
        ; ... add buttons, text, etc.

; Run the dialog
@loop   PushLong #0             ; No filter
        PushWord #0             ; Space for item
        _ModalDialog
        PullWord ItemHit
        CMP #okButton
        BEQ @ok
        CMP #cancelButton
        BEQ @cancel
        BRA @loop

@ok     ; Handle OK
@cancel ; Close dialog
        PushLong DialogPtr
        _CloseDialog
```

## Historical Notes

The Dialog Manager design came directly from the Macintosh Toolbox:

1. **Item List Format**: Compatible with Mac DITL resources
2. **Alert Sound**: Alerts play system beep
3. **Default Button**: Outlined with rounded rect, responds to Return
4. **Escape Convention**: Escape/Cmd+. maps to Cancel
5. **Tab Navigation**: Moves between editText items