# Resource Manager Equates (Tool #1E)

| Property | Value |
|----------|-------|
| Component | Resource Manager Equates (Tool #1E) |
| Tool Number | $1E (30) |
| ROM Versions | 1.03 |
| Source Files | `GSToolbox/ResourceMgr/Resource.a` |


Source: `GSToolbox/ResourceMgr/Resource.a`
Version: 1.03
Tool Number: $1E (30)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| ResToolNum | $1E | Tool set number (30) |
| ResVersion | $0103 | Version 1.03 |

## Standard Resource Types

| Type | Name | Description |
|------|------|-------------|
| $8001 | rIcon | Icon resource |
| $8002 | rPicture | QuickDraw picture |
| $8003 | rControlList | Control list |
| $8004 | rControlTemplate | Control template |
| $8005 | rC1InputString | C1 input string |
| $8006 | rPString | Pascal string |
| $8007 | rStringList | String list |
| $8008 | rMenuBar | Menu bar |
| $8009 | rMenu | Menu |
| $800A | rMenuItem | Menu item |
| $800B | rTextBox2 | Text box |
| $800C | rAlertString | Alert string |
| $800D | rTEColorTable | TextEdit colors |
| $800E | rWindow | Window template |
| $800F | rResName | Resource name |
| $8010 | rCtlDefProc | Control defProc |
| $8011 | rCtlColorTbl | Control color table |
| $8012 | rStyleBlock | Style block |
| $8016 | rTextBlock | Text block |
| $801D | rCString | C string |
| $8025 | rTERuler | TextEdit ruler |

## Resource Attributes

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 15 | $8000 | resChanged | Resource has been modified |
| 14 | $4000 | resPreLoad | Load at OpenResourceFile |
| 13 | $2000 | resProtected | Cannot be modified |
| 12 | $1000 | resAbsLoad | Load at fixed address |
| 11 | $0800 | resLocked | Cannot be moved in memory |
| 10 | $0400 | resPurgeable | Can be purged from memory |
| 9 | $0200 | resSystemRef | System reference |
| 8 | $0100 | resNoCrossBank | Don't cross bank boundary |
| 0 | $0001 | resConverter | Has type converter |

## Resource File Header

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | rFileVersion | 4 | File format version |
| $04 | rFileToMap | 4 | Offset to resource map |
| $08 | rFileMapSize | 4 | Size of resource map |
| $0C | (reserved) | 116 | Future expansion |

## Resource Map Structure

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | mapNext | 4 | Link to next map (search path) |
| $04 | mapRefNum | 2 | GS/OS file reference number |
| $06 | mapFileNum | 2 | Internal file number |
| $08 | mapID | 2 | User ID for memory allocation |
| $0A | mapAttributes | 2 | Map attributes |
| $0C | mapOffset | 4 | Offset in file |
| $10 | (index entries) | var | Array of resource entries |

## Map Index Entry

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | resType | 2 | Resource type code |
| $02 | resID | 4 | Resource ID |
| $06 | resOffset | 4 | Offset in file |
| $0A | resAttr | 2 | Resource attributes |
| $0C | resSize | 4 | Size in bytes |
| $10 | resHandle | 4 | Handle if loaded (else 0) |

## Map Attributes

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 15 | $8000 | mapChanged | Map has been modified |
| 0 | $0001 | mapReadOnly | File is read-only |

## Open Modes

| Value | Name | Description |
|-------|------|-------------|
| $0000 | readEnable | Open for reading only |
| $0001 | writeEnable | Open for writing only |
| $0002 | readWriteEnable | Open for read/write |

## Search Depth

| Value | Description |
|-------|-------------|
| 0 | Current file only |
| 1 | Current + one level up |
| n | Current + n levels up |
| -1 | Search all open files |

## NIL Pointer Convention

```
Resource Manager NIL Definition:
  - A pointer/handle is NIL if bits 8-23 are zero
  - This allows single-instruction NIL testing
  - Example: LDA ptr+1 ; BEQ is_nil
  - Externally, full 32-bit zero is standard NIL
```

## Error Codes ($1Exx)

| Value | Name | Description |
|-------|------|-------------|
| $1E01 | resForkNotFound | Resource fork not found |
| $1E02 | resNotFound | Resource not found |
| $1E03 | noMoreFiles | Too many open files |
| $1E04 | resForkUsed | Resource fork already in use |
| $1E05 | badFormat | Invalid file format |
| $1E06 | badAttr | Invalid attributes |
| $1E07 | mapReadErr | Error reading resource map |
| $1E08 | noFileSpace | No space in file |
| $1E09 | resExistsErr | Resource already exists |
| $1E0A | resDiskErr | Disk I/O error |
| $1E0B | badResID | Invalid resource ID |

## ID Search Flags

| Value | Name | Description |
|-------|------|-------------|
| $0000 | idSearchFile | Search in file only |
| $0001 | idSearchAll | Search all open files |

## System Addresses

| Address | Name | Description |
|---------|------|-------------|
| $E10000 | Dispatch | Tool dispatcher |
| $E11000 | SystemResFile | System resource file ID |

## References

- GSToolbox/ResourceMgr/Resource.a
- Apple IIGS Toolbox Reference Volume 1