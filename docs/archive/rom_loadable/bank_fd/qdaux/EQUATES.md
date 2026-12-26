# QuickDraw Auxiliary Equates (Tool #18/$12)

| Property | Value |
|----------|-------|
| Component | QuickDraw Auxiliary Equates (Tool #18/$12) |
| Tool Number | $12 (18) |
| ROM Versions | 3.2 |
| Source Files | `GSToolbox/QDAux/` |


Source: `GSToolbox/QDAux/`
Version: 3.2
Tool Number: $12 (18)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| QDAuxToolNum | $12 | Tool set number (18) |
| QDAuxVersion | $0302 | Version 3.2 |
| PicSaveRecSize | $B2 | Picture state record size |

## Picture Header

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | o_PicSize | 2 | Size of picture data |
| $02 | o_PicFrame | 8 | Bounding frame rectangle |
| $0A | o_PicData | var | Picture opcodes |

## Picture State Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | o_ThePic | 4 | Handle to picture data |
| $04 | o_PicMax | 4 | Current handle size |
| $08 | o_PicIndex | 4 | Next free byte |
| $0C | o_PicClipRgn | 4 | Clip region handle |
| $10 | o_PicOrigin | 4 | Picture origin |
| $14 | o_PicBkPat | 32 | Background pattern |
| $34 | o_PicFontID | 4 | Font ID |
| $38 | o_PicTxFace | 2 | Text face (style) |
| $3A | o_PicTxMode | 2 | Text mode |
| $3C | o_PicTxSize | 2 | Text size |
| $3E | o_PicSpExtra | 4 | Space extra |
| $42 | o_PicChExtra | 4 | Character extra |
| $46 | o_PicFontFlags | 2 | Font flags |
| $48 | o_PicTxLoc | 4 | Text location |
| $4C | o_PicFgColor | 2 | Foreground color |
| $4E | o_PicBgColor | 2 | Background color |
| $50 | o_PicPnMode | 2 | Pen mode |
| $52 | o_PicPnLoc | 4 | Pen location |
| $56 | o_PicPnSize | 4 | Pen size |
| $5A | o_PicPnPat | 32 | Pen pattern |
| $7A | o_PicFillPat | 32 | Fill pattern |
| $9A | o_PicTheRect | 8 | Current rectangle |
| $A2 | o_PicPnMask | 8 | Pen mask |
| $AA | o_PicOvSize | 4 | Oval size |
| $AE | o_PicArcRot | 2 | Arc rotation |
| $B0 | o_PicVersion | 2 | Picture version |

## Picture Opcodes

### Frame Operations

| Value | Name | Description |
|-------|------|-------------|
| $00 | opNOP | No operation |
| $01 | opClipRgn | Clip region |
| $02 | opBkPat | Background pattern |
| $03 | opTxFont | Text font |
| $04 | opTxFace | Text face |
| $05 | opTxMode | Text mode |
| $06 | opSpExtra | Space extra |
| $07 | opPnSize | Pen size |
| $08 | opPnMode | Pen mode |
| $09 | opPnPat | Pen pattern |
| $0A | opFillPat | Fill pattern |
| $0B | opOvSize | Oval size |
| $0C | opOrigin | Origin |
| $0D | opTxSize | Text size |
| $0E | opFgColor | Foreground color |
| $0F | opBgColor | Background color |

### Drawing Operations

| Value | Name | Description |
|-------|------|-------------|
| $20 | opLine | Draw line |
| $21 | opLineFrom | Draw line from current |
| $22 | opShortLine | Short line |
| $23 | opShortLineFrom | Short line from current |
| $28 | opLongText | Long text |
| $29 | opDHText | Delta H text |
| $2A | opDVText | Delta V text |
| $2B | opDHDVText | Delta HV text |
| $30 | opFrameRect | Frame rectangle |
| $31 | opPaintRect | Paint rectangle |
| $32 | opEraseRect | Erase rectangle |
| $33 | opInvertRect | Invert rectangle |
| $34 | opFillRect | Fill rectangle |

## Transfer Modes

| Value | Name | Description |
|-------|------|-------------|
| 0 | modeCopy | Copy pixels |
| 1 | modeOR | OR pixels |
| 2 | modeXOR | XOR pixels |
| 3 | modeAND | AND pixels |

## Icon Structure

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | iconType | 2 | Icon type code |
| $02 | iconSize | 2 | Icon data size |
| $04 | iconHeight | 2 | Height in pixels |
| $06 | iconWidth | 2 | Width in pixels |
| $08 | iconImage | var | Icon pixel data |
| var | iconMask | var | Icon mask data |

## Error Codes ($12xx)

| Value | Name | Description |
|-------|------|-------------|
| $1210 | picEmpty | Picture is empty |
| $1211 | picAlreadyOpen | Already recording |
| $1212 | pictureError | General picture error |
| $121F | badOpcodeError | Invalid picture opcode |
| $1221 | badRectError | Invalid rectangle |
| $1222 | badModeError | Invalid destination mode |
| $1230 | badGetSysIconInput | Invalid GetSysIcon input |
| $1231 | badQDAuxValue | Invalid parameter value |

## References

- GSToolbox/QDAux/
- Apple IIGS Toolbox Reference Volume 2