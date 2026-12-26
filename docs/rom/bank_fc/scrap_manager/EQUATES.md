# Scrap Manager Equates

| Property | Value |
|----------|-------|
| Component | Scrap Manager Equates |
| Source Files | Apple IIGS ROM (bank $FC toolbox) |
| Address Range | $FC8000 - $FC87FF |
| Size | 2,048 bytes |


Source: Apple IIGS ROM (bank $FC toolbox)
ROM Banks: $FC (Tool #16)
Verified against: Apple IIGS ROM

## Tool Information

| Equate | Value | Description |
|--------|-------|-------------|
| ScrapTool | $16 | Scrap Manager tool number |
| SCRAP_DISPATCH | $E11600 | Toolbox dispatch entry |

## Function Numbers

| Equate | Value | Function |
|--------|-------|----------|
| _ScrapBootInit | $0116 | Boot initialization (ROM only) |
| _ScrapStartUp | $0216 | Initialize for application |
| _ScrapShutDown | $0316 | Release resources |
| _ScrapVersion | $0416 | Get version |
| _ScrapReset | $0516 | Reset Scrap Manager |
| _ScrapStatus | $0616 | Get status |
| _ZeroScrap | $0916 | Clear the scrap |
| _PutScrap | $0A16 | Add data to scrap |
| _GetScrap | $0B16 | Get data from scrap |
| _GetScrapSize | $0C16 | Get type size |
| _GetScrapCount | $0D16 | Get modification count |
| _GetScrapHandle | $0E16 | Get scrap handle |
| _GetScrapState | $0F16 | Get scrap state |
| _ScrapTypeCount | $1016 | Count types in scrap |
| _GetIndScrapType | $1116 | Get type by index |
| _LoadScrap | $1216 | Load scrap from disk |
| _UnloadScrap | $1316 | Unload scrap to disk |

## Scrap Record Offsets

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| scrapSize | $00 | 4 | Total scrap size |
| scrapHandle | $04 | 4 | Handle to scrap data |
| scrapCount | $08 | 2 | Modification count |
| scrapState | $0A | 2 | State flags |
| scrapRecSize | $0C | - | Record size (12 bytes) |

## Scrap Entry Structure

Each entry in the scrap data:

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| entryType | $00 | 4 | Four-character type code |
| entrySize | $04 | 4 | Data size |
| entryData | $08 | ... | Actual data |

## Standard Scrap Types

| Equate | Value | Description |
|--------|-------|-------------|
| textType | $54455854 | 'TEXT' - Plain text |
| pictType | $50494354 | 'PICT' - QuickDraw picture |
| stylType | $7374796C | 'styl' - Text style info |
| sndType | $736E6420 | 'snd ' - Sound data |
| frefType | $46524546 | 'FREF' - File reference |

## Scrap State Flags

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| scrapInMem | $0001 | 0 | Scrap is in memory |
| scrapOnDisk | $0002 | 1 | Scrap is on disk |
| scrapModified | $0004 | 2 | Scrap has been modified |
| scrapLocked | $0008 | 3 | Scrap is locked |

## Error Codes

| Equate | Value | Description |
|--------|-------|-------------|
| scrapNotFound | $1601 | Type not in scrap |
| scrapTooBig | $1602 | Scrap too large |
| scrapEmpty | $1603 | Scrap is empty |
| scrapBadType | $1604 | Invalid type code |
| scrapNotStarted | $1605 | Scrap Manager not started |
| scrapDiskErr | $1606 | Disk I/O error |

## System Globals (Bank $E1)

| Equate | Address | Description |
|--------|---------|-------------|
| ScrapInfo | $E11B00 | Scrap record |
| ScrapHandle | $E11B04 | Current scrap handle |
| ScrapCount | $E11B08 | Modification counter |

## Scrap File

| Equate | Value | Description |
|--------|-------|-------------|
| ScrapFileName | ":SYSTEM:CLIPBRD" | Default scrap file |
| ScrapFileType | $0004 | File type for scrap |

## Size Limits

| Equate | Value | Description |
|--------|-------|-------------|
| maxScrapSize | $00FFFF00 | Maximum scrap size (~16MB) |
| minScrapSize | $00000008 | Minimum entry size |