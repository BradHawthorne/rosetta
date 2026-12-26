# Standard File Documentation (Tool #17)

| Property | Value |
|----------|-------|
| Component | Standard File Documentation (Tool #17) |
| Tool Number | $17 (23) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/StdFile/` |


Source: `GSToolbox/StdFile/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 3.0
Tool Number: $17 (23)

## Overview

Standard File provides the standard Open and Save dialog boxes for Apple IIGS applications. It presents users with a consistent interface for navigating the file system, selecting files, and specifying file names for saving.

### Key Features

1. **Open dialogs** - File selection with filtering
2. **Save dialogs** - File naming and location
3. **File type filtering** - Filter by file type
4. **Custom dialogs** - Extensible dialog templates
5. **Multi-file selection** - Select multiple files (6.0)
6. **Volume navigation** - Browse all mounted volumes

## Dialog Types

### SFGetFile (Open)

```
Standard Open Dialog:
  ┌─────────────────────────────────────┐
  │  [Volume Popup] [Eject] [Desktop]  │
  ├─────────────────────────────────────┤
  │  ┌─────────────────────────────┐   │
  │  │ file1.txt                   │▲  │
  │  │ file2.doc                   │   │
  │  │ folder/                     │   │
  │  │ ...                         │▼  │
  │  └─────────────────────────────┘   │
  │                                     │
  │  [Open]                  [Cancel]   │
  └─────────────────────────────────────┘
```

### SFPutFile (Save)

```
Standard Save Dialog:
  ┌─────────────────────────────────────┐
  │  [Volume Popup] [Eject] [Desktop]  │
  ├─────────────────────────────────────┤
  │  ┌─────────────────────────────┐   │
  │  │ file1.txt                   │▲  │
  │  │ folder/                     │   │
  │  │ ...                         │▼  │
  │  └─────────────────────────────┘   │
  │                                     │
  │  Save as: [__________________]      │
  │  [New Folder] [Save]     [Cancel]   │
  └─────────────────────────────────────┘
```

## Reply Records

### New Reply Record (System 6.0)

```
NewReplyRecord:
  Ngood      (2) - TRUE if file selected
  NfileType  (2) - File type code
  NauxType   (4) - Auxiliary type
  NnameVerb  (2) - Name reference verb
  NnameRef   (4) - Name (pointer/handle)
  NpathVerb  (2) - Path reference verb
  NpathRef   (4) - Path (pointer/handle)
```

### Old Reply Record

```
OldReplyRecord:
  Ogood      (2)   - TRUE if selected
  OfileType  (2)   - File type
  OauxType   (2)   - Auxiliary type (word)
  Oname      (16)  - Pascal string
  OPath      (129) - Pascal string path
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| SFBootInit | $0117 | Boot-time initialization |
| SFStartUp | $0217 | Application startup |
| SFShutDown | $0317 | Application shutdown |
| SFVersion | $0417 | Get version number |
| SFReset | $0517 | Reset |
| SFStatus | $0617 | Check if active |

### Open Dialogs

| Call | Number | Description |
|------|--------|-------------|
| SFGetFile | $0917 | Standard Open dialog |
| SFGetFile2 | $0A17 | Extended Open dialog |
| SFMultiGet | $0B17 | Multiple selection |
| SFAllCaps | $0C17 | All file types |

### Save Dialogs

| Call | Number | Description |
|------|--------|-------------|
| SFPutFile | $0D17 | Standard Save dialog |
| SFPutFile2 | $0E17 | Extended Save dialog |

### Custom Dialogs

| Call | Number | Description |
|------|--------|-------------|
| SFPGetFile | $0F17 | Custom Open dialog |
| SFPPutFile | $1017 | Custom Save dialog |

## Filter Procedures

```
Filter Procedure:
  Input:
    - Pointer to file info block
    - Contains file type, name, etc.

  Output:
    - TRUE to show file in list
    - FALSE to hide file

  Purpose:
    - Implement custom file filtering
    - Beyond simple type matching
```

## Dialog Hook Procedures

```
Dialog Hook:
  Input:
    - Item number hit
    - Dialog pointer

  Output:
    - Same item (normal handling)
    - Different item (redirect)
    - 0 (ignore event)

  Purpose:
    - Add custom items
    - Modify behavior
    - Handle special cases
```

## Type List

```
Type List Format:
  count  (2) - Number of types
  types  (n) - Array of file types

Special Values:
  count = 0    - Show all file types
  count = -1   - Show no files (folders only)

Example:
  dc.w  3        ; 3 types
  dc.w  $04      ; TXT
  dc.w  $B0      ; SRC
  dc.w  $FF      ; SYS
```

## Volume Navigation

```
Navigation Controls:
  Volume Popup - Shows current path
  Eject Button - Eject current disk
  Desktop Button - Go to desktop level
  Drive Button - Cycle through volumes

Tab Key:
  TAB - Next volume
  Shift-TAB - Previous volume
```

## Multiple Selection

```
SFMultiGet (System 6.0):
  - Shift-click extends
  - Command-click toggles
  - Returns list of files
  - Each file in reply array
```

## Source Files

| File | Description |
|------|-------------|
| sf.asm | Standard File implementation |
| sfmain.asm | Main entry points |
| GlobalEqu.aii | Equates and structures |
| Dialogs.aii | Dialog templates |
| custompopup.aii | Custom popup support |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Dialog Manager | Dialog display |
| List Manager | File list |
| GS/OS | File system access |
| Resource Manager | Dialog resources |
| LineEdit | File name entry |

## References

- GSToolbox/StdFile/
- Apple IIGS Toolbox Reference Volume 2