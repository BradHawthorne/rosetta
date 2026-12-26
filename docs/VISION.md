# Rosetta Project Vision

## Modern Tools for Vintage Computing

**Version 1.0 — February 2026**

---

## Executive Summary

The Rosetta project builds a modern, cross-platform development environment for the Apple IIGS that supports both preservation and active evolution of the platform. By combining a modern toolchain with the System 6 source code, the project aims to develop ROM5 and Orchard 6.1 — a coordinated set of enhancements that seeks to preserve documented backward compatibility (all documented Toolbox and GS/OS behavior unchanged) while improving performance and reliability.

The project also aims to produce comprehensive reference documentation for the Apple IIGS — cross-referenced to the source and validated against ROM behavior, and maintained in version control.

The focus is on tooling and documentation for the IIGS platform, not on emulation.

---

## What We've Built

### The Rosetta Toolchain (v2.1.2)

A cross-platform development environment:

| Component | Capability | Scale |
|-----------|------------|-------|
| **lib65816** | CPU core, OMF v2.1, symbol management, simulator | 20,673 LOC |
| **asmiigs** | Full MPW-compatible 65816 assembler | 13,569 LOC |
| **deasmiigs** | Decompiler with 50/50 round-trip validation | 23,348 LOC |
| **lspiigs** | Complete Language Server Protocol implementation | 18 modules |
| **reziigs** | Resource compiler (Rez syntax) | Full implementation |
| **stdlib** | Toolbox and GS/OS macro libraries | 81,000+ lines |
| **rosetta-cli** | Unified workflow interface | Build, test, run, package |
| **testiigs** | Unit test framework with integrated simulator | JUnit output |

**Total: ~150,000 lines of code across all components**

### romiigs (ROM Explorer)

A specialized ROM analysis and development environment built in approximately two weeks:

| Metric | Achievement |
|--------|-------------|
| **Test Coverage** | 1,126 tests passing |
| **Source Code** | 53,300 lines across 119 Python modules |
| **Documentation** | 21 toolbox reference files (function references, stack frames, diagrams) |
| **Auto-Comments** | 6 types: I/O registers, toolbox calls, processor modes, idioms, patterns, OS calls |
| **Region Detection** | 6 heuristic detectors for automatic code/data classification |
| **Plugins** | 6 built-in: signature scanner, string finder, checksum validator, IPS/BPS export, region detector |
| **AI Documentation** | 21 toolbox docs created via Claude-assisted analysis |
| **Runtime AI** | Ollama integration for end-user annotation (leverages existing docs) |

### Source Code Access

Complete Apple IIGS System 6.0.1 source code (reference/original_601/):

| Directory | Contents | Scale |
|-----------|----------|-------|
| **GS.OS/** | Kernel, bootloader, FSTs, device drivers, loader, cache manager | ~180 source files |
| **GSToolbox/** | All 35+ toolbox libraries (Tool001–035) | ~250 source files |
| **GSFirmware/** | ROM firmware: Monitor, Serial, AppleTalk, SmartPort, BASIC | ~60 source files |
| **A.U.G/** | Finder, Installer, Control Panel, ADU, accessories | ~120 source files |
| **Debugger/** | GSBug system debugger | ~15 source files |
| **BASIC.SYSTEM/** | Integer BASIC system | ~10 source files |

**This is not reconstructed or reverse-engineered code — this is Apple's original source.**

The 21 toolbox documentation files were created through Claude-assisted analysis of this source code, cross-referenced with Apple Tech Notes, the Toolbox Reference manuals, and the ROM4 binary. This is the model for the documentation work: Claude assists with analysis; the toolchain provides the infrastructure.

---

## The Vision

### Beyond Preservation

Most vintage computing projects focus on preservation—keeping old software running. Rosetta aims higher: **active evolution** of the Apple IIGS platform.

We have something unique:
1. **Complete source code** for the operating system
2. **Professional tooling** that rivals modern development environments
3. **Round-trip validation** ensuring our changes are correct
4. **AI-assisted analysis** that can find optimizations humans miss
5. **Time** to do it right, without the deadline pressure Apple faced

This combination enables something Apple couldn't achieve in 1992: a fully validated, comprehensively tested, performance-optimized ROM and operating system.

### The Symbiotic Relationship

The tools and the target evolve together:

```
┌─────────────────────────────────────────────────────────────────┐
│                      VIRTUOUS CYCLE                             │
│                                                                 │
│    ┌────────────┐                          ┌────────────┐      │
│    │   TOOLS    │                          │  ROM/SYS   │      │
│    │            │         informs          │            │      │
│    │  Rosetta   │ ◄──────────────────────  │   ROM5     │      │
│    │  romiigs   │                          │   Sys6.1   │      │
│    │  AI/LLM    │ ──────────────────────►  │            │      │
│    │            │         enables          │            │      │
│    └────────────┘                          └────────────┘      │
│           │                                       │             │
│           │         ┌─────────────┐               │             │
│           └────────►│ INNOVATION  │◄──────────────┘             │
│                     └─────────────┘                             │
└─────────────────────────────────────────────────────────────────┘
```

Working on ROM5 reveals what analysis features romiigs needs. Better romiigs analysis reveals optimization opportunities in ROM5. The cycle accelerates both.

---

## ROM5: The ROM Apple Would Have Built

### Design Philosophy

**"Same API, Better Implementation"**

Every documented behavior remains identical. Every undocumented internal detail is fair game for optimization.

### Compatibility Guarantees

| Aspect | Commitment |
|--------|------------|
| **Toolbox API** | All documented calls work identically |
| **Entry Vectors** | $E10000 dispatch, interrupt vectors unchanged |
| **Soft Switches** | $C000-$C0FF behavior identical |
| **Memory Map** | Bank $00-$01 layout preserved |
| **Boot Sequence** | Boots existing System 6.0.x disks |

### Modern Hardware Assumptions

The Apple IIGS community in 2026 has access to hardware Apple never imagined:

| Resource | 1992 Reality | 2026 Reality |
|----------|--------------|--------------|
| **RAM** | 1MB typical, 8MB rare ($$$) | 8MB common ($35 GW4RAM) |
| **Storage** | 800KB floppy, 20MB HD | SD cards, USB drives (GB+) |
| **Network** | LocalTalk (230Kbps) | Uthernet II (10Mbps TCP/IP) |
| **CPU** | 2.8MHz stock | TransWarp (14MHz+) common |

**Design Principle:** Design for 2026 defaults, degrade gracefully to 1992.

ROM5 and Orchard 6.1 should:
- Assume 4MB+ RAM is common (larger caches, less aggressive purging)
- Optimize for fast solid-state storage (larger buffers, prefetching)
- Support TCP/IP networking when Uthernet II present
- Take advantage of accelerators while remaining compatible with stock speed

### Performance Targets

| Function | Current (ROM04) | Target (ROM5) | Improvement |
|----------|-----------------|---------------|-------------|
| NewHandle | ~850 cycles | ~400 cycles | 2x faster |
| DisposeHandle | ~620 cycles | ~300 cycles | 2x faster |
| DrawChar | ~1200 cycles | ~600 cycles | 2x faster |
| CopyPixels | ~45 cycles/byte | ~25 cycles/byte | 1.8x faster |
| GetNextEvent (idle) | ~180 cycles | ~100 cycles | 1.8x faster |
| Tool dispatch overhead | ~95 cycles | ~60 cycles | 1.6x faster |

### New Capabilities

Extended functions via high function numbers (existing software never calls these):

| Tool | New Function | Purpose |
|------|--------------|---------|
| Memory Manager | $0218 MMGetStats | Heap diagnostics |
| Memory Manager | $0219 MMDefragment | On-demand compaction |
| QuickDraw | $0450 QDBatchDraw | Batched drawing commands |
| Event Manager | $0620 EMSetRepeatRate | Per-key repeat configuration |
| Sound Manager | $0830 SoundStreamOpen | Streaming audio API |
| System | — | ExtendedFeatures flag word |

### Known Bug Fixes

Issues documented in Apple Tech Notes and user reports:

- Memory Manager heap corruption under fragmentation
- QuickDraw region calculation edge cases
- Event Manager modifier key state inconsistencies
- Sound Manager DOC register timing issues
- Window Manager update region


---

## Orchard 6.1: The Coordinated Enhancement

### Philosophy

With both ROM and OS under our control, we can make changes that neither could achieve alone.

### Enhancements Enabled by ROM5

| System Component | Enhancement | Requires ROM5 |
|------------------|-------------|---------------|
| **Finder** | Memory fragmentation display | MMGetStats |
| **Finder** | Faster icon grid redraws | QDBatchDraw |
| **Loader** | Smart defragmentation | MMDefragment |
| **Control Panel** | Per-key repeat rates | EMSetRepeatRate |
| **Alert sounds** | Streaming playback | SoundStreamOpen |

### OS-Level Improvements

| Component | Change |
|-----------|--------|
| **Boot sequence** | Parallel tool initialization |
| **System file** | Reorganized for sequential reading |
| **Desk accessories** | Lazy-loaded on first open |
| **ProDOS FST** | Cache prefetch hints |
| **Finder** | Background icon resource loading |

### Graceful Degradation

Orchard 6.1 runs on ROM 01/03/04—it just doesn't get ROM5 enhancements. ROM5 runs System 6.0.x—it just doesn't get OS-level improvements. Together, they unlock everything.

```asm
; Feature detection pattern
        _TLVersion
        cmp     #$0500              ; ROM5?
        blt     @use_legacy

        lda     >SystemInfo+2       ; Orchard 6.1?
        cmp     #$0601
        blt     @use_legacy

        ; Both present — use enhanced path
        _MMGetStats
        bra     @display

@use_legacy
        ; Fallback to ROM04/Sys6.0 behavior
```

---

## Comprehensive Documentation: An Academic Record

With source code, AI-assisted analysis, and modern tooling, the project aims to produce comprehensive documentation — a cross-referenced academic record of how the Apple IIGS works.

### Why Comprehensive Internals Documentation Has Been Rare

Apple's documentation was written for application developers, not system internals:
- **Toolbox Reference** — API signatures, but not implementation details
- **Hardware Reference** — Register descriptions, but not firmware behavior
- **Tech Notes** — Workarounds for bugs, but not root cause analysis
- **Inside Macintosh (IIGS supplement)** — High-level architecture only

The actual source code was proprietary. The engineers who wrote it have moved on. The institutional knowledge was never captured.

**We can change that.**

### Documentation Deliverables

#### 1. Complete Toolbox Reference (35+ Tools)

For every toolbox function:

| Element | Detail Level |
|---------|--------------|
| **Signature** | Parameters, return values, error codes |
| **Implementation** | Source file, entry point, algorithm description |
| **Stack Frame** | Exact stack layout with offsets |
| **Register Usage** | Which registers modified, preserved |
| **Cycle Counts** | Best/worst/typical performance |
| **Dependencies** | Other tools/functions called |
| **Known Issues** | Bugs, workarounds, version differences |
| **Historical Notes** | Why it works this way (from source comments) |

Already documented: 21 tools. Remaining: 14 tools.

#### 2. Firmware Technical Reference

Complete documentation of ROM banks $FC-$FF:

| Component | Coverage |
|-----------|----------|
| **Tool Locator** | Dispatch mechanism, tool table format, version negotiation |
| **Memory Manager** | Heap algorithms, handle structure, purge/compact logic |
| **QuickDraw** | Rendering pipeline, region algebra, pattern/color handling |
| **Monitor** | Entry points, command parser, disassembler internals |
| **SmartPort** | Protocol state machine, device abstraction, DMA handling |
| **Serial Driver** | Z8530 SCC programming, interrupt handling, flow control |
| **AppleTalk** | LLAP/ELAP framing, NBP/ATP protocols, firmware hooks |
| **Diagnostics** | POST sequence, RAM test algorithms, error codes |

#### 3. GS/OS Internals Guide

| Subsystem | Documentation |
|-----------|---------------|
| **Boot Sequence** | Stage-by-stage from power-on to Finder |
| **Device Dispatcher** | Driver interface, I/O queue, interrupt routing |
| **Cache Manager** | Block caching strategy, write-back policy, coherency |
| **Loader** | Segment loading, relocation, dynamic linking |
| **FST Architecture** | File system translator interface, ProDOS/HFS/DOS 3.3 |
| **Memory Model** | Bank switching, shadow RAM, I/O space mapping |

#### 4. Hardware Interaction Atlas

Every soft switch, every register, every timing constraint:

```
$C034 - BORDERCOLOR (Apple IIGS specific)
  ────────────────────────────────────────
  Bits 0-3: Border color (0-15)
  Bits 4-7: Reserved (must be 0)

  Write: Sets border color immediately
  Read:  Returns last written value

  Timing: Change takes effect at next horizontal blank

  Source: GSFirmware/Video/bordercolor.asm:47
  Related: $C029 (NEWVIDEO), $C035 (SHDWREG)

  Note: Unlike //e, border extends into overscan area
        on composite output. RGB monitors show full border.
```

This level of detail for ALL 147 I/O registers.

#### 5. Cross-Reference Database

Machine-navigable relationships:

```
Query: "What calls _NewHandle?"
────────────────────────────────
  GS.OS/Loader/segload.asm:234     - Load segment into memory
  GSToolbox/Resource/rsrcload.asm:89 - Load resource data
  GSToolbox/Window/newwind.asm:156  - Allocate window record
  GSToolbox/Menu/newmenu.asm:78     - Allocate menu record
  GSToolbox/Control/newctl.asm:112  - Allocate control record
  A.U.G/Finder/iconmgr.asm:445      - Allocate icon cache entry
  ... (73 more call sites)

Query: "What does _NewHandle call?"
────────────────────────────────────
  _MMStartUp (if not started)       - Ensure MM initialized
  _BlockMove                        - Copy initial data if provided
  Internal: FindFreeBlock           - Locate space in heap
  Internal: SplitBlock              - Subdivide large free block
  Internal: UpdateMasterPtr         - Set handle indirection
```

#### 6. Annotated Source Archive

Every source file with AI-generated annotations:

```asm
; GSToolbox/mm/newhandle.asm
; ══════════════════════════════════════════════════════════════
; NewHandle - Allocate relocatable memory block
; ══════════════════════════════════════════════════════════════
;
; HISTORICAL CONTEXT:
;   Derived from Macintosh Memory Manager (Inside Macintosh Vol II)
;   Modified for 65816's 24-bit addressing and bank-based memory
;   Original author: Apple IIGS team, circa 1986
;   Last modified: System 6.0.1, 1992
;
; ALGORITHM:
;   1. Round requested size to allocation granularity (16 bytes)
;   2. Search free list for best-fit block
;   3. If no fit, attempt heap compaction
;   4. If still no fit, attempt purge of purgeable blocks
;   5. If still no fit, return memFullErr
;   6. Split block if significantly larger than request
;   7. Allocate master pointer from master pointer block
;   8. Link handle to allocated block
;   9. Return handle (pointer to master pointer)
;
; KNOWN ISSUES:
;   - Heap fragmentation under heavy churn (see Tech Note #122)
;   - Master pointer blocks not compacted (design limitation)
;
; PERFORMANCE:
;   Best case (exact fit found): ~340 cycles
;   Typical (first-fit search): ~850 cycles
;   Worst case (compact + purge): ~45,000 cycles
;
; ══════════════════════════════════════════════════════════════

NewHandle       PROC    EXPORT
                ...
```

### Documentation Standards

All documentation follows academic standards:

| Standard | Implementation |
|----------|----------------|
| **Reproducibility** | Every claim traceable to source file:line |
| **Completeness** | No undocumented functions, registers, or behaviors |
| **Accuracy** | Validated against actual ROM binary execution |
| **Currency** | Auto-updated when source changes (doc-sync) |
| **Accessibility** | Markdown source, HTML/PDF generated output |
| **Versioning** | Git-tracked with full revision history |

### Generated Outputs

From the master documentation:

| Format | Purpose |
|--------|---------|
| **Markdown** | Source format, editable, diff-friendly |
| **HTML** | Browsable with cross-reference links |
| **PDF** | Printable reference manual |
| **JSON** | Machine-readable for tooling |
| **IDE Integration** | Hover docs in lspiigs |
| **romiigs Overlay** | Inline annotations in disassembly view |

### The Goal

When complete, this documentation aims to be:

1. **Comprehensive** — covering the toolbox, GS/OS, and firmware
2. **Accurate** — cross-referenced to source and validated against ROM behavior
3. **Accessible** — more approachable than the raw source code
4. **Consolidated** — gathering material otherwise scattered across Tech Notes
5. **Preserved** — maintained in version control

**A comprehensive, preserved reference for the Apple IIGS.**

---

## Toolchain-Enabled Innovation

### 1. Whole-System Static Analysis

Analyze ROM + System + Applications as one codebase:

```
Cross-Reference Analysis:
  ├── Find duplicate routines across components
  ├── Identify dead code paths
  ├── Detect M/X flag mismatches
  ├── Trace data flow across module boundaries
  └── Validate API usage patterns
```

**Example discovery:** Three nearly-identical `CopyBytes` implementations exist in Memory Manager, QuickDraw, and Loader. ROM5 consolidates to one optimized version.

### 2. Two-Tier AI Strategy

**Development-time (Claude):** The detailed documentation and analysis work:

- Create comprehensive documentation (21 tools complete)
- Cross-reference source code with hardware manuals and Tech Notes
- Identify bugs, optimization opportunities, and architectural patterns
- Generate accurate annotations with historical context
- Validate documentation against actual ROM behavior

This is where the insight comes from — Claude working interactively with the full codebase context.

**Runtime (Ollama):** End-user annotation in romiigs:

- Leverage the documentation Claude already created
- Provide quick annotations for addresses not yet fully documented
- Answer user queries about specific code sections
- Suggest based on patterns learned from the existing docs

```
The flow:
  Claude (development) → Creates the reference documentation →
  Ollama (runtime) → Leverages that documentation for users
```

The heavy lifting is done during development. The runtime AI is a convenience that builds on that foundation.

### 3. Automated Regression Testing

```
For each toolbox function:
  1. Parse documentation for expected behavior
  2. Generate test harness automatically
  3. Execute in lib65816 simulator
  4. Verify outputs match specification
  5. Compare ROM5 vs ROM04 results
  6. Report any behavioral differences
```

Hundreds of automated tests validate that ROM5 maintains compatibility.

### 4. Profile-Guided Optimization

```bash
# Instrument emulator run
rosetta profile --app=Finder --duration=60s --output=profile.json

# Results:
#   GetNextEvent:  23.4% of cycles (847,293 calls)
#   CopyPixels:    18.1% of cycles (12,847 calls)
#   DrawChar:       7.2% of cycles (94,721 calls)
#   NewHandle:      4.1% of cycles (2,847 calls)

# Build with profile data
rosetta build rom5/ --profile=profile.json --optimize=hot-paths
```

Now we know exactly where optimization effort pays off.

### 5. Round-Trip Validation

The 50/50 round-trip validation in deasmiigs ensures:

```
Original ROM04 ──► Disassemble ──► Source ──► Assemble ──► ROM04'
       │                              │                        │
       │                              ▼                        │
       │                         Modify for ROM5               │
       │                              │                        │
       │                              ▼                        │
       │                        Assemble ──► ROM5              │
       │                              │                        │
       └──────────────────────────────┼────────────────────────┘
                                      │
                              Byte-level diff
                         (only intentional changes)
```

Every difference between ROM04 and ROM5 is accounted for.

### 6. Living Documentation

Our 21 toolbox documents become executable specifications:

```bash
rosetta doc-sync --verify
  ✓ MEMORY_MANAGER.md matches rom5/mm/*.asm (47 functions)
  ✓ WINDOW_MANAGER.md matches rom5/wm/*.asm (38 functions)
  ✓ QUICKDRAW.md matches rom5/qd/*.asm (156 functions)
  ✗ SOUND_MANAGER.md: FFSoundDoneStatus parameter mismatch
      Doc says: "Returns status in A"
      Code returns: status in A, extended info in X
      → Documentation updated automatically
```

### 7. Debug-Aware ROM5

ROM5 can embed debug information that tools consume:

```
ROM5 Debug Region ($FF/F000):
  .word   SymbolTablePtr        ; Compressed symbol table
  .word   SourceMapPtr          ; Address → source:line
  .word   ProfileCountersPtr    ; Per-function call counts
  .word   BreakpointVectorPtr   ; Tool-settable breakpoints
  .long   BuildTimestamp        ; When this ROM was built
  .long   BuildFlags            ; Debug/release, optimizations
```

romiigs and emulators can provide source-level debugging of ROM code.

### 8. Test-Driven ROM Development

Rosetta's TEST/TESTRUN/ENDTEST blocks enable ROM unit tests:

```asm
; rom5/mm/newhandle.asm

        TEST    "NewHandle allocates requested size"
        PushLong #$1000           ; Request 4KB
        PushWord #attrNoSpec
        _NewHandle
        TESTRUN
        bcs     @fail             ; Should succeed
        sta     @handle
        stx     @handle+2

        ; Verify handle is valid
        _HGetState
        bcs     @fail

        ; Verify size is correct
        PushLong @handle
        _GetHandleSize
        TESTRUN
        pla
        plx
        cmp     #$1000
        bne     @fail
        cpx     #$0000
        bne     @fail

        PASS
        bra     @cleanup

@fail   FAIL    "NewHandle size mismatch"
@cleanup
        ; Dispose handle
        PushLong @handle
        _DisposeHandle
        ENDTEST

@handle .long   0
```

Execute with: `rosetta test rom5/mm/` → Simulator runs all Memory Manager tests.

---

## Distribution Strategy

### Patch-Based Distribution

Rather than distributing full ROM images (legal concerns), distribute patches:

```
rom5-upgrade.bps
  Source: ROM 04 Mark Twain (verified by CRC32)
  Target: ROM5 v1.0
  Size: ~12KB (vs 256KB full ROM)

system61-upgrade.bps
  Source: System 6.0.4 disk
  Target: Orchard 6.1 disk
  Size: ~45KB
```

Users with legitimate ROM04 can legally create ROM5.

### Modular Patch Sets

```
rom5-patches/
  ├── base/                 # Bug fixes (recommended for all)
  │   ├── mm-heap-fix.bps
  │   ├── qd-region-fix.bps
  │   └── em-modifier-fix.bps
  │
  ├── performance/          # Speed optimizations
  │   ├── mm-fast-alloc.bps
  │   ├── qd-fast-draw.bps
  │   └── tool-dispatch.bps
  │
  ├── features/             # New capabilities
  │   ├── mm-diagnostics.bps
  │   ├── streaming-audio.bps
  │   └── debug-symbols.bps
  │
  └── experimental/         # Bleeding edge
      └── 65gs832-support.bps
```

Users choose their comfort level:
- Conservative: `base` only
- Performance-focused: `base` + `performance`
- Developers: `base` + `performance` + `features`
- Adventurous: Everything

---

## Development Workflow

### For ROM5 Contributors

```bash
# Clone the repository
git clone https://github.com/project/rom5.git
cd rom5

# Build ROM5
rosetta build --target=rom5

# Run test suite
rosetta test rom5/
# → 847 tests passed, 0 failed

# Profile against real application
rosetta profile --rom=build/rom5.bin --app=Finder

# Compare to ROM04
rosetta compare rom04.bin build/rom5.bin --report=changes.html

# Generate patch
rosetta patch create rom04.bin build/rom5.bin --output=rom5-upgrade.bps
```

### For Orchard 6.1 Contributors

```bash
# Build Orchard 6.1
rosetta build --target=system61

# Create bootable disk image
rosetta disk create system61.po --boot --files=build/system61/

# Test in emulator
rosetta run system61.po --emulator=gsplus

# Validate against System 6.0 behavior
rosetta test system61/ --compatibility=sys60
```

### Continuous Integration

```yaml
# .github/workflows/rom5.yml
on: [push, pull_request]

jobs:
  build:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4

      - name: Build ROM5
        run: rosetta build --target=rom5

      - name: Run unit tests
        run: rosetta test rom5/ --junit=results.xml

      - name: Compatibility tests
        run: rosetta test --suite=compatibility --apps=finder,appleworks

      - name: Performance regression
        run: rosetta benchmark rom5/ --baseline=rom04 --threshold=0.95

      - name: Generate patch
        run: rosetta patch create rom04.bin build/rom5.bin -o rom5.bps

      - name: Upload artifacts
        uses: actions/upload-artifact@v4
        with:
          name: rom5-build
          path: |
            build/rom5.bin
            rom5.bps
            results.xml
```

---

## Why This Matters

### For Preservation

The Apple IIGS represents a unique moment in computing history—a 16-bit machine with capabilities that wouldn't become standard for years. Preserving it means more than keeping binaries on archive.org. It means understanding the code deeply enough to maintain and improve it.

### For Education

The IIGS codebase is a masterclass in systems programming:
- Elegant 65816 assembly techniques
- Cooperative multitasking implementation
- Hardware abstraction layers
- Resource management systems

With our tooling, this becomes accessible to study and learn from.

### For the Community

The Apple IIGS community remains active. New hardware projects (FPGA implementations, accelerators, memory expansions) need software that can take advantage of them. ROM5 and Orchard 6.1 can be that software.

### For the Craft

There's value in finishing what was started. Apple's engineers built something remarkable under impossible constraints. With modern tools and no deadlines, we can realize the full potential of their design.

---

## Roadmap

### Phase 1: Foundation (Complete)

- [x] Rosetta v2 toolchain complete (150,000+ LOC)
- [x] romiigs ROM Explorer functional (53,300 LOC, 1,126 tests)
- [x] 21 toolbox documents complete (AI-assisted)
- [x] Round-trip validation proven (50/50 pass rate)
- [x] Original ROM4 + System 6 source code available
- [x] LST file parser for source ↔ binary correlation
- [x] Auto-comment system (6 types: I/O, toolbox, mode, idiom, pattern, OS)
- [x] Claude-assisted documentation workflow established
- [ ] Ollama runtime annotation (leverages existing docs) — in progress

### Phase 2: Source Analysis & Validation (Current)

We have the original source — the work is correlation and validation, not reverse engineering:

- [ ] Build verification: assemble source → compare to original ROM4 binary
- [ ] Source-to-documentation sync validation (21 toolbox docs vs source)
- [ ] Cross-reference database from SOURCE (not disassembly)
  - Function call graph across all components
  - Shared routine identification
  - Dead code detection
- [ ] Performance profiling baseline (Finder, AppleWorks in emulator)
- [ ] Bug inventory from:
  - Apple Tech Notes (documented issues)
  - Original source comments (TODOs, FIXMEs, known issues)
  - Community reports (30+ years of real-world usage)
- [ ] Identify optimization candidates from source analysis

### Phase 3: ROM5 Development

Working from SOURCE, not patches:

- [ ] Memory Manager optimizations (source: GSToolbox/mm/)
- [ ] QuickDraw optimizations (source: GSToolbox/QD/)
- [ ] Event Manager improvements (source: GSToolbox/events/)
- [ ] Tool dispatch overhead reduction (source: GSToolbox/tl/)
- [ ] New extended functions (high function numbers)
- [ ] Debug symbol region ($FF/F000)
- [ ] Unit test suite integrated with source (target: 500+ tests)
- [ ] Byte-level diff: ROM5 vs ROM04 (document every change)

### Phase 4: Orchard 6.1 Development

Working from SOURCE (reference/original_601/):

- [ ] Boot sequence optimization (source: GS.OS/Boot/)
- [ ] Finder enhancements (source: A.U.G/Finder/)
- [ ] Control Panel updates (source: A.U.G/ControlPanel/)
- [ ] Loader improvements (source: GS.OS/Loader/)
- [ ] ROM5 feature integration (conditional on TLVersion)
- [ ] Compatibility test suite against System 6.0.x apps

### Phase 5: Release

- [ ] Beta testing with community
- [ ] Patch distribution system (BPS format)
- [ ] Build-from-source instructions
- [ ] Community contribution guidelines

### Parallel Track: Academic Documentation

Running alongside all phases — documentation is a first-class deliverable:

**Phase 1-2 (Current):**
- [x] 21 toolbox documents complete (Claude-assisted)
- [ ] Complete remaining 14 toolbox documents
- [ ] Hardware Interaction Atlas (147 I/O registers)
- [ ] Claude-annotate all source files with contextual comments

**Phase 3-4:**
- [ ] GS/OS Internals Guide (from source analysis)
- [ ] Firmware Technical Reference (ROM banks $FC-$FF)
- [ ] Cross-reference database (machine-navigable)
- [ ] Annotated source archive (every file documented)

**Phase 5:**
- [ ] Generate HTML/PDF reference manuals
- [ ] Publish searchable online documentation
- [ ] Archive in Internet Archive / archive.org
- [ ] Submit to academic repositories (preservation)

**Target: a comprehensive, preserved reference record of the Apple IIGS.**

### Drop-In Upgrade: 65GS832

The 65GS832 is a working FPGA implementation (v0.14, 743 tests passing) intended as a drop-in upgrade for existing Apple IIGS machines:

| Aspect | Original IIGS | 65GS832 Drop-In |
|--------|---------------|-----------------|
| CPU | 2.8-14 MHz | 79 MHz |
| GPU | None | 104.8 MHz hardware rasterizer |
| Registers | 16-bit A/X/Y | 32-bit + R0-R7 + HW math |
| Video | Analog RGB | HDMI 960×600 |
| Audio | DOC 8-bit/26kHz | DOC 16-bit/44.1kHz |

**ROM5 unifies the platform:**
```
ROM5 / Orchard 6.1
        │
        ├──► Original IIGS: Runs as-is, benefits from optimizations
        │
        └──► 65GS832 IIGS: Runs as-is + detects enhanced features
                          Uses R0-R7, hardware MUL/DIV, GPU
```

Same binary. Same ROM. Capabilities detected at runtime. Every improvement to ROM5 benefits both original hardware users AND 65GS832 users.

**Future (ROM6 / System 7):**
- [ ] Native 32-bit builds for 65GS832
- [ ] True preemptive multitasking
- [ ] Memory protection
- [ ] Hardware GPU API
- [ ] Modern filesystem

The path is: ROM5 runs everywhere → ROM6 is 65GS832-native.

---

## Conclusion

The Rosetta project aims to go beyond preserving the Apple IIGS toward extending the platform and documenting it thoroughly.

With a modern toolchain, source access, and AI-assisted analysis, the project aims to:

1. **Build** enhancements to the platform using a modern toolchain
2. **Document** the system comprehensively, cross-referenced to source
3. **Preserve** this knowledge in version control

ROM5 and Orchard 6.1 aim to make the Apple IIGS faster and more reliable while preserving documented compatibility.

The documentation aims to provide a rigorous, cross-referenced record of how the Apple IIGS works — from silicon to Finder.

The tools, the source, and the analysis workflow are in place; the remaining work is to complete and preserve the documentation and enhancements.

---

*Document Version: 1.7*
*Last Updated: February 2026*
*Project: Rosetta / romiigs / ROM5 / Orchard 6.1*
