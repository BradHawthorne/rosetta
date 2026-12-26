# Standard File Function Map (Tool #17)

| Property | Value |
|----------|-------|
| Component | Standard File Function Map (Tool #17) |
| Tool Number | $17 (23) |
| ROM Versions | 3.0 |
| Source Files | `GSToolbox/StdFile/` |


Source: `GSToolbox/StdFile/`
Tool Number: $17 (23)
Version: 3.0

## Standard File Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $0117 | SFBootInit | Boot-time initialization |
| 2 | $0217 | SFStartUp | Application startup |
| 3 | $0317 | SFShutDown | Application shutdown |
| 4 | $0417 | SFVersion | Get version ($0300) |
| 5 | $0517 | SFReset | Reset |
| 6 | $0617 | SFStatus | Check if active |
| 7 | $0717 | (spare) | Not implemented |
| 8 | $0817 | (spare) | Not implemented |

### Open Dialogs ($09-$0C)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $0917 | SFGetFile | Standard Open dialog |
| 10 | $0A17 | SFGetFile2 | Extended Open dialog |
| 11 | $0B17 | SFMultiGet | Multiple selection Open |
| 12 | $0C17 | SFAllCaps | All file types Open |

### Save Dialogs ($0D-$0E)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 13 | $0D17 | SFPutFile | Standard Save dialog |
| 14 | $0E17 | SFPutFile2 | Extended Save dialog |

### Custom Dialogs ($0F-$10)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 15 | $0F17 | SFPGetFile | Custom Open dialog |
| 16 | $1017 | SFPPutFile | Custom Save dialog |

### Extended Calls ($11+)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 17 | $1117 | SFPMultiGet2 | Extended multi-select |
| 18 | $1217 | SFReScan | Rescan directory |
| 19 | $1317 | SFShowInvisible | Show invisible files |

## Internal Functions

### Dialog Management

| Label | Description |
|-------|-------------|
| SetupDialog | Initialize dialog |
| RunDialog | Run dialog loop |
| CloseDialog | Close and cleanup |
| HandleItem | Process dialog item |

### File List

| Label | Description |
|-------|-------------|
| BuildFileList | Build file list |
| FilterFiles | Apply filter procedure |
| SortFileList | Sort by name |
| UpdateList | Update list display |

### Navigation

| Label | Description |
|-------|-------------|
| OpenFolder | Navigate into folder |
| GoToParent | Go to parent directory |
| GoToDesktop | Go to desktop level |
| ChangeVolume | Switch volumes |

### Selection

| Label | Description |
|-------|-------------|
| SelectFile | Select file in list |
| DeselectFile | Deselect file |
| GetSelection | Get current selection |
| ConfirmSelection | Validate selection |

## Call Conventions

### SFStartUp

```
Input:
  Push UserID (word) - Memory manager ID
  Push DirectPage (word) - Direct page address
```

### SFGetFile

```
Input:
  Push WhereX (word) - Dialog X position
  Push WhereY (word) - Dialog Y position
  Push PromptPtr (long) - Prompt string
  Push FilterProc (long) - Filter procedure (or 0)
  Push TypeListPtr (long) - Type list (or 0)
  Push ReplyPtr (long) - Reply record buffer

Output:
  Reply record filled with selection
  (check Ngood/Ogood for success)
```

### SFGetFile2

```
Input:
  Push WhereX (word) - Dialog X position
  Push WhereY (word) - Dialog Y position
  Push PromptVerb (word) - Prompt verb
  Push PromptRef (long) - Prompt reference
  Push FilterProc (long) - Filter procedure
  Push TypeListPtr (long) - Type list
  Push ReplyPtr (long) - Reply record

Output:
  Reply record filled with selection
```

### SFMultiGet

```
Input:
  Push WhereX (word) - Dialog X position
  Push WhereY (word) - Dialog Y position
  Push PromptPtr (long) - Prompt string
  Push FilterProc (long) - Filter procedure
  Push TypeListPtr (long) - Type list
  Push ReplyPtr (long) - Reply record

Output:
  Multiple selections in reply list
```

### SFAllCaps

```
Input:
  Push WhereX (word) - Dialog X position
  Push WhereY (word) - Dialog Y position
  Push PromptPtr (long) - Prompt string
  Push FilterProc (long) - Filter procedure
  Push ReplyPtr (long) - Reply record

Output:
  Reply with any file type
```

### SFPutFile

```
Input:
  Push WhereX (word) - Dialog X position
  Push WhereY (word) - Dialog Y position
  Push PromptPtr (long) - Prompt string
  Push NamePtr (long) - Default file name
  Push MaxLen (word) - Maximum name length
  Push ReplyPtr (long) - Reply record

Output:
  Reply record with save path/name
```

### SFPutFile2

```
Input:
  Push WhereX (word) - Dialog X position
  Push WhereY (word) - Dialog Y position
  Push PromptVerb (word) - Prompt verb
  Push PromptRef (long) - Prompt reference
  Push NameVerb (word) - Name verb
  Push NameRef (long) - Default name
  Push MaxLen (word) - Maximum length
  Push ReplyPtr (long) - Reply record

Output:
  Reply record with save path/name
```

### SFPGetFile

```
Input:
  Push WhereX (word) - Dialog X position
  Push WhereY (word) - Dialog Y position
  Push PromptPtr (long) - Prompt string
  Push FilterProc (long) - Filter procedure
  Push TypeListPtr (long) - Type list
  Push DialogHook (long) - Dialog hook procedure
  Push DialogPtr (long) - Custom dialog template
  Push ReplyPtr (long) - Reply record

Output:
  Reply with custom dialog handling
```

### SFPPutFile

```
Input:
  Push WhereX (word) - Dialog X position
  Push WhereY (word) - Dialog Y position
  Push PromptPtr (long) - Prompt string
  Push NamePtr (long) - Default name
  Push MaxLen (word) - Maximum length
  Push DialogHook (long) - Dialog hook
  Push DialogPtr (long) - Custom dialog
  Push ReplyPtr (long) - Reply record

Output:
  Reply with custom dialog handling
```

### SFShowInvisible

```
Input:
  Push ShowFlag (word) - TRUE to show invisibles

Output:
  Invisible files shown/hidden in list
```

## Filter Procedure Interface

```
Filter Procedure:
  Input (on stack):
    FileInfoPtr (long) - Pointer to file info

  Output:
    A = TRUE (non-zero) - Show file
    A = FALSE (0) - Hide file

  Note:
    Called for each file in directory
```

## Dialog Hook Interface

```
Dialog Hook:
  Input (on stack):
    Item (word) - Item number hit
    DialogPtr (long) - Dialog pointer

  Output:
    A = Item number to process
    A = 0 to ignore event

  Note:
    Called for each dialog event
```

## Notes

1. **WhereX/WhereY = -1** centers dialog on screen.

2. **FilterProc = 0** uses type list filtering only.

3. **TypeList = 0** shows all file types.

4. **Reply record** must be pre-allocated.

5. **Check Ngood/Ogood** before using other reply fields.

6. **Custom dialogs** can add items to standard dialog.

7. **SFMultiGet** returns linked list for multiple files.

8. **Path popup** shows current directory hierarchy.

## References

- GSToolbox/StdFile/
- Apple IIGS Toolbox Reference Volume 2