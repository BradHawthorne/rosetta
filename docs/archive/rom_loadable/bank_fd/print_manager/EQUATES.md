# Print Manager Equates (Tool #13)

| Property | Value |
|----------|-------|
| Component | Print Manager Equates (Tool #13) |
| Tool Number | $13 (19) |
| ROM Versions | 3.2 |
| Source Files | `GSToolbox/PrintMgr/` |


Source: `GSToolbox/PrintMgr/`
Version: 3.2
Tool Number: $13 (19)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| PMToolNum | $13 | Tool set number (19) |
| PMVersion | $0302 | Version 3.2 |

## Print Record Structure

### PMRec Main Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | prVersion | 2 | Print record version |
| $02 | prInfo | 14 | Page info subrecord |
| $10 | rPage | 8 | Paper rectangle |
| $18 | prStl | 12 | Style subrecord |
| $24 | prInfoPT | 14 | Printer-specific info |
| $32 | prXInfo | 24 | Extended info |
| $4A | prJob | 20 | Job subrecord |
| $5E | printX | 38 | Auxiliary data |

### PrInfo Subrecord

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | iDev | 2 | Device code |
| $02 | iVRes | 2 | Vertical resolution (DPI) |
| $04 | iHRes | 2 | Horizontal resolution (DPI) |
| $06 | rPage | 8 | Printable page rectangle |

### PrStl Subrecord

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | wDev | 2 | Printer device type |
| $02 | feed | 2 | Paper feed method |
| $04 | port | 2 | Printer port |
| $06 | quality | 2 | Print quality |
| $08 | paperType | 2 | Paper size code |
| $0A | vMargin | 2 | Vertical margin |

### PrJob Subrecord

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | iFstPage | 2 | First page to print |
| $02 | iLstPage | 2 | Last page to print |
| $04 | iCopies | 2 | Number of copies |
| $06 | bJDocLoop | 1 | Document loop type |
| $07 | fFromUsr | 1 | User dialog shown |
| $08 | pIdleProc | 4 | Idle procedure |
| $0C | pFileName | 4 | Spool file name |
| $10 | iFileVol | 2 | Spool volume |
| $12 | bFileVers | 1 | Spool file version |
| $13 | bJobX | 1 | Reserved |

## Device Types (wDev)

| Value | Name | Description |
|-------|------|-------------|
| $0000 | iwDraft | ImageWriter draft |
| $0001 | iwStandard | ImageWriter standard |
| $0002 | iwHigh | ImageWriter high quality |
| $0100 | lwStandard | LaserWriter |
| $0200 | styleWriter | StyleWriter |

## Paper Feed (feed)

| Value | Name | Description |
|-------|------|-------------|
| 0 | fanFold | Fan-fold paper |
| 1 | cutSheet | Cut sheet |
| 2 | mechCut | Mechanical cut sheet |
| 3 | autoFeed | Automatic feed |

## Port Values (port)

| Value | Name | Description |
|-------|------|-------------|
| 0 | printerPort | Printer port (serial) |
| 1 | modemPort | Modem port (serial) |
| 2 | appleTalk | AppleTalk |
| 3 | parallelPort | Parallel card |

## Quality Values (quality)

| Value | Name | Description |
|-------|------|-------------|
| 0 | draftQual | Draft quality |
| 1 | standardQual | Standard quality |
| 2 | highQual | High quality |
| 3 | bestQual | Best quality |

## Paper Types (paperType)

| Value | Name | Description |
|-------|------|-------------|
| 0 | usLetter | US Letter (8.5x11) |
| 1 | usLegal | US Legal (8.5x14) |
| 2 | a4Letter | A4 |
| 3 | b5Letter | B5 |
| 6 | envelope | Envelope |

## Document Loop (bJDocLoop)

| Value | Name | Description |
|-------|------|-------------|
| 0 | draftLoop | No spool (draft) |
| 1 | spoolLoop | Spool printing |
| 2 | deferLoop | Deferred printing |

## Printer Driver Offsets

| Offset | Name | Description |
|--------|------|-------------|
| $0000 | oPrintDefault | Get default print record |
| $0004 | oPrValidate | Validate print record |
| $0008 | oPrStlDialog | Page setup dialog |
| $000C | oPrJobDialog | Print job dialog |
| $0010 | oPrOpenDoc | Open document |
| $0014 | oPrCloseDoc | Close document |
| $0018 | oPrOpenPage | Open page |
| $001C | oPrClosePage | Close page |
| $0020 | oPrPicFile | Process spool file |
| $0024 | oPrDlgMain | Main dialog handler |
| $0028 | oPrError | Get/set error |
| $002C | oPrGetDevInfo | Get device info |
| $0030 | oPrGetPtrName | Get printer name |
| $0034 | oPrDevPrChanged | Device/printer changed |
| $0038 | oPrChooser | Chooser support |
| $003C | oPrDevStartup | Device startup |
| $0040 | oPrDevShutDown | Device shutdown |

## Port Driver Offsets

| Offset | Name | Description |
|--------|------|-------------|
| $0000 | oDevStartup | Initialize port |
| $0004 | oDevOpen | Open port |
| $0008 | oDevRead | Read from port |
| $000C | oDevWrite | Write to port |
| $0010 | oDevClose | Close port |
| $0014 | oDevShutDown | Shutdown port |
| $0018 | oDevStatus | Get port status |
| $001C | oDevControl | Control port |

## Print Dialog Item IDs

| Value | Name | Description |
|-------|------|-------------|
| 1 | okButton | OK button |
| 2 | cancelButton | Cancel button |
| 3 | pagesAllRad | All pages radio |
| 4 | pagesFromRad | From/to radio |
| 5 | fromEdit | From page edit |
| 6 | toEdit | To page edit |
| 7 | copiesEdit | Copies edit |

## Page Setup Dialog Item IDs

| Value | Name | Description |
|-------|------|-------------|
| 1 | okButton | OK button |
| 2 | cancelButton | Cancel button |
| 3 | orientPortrait | Portrait radio |
| 4 | orientLandscape | Landscape radio |
| 5 | paperPopup | Paper size popup |
| 6 | scaleEdit | Scale percentage |

## Resolution Values (ImageWriter)

| Setting | Resolution | Description |
|---------|------------|-------------|
| Draft | 72 x 72 | Fast, low quality |
| Standard | 80 x 72 | Normal printing |
| High | 144 x 144 | Double density |

## Resolution Values (LaserWriter)

| Setting | Resolution | Description |
|---------|------------|-------------|
| Standard | 300 x 300 | PostScript |

## Error Codes ($13xx)

| Value | Name | Description |
|-------|------|-------------|
| $1301 | prNotStarted | Not initialized |
| $1302 | prAborted | User cancelled |
| $1303 | prNoDriver | Driver not found |
| $1304 | prNoPort | Port not available |
| $1305 | prIOError | I/O error |
| $1306 | prOffLine | Printer offline |
| $1307 | prPaperOut | Paper out |

## Spool File Format

| Offset | Name | Description |
|--------|------|-------------|
| $00 | spVersion | Spool version |
| $02 | spNumPages | Number of pages |
| $04 | spPrRec | Print record copy |
| var | spPictures | QuickDraw pictures |

## Driver Locations

```
Printer Drivers:
  */System/Drivers/ImageWriter.IIGS
  */System/Drivers/ImageWriter.LQ
  */System/Drivers/LaserWriter
  */System/Drivers/Epson
  */System/Drivers/StyleWriter

Spool Queue:
  */System/PrintQueue/
```

## References

- GSToolbox/PrintMgr/
- Apple IIGS Toolbox Reference Volume 2