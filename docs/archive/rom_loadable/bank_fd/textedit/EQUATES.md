# TextEdit Equates (Tool #22)

| Property | Value |
|----------|-------|
| Component | TextEdit Equates (Tool #22) |
| Tool Number | $22 (34) |
| ROM Versions | 1.4 |
| Source Files | `GSToolbox/TextEdit/` |


Source: `GSToolbox/TextEdit/`
Version: 1.4
Tool Number: $22 (34)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| TEToolNumber | $22 | Tool set number (34) |
| TEVersionNumber | $0104 | Version 1.4 |
| MinBlockSize | $0800 | 2KB minimum block |
| SplitBlockSize | $1000 | 4KB split threshold |
| MaxBlockSize | $1800 | 6KB maximum block |

## Initial Parameter Flags

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 15 | $8000 | fNotControl | Not a window control |
| 14 | $4000 | fSingleFormat | Single format only |
| 13 | $2000 | fSingleStyle | Single style only |
| 12 | $1000 | fNoWordWrap | Disable word wrap |
| 11 | $0800 | fNoScroll | Disable scrolling |
| 10 | $0400 | fReadOnly | Read-only mode |
| 9 | $0200 | fSmartCutPaste | Smart cut/paste |
| 8 | $0100 | fTabSwitch | Tab switches fields |
| 7 | $0080 | fDrawBounds | Draw boundary box |
| 6 | $0040 | fColorHilight | Color highlighting |
| 5 | $0020 | fGrowRuler | Growable ruler |
| 4 | $0010 | fDisableSelection | Disable selection |
| 3 | $0008 | fDrawInactiveSelc | Draw inactive selection |

## Data Type Masks

| Value | Name | Description |
|-------|------|-------------|
| $07 | dataIsMask | Data type mask |
| $00 | dataIsPString | Pascal string |
| $01 | dataIsCString | C string |
| $02 | dataIsC1Input | C1 input string |
| $03 | dataIsC1Output | C1 output string |
| $04 | dataIsTextBox2 | TextBox2 format |
| $05 | dataIsTextBlock | Text block |

## Text Reference Types

| Value | Name | Description |
|-------|------|-------------|
| $18 | textIsMask | Text reference mask |
| $00 | textIsPointer | Pointer to text |
| $08 | textIsHandle | Handle to text |
| $10 | textIsResource | Resource ID |
| $18 | textIsNewHandle | Allocate new handle |

## Style Reference Types

| Value | Name | Description |
|-------|------|-------------|
| $03 | refIsMask | Reference mask |
| $00 | refIsPointer | Pointer |
| $01 | refIsHandle | Handle |
| $02 | refIsResource | Resource ID |
| $03 | refIsNewHandle | New handle |

## Color Reference Types

| Value | Name | Description |
|-------|------|-------------|
| $0C | colorIsMask | Color reference mask |
| $00 | colorIsPointer | Pointer |
| $04 | colorIsHandle | Handle |
| $08 | colorIsResource | Resource ID |
| $0C | colorIsNewHandle | New handle |

## Selection Style Flags

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 5 | $0020 | fUseFont | Apply font |
| 4 | $0010 | fUseSize | Apply size |
| 3 | $0008 | fUseForeColor | Apply foreground color |
| 2 | $0004 | fUseBackColor | Apply background color |
| 1 | $0002 | fUseUserData | Apply user data |
| 0 | $0001 | fUseAttributes | Apply attributes |

## Style Change Flags

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 6 | $0040 | fReplaceFont | Replace font |
| 5 | $0020 | fReplaceSize | Replace size |
| 4 | $0010 | fReplaceForeColor | Replace foreground |
| 3 | $0008 | fReplaceBackColor | Replace background |
| 2 | $0004 | fReplaceUserData | Replace user data |
| 1 | $0002 | fReplaceAttributes | Replace attributes |
| 0 | $0001 | fSwitchAttributes | Toggle attributes |

## Ruler Flags

| Value | Name | Description |
|-------|------|-------------|
| $8000 | fEqualLineSpacing | Equal line spacing |
| $4000 | fShowInvisibles | Show invisible chars |

## Tab Types

| Value | Name | Description |
|-------|------|-------------|
| 0 | noTabs | No tab stops |
| 1 | equalTabs | Equal-spaced tabs |
| 2 | variableTabs | Variable tab stops |

## Justification Values

| Value | Name | Description |
|-------|------|-------------|
| 0 | leftJust | Left justified |
| 1 | centerJust | Centered |
| 2 | fullJust | Full justification |
| $FFFF | rightJust | Right justified |

## Default Values

| Name | Value | Description |
|------|-------|-------------|
| DefaultTabType | 1 | Equal tabs |
| DefaultTabValue | 64 | Tab spacing (pixels) |
| IndentTop | 2 | Top indent |
| IndentLeft | 6 | Left indent |
| IndentBottom | 2 | Bottom indent |
| IndentRight | 4 | Right indent |

## Keystroke Operations

| Value | Name | Description |
|-------|------|-------------|
| 0 | opNormal | Let TextEdit handle |
| 1 | opNothing | Ignore keystroke |
| 2 | opReplaceText | Replace selection |
| 3 | opMoveCursor | Move cursor |
| 4 | opExtendLeft | Extend selection left |
| 5 | opExtendRight | Extend selection right |
| 6 | opCut | Cut selection |
| 7 | opCopy | Copy selection |
| 8 | opPaste | Paste |
| 9 | opClear | Clear selection |

## Part Codes

| Value | Name | Description |
|-------|------|-------------|
| 130 | Text_Part | Text area |
| 131 | ScrollBar_Part | Scroll bar |
| 132 | GrowBox_Part | Grow box |

## Filter Proc Commands

| Value | Name | Description |
|-------|------|-------------|
| 1 | doEraseRect | Erase rectangle |
| 2 | doEraseBuffer | Erase buffer |
| 3 | doRectChanged | Rectangle changed |
| 4 | doHilightRect | Highlight rectangle |
| 5 | doHilightBuffer | Highlight buffer |

## Block Flags

| Value | Name | Description |
|-------|------|-------------|
| $8000 | fBlockIsDirty | Block modified |

## Super Array Sizes

| Name | Value | Description |
|------|-------|-------------|
| ItemsInSmallBlock | 32 | Small block items |
| ItemsInMediumBlock | 256 | Medium block items |
| ItemsInLargeBlock | 1024 | Large block items |
| SuperItemSize | 8 | Bytes per item |

## Resource Types

| Value | Name | Description |
|-------|------|-------------|
| $8012 | rStyleBlock | Style block |
| $800D | rTEColorTable | Color table |
| $8025 | rTERuler | Ruler |
| $8006 | rPString | Pascal string |
| $801D | rCString | C string |
| $8005 | rC1InputString | C1 input |
| $8023 | rC1OutputString | C1 output |
| $800B | rTextBox2 | Text box |
| $8016 | rTextBlock | Text block |

## Standard Menu Item IDs

| Value | Name | Description |
|-------|------|-------------|
| 250 | UndoItemID | Undo |
| 251 | CutItemID | Cut |
| 252 | CopyItemID | Copy |
| 253 | PasteItemID | Paste |
| 254 | ClearItemID | Clear |

## Scrap Types

| Value | Name | Description |
|-------|------|-------------|
| 0 | textScrap | Text scrap |
| 100 | styleScrap | Style scrap |

## Error Codes ($22xx)

| Value | Name | Description |
|-------|------|-------------|
| $2201 | teAlreadyStarted | Already started |
| $2202 | teNotStarted | Not started |
| $2203 | teInvalidHandle | Invalid handle |
| $2204 | teInvalidVerb | Invalid verb |
| $2205 | teInvalidFlag | Invalid flag |
| $2206 | teInvalidPCount | Invalid param count |
| $2207 | teInvalidRect | Invalid rectangle |
| $2208 | teBufferOverflow | Buffer overflow |
| $2209 | teInvalidLine | Invalid line number |
| $220A | teInvalidCall | Invalid call |
| $220B | teInvalidParameter | Invalid parameter |
| $220C | teInvalidTextBox2 | Invalid TextBox2 |
| $220D | teNeedsTools | Required tools missing |

## References

- GSToolbox/TextEdit/
- Apple IIGS Toolbox Reference Volume 3