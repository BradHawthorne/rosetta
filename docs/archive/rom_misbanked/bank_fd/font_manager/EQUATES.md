# Font Manager Equates (Tool #1B)

| Property | Value |
|----------|-------|
| Component | Font Manager Equates (Tool #1B) |
| Tool Number | $1B (27) |
| ROM Versions | 3.2 |
| Source Files | `GSToolbox/FontMgr/fm.asm` |


Source: `GSToolbox/FontMgr/fm.asm`
Version: 3.2
Tool Number: $1B (27)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| FMToolNum | $1B | Tool set number (27) |
| FMVersion | $0302 | Version 3.2 |
| ourVersion | $0101 | Font version 1.01 |
| newVersion | $0105 | Font version 1.05 (scaled fonts) |
| ourHeadLength | 12 | IIGS font header (v1.01) |
| newHeadLength | 14 | IIGS font header (v1.02) |
| macHeadLength | 26 | Mac font record header |

## Font ID Format

| Byte | Name | Description |
|------|------|-------------|
| 0-1 | FamilyID | Font family number (word) |
| 2 | FontStyle | Style bits (byte) |
| 3 | FontSize | Point size (byte) |

## Font Style Bits

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 0 | $01 | Bold | Bold style |
| 1 | $02 | Italic | Italic style |
| 2 | $04 | Underline | Underline style |
| 3 | $08 | Outline | Outline style |
| 4 | $10 | Shadow | Shadow style |
| 5 | $20 | Reserved | Reserved |
| 6 | $40 | Reserved | Reserved |
| 7 | $80 | Reserved | Reserved |

## Common Family IDs

| Value | Name | Description |
|-------|------|-------------|
| $0000 | SystemFont | System font |
| $0001 | ApplFont | Application font |
| $FFFD | LastResort | Last resort font |
| $FFFE | SymbolFont | Symbol font |
| $FFFF | DefaultFont | System default |

## IIGS Font Header (14 bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | offsetToMF | 2 | Offset to Mac font record (words) |
| $02 | famNum | 2 | Family ID number |
| $04 | fontStyle | 2 | Style flags |
| $06 | fontSize | 2 | Point size |
| $08 | fontVersion | 2 | Font version number |
| $0A | fbrExtent | 2 | Font bounds rectangle extent |
| $0C | highOwTLoc | 2 | High word of O/W table offset |

## Mac Font Record (26+ bytes)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | fFormat | 2 | Font type |
| $02 | fMinChar | 2 | First character code |
| $04 | fMaxChar | 2 | Last character code |
| $06 | fMaxWd | 2 | Maximum character width |
| $08 | fBBox | 2 | Kerning (negative left offset) |
| $0A | fBBoY | 2 | Negative descent |
| $0C | fBBDX | 2 | Maximum rectangle width |
| $0E | fBBDY | 2 | Font height (ascent + descent) |
| $10 | owTLoc | 2 | Offset/width table offset |
| $12 | fAscent | 2 | Ascent (baseline to top) |
| $14 | fDescent | 2 | Descent (baseline to bottom) |
| $16 | fLeading | 2 | Inter-line spacing |
| $18 | fRaster | 2 | Row words in strike |
| $1A | fStrike | var | Font strike data |

## Font Lore Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | o_FLFamNum | 2 | Family number |
| $02 | o_FLStyle | 2 | Style flags |
| $04 | o_FLSize | 2 | Point size |
| $06 | o_FLVersion | 2 | Font version |
| $08 | o_FLMaxWid | 2 | Maximum width |
| $0A | o_FLFBRXtnt | 2 | Font bounds extent |
| $0C | o_FLHighOffset | 2 | High word of O/W offset |

## Offset/Width Table Entry

| Bits | Name | Description |
|------|------|-------------|
| 15-8 | Offset | Character offset in strike |
| 7-0 | Width | Character width in pixels |
| $FFFF | owMSVal | Missing symbol indicator |

## Zero Page Variables (Font Manager)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | Temp | 4 | Temporary storage |
| $04 | BestPtr | 4 | Best match font pointer |
| $08 | BestStyle | 2 | Best style found |
| $0A | BestSize | 2 | Best size found |
| $0C | IDStyle | 2 | Requested style |
| $0E | IDSize | 2 | Requested size |
| $10 | WantStyle | 2 | Desired style |
| $12 | WantSize | 2 | Desired size |
| $14 | WantFam | 2 | Desired family |
| $16 | MatchLevel | 2 | Current match level |
| $18 | NewLevel | 2 | New match level |
| $1A | Count | 2 | Search counter |
| $1C | NumStyles | 2 | Number of styles |
| $1E | Err | 2 | Error code |
| $20 | NewIDSize | 2 | New ID size |
| $22 | FontSize | 4 | Font data size |
| $26 | NameSize | 2 | Font name size |
| $28 | loadFlags | 2 | Loading flags |
| $2A | currEOFSize | 4 | Current EOF size |

## Zero Page Variables (Font Scaler)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | mPortRef | 4 | Port reference |
| $04 | fontHandle | 4 | Current font handle |
| $08 | fontHeadPtr | 4 | Font header pointer |
| $0C | fontRecPtr | 4 | Font record pointer |
| $10 | strikePtr | 4 | Strike data pointer |
| $14 | owTPtr | 4 | Offset/width table pointer |
| $18 | locTPtr | 4 | Location table pointer |
| $1C | nFontHandle | 4 | New font handle |
| $20 | nFontHeadPtr | 4 | New font header pointer |
| $24 | nFontRecPtr | 4 | New font record pointer |
| $28 | nStrikePtr | 4 | New strike pointer |
| $2C | nOWTPtr | 4 | New O/W table pointer |
| $30 | nLocTPtr | 4 | New location table pointer |

## Match Levels

| Level | Description |
|-------|-------------|
| 0 | Exact match (family, style, size) |
| 1 | Size differs (nearest available) |
| 2 | Style applied synthetically |
| 3 | Family only match |
| 4 | Fallback to system font |

## Error Codes ($1Bxx)

| Value | Name | Description |
|-------|------|-------------|
| $1B01 | fmNotStarted | Font Manager not initialized |
| $1B02 | fmNoFont | Font not found |
| $1B03 | fmBadFontID | Invalid font ID |
| $1B04 | fmBadStyle | Invalid style |
| $1B05 | fmMemErr | Memory allocation error |
| $1B0C | scaleSizeErr | Scaled font too large |

## QuickDraw Port Offsets

| Offset | Name | Description |
|--------|------|-------------|
| $00 | O_portInfo | Port info |
| $08 | O_boundsRect | Bounds rectangle |
| $74 | O_font | Font handle (116) |

## System Addresses

| Address | Name | Description |
|---------|------|-------------|
| $E10064 | IncBusyFlg | Increment busy flag |
| $E10068 | DecBusyFlg | Decrement busy flag |
| $E01E00 | ToSlab | QuickDraw vector table |

## References

- GSToolbox/FontMgr/fm.asm
- GSToolbox/FontMgr/scale.asm
- GSToolbox/FontMgr/SOMEFMEQUS
- Apple IIGS Toolbox Reference Volume 2