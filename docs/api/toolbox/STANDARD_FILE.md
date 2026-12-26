# Standard File Tool ($17)

## Overview

| Property | Value |
|----------|-------|
| Tool Number | $17 |
| Tool Name | Standard File |
| Version | $0304 (System 6.0.1) |
| Introduced | System 4.0 |
| Memory | Loadable Tool |
| Source | `GSToolbox/StdFile/` |

## Purpose

Standard File provides the user interface for file open and save operations. It presents familiar dialogs that let users navigate the file system, select files to open, or choose locations for saving files. The tool handles file type filtering, multiple file selection, custom dialogs, and integrates with GS/OS for full long-filename and AppleShare support.

## Historical Context

Standard File was completely rewritten for GS/OS in 1988, replacing the original ProDOS-era Standard File with modern toolbox-based dialogs. The rewrite by Harry Yee leveraged the List Manager, Dialog Manager, and other System 5.0 tools that weren't available when Standard File was first written.

Key evolution:
- **1988**: Complete rewrite for GS/OS with List Manager integration
- **1989**: Multi-file selection (SFMultiGet2), custom icon hooks, AppleShare support
- **1990**: Volume popup menu, OS notification queue integration
- **1991**: Dave Lyons enhancements - path popup menu, international sorting, Format/Erase integration
- **1993**: Steve Stephenson enhancements - multiple edit lines, Cmd+Arrow key equivalents

## Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                    Application                                   │
│         SFGetFile2() / SFPutFile2() / SFMultiGet2()             │
├─────────────────────────────────────────────────────────────────┤
│                   Standard File ($17)                            │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                   Dialog Layer                            │   │
│  │  Get/Put/Multi dialogs • Custom dialog templates          │   │
│  │  640/320 mode variants • Path display • File list        │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                 File System Layer                         │   │
│  │  Volume enumeration • Directory traversal                 │   │
│  │  File type filtering • AppleShare access control          │   │
│  └──────────────────────────────────────────────────────────┘   │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                  Event Handling                           │   │
│  │  OS notification queue • Disk switch events               │   │
│  │  Key equivalents • Mouse tracking                        │   │
│  └──────────────────────────────────────────────────────────┘   │
├─────────────────────────────────────────────────────────────────┤
│         List Manager    Dialog Manager    QDAux    GS/OS        │
└─────────────────────────────────────────────────────────────────┘
```

## Data Structures

### Reply Records

```
NewReplyRecord (18 bytes):
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Name      │ Description                        │
├────────┼──────┼───────────┼────────────────────────────────────┤
│ +$00   │  2   │ good      │ Boolean: TRUE if user selected     │
│ +$02   │  2   │ fileType  │ File type of selected file         │
│ +$04   │  4   │ auxType   │ Auxiliary type (full 4 bytes)      │
│ +$08   │  2   │ nameVerb  │ Name reference descriptor          │
│ +$0A   │  4   │ nameRef   │ Name reference (ptr/handle/resID)  │
│ +$0E   │  2   │ pathVerb  │ Path reference descriptor          │
│ +$10   │  4   │ pathRef   │ Path reference (ptr/handle/resID)  │
└─────────────────────────────────────────────────────────────────┘

OldReplyRecord (148 bytes):
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Name      │ Description                        │
├────────┼──────┼───────────┼────────────────────────────────────┤
│ +$00   │  2   │ good      │ Boolean: TRUE if user selected     │
│ +$02   │  2   │ fileType  │ File type (ProDOS compatible)      │
│ +$04   │  2   │ auxType   │ Auxiliary type (2 bytes only)      │
│ +$06   │ 16   │ name      │ Pascal string filename (15 chars)  │
│ +$16   │ 129  │ path      │ Pascal string full pathname        │
└─────────────────────────────────────────────────────────────────┘

MultiReplyRecord (6+ bytes):
┌─────────────────────────────────────────────────────────────────┐
│ Offset │ Size │ Name        │ Description                      │
├────────┼──────┼─────────────┼──────────────────────────────────┤
│ +$00   │  2   │ numSelected │ Number of files selected         │
│ +$02   │  4   │ pathsHandle │ Handle to file paths data        │
└─────────────────────────────────────────────────────────────────┘

MultiReplyRecord Paths Data:
┌─────────────────────────────────────────────────────────────────┐
│ +$00   │  2   │ bufferSize  │ Total size of buffer             │
│ For each file:                                                   │
│ +N     │  2   │ fileType    │ File type                        │
│ +N+2   │  4   │ auxType     │ Auxiliary type                   │
│ +N+6   │  2   │ pathLen     │ Length of path string            │
│ +N+8   │  var │ pathStr     │ Path string (e.g., "8:filename") │
└─────────────────────────────────────────────────────────────────┘
```

### Reference Verbs

| Value | Name | Description |
|-------|------|-------------|
| 0 | Pointer | Direct pointer to C1 input string |
| 1 | Handle | Handle to C1 input string |
| 2 | Resource ID | Resource ID (not valid in reply records) |
| 3 | Null | No reference / empty |

### Type List Structure

```
TypeList (Old Format - ProDOS):
┌─────────────────────────────────────────────────────────────────┐
│ +$00   │  1   │ numTypes   │ Number of file types (or -1)      │
│ +$01   │  var │ types[]    │ Array of 1-byte ProDOS file types │
└─────────────────────────────────────────────────────────────────┘
Note: numTypes = -1 ($FF) means display all files

TypeList (New Format - GS/OS):
┌─────────────────────────────────────────────────────────────────┐
│ +$00   │  2   │ numEntries │ Number of type entries            │
│ For each entry:                                                  │
│ +N     │  2   │ flags      │ Flags (bit 15 = use wildcard)     │
│ +N+2   │  2   │ fileType   │ File type ($0000 = any)           │
│ +N+4   │  4   │ auxType    │ Auxiliary type ($00000000 = any)  │
└─────────────────────────────────────────────────────────────────┘
```

### Dialog Items

Standard dialogs contain these items:

| Item # | Get Dialog | Put Dialog |
|--------|------------|------------|
| 1 | Open button | Save button |
| 2 | Close button | Close button |
| 3 | Disks button | Disks button |
| 4 | Cancel button | Cancel button |
| 5 | Accept button (multi) / Scroll (single) | New Folder button |
| 6 | Path display | K Free/Used display |
| 7 | File list area | Path display |
| 8 | Prompt text | File list area |
| 9 | - | Prompt text |
| 10 | - | Edit line (filename) |
| 11 | - | K Free/Used text |

### FGetPutFlag Bits

Internal flags used during dialog operation:

| Bit | Mask | Name | Description |
|-----|------|------|-------------|
| 15 | $8000 | PutFlag | 1 = Put dialog, 0 = Get dialog |
| 14 | $4000 | Size320Flag | 1 = 320 mode, 0 = 640 mode |
| 13 | $2000 | PatchedFlag | 1 = Custom dialog template |
| 12 | $1000 | PathDrawPatched | Path draw routine patched |
| 7 | $0080 | HaveVisibleEdit | Put dialog has visible edit line |
| 6 | $0040 | TabBackwards | Previous drive (reverse tab) |
| 5 | $0020 | FunkyPutFile | Line edit outside window |
| 4 | $0010 | PutFileListActive | List control active in PutFile |
| 3 | $0008 | InVolumeList | Displaying volume list |
| 2 | $0004 | TABorMouseDown | TAB key hit |
| 1 | $0002 | MultiFileMode | Multi-file selection mode |
| 0 | $0001 | OldStyleFlag | Old-style call (ProDOS) |

## Entry Points

### Tool Call Table

| Number | Function | Description |
|--------|----------|-------------|
| $0117 | SFBootInit | Initialize at boot |
| $0217 | SFStartUp | Start Standard File |
| $0317 | SFShutDown | Shut down Standard File |
| $0417 | SFVersion | Return version number |
| $0517 | SFReset | Reset Standard File |
| $0617 | SFStatus | Return status |
| $0717 | Reserved | - |
| $0817 | Reserved | - |
| $0917 | SFGetFile | ProDOS-style Get File |
| $0A17 | SFPutFile | ProDOS-style Put File |
| $0B17 | SFPGetFile | Custom Get File (ProDOS) |
| $0C17 | SFPPutFile | Custom Put File (ProDOS) |
| $0D17 | SFAllCaps | Set all-caps mode |
| $0E17 | SFGetFile2 | GS/OS-style Get File |
| $0F17 | SFPutFile2 | GS/OS-style Put File |
| $1017 | SFPGetFile2 | Custom Get File (GS/OS) |
| $1117 | SFPPutFile2 | Custom Put File (GS/OS) |
| $1217 | SFSetInvisible | Show/hide invisible files |
| $1317 | SFReScan2 | Rescan file list |
| $1417 | SFMultiGet2 | Multi-file Get |
| $1517 | SFPMultiGet2 | Custom Multi-file Get |

## Function Reference

### Lifecycle Functions

#### SFBootInit ($0117)
```
SFBootInit()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Initializes Standard File at boot time.
```

#### SFStartUp ($0217)
```
SFStartUp(userID, directPage)

Inputs:  userID     - Word: Memory Manager user ID
         directPage - Word: Direct page address for tool
                      (must not be 0)
Outputs: A = error code
         Carry set if error

Starts Standard File tool. Automatically loads and starts
the List Manager if not already active.
```

#### SFShutDown ($0317)
```
SFShutDown()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Shuts down Standard File and releases resources.
```

#### SFVersion ($0417)
```
SFVersion(): version

Inputs:  None
Outputs: A = version number ($0304)

Returns the Standard File version number.
```

#### SFReset ($0517)
```
SFReset()

Inputs:  None
Outputs: A = 0 (no error)
         Carry clear

Resets Standard File to initial state.
```

#### SFStatus ($0617)
```
SFStatus(): status

Inputs:  None
Outputs: A = status (high bit set if active)

Returns Standard File activity status.
```

### Get File Functions

#### SFGetFile ($0917)
```
SFGetFile(whereX, whereY, promptPtr, filterProc, typeList, replyPtr)

Inputs:  whereX     - Word: X coordinate of dialog
         whereY     - Word: Y coordinate of dialog
         promptPtr  - Long: Pointer to prompt Pascal string
         filterProc - Long: Pointer to filter procedure (or NIL)
         typeList   - Long: Pointer to type list (or NIL for all)
         replyPtr   - Long: Pointer to OldReplyRecord
Outputs: A = error code
         Carry set if error
         Reply record filled in

Displays ProDOS-style Get File dialog for selecting a file.
Returns pathname in prefix 0 format with colon separators.
```

#### SFGetFile2 ($0E17)
```
SFGetFile2(whereX, whereY, promptVerb, promptRef, filterProc,
           typeList, replyPtr)

Inputs:  whereX     - Word: X coordinate of dialog
         whereY     - Word: Y coordinate of dialog
         promptVerb - Word: Prompt reference descriptor (0-2)
         promptRef  - Long: Prompt reference (per verb)
         filterProc - Long: Pointer to filter procedure (or NIL)
         typeList   - Long: Pointer to GS/OS type list (or NIL)
         replyPtr   - Long: Pointer to NewReplyRecord
Outputs: A = error code
         Carry set if error
         Reply record filled in

Displays GS/OS-style Get File dialog with long filename support.
Returns pathname in prefix 8 format with colon separators.
```

#### SFPGetFile ($0B17)
```
SFPGetFile(whereX, whereY, promptPtr, filterProc, typeList,
           dialogTemplate, dialogHook, replyPtr)

Inputs:  whereX         - Word: X coordinate of dialog
         whereY         - Word: Y coordinate of dialog
         promptPtr      - Long: Pointer to prompt Pascal string
         filterProc     - Long: Pointer to filter procedure
         typeList       - Long: Pointer to type list
         dialogTemplate - Long: Pointer to custom dialog template
         dialogHook     - Long: Pointer to dialog hook procedure
         replyPtr       - Long: Pointer to OldReplyRecord
Outputs: A = error code
         Carry set if error

Custom Get File dialog with user-defined template (ProDOS-style).
```

#### SFPGetFile2 ($1017)
```
SFPGetFile2(whereX, whereY, itemDrawProc, promptVerb, promptRef,
            filterProc, typeList, dialogTemplate, dialogHook, replyPtr)

Inputs:  whereX         - Word: X coordinate of dialog
         whereY         - Word: Y coordinate of dialog
         itemDrawProc   - Long: Custom item draw procedure
         promptVerb     - Word: Prompt reference descriptor
         promptRef      - Long: Prompt reference
         filterProc     - Long: Pointer to filter procedure
         typeList       - Long: Pointer to GS/OS type list
         dialogTemplate - Long: Pointer to custom dialog template
         dialogHook     - Long: Pointer to dialog hook procedure
         replyPtr       - Long: Pointer to NewReplyRecord
Outputs: A = error code
         Carry set if error

Custom Get File dialog with user-defined template (GS/OS-style).
```

### Put File Functions

#### SFPutFile ($0A17)
```
SFPutFile(whereX, whereY, promptPtr, defaultName, maxLen, replyPtr)

Inputs:  whereX      - Word: X coordinate of dialog
         whereY      - Word: Y coordinate of dialog
         promptPtr   - Long: Pointer to prompt Pascal string
         defaultName - Long: Pointer to default filename
         maxLen      - Word: Maximum filename length (max 32)
         replyPtr    - Long: Pointer to OldReplyRecord
Outputs: A = error code
         Carry set if error
         Reply record filled in

Displays ProDOS-style Put File dialog for saving a file.
Handles filename validation and replace confirmation.
```

#### SFPutFile2 ($0F17)
```
SFPutFile2(whereX, whereY, promptVerb, promptRef, nameVerb,
           nameRef, replyPtr)

Inputs:  whereX     - Word: X coordinate of dialog
         whereY     - Word: Y coordinate of dialog
         promptVerb - Word: Prompt reference descriptor
         promptRef  - Long: Prompt reference
         nameVerb   - Word: Default name reference descriptor
         nameRef    - Long: Default name reference
         replyPtr   - Long: Pointer to NewReplyRecord
Outputs: A = error code
         Carry set if error
         Reply record filled in

Displays GS/OS-style Put File dialog with long filename support.
Maximum filename length is 32 characters.
```

#### SFPPutFile ($0C17)
```
SFPPutFile(whereX, whereY, promptPtr, defaultName, maxLen,
           dialogTemplate, dialogHook, replyPtr)

Inputs:  whereX         - Word: X coordinate of dialog
         whereY         - Word: Y coordinate of dialog
         promptPtr      - Long: Pointer to prompt Pascal string
         defaultName    - Long: Pointer to default filename
         maxLen         - Word: Maximum filename length
         dialogTemplate - Long: Pointer to custom dialog template
         dialogHook     - Long: Pointer to dialog hook procedure
         replyPtr       - Long: Pointer to OldReplyRecord
Outputs: A = error code
         Carry set if error

Custom Put File dialog with user-defined template (ProDOS-style).
```

#### SFPPutFile2 ($1117)
```
SFPPutFile2(whereX, whereY, itemDrawProc, promptVerb, promptRef,
            nameVerb, nameRef, dialogTemplate, dialogHook, replyPtr)

Inputs:  whereX         - Word: X coordinate of dialog
         whereY         - Word: Y coordinate of dialog
         itemDrawProc   - Long: Custom item draw procedure
         promptVerb     - Word: Prompt reference descriptor
         promptRef      - Long: Prompt reference
         nameVerb       - Word: Default name reference descriptor
         nameRef        - Long: Default name reference
         dialogTemplate - Long: Pointer to custom dialog template
         dialogHook     - Long: Pointer to dialog hook procedure
         replyPtr       - Long: Pointer to NewReplyRecord
Outputs: A = error code
         Carry set if error

Custom Put File dialog with user-defined template (GS/OS-style).
```

### Multi-File Selection

#### SFMultiGet2 ($1417)
```
SFMultiGet2(whereX, whereY, promptVerb, promptRef, filterProc,
            typeList, replyPtr)

Inputs:  whereX     - Word: X coordinate of dialog
         whereY     - Word: Y coordinate of dialog
         promptVerb - Word: Prompt reference descriptor
         promptRef  - Long: Prompt reference
         filterProc - Long: Pointer to filter procedure
         typeList   - Long: Pointer to GS/OS type list
         replyPtr   - Long: Pointer to MultiReplyRecord
Outputs: A = error code
         Carry set if error
         Reply record filled in with selected files

Displays Get File dialog allowing multiple file selection.
User can Shift-click or use Accept button to select multiple files.
```

#### SFPMultiGet2 ($1517)
```
SFPMultiGet2(whereX, whereY, itemDrawProc, promptVerb, promptRef,
             filterProc, typeList, dialogTemplate, dialogHook, replyPtr)

Inputs:  whereX         - Word: X coordinate of dialog
         whereY         - Word: Y coordinate of dialog
         itemDrawProc   - Long: Custom item draw procedure
         promptVerb     - Word: Prompt reference descriptor
         promptRef      - Long: Prompt reference
         filterProc     - Long: Pointer to filter procedure
         typeList       - Long: Pointer to GS/OS type list
         dialogTemplate - Long: Pointer to custom dialog template
         dialogHook     - Long: Pointer to dialog hook procedure
         replyPtr       - Long: Pointer to MultiReplyRecord
Outputs: A = error code
         Carry set if error

Custom multi-file Get dialog with user-defined template.
```

### Utility Functions

#### SFAllCaps ($0D17)
```
SFAllCaps(flag)

Inputs:  flag - Word: TRUE = uppercase only, FALSE = mixed case
Outputs: None

Sets whether filenames display in all uppercase or mixed case.
Primarily for compatibility with older applications.
```

#### SFSetInvisible ($1217)
```
SFSetInvisible(flag)

Inputs:  flag - Word: non-zero = show invisible files
Outputs: None

Controls whether invisible files are displayed in the file list.
Default is to hide invisible files.
```

#### SFReScan2 ($1317)
```
SFReScan2(filterProc, typeList)

Inputs:  filterProc - Long: New filter procedure (or NIL for no change)
         typeList   - Long: New type list (or NIL for no change)
Outputs: A = error code
         Carry set if error

Rescans the current directory with new filter criteria.
Called from within a dialog hook procedure to refresh the file list.
Works in both file list and volume list views.
```

## Callback Procedures

### Filter Procedure

Called for each file to determine if it should be displayed:

```
filterProc(fileInfo): Boolean

For new calls (GS/OS format), receives full GetDirEntry parameters.
For old calls, receives converted ProDOS directory entry format.

Return: TRUE ($FFFF) to display file, FALSE ($0000) to hide
```

### Dialog Hook Procedure

Called after each ModalDialog return:

```
dialogHook(itemHit, dialogPtr)

Inputs:  itemHit   - Word: Dialog item that was hit
         dialogPtr - Long: Pointer to dialog record
Return:  Modified itemHit (or 0 to continue modal loop)
```

### Custom Draw Procedure

Called to draw each file list item:

```
drawProc(memberPtr, listRect)

Inputs:  memberPtr - Long: Pointer to list member data
         listRect  - Rect: Rectangle to draw in
```

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| $1701 | BadVerbPrompt | Invalid prompt verb (must be 0-2) |
| $1702 | BadVerbName | Invalid name verb (must be 0-3) |
| $1703 | BadVerbDialog | Invalid dialog verb |
| $1704 | BadVerbRRName | Reply record name verb = 2 (invalid) |
| $1705 | BadVerbRRPath | Reply record path verb = 2 (invalid) |
| $17FF | sfNotStarted | Standard File not started (WAP = 0) |

GS/OS errors may also be returned for file system operations.

## Key Equivalents

| Key | Action |
|-----|--------|
| Return/Enter | Open/Save (if button active) |
| Escape | Cancel |
| Cmd-D | Disks button |
| Cmd-Shift-Up | Disks button |
| Cmd-Right | Next volume |
| Cmd-Left | Previous volume |
| Cmd-Tab | Next volume |
| Tab | Move between controls |
| Cmd-Tab | Toggle list/edit line (Put dialogs) |
| Up/Down | Navigate file list |
| Letter keys | Jump to file starting with letter |

## Implementation Notes

### Memory Requirements

Standard File allocates several handles during operation:
- List pointer handle (variable)
- Strings handle (512+ bytes)
- Name buffer handle (256 bytes)
- DInfo buffer handle (135 bytes)
- List record handle (40 bytes)
- Size info handle (32 bytes)

### Volume Detection

Standard File monitors disk insertion/ejection via the OS notification queue. It calls `ScanDevices` to detect newly inserted media and `HandleDiskInsert` for format/initialize dialogs on unrecognized disks.

### Path Display

The path item shows:
- Down-arrow icon (popup menu for navigation)
- File system name (HFS, ProDOS, etc.)
- Current directory path
- Padlock icon if write-protected

Clicking the down-arrow pops up a menu to navigate up the directory hierarchy.

### Sorting

File lists use `SortList` with international-aware string comparison. Volume lists are sorted alphabetically. The sort routine ignores leading colons on volume names.

### AppleShare Support

Standard File handles AppleShare volumes specially:
- Grays out folders without access privileges
- Displays appropriate error messages for access denied
- Supports user folder paths for Printer.Setup

### Custom Dialogs

When using custom dialog templates:
1. Templates must include required items in correct positions
2. Standard File patches the path draw routine at runtime
3. Templates are unpatched on exit to avoid stale pointers
4. Edit line items outside the window enable "choose directory" mode

## Version History

| Version | Date | Changes |
|---------|------|---------|
| $0301 | 1989 | Initial GS/OS release |
| $0302 | 1989 | Multi-file support, custom icon hooks |
| $0303 | 1990 | Volume popup, notification queue |
| $0304 | 1993 | System 6.0.1 - multiple edit lines, key equivalents |

## See Also

- Dialog Manager ($15) - Modal dialog infrastructure
- List Manager ($1C) - File list display
- QuickDraw Auxiliary ($12) - GetSysIcon for file icons
- GS/OS Reference - File system calls

## Source Files

| File | Description |
|------|-------------|
| `sf.asm` | Main implementation, all entry points |
| `sfmain.asm` | Tool startup, call table |
| `GlobalEqu.aii` | Data structures, equates |
| `Dialogs.aii` | Standard dialog templates |
| `CustomPopUp.aii` | Volume popup menu code |

---
*Last Updated: 2026-02-01*
*Standard File Tool Documentation*
