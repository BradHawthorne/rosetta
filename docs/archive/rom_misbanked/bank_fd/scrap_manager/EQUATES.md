# Scrap Manager Equates (Tool #16)

| Property | Value |
|----------|-------|
| Component | Scrap Manager Equates (Tool #16) |
| Tool Number | $16 (22) |
| ROM Versions | 3.02 |
| Source Files | `GSToolbox/Scrap/scrap.asm` |


Source: `GSToolbox/Scrap/scrap.asm`
Version: 3.02
Tool Number: $16 (22)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| ScrapToolNum | $16 | Scrap Tool number (22) |
| ScrapVersion | $0302 | Version 3.02 |

## Standard Scrap Types

| Value | Name | Description |
|-------|------|-------------|
| $0000 | textScrap | Plain text (null-terminated) |
| $0001 | picScrap | QuickDraw picture |
| $0002 | soundScrap | Sound data |
| $0064 | teStyleScrap | TextEdit styled text (type 100) |

## Scrap Entry Header

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | scrapType | 2 | Scrap type code |
| $02 | scrapLength | 4 | Data length in bytes |
| $06 | scrapData | var | Actual scrap data |

## Clipboard File

```
Default Path: */System/Clipboard

File Structure:
  Entry 1 (type, length, data)
  Entry 2 (type, length, data)
  ...
```

## Scrap Info Structure

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | scrapFlags | 2 | Status flags |
| $02 | scrapHandle | 4 | Handle to scrap data |
| $06 | scrapCount | 2 | Number of types |

## Text Scrap Format

```
Text Format:
  - Null-terminated C string
  - No length prefix
  - Line endings: CR ($0D)
```

## Picture Scrap Format

```
Picture Format:
  - QuickDraw II picture
  - Complete picture record
  - Includes opcodes and data
```

## TextEdit Style Scrap (Type 100)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | offset | 4 | Character offset |
| $04 | fontID | 4 | Font identification |
| $08 | textStyle | 2 | Style flags |
| $0A | textSize | 2 | Point size |
| $0C | foreColor | 2 | Foreground color |
| $0E | backColor | 2 | Background color |

## Error Codes ($16xx)

| Value | Name | Description |
|-------|------|-------------|
| $1601 | scrapNotStarted | Scrap Manager not initialized |
| $1602 | noScrapErr | Scrap is empty |
| $1603 | noTypeErr | Requested type not found |
| $1604 | scrapTooBig | Scrap exceeds available memory |
| $1605 | scrapDiskErr | Disk I/O error |

## References

- GSToolbox/Scrap/scrap.asm
- Apple IIGS Toolbox Reference Volume 2