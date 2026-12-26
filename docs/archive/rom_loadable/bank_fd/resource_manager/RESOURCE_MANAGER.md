# Resource Manager Documentation (Tool #1E)

| Property | Value |
|----------|-------|
| Component | Resource Manager Documentation (Tool #1E) |
| Tool Number | $1E (30) |
| Location | Banks $FD-$FE (Toolbox) |
| ROM Versions | 1.03 |
| Source Files | `GSToolbox/ResourceMgr/` |


Source: `GSToolbox/ResourceMgr/`
ROM Location: Banks $FD-$FE (Toolbox)
Version: 1.03
Tool Number: $1E (30)

## Overview

The Resource Manager reads and writes typed, named data blocks (resources) to disk and manages them in memory. Written by Dan Oliver, it provides a flexible mechanism for storing and retrieving application data separate from code.

### Key Features

1. **Typed resources** - Resources identified by type and ID
2. **Multiple files** - Resource fork and separate files
3. **Memory caching** - Resources cached after loading
4. **Automatic loading** - Resources loaded on demand
5. **Converter support** - Transform resources on load/save
6. **Search path** - Multiple files searched in order

## Resource Architecture

### Resource Identification

```
Resource Reference:
  Type: 2 bytes (resource type code)
  ID:   4 bytes (unique within type)

Example:
  Type $8001 (rIcon), ID $00001000
  = Icon resource with ID 4096
```

### File Structure

```
Resource File Layout:
  ┌─────────────────────────────────────────┐
  │ File Header (128 bytes)                 │
  │   rFileVersion - Format version         │
  │   rFileToMap   - Offset to map          │
  │   rFileMapSize - Size of map            │
  ├─────────────────────────────────────────┤
  │ Resource Data Blocks                    │
  │   Resource 1 data                       │
  │   Resource 2 data                       │
  │   ...                                   │
  ├─────────────────────────────────────────┤
  │ Resource Map                            │
  │   Map header                            │
  │   Index entry 1                         │
  │   Index entry 2                         │
  │   ...                                   │
  └─────────────────────────────────────────┘
```

### Resource Map

```
Resource Map Structure:
  mapNext      - Link to next map (search chain)
  mapRefNum    - GS/OS file reference
  mapFileNum   - Internal file number
  mapID        - Memory allocation ID
  mapAttributes- Map flags
  mapOffset    - File offset
  [entries]    - Array of index entries

Index Entry:
  resType      - Resource type (word)
  resID        - Resource ID (long)
  resOffset    - File offset (long)
  resAttr      - Attributes (word)
  resSize      - Size in bytes (long)
  resHandle    - Handle if loaded (long)
```

## Search Path

### File Chain

```
Search Path:
  Application file ──► System file ──► ROM resources
        │                   │                │
     depth=0             depth=1         depth=2

When searching for a resource:
  1. Start at current file
  2. Follow mapNext chain
  3. Stop at specified depth
  4. Return first match found
```

### Depth Control

| Depth | Meaning |
|-------|---------|
| 0 | Current file only |
| 1 | Current + immediate parent |
| n | Current + n levels |
| -1 | Search all open files |

## Resource Attributes

### Attribute Flags

| Flag | Description |
|------|-------------|
| resChanged | Modified since loading |
| resPreLoad | Load when file opens |
| resProtected | Write-protected |
| resAbsLoad | Load at fixed address |
| resLocked | Don't move in memory |
| resPurgeable | Can be purged |
| resSystemRef | System reference |
| resNoCrossBank | Keep within bank |
| resConverter | Has type converter |

### Usage Guidelines

```
Typical Attribute Combinations:

Read-only data:
  resPurgeable | resProtected

Critical resource:
  resLocked

Startup resource:
  resPreLoad

User-modified data:
  resChanged (set automatically)
```

## Tool Calls

### Initialization

| Call | Number | Description |
|------|--------|-------------|
| ResourceBootInit | $011E | Boot initialization |
| ResourceStartUp | $021E | Application startup |
| ResourceShutDown | $031E | Application shutdown |
| ResourceVersion | $041E | Get version number |
| ResourceReset | $051E | Reset |
| ResourceStatus | $061E | Check if active |

### File Operations

| Call | Number | Description |
|------|--------|-------------|
| OpenResourceFile | $0A1E | Open resource file |
| CloseResourceFile | $0B1E | Close resource file |
| CreateResourceFile | $091E | Create new file |
| HomeResourceFile | $151E | Find file containing resource |

### Resource Access

| Call | Number | Description |
|------|--------|-------------|
| LoadResource | $0E1E | Load resource into memory |
| ReleaseResource | $181E | Release from memory |
| DetachResource | $191E | Detach from file |
| UniqueResourceID | $191E | Find unused ID |

### Resource Modification

| Call | Number | Description |
|------|--------|-------------|
| AddResource | $0C1E | Add resource to file |
| RemoveResource | $0F1E | Remove from file |
| UpdateResourceFile | $0D1E | Write changes to disk |
| MarkResourceChange | $101E | Mark as changed |

### Search Control

| Call | Number | Description |
|------|--------|-------------|
| SetCurResourceFile | $111E | Set current file |
| GetCurResourceFile | $121E | Get current file |
| SetCurResourceApp | $131E | Set current app |
| GetCurResourceApp | $141E | Get current app |
| SetResourceFileDepth | $251E | Set search depth |
| GetResourceFileDepth | $261E | Get search depth |

### Resource Information

| Call | Number | Description |
|------|--------|-------------|
| GetResourceSize | $1C1E | Get resource size |
| GetResourceAttr | $1D1E | Get attributes |
| SetResourceAttr | $1E1E | Set attributes |
| CountTypes | $201E | Count resource types |
| GetIndType | $211E | Get type by index |
| CountResources | $221E | Count resources of type |
| GetIndResource | $231E | Get ID by index |

### ROM Resources

| Call | Number | Description |
|------|--------|-------------|
| LoadAbsResource | $271E | Load to absolute address |
| ReleaseRomResource | $281E | Release ROM resource |

### Converters

| Call | Number | Description |
|------|--------|-------------|
| SetResourceConverter | $2A1E | Install type converter |
| GetResourceConverter | $2B1E | Get type converter |

## Type Converters

### Converter Purpose

Converters transform resources during load/save:
- Decompress compressed resources
- Convert between versions
- Translate formats

### Converter Interface

```
Converter Procedure:
  Input:
    A = operation (0=load, 1=save)
    X = source handle
    Y = destination handle

  Output:
    Carry clear = success
    Carry set = error
```

## Startup Sequence

```
ResourceStartUp(userID):
  1. Allocate zero page/data area
  2. Initialize file table
  3. Set up search path
  4. Register with Tool Locator
```

## Source Files

| File | Description |
|------|-------------|
| Resource.a | Complete Resource Manager source |
| resource.macros | Resource Manager macros |
| ResDebugCode.a | Debug support code |
| makefile | Build instructions |

## Version History

| Version | Date | Changes |
|---------|------|---------|
| 0.0 | Jun 20, 1988 | Project start |
| 0.1 | Jul 20, 1988 | Committee changes |
| 0.8 | Sep 15, 1988 | Alpha release |
| 1.0 | 1989 | Initial release |
| 1.03 | Apr 2, 1993 | Current version |

## Cross-References

| Component | Relationship |
|-----------|--------------|
| Memory Manager | Resource memory allocation |
| GS/OS | File I/O |
| All Tools | Resource templates |
| System Loader | Resource segments |

## References

- GSToolbox/ResourceMgr/Resource.a
- Apple IIGS Toolbox Reference Volume 1