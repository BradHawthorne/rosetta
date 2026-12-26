# Resource Manager Function Map (Tool #1E)

| Property | Value |
|----------|-------|
| Component | Resource Manager Function Map (Tool #1E) |
| Tool Number | $1E (30) |
| ROM Versions | 1.03 |
| Source Files | `GSToolbox/ResourceMgr/Resource.a` |


Source: `GSToolbox/ResourceMgr/Resource.a`
Tool Number: $1E (30)
Version: 1.03

## Resource Manager Call Table

### Initialization ($01-$08)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 1 | $011E | ResourceBootInit | Boot-time initialization |
| 2 | $021E | ResourceStartUp | Application startup |
| 3 | $031E | ResourceShutDown | Application shutdown |
| 4 | $041E | ResourceVersion | Get version number |
| 5 | $051E | ResourceReset | Reset |
| 6 | $061E | ResourceStatus | Check if active |
| 7 | $071E | (spare) | Not implemented |
| 8 | $081E | (spare) | Not implemented |

### File Operations ($09-$0B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 9 | $091E | CreateResourceFile | Create new resource file |
| 10 | $0A1E | OpenResourceFile | Open resource file |
| 11 | $0B1E | CloseResourceFile | Close resource file |

### Resource Modification ($0C-$10)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 12 | $0C1E | AddResource | Add resource to file |
| 13 | $0D1E | UpdateResourceFile | Write changes to disk |
| 14 | $0E1E | LoadResource | Load resource into memory |
| 15 | $0F1E | RemoveResource | Remove resource from file |
| 16 | $101E | MarkResourceChange | Mark resource as changed |

### Current File/App ($11-$14)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 17 | $111E | SetCurResourceFile | Set current resource file |
| 18 | $121E | GetCurResourceFile | Get current resource file |
| 19 | $131E | SetCurResourceApp | Set current application |
| 20 | $141E | GetCurResourceApp | Get current application |

### Resource Location ($15-$19)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 21 | $151E | HomeResourceFile | Find file containing resource |
| 22 | $161E | GetResourceHandle | Get handle of loaded resource |
| 23 | $171E | UniqueResourceID | Find unused resource ID |
| 24 | $181E | ReleaseResource | Release resource from memory |
| 25 | $191E | DetachResource | Detach resource from file |

### Resource Handles ($1A-$1B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 26 | $1A1E | SetResourceHandle | Set resource handle |
| 27 | $1B1E | GetOpenFileRefNum | Get GS/OS file reference |

### Resource Information ($1C-$1F)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 28 | $1C1E | GetResourceSize | Get resource size |
| 29 | $1D1E | GetResourceAttr | Get resource attributes |
| 30 | $1E1E | SetResourceAttr | Set resource attributes |
| 31 | $1F1E | WriteResource | Write resource to disk |

### Enumeration ($20-$24)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 32 | $201E | CountTypes | Count resource types in file |
| 33 | $211E | GetIndType | Get type by index |
| 34 | $221E | CountResources | Count resources of type |
| 35 | $231E | GetIndResource | Get resource ID by index |
| 36 | $241E | MatchResourceHandle | Find resource by handle |

### Search Depth ($25-$26)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 37 | $251E | SetResourceFileDepth | Set search depth for file |
| 38 | $261E | GetResourceFileDepth | Get search depth |

### ROM Resources ($27-$28)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 39 | $271E | LoadAbsResource | Load resource to absolute address |
| 40 | $281E | ReleaseRomResource | Release ROM resource |

### Load Flags ($29)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 41 | $291E | SetResourceLoad | Set auto-load behavior |

### Converters ($2A-$2B)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 42 | $2A1E | SetResourceConverter | Install type converter |
| 43 | $2B1E | GetResourceConverter | Get type converter |

### Extended ($2C-$2F)

| Index | Call Number | Label | Description |
|-------|-------------|-------|-------------|
| 44 | $2C1E | ResourceSCBError | Get/set SCB error code |
| 45 | $2D1E | OpenResourceFileByID | Open by ID |
| 46 | $2E1E | CompactResourceFile | Compact file |
| 47 | $2F1E | GetMapHandle | Get resource map handle |

## Call Conventions

### ResourceStartUp

```
Input:
  Push UserID (word) - Memory manager ID
```

### OpenResourceFile

```
Input:
  Push result space (2 bytes)
  Push OpenMode (word) - 0=read, 1=write, 2=read/write
  Push MapPtr (long) - Ptr to receive map address (or 0)
  Push PathPtr (long) - Pathname

Output:
  Pop FileID (word) - Resource file ID
```

### CloseResourceFile

```
Input:
  Push FileID (word) - File to close
```

### CreateResourceFile

```
Input:
  Push Access (word) - File access code
  Push FileType (word) - GS/OS file type
  Push AuxType (long) - Auxiliary type
  Push PathPtr (long) - Pathname
```

### LoadResource

```
Input:
  Push result space (4 bytes)
  Push ResType (word) - Resource type
  Push ResID (long) - Resource ID

Output:
  Pop Handle (long) - Handle to resource
```

### AddResource

```
Input:
  Push Handle (long) - Handle of data to add
  Push Attrs (word) - Resource attributes
  Push ResType (word) - Resource type
  Push ResID (long) - Resource ID
```

### RemoveResource

```
Input:
  Push ResType (word) - Resource type
  Push ResID (long) - Resource ID
```

### ReleaseResource

```
Input:
  Push Depth (word) - Search depth
  Push ResType (word) - Resource type
  Push ResID (long) - Resource ID
```

### GetResourceSize

```
Input:
  Push result space (4 bytes)
  Push ResType (word)
  Push ResID (long)

Output:
  Pop Size (long) - Size in bytes
```

### GetResourceAttr

```
Input:
  Push result space (2 bytes)
  Push ResType (word)
  Push ResID (long)

Output:
  Pop Attrs (word) - Attribute flags
```

### SetResourceAttr

```
Input:
  Push Attrs (word) - New attributes
  Push ResType (word)
  Push ResID (long)
```

### UniqueResourceID

```
Input:
  Push result space (4 bytes)
  Push IdSearch (word) - Search scope
  Push ResType (word)

Output:
  Pop ResID (long) - Unused resource ID
```

### HomeResourceFile

```
Input:
  Push result space (2 bytes)
  Push ResType (word)
  Push ResID (long)

Output:
  Pop FileID (word) - File containing resource
```

### CountTypes

```
Input:
  Push result space (2 bytes)

Output:
  Pop Count (word) - Number of types
```

### GetIndType

```
Input:
  Push result space (2 bytes)
  Push Index (word) - 1-based index

Output:
  Pop ResType (word) - Resource type at index
```

### CountResources

```
Input:
  Push result space (2 bytes)
  Push ResType (word)

Output:
  Pop Count (word) - Number of resources
```

### GetIndResource

```
Input:
  Push result space (4 bytes)
  Push ResType (word)
  Push Index (word) - 1-based index

Output:
  Pop ResID (long) - Resource ID at index
```

### SetResourceFileDepth

```
Input:
  Push Depth (word) - Search depth
  Push FileID (word) - File ID
```

### GetResourceFileDepth

```
Input:
  Push result space (2 bytes)
  Push FileID (word)

Output:
  Pop Depth (word) - Current search depth
```

## Notes

1. **File IDs** are assigned by the Resource Manager, starting at 1.

2. **Resource IDs** are unique within a type in a file.

3. **Search depth** controls how many files are searched.

4. **Converters** are called automatically on load/save.

5. **resChanged** is set automatically when data modified.

6. **Memory handles** are locked while resource is in use.

7. **UpdateResourceFile** must be called to persist changes.

## References

- GSToolbox/ResourceMgr/Resource.a
- Apple IIGS Toolbox Reference Volume 1