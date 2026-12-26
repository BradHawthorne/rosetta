# Standard File Equates (Tool #17)

| Property | Value |
|----------|-------|
| Component | Standard File Equates (Tool #17) |
| Tool Number | $17 (23) |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/StdFile/` |


Source: `GSToolbox/StdFile/`
Version: 3.0
Tool Number: $17 (23)

## Constants

| Name | Value | Description |
|------|-------|-------------|
| SFToolNum | $17 | Tool set number (23) |
| SFVersion | $0300 | Version 3.0 |
| LenEntry | 22 | Bytes per list entry |
| HeightFileC | 10 | Pixels per row |

## Direct Page Variables

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | PromptPtr | 4 | Prompt string pointer |
| $04 | PromptVerb | 2 | Prompt descriptor |
| $06 | FilterProcPtr | 4 | Filter procedure pointer |
| $06 | OrigNamePtr | 4 | (PutFile) Original name |
| $0A | TypeList | 4 | File type list pointer |
| $0A | OrigName | 4 | (PutFile) Original name |
| $0E | OrigNameVerb | 2 | Name verb |
| $10 | DlgHook | 4 | Dialog hook procedure |
| $14 | MaxLen | 2 | Maximum characters |
| $16 | ReplyPtr | 4 | Reply record pointer |
| $1A | WhereX | 2 | Dialog X position |
| $1C | WhereY | 2 | Dialog Y position |
| $1E | stackSize | 2 | Stack correction |

## New Reply Record

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | Ngood | 2 | TRUE if user selected |
| $02 | NfileType | 2 | Selected file type |
| $04 | NauxType | 4 | Auxiliary type |
| $08 | NnameVerb | 2 | Name reference verb |
| $0A | NnameRef | 4 | Name reference |
| $0E | NpathVerb | 2 | Path reference verb |
| $10 | NpathRef | 4 | Path reference |

## Old Reply Record (Compatibility)

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | Ogood | 2 | TRUE if user selected |
| $02 | OfileType | 2 | Selected file type |
| $04 | OauxType | 2 | Auxiliary type (word) |
| $06 | Oname | 16 | File name (Pascal string) |
| $16 | OPath | 129 | Full path (Pascal string) |

## FGetPutFlag Bits

| Bit | Value | Name | Description |
|-----|-------|------|-------------|
| 15 | $8000 | PutFlag | 1=Put, 0=Get |
| 14 | $4000 | Size320Flag | 1=320 mode, 0=640 |
| 13 | $2000 | PatchedFlag | Custom dialog |
| 12 | $1000 | PathDrawPatched | PathDraw patched |
| 7 | $0080 | HaveVisibleEdit | Visible edit line |
| 6 | $0040 | TabBackwards | Previous drive |
| 5 | $0020 | FunkyPutFile | External edit |
| 4 | $0010 | PutFileListActive | List active |
| 3 | $0008 | InVolumeList | Volume list mode |
| 2 | $0004 | TABorMouseDown | TAB vs mouse |
| 1 | $0002 | MultiFileMode | Multi-file selection |
| 0 | $0001 | OldStyleFlag | Old API call |

## Reference Verbs

| Value | Name | Description |
|-------|------|-------------|
| $0000 | refIsPointer | Pointer reference |
| $0001 | refIsHandle | Handle reference |
| $0002 | refIsResource | Resource reference |
| $0003 | refIsNewHandle | New handle |

## Type List Format

```
Type List Structure:
  count  (word) - Number of types
  type1  (word) - First file type
  type2  (word) - Second file type
  ...

Special Values:
  count = 0    - Show all types
  count = -1   - Show no files
```

## File List Entry

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | memPtr | 4 | Pointer to file info |
| $04 | memFlag | 2 | Member flags |

## Member Flags

| Value | Name | Description |
|-------|------|-------------|
| $80 | MEM_SEL | Member selected |
| $40 | MEM_DISABLE | Member disabled |
| $20 | NOT_POSSIBLE | Cannot select |

## Dialog Item IDs

### Common Items

| Value | Name | Description |
|-------|------|-------------|
| 1 | sfItemOpenButton | Open/Save button |
| 2 | sfItemCancelButton | Cancel button |
| 3 | sfItemEjectButton | Eject button |
| 4 | sfItemDesktopButton | Desktop button |
| 5 | sfItemDriveButton | Drive button |
| 6 | sfItemScrollList | File list |
| 7 | sfItemPromptText | Prompt text |
| 8 | sfItemNewFolder | New Folder button |
| 9 | sfItemFileNameEdit | File name edit |
| 10 | sfItemPathPopup | Path popup |

## Standard Positions

| Name | X | Y | Description |
|------|---|---|-------------|
| sfTop320 | 50 | 28 | 320 mode position |
| sfTop640 | 100 | 28 | 640 mode position |
| sfCenter | -1 | -1 | Center on screen |

## Filter Procedure

```
Filter Procedure Signature:
  filterProc (fileInfoPtr): boolean

Purpose:
  - Called for each file
  - Return TRUE to show file
  - Return FALSE to hide file
```

## Dialog Hook Procedure

```
Hook Procedure Signature:
  dialogHook (item, dialogPtr): item

Purpose:
  - Called on each dialog event
  - Can modify item behavior
  - Return 0 to ignore event
```

## Error Codes ($17xx)

| Value | Name | Description |
|-------|------|-------------|
| $1701 | BadVerbPrompt | Invalid prompt verb |
| $1702 | BadVerbName | Invalid name verb |
| $1703 | BadVerbDialog | Invalid dialog verb |
| $1704 | BadVerbRRName | Invalid reply name verb |
| $1705 | BadVerbRRPath | Invalid reply path verb |
| $17FF | sfNotStarted | Not initialized |

## File Info Block

| Offset | Name | Size | Description |
|--------|------|------|-------------|
| $00 | pCount | 2 | Parameter count |
| $02 | pathname | 4 | Pathname pointer |
| $06 | access | 2 | Access permissions |
| $08 | fileType | 2 | File type |
| $0A | auxType | 4 | Auxiliary type |
| $0E | storageType | 2 | Storage type |
| $10 | createDate | 8 | Creation date/time |
| $18 | modDate | 8 | Modification date/time |
| $20 | optionList | 4 | Option list pointer |
| $24 | eof | 4 | End of file |
| $28 | blocksUsed | 4 | Blocks used |
| $2C | resourceEof | 4 | Resource fork EOF |
| $30 | resourceBlks | 4 | Resource fork blocks |

## System Addresses

| Address | Name | Description |
|---------|------|-------------|
| $E10064 | IncBusyFlg | Increment busy flag |
| $E10068 | DecBusyFlg | Decrement busy flag |

## References

- GSToolbox/StdFile/
- Apple IIGS Toolbox Reference Volume 2