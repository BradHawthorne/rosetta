# LineEdit Equates (Tool #14)

| Property | Value |
|----------|-------|
| Component | LineEdit Equates (Tool #14) |
| Tool Number | $14 (20) |
| Address Range | $FC5000 - $FC5FFF |
| Size | 4,096 bytes |
| ROM Versions | 3.04 |
| Source Files | `GSToolbox/LineEdit/` |


Source: `GSToolbox/LineEdit/`
Version: 3.04
Tool Number: $14 (20)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| LEToolNum | $14 | Tool set number (20) |
| LEVerNum | $0304 | Version 3.04 |
| MaxChars | 256 | Maximum characters per line |
| LERecSize | $3C | LineEdit record size |

## LineEdit Record Structure

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | leLineHandle | 4 | Handle to text data |
| $04 | leLength | 2 | Current text length |
| $06 | leMaxLength | 2 | Maximum allowed length |
| $08 | leDestRect | 8 | Destination rectangle |
| $10 | leViewRect | 8 | Visible view rectangle |
| $18 | lePort | 4 | Pointer to GrafPort |
| $1C | leLineHite | 2 | Line height in pixels |
| $1E | leBaseHite | 2 | Baseline height |
| $20 | leSelStart | 2 | Selection start position |
| $22 | leSelEnd | 2 | Selection end position |
| $24 | leActFlg | 2 | Active flag |
| $26 | leCarAct | 2 | Caret active flag |
| $28 | leCarOn | 2 | Caret visible flag |
| $2A | leCarTime | 4 | Caret blink timer |
| $2E | leHiliteHook | 4 | Custom highlight routine |
| $32 | leCaretHook | 4 | Custom caret routine |
| $36 | leJust | 2 | Text justification |
| $38 | lePWChar | 2 | Password character (0=none) |
| $3A | leHScrollPos | 2 | Horizontal scroll position |

## Zero Page Variables

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | TempWord1 | 2 | Temporary word |
| $02 | TempWord2 | 2 | Temporary word |
| $04 | TempPtr1 | 4 | Temporary pointer |
| $08 | TempPtr2 | 4 | Temporary pointer |
| $0C | SavePort | 4 | Saved GrafPort |
| $10 | SaveClip | 4 | Saved clip region |
| $14 | TextPtr | 4 | Text data pointer |
| $18 | TextLength | 2 | Text length |
| $1A | RecHandle | 4 | LineEdit record handle |
| $1E | RecPtr | 4 | LineEdit record pointer |
| $22 | LineHandle | 4 | Text handle |
| $26 | LinePtr | 4 | Text pointer |
| $2A | ScrapHandle | 4 | Scrap handle |
| $2E | ScrapLength | 2 | Scrap length |
| $30 | StartPtr | 4 | Start pointer |
| $34 | DispStart | 2 | Display start |
| $36 | DispEnd | 2 | Display end |
| $38 | WordStart | 2 | Word start for selection |
| $3A | WordEnd | 2 | Word end for selection |
| $3C | SelPoint | 4 | Selection point |
| $40 | SelRect | 8 | Selection rectangle |
| $48 | ClickLoc | 2 | Click location |
| $4A | ClickTime | 4 | Click time |
| $4E | DoubleTime | 4 | Double-click threshold |
| $50 | DoubleClick | 2 | Double-click flag |
| $52 | RevFlag | 2 | Reverse flag |
| $54 | ErrFlag | 2 | Error flag |
| $56 | TheChar | 2 | Current character |
| $58 | Mods | 2 | Modifier keys |

## Justification Values

| Value | Name | Description |
|-------|------|-------------|
| 0 | leftJust | Left justified |
| 1 | centerJust | Center justified |
| $FFFF | rightJust | Right justified |

## Password Characters

| Value | Description |
|-------|-------------|
| $00 | No password masking |
| $D7 | Default password character (hollow diamond) |
| $95 | Bullet character |

## Caret Timing

| Name | Value | Description |
|------|-------|-------------|
| CaretTime | 32 | Caret blink rate (ticks) |

## Selection State

```
Selection Encoding:
  leSelStart == leSelEnd: Insertion point
  leSelStart < leSelEnd:  Selection range
  leSelStart > leSelEnd:  Invalid (normalized)
```

## Active Flags

| Value | Name | Description |
|-------|------|-------------|
| 0 | leInactive | LineEdit is inactive |
| $FFFF | leActive | LineEdit is active |

## Hook Procedure Types

### Highlight Hook

```
Highlight Hook:
  Called to draw selection highlight

  Input:
    Pointer to rectangle
    Highlight state

  Default:
    XOR inversion
```

### Caret Hook

```
Caret Hook:
  Called to draw/hide caret

  Input:
    Caret position
    Show/hide flag

  Default:
    XOR vertical line
```

## Scrap Type

| Value | Name | Description |
|-------|------|-------------|
| 0 | textScrap | Text scrap type |

## DefProc Messages

| Value | Name | Description |
|-------|------|-------------|
| 0 | drawCtl | Draw the control |
| 1 | calcCRect | Calculate content rect |
| 2 | testCtl | Hit test |
| 3 | initCtl | Initialize control |
| 4 | dispCtl | Dispose control |
| 5 | posCtl | Position changed |
| 6 | thumbCtl | Thumb setup |
| 7 | dragCtl | Dragging |
| 8 | autoTrack | Auto-tracking |
| 9 | newValue | New value set |
| 10 | setParams | Set min/max |
| 11 | moveCtl | Move control |
| 12 | recSize | Get record size |

## Error Codes ($14xx)

| Value | Name | Description |
|-------|------|-------------|
| $1401 | leInitErr | Duplicate init call |
| $1402 | leResetErr | Can't reset LineEdit |
| $1403 | leActiveErr | LineEdit not active |
| $1404 | leDSErr | Desk scrap too big |

## Control Part Codes

| Value | Name | Description |
|-------|------|-------------|
| 0 | noPart | No part hit |
| 1 | textPart | Text area |

## Keyboard Commands

| Key | Action |
|-----|--------|
| Left Arrow | Move cursor left |
| Right Arrow | Move cursor right |
| Cmd+Left | Move to line start |
| Cmd+Right | Move to line end |
| Delete | Delete backward |
| Fwd Delete | Delete forward |
| Cmd+X | Cut |
| Cmd+C | Copy |
| Cmd+V | Paste |

## System Addresses

| Address | Name | Description |
|---------|------|-------------|
| $E10064 | IncBusyFlg | Increment busy flag |
| $E10068 | DecBusyFlg | Decrement busy flag |

## References

- GSToolbox/LineEdit/le.asm
- GSToolbox/LineEdit/LineEditEquates.asm
- Apple IIGS Toolbox Reference Volume 2