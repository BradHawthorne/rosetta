# LineEdit Function Address Map

| Property | Value |
|----------|-------|
| Component | LineEdit Function Address Map |
| Tool Number | $14 |
| Address Range | $FC5000 - $FC5FFF |
| Size | 4,096 bytes |


ROM: Apple IIGS ROM
Tool Number: $14

## Dispatch Entry

| Address | Label | Description |
|---------|-------|-------------|
| $E11400 | LE_DISPATCH | LineEdit toolbox dispatch |

## Boot/Startup Functions ($FC6000-$FC61FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC6000 | LEBootInit | $0114 | Cold boot initialization |
| $FC6020 | LEStartUp | $0214 | Initialize for application |
| $FC6060 | AllocLEGlobals | - | Allocate global workspace |
| $FC60A0 | LEShutDown | $0314 | Release resources |
| $FC60E0 | FreeLEGlobals | - | Free global workspace |
| $FC6100 | LEVersion | $0414 | Return version |
| $FC6120 | LEReset | $0514 | Reset LineEdit |
| $FC6140 | LEStatus | $0614 | Return status |

## Record Management ($FC6200-$FC63FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC6200 | LENew | $0914 | Create new LE field |
| $FC6220 | AllocLERec | - | Allocate LE record |
| $FC6260 | InitLERec | - | Initialize record fields |
| $FC62A0 | AllocTextHandle | - | Allocate text storage |
| $FC62E0 | LEDispose | $0A14 | Dispose LE field |
| $FC6320 | FreeLERec | - | Free LE record |
| $FC6360 | FreeTextHandle | - | Free text storage |

## Text Access ($FC6400-$FC65FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC6400 | LEGetText | $0B14 | Get text handle |
| $FC6440 | LESetText | $0C14 | Set text content |
| $FC6480 | CopyTextIn | - | Copy text to field |
| $FC64C0 | LEGetTextLen | $0D14 | Get text length |
| $FC6500 | LEGetTextPtr | - | Get dereferenced pointer |

## Input Processing ($FC6600-$FC69FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC6600 | LEKey | $0E14 | Process keystroke |
| $FC6620 | HandleArrow | - | Process arrow keys |
| $FC6660 | HandleBackspace | - | Delete backward |
| $FC66A0 | HandleDelete | - | Delete forward |
| $FC66E0 | HandleChar | - | Insert character |
| $FC6720 | CheckMaxLength | - | Enforce max length |
| $FC6760 | LEClick | $0F14 | Process mouse click |
| $FC6780 | CalcClickOffset | - | Convert point to offset |
| $FC67C0 | HandleShiftClick | - | Extend selection |
| $FC6800 | HandleDrag | - | Track selection drag |
| $FC6840 | HandleDoubleClick | - | Select word |

## Clipboard Operations ($FC6A00-$FC6BFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC6A00 | LECut | $1014 | Cut to scrap |
| $FC6A40 | LECopy | $1114 | Copy to scrap |
| $FC6A80 | CopyToScrap | - | Write to Scrap Manager |
| $FC6AC0 | LEPaste | $1214 | Paste from scrap |
| $FC6B00 | GetFromScrap | - | Read from Scrap Manager |
| $FC6B40 | LEDelete | $1314 | Delete selection |
| $FC6B80 | RemoveSelection | - | Remove selected text |
| $FC6BC0 | LEFromScrap | $1B14 | Get text scrap |
| $FC6C00 | LEToScrap | $1C14 | Put text scrap |

## Selection Management ($FC6C40-$FC6DFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC6C40 | LESetSelect | $1414 | Set selection range |
| $FC6C80 | ValidateSelection | - | Clamp to text bounds |
| $FC6CC0 | LEGetSelect | $1514 | Get selection range |
| $FC6D00 | HasSelection | - | Check if text selected |
| $FC6D40 | SelectAll | - | Select entire field |
| $FC6D80 | SelectWord | - | Select word at offset |
| $FC6DC0 | FindWordBounds | - | Find word boundaries |

## Display ($FC6E00-$FC6FFF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC6E00 | LEActivate | $1614 | Activate field |
| $FC6E40 | ShowCursor | - | Display insertion cursor |
| $FC6E80 | LEDeactivate | $1714 | Deactivate field |
| $FC6EC0 | HideCursor | - | Hide insertion cursor |
| $FC6F00 | LEUpdate | $1814 | Redraw field |
| $FC6F20 | DrawBorder | - | Draw 3D border |
| $FC6F40 | DrawText | - | Draw field text |
| $FC6F60 | DrawSelection | - | Draw selection highlight |
| $FC6F80 | DrawCursor | - | Draw insertion cursor |
| $FC6FA0 | LEIdle | $1914 | Blink cursor |
| $FC6FC0 | ToggleCursor | - | XOR cursor on/off |
| $FC6FE0 | LEScroll | $1A14 | Scroll text in field |

## Word Navigation

```asm
; FindWordBounds: Find word at offset
; Input: Y = character offset
; Output: leSelStart/leSelEnd set to word bounds
FindWordBounds  PROC
                ; Scan backward to word start
                LDA #' '
@back           DEY
                BMI @foundStart
                CMP (TextPtr),Y
                BNE @back
@foundStart     INY
                STY leSelStart

                ; Scan forward to word end
@fwd            INY
                CPY TextLen
                BCS @foundEnd
                CMP (TextPtr),Y
                BNE @fwd
@foundEnd       STY leSelEnd
                RTS
                ENDP
```

## Calling Convention

Standard toolbox calling convention:

**Example - Create LE field:**
```asm
        PushLong #InputRect     ; Rectangle
        PushWord #32            ; Max 32 chars
        PushLong #0             ; No initial text
        PushWord #leLeftJust    ; Flags
        PushLong MyPort         ; GrafPort
        PushLong #0             ; Space for handle
        LDX #$0914              ; _LENew
        JSL $E10000
        PullLong MyLEHandle
        BCS @Error
```

**Example - Process key:**
```asm
        PushLong MyLEHandle
        PushWord KeyCode
        PushWord Modifiers
        LDX #$0E14              ; _LEKey
        JSL $E10000
```
