# Font Manager Equates

| Property | Value |
|----------|-------|
| Component | Font Manager Equates |
| Address Range | $FC8800 - $FCA7FF |
| Size | 8,192 bytes |


ROM Banks: $FC (Tool #1B)
Verified against: Apple IIGS ROM

## Tool Information

| Equate | Value | Description |
|--------|-------|-------------|
| FontTool | $1B | Font Manager tool number |
| FONT_DISPATCH | $E11B00 | Toolbox dispatch entry |

## Function Numbers

| Equate | Value | Function |
|--------|-------|----------|
| _FMBootInit | $011B | Boot initialization (ROM only) |
| _FMStartUp | $021B | Initialize for application |
| _FMShutDown | $031B | Release resources |
| _FMVersion | $041B | Get version |
| _FMReset | $051B | Reset Font Manager |
| _FMStatus | $061B | Get status |
| _InstallFont | $091B | Install font resource |
| _SetFontFamily | $0A1B | Set current family |
| _GetFontFamily | $0B1B | Get current family |
| _SetFontSize | $0C1B | Set current size |
| _GetFontSize | $0D1B | Get current size |
| _SetFontStyle | $0E1B | Set current style |
| _GetFontStyle | $0F1B | Get current style |
| _GetFontInfo | $101B | Get font metrics |
| _CharWidth | $111B | Get character width |
| _StringWidth | $121B | Get string width |
| _CountFamilies | $131B | Count installed families |
| _GetFamilyList | $141B | Get family ID list |
| _GetFamilyName | $151B | Get family name |
| _FixFontSize | $161B | Find available size |
| _FMSetSysFont | $171B | Set system font |
| _FMGetSysFont | $181B | Get system font |

## Font Style Flags

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| plainStyle | $0000 | - | No styling |
| boldStyle | $0001 | 0 | Bold weight |
| italicStyle | $0002 | 1 | Italic slant |
| underStyle | $0004 | 2 | Underline |
| outlineStyle | $0008 | 3 | Outline |
| shadowStyle | $0010 | 4 | Drop shadow |
| condStyle | $0020 | 5 | Condensed |
| extendStyle | $0040 | 6 | Extended |

## Standard Font Family IDs

| Equate | Value | Description |
|--------|-------|-------------|
| chicagoFont | $0000 | Chicago (system) |
| newYorkFont | $0001 | New York (serif) |
| genevaFont | $0002 | Geneva (sans-serif) |
| monacoFont | $0003 | Monaco (monospace) |
| veniceFont | $0004 | Venice (decorative) |
| londonFont | $0005 | London (old english) |
| athensFont | $0006 | Athens (greek) |
| sanFranFont | $0007 | San Francisco |
| timesFont | $0014 | Times (serif) |
| helveticaFont | $0015 | Helvetica (sans) |
| courierFont | $0016 | Courier (mono) |
| symbolFont | $0017 | Symbol |
| systemFont | $FFFE | System font (Chicago) |
| applFont | $FFFF | Application font |

## Font Record Offsets

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| fontType | $00 | 2 | Font type flags |
| firstChar | $02 | 2 | First character code |
| lastChar | $04 | 2 | Last character code |
| widMax | $06 | 2 | Maximum width |
| kernMax | $08 | 2 | Maximum kern |
| nDescent | $0A | 2 | Negative descent |
| fRectWidth | $0C | 2 | Font rect width |
| fRectHeight | $0E | 2 | Font rect height |
| owTLoc | $10 | 2 | Width table offset |
| ascent | $12 | 2 | Ascent height |
| descent | $14 | 2 | Descent depth |
| leading | $16 | 2 | Inter-line space |
| rowWords | $18 | 2 | Row width in words |

## FontInfo Record

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| fiAscent | $00 | 2 | Ascent |
| fiDescent | $02 | 2 | Descent |
| fiWidMax | $04 | 2 | Maximum width |
| fiLeading | $06 | 2 | Leading |
| fiInfoSize | $08 | - | Record size (8 bytes) |

## Font Type Flags

| Equate | Value | Description |
|--------|-------|-------------|
| propFont | $9000 | Proportional font |
| fixedFont | $B000 | Fixed-width font |
| fontWid | $ACB0 | Font width table offset |

## Font Resource Types

| Equate | Value | Description |
|--------|-------|-------------|
| FONT | $8005 | Font resource type |
| FOND | $8006 | Font family resource |
| NFNT | $8007 | New font format |

## Standard Font Sizes

| Equate | Value | Description |
|--------|-------|-------------|
| size9 | 9 | 9 point |
| size10 | 10 | 10 point |
| size12 | 12 | 12 point |
| size14 | 14 | 14 point |
| size18 | 18 | 18 point |
| size24 | 24 | 24 point |
| size36 | 36 | 36 point |

## Font Cache Constants

| Equate | Value | Description |
|--------|-------|-------------|
| cacheSize | 8 | Maximum cached fonts |
| maxFontSize | 127 | Maximum font size |
| minFontSize | 1 | Minimum font size |

## Error Codes

| Equate | Value | Description |
|--------|-------|-------------|
| fmFontNotFound | $1B01 | Font not installed |
| fmNoRoom | $1B02 | Cache full |
| fmBadFontID | $1B03 | Invalid family ID |
| fmBadSize | $1B04 | Invalid size |
| fmNotStarted | $1B05 | Font Mgr not started |

## System Globals (Bank $E1)

| Equate | Address | Description |
|--------|---------|-------------|
| FMCurFamily | $E11C00 | Current font family |
| FMCurSize | $E11C02 | Current font size |
| FMCurStyle | $E11C04 | Current font style |
| FMCachePtr | $E11C06 | Font cache pointer |
| FMSysFont | $E11C0A | System font ID |
