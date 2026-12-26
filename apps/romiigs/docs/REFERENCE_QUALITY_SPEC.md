# ROM Reference Documentation Quality Specification

## Overview

This document defines the requirements for achieving **5/5 quality** in ROM documentation. Each component should aspire to this standard, with the documentation serving as the **single source of truth** for all aspects of the firmware.

## Documentation Locations

romiigs draws its reference corpus from the `docs/` tree at the **Rosetta repo
root** — not from `apps/romiigs/docs/`, which holds this spec and the other
project guides. Counts below are the live file totals at time of verification:

```
docs/                                  # Reference corpus (Rosetta repo root)
├── api/
│   ├── toolbox/                        # Toolbox component docs (38 *.md)
│   │   ├── MEMORY_MANAGER.md
│   │   ├── QUICKDRAW.md
│   │   └── ...
│   └── gsos/                           # Owned GS/OS API docs (84 *.md)
├── rom/                                # Bank-organized ROM knowledge base
│   ├── *.md                            # ROM-wide references (10 *.md:
│   │                                   #   ROM_MEMORY_MAP, BOOT_SEQUENCE, ...)
│   ├── bank_fc/                        # Memory, Sound, ADB, Scheduler, SANE ...
│   ├── bank_fd/                        # Window, Menu, Control, Note ...
│   ├── bank_fe/                        # Tool Locator, QuickDraw, Event, Misc ...
│   └── bank_ff/                        # Serial, SmartPort, Monitor, Applesoft ...
│                                       #   (237 *.md across the four banks)
├── hardware/                           # Hardware / I/O-register reference (5 *.md)
└── reference/                          # Legacy reference materials (36 *.md)
```

### romiigs Documentation Loading

romiigs indexes this corpus at runtime through `DocsLoader`
(`core/ai_docs_loader.py`). It consumes **only `*.md` files** — never binary ROM
images or assembler source.

The repo root is located by a **marker-based resolver** in `core/paths.py`
(`find_repo_root` / `find_docs_base` / `find_toolbox_docs`): starting from the
module's own file location, it walks *up* until it finds the `docs/api/toolbox`
marker directory. This is both working-directory- and package-depth-independent.
It replaced the earlier fragile `Path(__file__).parents[N]` parent-counting,
which was off-by-one for some callers (the package is double-nested at
`apps/romiigs/src/romiigs/`, and source files sit at differing depths) and
silently loaded the entire reference corpus **empty** in the documented
`cd apps/romiigs; python run.py` launch.

Once the root is resolved, `DocsLoader` indexes each corpus:

| Corpus             | Source path (repo-root-relative)               |
|--------------------|------------------------------------------------|
| Toolbox            | `docs/api/toolbox/*.md`                         |
| Firmware           | `docs/rom/bank_ff/**/*.md`                      |
| GS/OS API          | `docs/api/gsos/**/*.md`                         |
| ROM knowledge base | `docs/rom/bank_{fc,fd,fe,ff}/` (per-component)  |
| Reference          | `docs/rom/*.md` + `docs/reference/**/*.md`      |
| Hardware           | `docs/hardware/**/*.md`                         |

## Quality Levels

| Level | Description | Requirements |
|-------|-------------|--------------|
| 1/5 | Stub | File exists, basic structure |
| 2/5 | Incomplete | Address/size known, entry points listed |
| 3/5 | Adequate | Technical "how" documented, basic code flow |
| 4/5 | Good | How + Why + History, most details covered |
| 5/5 | Complete | Full coverage per this specification |

## 5/5 Quality Requirements

### 1. Technical Details (HOW)

#### 1.1 Memory Layout
- [ ] Start address, end address, size in bytes
- [ ] Internal structure diagram (subsections within component)
- [ ] RAM usage (zero-page, stack, bank $E1)
- [ ] I/O register addresses accessed

#### 1.2 Entry Points
- [ ] All entry points with addresses
- [ ] Calling convention for each (registers, inline params, stack)
- [ ] Return values and error codes
- [ ] Side effects (registers clobbered, memory modified)

#### 1.3 Data Structures
- [ ] Byte-level layout of all structures
- [ ] Field offsets and sizes
- [ ] Valid value ranges
- [ ] Example data with annotations

#### 1.4 Control Flow
- [ ] Call graph diagram (ASCII or Mermaid)
- [ ] Main execution paths
- [ ] Interrupt handling flow
- [ ] Error handling paths

#### 1.5 Validation Signatures
- [ ] Entry point byte patterns
- [ ] Checksum (if applicable)
- [ ] Version identification bytes

### 2. Design Rationale (WHY)

#### 2.1 Architecture Decisions
- [ ] Why this design was chosen
- [ ] Alternatives considered
- [ ] Trade-offs made (speed vs size, compatibility vs features)

#### 2.2 Compatibility Constraints
- [ ] Apple II compatibility requirements
- [ ] ProDOS/GS.OS interface obligations
- [ ] Hardware limitations accommodated

#### 2.3 Integration Points
- [ ] How this component interacts with others
- [ ] Dependencies (what it requires)
- [ ] Dependents (what requires it)

### 3. Historical Context (WHEN/WHO)

#### 3.1 Version History
- [ ] All known versions (ROM00/01/03/04, ROM5, and prototypes: Alpha, BT, PVT92, Tenspeed, Proto12)
- [ ] Dates for each version
- [ ] Authors/contributors
- [ ] Specific changes between versions (byte counts, semantic changes)

#### 3.2 Development Context
- [ ] Original development timeframe
- [ ] Codenames used (Cortland, Tenspeed, etc.)
- [ ] Relevant Apple history

#### 3.3 Provenance
- [ ] How we know this information
- [ ] Sources: disassembly, source code, documentation, interviews
- [ ] Confidence level for each claim

### 4. Validation & Testing

#### 4.1 Test Vectors
- [ ] Sample inputs and expected outputs
- [ ] Edge cases to verify
- [ ] Regression tests for known bugs

#### 4.2 Bug/Quirk Catalog
- [ ] Known bugs in this version
- [ ] Workarounds used by software
- [ ] Hardware errata affecting this code

#### 4.3 Binary Validation
- [ ] Byte patterns that identify this version
- [ ] Checksums for verification
- [ ] Diff summary vs other versions

### 5. Cross-References

#### 5.1 Internal References
- [ ] Links to related components
- [ ] Shared data structures
- [ ] Shared equates/constants

#### 5.2 External References
- [ ] Apple technical documentation
- [ ] Third-party reverse engineering
- [ ] Community knowledge base

### 6. Visual Aids

#### 6.1 Diagrams (Required for 5/5)
- [ ] Memory map diagram
- [ ] Call graph (at least main paths)
- [ ] Data flow diagram (for I/O components)
- [ ] State machine diagram (for protocol handlers)

#### 6.2 Code Examples
- [ ] Annotated disassembly of key routines
- [ ] Usage examples for entry points
- [ ] Common calling patterns

## Template Structure

```markdown
# Component Name

## Overview
Brief description, purpose, location in ROM

## Memory Map
Diagram showing internal layout

## Entry Points
| Address | Name | Convention | Purpose |
|---------|------|------------|---------|

## Data Structures
### StructureName
| Offset | Size | Field | Description |
|--------|------|-------|-------------|

## Control Flow
graph TD
    A[Entry] --> B{Check}
    B -->|Yes| C[Process]
    B -->|No| D[Error]

## Design Rationale
Why this component works the way it does

## Version History
| Version | Date | Author | Changes |
|---------|------|--------|---------|

## Validation
### Signatures
Entry bytes, checksums

### Test Vectors
| Input | Expected Output |
|-------|-----------------|

### Known Bugs
| Bug | Workaround | Fixed In |
|-----|------------|----------|

## Cross-References
- Related: [Component1](link), [Component2](link)
- Apple Docs: Technical Note #xxx
- Knowledge base: docs/rom/bank_XX/<component>/

## Provenance
How we verified this information
```

## Current Status

Per-component documentation quality is tracked in the ROM knowledge-base status
table at `docs/rom/README.md`. That tracker currently reports **61 documented
components** — the four ROM banks ($FC/$FD/$FE/$FF) plus system-level docs — at
**5/5 quality**.

---
*Specification Version: 2.0*
*Verified against the live rosetta_v3 tree.*
