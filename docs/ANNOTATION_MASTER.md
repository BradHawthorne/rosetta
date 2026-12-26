# ANNOTATION MASTER - Read This First

**PURPOSE:** This document re-establishes context when working on the reference documentation project. Read this completely before doing any annotation work.

## Connection to the closed-loop methodology

Annotation work is **leg 3** (annotation maturity) and **leg 9**
(annotations-as-validation) of the nine-leg closed-loop methodology.
The closed-loop methodology is kept in the private development repository.
for the broader framework before doing annotation work.

Key points for annotation work specifically:

- **Two-pass architecture** — CIDAR auto-annotation (Pass 1) + max-reasoning
  Claude refinement (Pass 2). The two are committed separately; the diff
  between them is CIDAR's training signal.
- **Ground-truth supervised tuning** — when original source is available
  (GS/OS 6.0.1 tree, ORCA source), Pass 1's name inference is measured
  against real names and CIDAR's heuristics are tuned accordingly. Pass 1
  always autoassigns; ground truth is the training signal, not the output.
- **Academic how/why depth** — Pass 2 output must include algorithmic
  description, why-claims with citations, explicit assumptions, enumerated
  failure modes, cross-references, and alternative-approaches-considered
  commentary. Shallow annotations fail leg 9 and invalidate downstream
  judgments.
- **Cold-read test** — "does this annotation, read by someone unfamiliar
  with the code, let them predict behavior they haven't observed?" If no,
  fix the annotation before trusting other work on that module.

---

## THREE CONSUMERS

This documentation serves three distinct consumers. Format and content must satisfy all three:

### 1. Human Reference
- Researchers, historians, developers reading documentation directly
- Needs: Clear prose, logical organization, cross-references, searchability
- Format: Markdown with consistent heading structure

### 2. AI Annotation (romiigs)
- AI-assisted ROM annotation in the romiigs tool
- Needs: Structured data, consistent field names, parseable format
- Format: Tables with consistent columns, labeled sections

### 3. Toolchain Integration (Rosetta)
- LSP, assembler, decompiler contextual enhancement
- Needs: Machine-parseable metadata, symbol mappings, address references
- Format: Consistent frontmatter, linkable identifiers, address tables

**All three consumers must be satisfied by every annotation file.**

---

## Single-Source Policy

To avoid fractured guidance, all **rules and templates** live in the canonical
docs under `docs/`:

- `docs/ANNOTATION_MASTER.md` (this file)
- `docs/ANNOTATION_TEMPLATE.md`
- the documentation standards kept in the private development repository

Any instruction files under `docs/source/annotated/` should be **short pointers**
back to these canonical sources. Operational data (coverage, assignments) stays
local, but rules do not.

---

## THE GOAL

Create a **5/5 quality annotated reference** for Apple IIgs System 6.0.1 source code.

- **1,415 total files** in the archive (code + all supporting documents)
- **Every file** gets 13 dimensions of coverage (4 core + 9 extended)
- **Academic detail** - publication quality, not surface-level
- **Bug discovery** - find issues the original engineers missed

### Why This Reference Will Be MORE VALUABLE Than Apple's Original Docs

1. **Complete coverage** - Every file, not just the public APIs
2. **All supporting context** - Makefiles, equates, macros, scripts
3. **Design rationale** - WHY decisions were made, not just what
4. **Bug discovery** - Code review finding issues 35 years later
5. **Modern relevance** - Emulator guidance, preservation notes
6. **Machine-parseable** - Rigid template enables AI consumption

The bug discovery aspect is particularly valuable: we are performing code review on vintage source code with fresh eyes and modern understanding. Issues we find become a **roadmap for future improvements** to the original codebase.

### File Types

| Type | Count | Priority | Content |
|------|-------|----------|---------|
| .aii/.asm | 550 | High | Assembly source - main code |
| .equ | 24 | High | Equate definitions - constants |
| .macros | 36 | High | Macro libraries - reusable patterns |
| .h | 29 | Medium | Headers - data structures |
| .r/.rez | 64 | Medium | Resource definitions - UI elements |
| .c | 21 | Medium | C source code |
| .p/.pii | 51 | Medium | Pascal source code |
| .make | 28 | Lower | Build scripts - build process |
| Other | 612 | Varies | Scripts, data, misc |

---

## THE RULE

**ONE FILE AT A TIME. FULL DEPTH. NO SHORTCUTS.**

Do NOT:
- Batch process multiple files
- Create stub-quality annotations
- Skip the "Why" explanations
- Move to the next file until current is 5/5

---

## FILE LOCATIONS

```
ORIGINAL SOURCE (read-only - never modify)
docs/source/IIGS.601.SRC_ORIGINAL/{Component}/{file}.asm

ANNOTATION (your output)
docs/source/annotated/{Component}/{file}.asm.md

ROM REFERENCE (summary for romiigs - bank-organized)
docs/rom/bank_{XX}/{component}/
```

**Example:**
```
Original:   docs/source/IIGS.601.SRC_ORIGINAL/GSToolbox/MM/mm.asm
Annotation: docs/source/annotated/GSToolbox/MM/mm.asm.md
ROM Ref:    docs/rom/bank_fc/memory_manager/
```

---

## THE THIRTEEN DIMENSIONS

Every annotation file covers dimensions organized into **Core** (required for all files) and **Extended** (where applicable).

**Template of record:** `docs/ANNOTATION_TEMPLATE.md`. Always follow it; it includes required subsections and the RAG Summary table used by romiigs.

### CORE DIMENSIONS (Required)

#### 1. HOW (Technical)
- What does each routine do?
- Algorithm walkthrough
- Register usage (A, X, Y, D, DBR, P flags)
- Entry/exit conditions
- Stack effects

#### 2. WHY (Design)
- Why was it designed this way?
- What alternatives were considered?
- What constraints drove the design?
- Trade-offs made and rationale

#### 3. HISTORY (Evolution + Academic Context)
**A. File Evolution** - From source headers:
- Every date, author, version, change
- Bug fixes and their context
- Design changes over time

**B. Academic Context** - Era knowledge:
- Apple IIgs hardware constraints of 1986-1992
- Industry context (what else existed, why Apple's approach)
- Technical decisions in historical perspective
- Why 65816 design choices made sense then
- References to contemporaneous documentation

#### 4. DIAGRAMS
- Mermaid for reference docs (docs/rom/)
- ASCII for inline annotations (docs/source/annotated/)
- Must illuminate, not decorate
- State machines, memory layouts, call flows

---

### EXTENDED DIMENSIONS (Where Applicable)

#### 5. DEPENDENCIES (What This Calls)
- Files/routines this code imports or calls
- Tool calls made (with tool number and function)
- System services used
- Example: "Requires MM ($02) for NewHandle, DisposeHandle"

#### 6. DEPENDENTS (What Calls This)
- Files/routines that call into this code
- Who depends on this interface remaining stable
- Example: "Called by WindMgr, MenuMgr, DialogMgr, ControlMgr"

#### 7. HARDWARE (Physical Interfaces)
- Chips interfaced: SCC Z8530, ADB GLU, VGC, IWM, etc.
- I/O addresses accessed
- Timing requirements
- Hardware quirks and workarounds
- Example: "SCC at $C039-$C03B, requires 2.8µs recovery time"

#### 8. MEMORY MODEL (Resource Usage)
- Bank usage (which banks, why)
- Stack requirements (depth, contents)
- Direct page usage
- Buffer allocation patterns
- Handle vs pointer usage
- Example: "Uses bank $E1 for 8K circular buffer, 256-byte stack max"

#### 9. ERROR PATHS (Failure Handling)
- How errors are detected
- How errors are reported (carry flag, error codes, etc.)
- Error propagation to callers
- Recovery mechanisms
- Example: "Sets carry on error, A = error code per IIgs Toolbox ref"

#### 10. COMPATIBILITY (Version Notes)
- System version requirements
- API changes between versions
- Backward compatibility provisions
- What breaks and why
- Example: "Changed in 6.0: added auxType parameter, breaks pre-5.0.4 apps"

#### 11. EXTERNAL REFS (Documentation Links)
- Apple Tech Notes (cite by number)
- Apple IIgs Toolbox Reference
- Apple IIgs Hardware Reference
- Inside Macintosh (where applicable)
- Third-party documentation (FTN, Call-A.P.P.L.E., etc.)
- Example: "See Apple IIgs TN #53, IIgs HW Ref Ch.7 pp.234-241"

#### 12. KNOWN ISSUES (Bugs & Limitations) ⭐ HIGH VALUE

**This dimension is a PRIMARY VALUE-ADD of the annotation project.**

We are performing code review on 35+ year old source code with fresh eyes. The original Apple engineers were under deadline pressure and couldn't catch everything. We can.

**Document:**
- Documented bugs (from source comments or known issues)
- **Newly discovered issues** found during annotation
- Undocumented limitations discovered through code analysis
- Race conditions, edge cases, boundary conditions
- Buffer overflows, unchecked inputs
- Incomplete features, TODO comments, stubbed code
- Workarounds that compensate for bugs elsewhere
- Performance inefficiencies

**Why This Matters:**
- Emulator authors need to know what edge cases to handle
- Anyone improving/patching the original code needs a roadmap
- Historians need accurate understanding of the system's real state
- Our reference becomes MORE VALUABLE than Apple's original docs

**CRITICAL:** When analyzing code, if you discover ANY issue not mentioned in source comments or historical records:
1. Add it to Known Issues with tag `[Discovered]`
2. Document the exact line numbers
3. Explain the problem clearly
4. Suggest a fix approach if obvious
5. Rate severity (High/Medium/Low)

Example: "Race condition if interrupt during bank switch (line 847). If VBL interrupt fires between STA $C068 and the following PLP, the interrupt handler will execute with wrong data bank. [Discovered] Severity: Medium. Fix: Disable interrupts before bank switch."

#### 13. MODERN NOTES (Preservation Relevance)
- Emulator handling differences (KEGS, GSplus, MAME)
- Modern reimplementation notes
- Preservation considerations
- How modern tools handle this code
- Example: "KEGS approximates SCC timing; GSplus uses native serial"

---

## QUALITY STANDARD

A file is NOT complete until all applicable dimensions are covered:

### Core Dimensions (ALL required)
- [ ] **How:** Every routine documented (including internal helpers)
- [ ] **Why:** Every design decision explained with rationale
- [ ] **History:** Full evolution from header + academic era context
- [ ] **Diagrams:** Visual aids for complex concepts (ASCII inline)

### Extended Dimensions (where applicable)
- [ ] **Dependencies:** All external calls documented
- [ ] **Dependents:** Known callers identified
- [ ] **Hardware:** All I/O and chip interfaces documented
- [ ] **Memory Model:** Bank, stack, DP usage explained
- [ ] **Error Paths:** All error conditions and handling documented
- [ ] **Compatibility:** Version differences noted
- [ ] **External Refs:** Apple Tech Notes, manuals cited
- [ ] **Known Issues:** Bugs, limitations, edge cases documented
- [ ] **Discovered Issues:** NEW bugs/issues found during annotation (⭐ high value)
- [ ] **Modern Notes:** Emulator/preservation relevance noted

### Quality Gate
- [ ] Would you cite this in an academic paper?
- [ ] Could someone reimplement this from the documentation alone?
- [ ] Are all cross-references valid links?

**If any applicable box is unchecked, the file is NOT complete.**

---

## PHASE OVERVIEW

| Phase | Focus | Files | Start With |
|-------|-------|-------|------------|
| 1 | Critical Infrastructure | 7 | mm.asm, tl.asm |
| 2 | Bank $FF Firmware | 45 | Serial, Monitor |
| 3 | Bank $FE Core Tools | 51 | QuickDraw, Events |
| 4 | Bank $FD UI Managers | 62 | Window, Menu, Control |
| 5 | Bank $FC System Managers | 37 | Sound, Font, ADB |
| 6 | Additional Toolbox | 123 | MIDI, Animation |
| 7 | GS.OS Core | 33 | FSTs, Loader |
| 8 | GS.OS Drivers & Net | 68 | Drivers, NetBoot |
| 9 | A.U.G Applications | 104 | Finder, Installer |
| 10 | Miscellaneous | 25 | Debugger, etc. |

**Current Phase:** Check `docs/source/annotated/COVERAGE_INDEX.md` for progress.

---

## SINGLE FILE WORKFLOW

### Step 1: Identify the File
- Check COVERAGE_INDEX.md for next unannotated file
- Or user specifies which file to work on

### Step 2: Deep Read (DO NOT SKIP)
- Read the ENTIRE original source file
- Read the revision history in the header
- Identify all entry points, routines, data structures
- Note questions: "Why is this done this way?"
- Understand before writing

### Step 3: Create Annotation File

Template:
```markdown
# {filename} - Full Annotation

**Source:** `IIGS.601.SRC_ORIGINAL/{path}`
**Lines:** {count}
**Bank:** ${XX} (or N/A for non-ROM files)
**Phase:** {N}
**Status:** ○ In Progress | ◐ Review | ✓ Complete

---

## Dimension Coverage

| Core | Status | Extended | Status |
|------|--------|----------|--------|
| How | ○/◐/✓ | Dependencies | ○/◐/✓/N/A |
| Why | ○/◐/✓ | Dependents | ○/◐/✓/N/A |
| History | ○/◐/✓ | Hardware | ○/◐/✓/N/A |
| Diagrams | ○/◐/✓ | Memory Model | ○/◐/✓/N/A |
| | | Error Paths | ○/◐/✓/N/A |
| | | Compatibility | ○/◐/✓/N/A |
| | | External Refs | ○/◐/✓/N/A |
| | | Known Issues | ○/◐/✓/N/A |
| | | Modern Notes | ○/◐/✓/N/A |

---

## 1. History

### File Evolution

| Date | Author | Version | Changes |
|------|--------|---------|---------|
[Extract every entry from source header]

### Academic Context
[Era context: 1986-1992 Apple IIgs development, industry context,
why decisions made sense at the time, hardware constraints]

---

## 2. Overview
[Component purpose, role in system, high-level architecture]

---

## 3. Entry Points

| Address | Label | Description |
|---------|-------|-------------|

---

## 4. Routines

### RoutineName (line XXX)

**Purpose:** [What it does]

**Why:** [Why designed this way, constraints, trade-offs]

**Entry Conditions:**
- A = ...
- X = ...
- Y = ...
- D = ...
- DBR = ...
- M/X flags = ...

**Exit Conditions:**
- A = ...
- Carry = ... (error indicator)
- Stack = ...

**Algorithm:**
1. Step one
2. Step two

**Code Walkthrough:**
[Line-by-line explanation of non-obvious code]

---

## 5. Data Structures

[ASCII diagrams for memory layouts]

    ┌─────────────────┐
    │ Field 1         │ +0
    ├─────────────────┤
    │ Field 2         │ +2
    └─────────────────┘

---

## 6. Dependencies (What This Calls)

| Component | Tool # | Functions Used |
|-----------|--------|----------------|
[List all external calls]

---

## 7. Dependents (What Calls This)

| Component | Context |
|-----------|---------|
[List all known callers]

---

## 8. Hardware Interfaces

| Chip/Device | Addresses | Purpose |
|-------------|-----------|---------|
[List hardware interfaces, if any]

### Hardware Notes
[Timing requirements, quirks, workarounds]

---

## 9. Memory Model

**Bank Usage:** [Which banks and why]
**Stack Requirements:** [Depth, contents]
**Direct Page:** [DP usage]
**Buffers:** [Allocation patterns]

---

## 10. Error Handling

| Error Code | Meaning | Recovery |
|------------|---------|----------|
[Document all error paths]

---

## 11. Compatibility Notes

| Version | Change | Impact |
|---------|--------|--------|
[Document version-specific behavior]

---

## 12. External References

- **Apple Tech Notes:** [TN #xxx, #yyy]
- **IIgs Toolbox Ref:** [Chapter/page]
- **IIgs Hardware Ref:** [Chapter/page]
- **Other:** [FTN, Call-A.P.P.L.E., etc.]

---

## 13. Known Issues

| Issue | Location | Source | Workaround |
|-------|----------|--------|------------|
[Document bugs, limitations, edge cases]

**Source values:**
- `Header` - Documented in source file header
- `Comment` - Mentioned in source code comment
- `BRC #xxxxx` - Apple Bug Report number
- `TN #xx` - Apple Tech Note
- `[Discovered]` - Found during annotation (NEW - not previously documented)

---

## 14. Modern Notes

**Emulator Behavior:**
- KEGS: [notes]
- GSplus: [notes]
- MAME: [notes]

**Preservation Notes:**
[Relevance to modern preservation/reimplementation]

---

## 15. Diagrams

[ASCII for inline, Mermaid for ROM reference docs]

### State Machine (if applicable)
```
    [diagram]
```

### Call Flow (if applicable)
```
    [diagram]
```

### Memory Layout (if applicable)
```
    [diagram]
```
```

### Step 4: Quality Check
Before marking complete, verify all dimensions:

**Core (must be ✓):**
- [ ] How - Every routine documented with entry/exit conditions?
- [ ] Why - Design rationale explained for all decisions?
- [ ] History - File evolution + academic context complete?
- [ ] Diagrams - Visual aids illuminate complex concepts?

**Extended (✓ or N/A):**
- [ ] Dependencies - All calls to other code documented?
- [ ] Dependents - Known callers identified?
- [ ] Hardware - All I/O interfaces documented?
- [ ] Memory Model - Bank/stack/DP usage explained?
- [ ] Error Paths - All error handling documented?
- [ ] Compatibility - Version differences noted?
- [ ] External Refs - Tech Notes, manuals cited?
- [ ] Known Issues - Bugs, limitations documented?
- [ ] Modern Notes - Emulator relevance noted?

**Final Gate:**
- [ ] Academic publication quality?
- [ ] Could reimplement from docs alone?

### Step 5: Update Coverage
After completing a file, the coverage index auto-updates on next scan.

---

## TIME EXPECTATIONS (Honest)

| File Size | Lines | Expected Time |
|-----------|-------|---------------|
| Small | <500 | 2-4 hours |
| Medium | 500-1500 | 4-8 hours |
| Large | 1500-3000 | 8-16 hours |
| Very Large | 3000+ | 16-40 hours |

**Do not rush. Quality over speed.**

---

## WHAT "ACADEMIC DETAIL" MEANS

**BAD (surface-level):**
> "Fixed a bug in the status call."

**GOOD (academic detail):**
> The Status call ($0B) originally reported characters ready even when
> the SCC had flagged a framing or parity error. This caused applications
> to read corrupt data without knowing it was corrupt.
>
> The fix (line 1847-1862) now checks the SCC's Read Register 1 (RR1)
> for error flags before reporting character availability. If errors
> are present, the status call returns "not ready" and sets an error
> flag in the screen hole at $778+slot.
>
> This was a subtle bug because the Z8530 doesn't latch errors - they
> clear on data read, making error detection timing-critical.

---

## MULTI-AGENT COORDINATION

This project supports parallel multi-agent execution. If you are one of multiple agents:

### Before Starting Work
1. Read `docs/source/annotated/TASK_ASSIGNMENTS.md`
2. Find an unassigned file in your specialization area
3. Add your assignment (file, timestamp, status: `in_progress`)
4. Verify no conflict with another agent

### Agent Specializations
| Role | Scope | Priority Files |
|------|-------|----------------|
| Firmware | GSFirmware (Bank $FF) | Serial, Monitor, SmartPort |
| Core Tools | GSToolbox Banks $FE | TL, QD, Events |
| UI Tools | GSToolbox Banks $FD-$FC | WindMgr, MenuMgr, MM |
| GS.OS | GS.OS, FSTs, Drivers | FST cores, device drivers |
| Applications | A.U.G utilities | Finder, Installer |

### Conflict Prevention
- Check TASK_ASSIGNMENTS.md before claiming a file
- Earlier timestamp wins conflicts
- Move to next unassigned file if conflict detected

### Quality Gate
All work must pass verification before marking `complete`:
- Another agent or the user verifies 5/5 quality
- Mark as `review` when done, await verification

---

## CONTEXT LOSS RECOVERY

If you've lost context and are reading this:

1. **You are working on the reference documentation project**
2. **Goal:** 5/5 quality annotations for 1,415 Apple IIgs source files
3. **Method:** One file at a time, full depth, academic quality
4. **Check:** `docs/source/annotated/COVERAGE_INDEX.md` for current progress
5. **Check:** `docs/source/annotated/TASK_ASSIGNMENTS.md` for active work
6. **Check:** `docs/FILE_LOCATION_MAP.md` for complete file list
7. **Ask user:** "Which file should I work on next?"

**DO NOT:**
- Start batch-processing files
- Create stub annotations
- Skip the deep read step
- Declare files complete without 5/5 quality
- Claim files already assigned to another agent

---

## KEY DOCUMENTS

| Document | What It Contains |
|----------|------------------|
| `ANNOTATION_MASTER.md` | THIS FILE - read first |
| `FILE_LOCATION_MAP.md` | All 1,415 files with locations |
| `ANNOTATION_PHASES.md` | Phase breakdown and priorities |
| `ANNOTATION_WORKFLOW.md` | Detailed workflow steps |
| `internal/DOCUMENTATION_STANDARDS.md` | Format rules (Mermaid vs ASCII) |
| `COVERAGE_INDEX.md` | Auto-generated progress tracking |
| `TASK_ASSIGNMENTS.md` | Multi-agent coordination (in annotated/) |

---

## REMEMBER

> "Each file is a task. Each task gets full attention.
> Quality is non-negotiable. One file at a time."


## Appendix: Detailed Workflow (Merged)
## Annotation Workflow - One File at a Time

### Project Context

This is the annotation reference for Apple IIgs System 6.0.1 source code. Goal: documentation for 1,415 files with **13 dimensions** (4 core + 9 extended).

**Core:** How, Why, History, Diagrams
**Extended:** Dependencies, Dependents, Hardware, Memory Model, Error Paths, Compatibility, External Refs, Known Issues, Modern Notes

**Three Consumers:** Human reference, AI annotation (romiigs), Toolchain integration (Rosetta)

**Start Here:** Read `ANNOTATION_MASTER.md` first for full rules and context.

---

### The Problem with Macro-Level Work

Racing through files produces:
- Surface-level documentation
- Missing edge cases
- Incomplete "Why" explanations
- Generic diagrams that don't illuminate
- Cross-references that don't exist yet

### The Standard: Academic Detail

Each source file annotation must be **publication quality** - as if writing for:
- A technical journal article
- A graduate-level textbook chapter
- An authoritative reference that researchers will cite

This means **one file, fully complete, before moving to the next.**

---

### Single File Workflow

#### Step 1: Deep Read (30-60 min per 500 lines)

Before writing anything:
1. Read the entire source file start to finish
2. Read the revision history in the header (extract for History section)
3. Identify all entry points, internal routines, data structures
4. Note questions: "Why is this done this way?"
5. Trace calls to/from other files
6. Read related API documentation

**Do not proceed until you understand the file.**

#### Step 2: History Section

Extract from source headers:
- Every date, author, version mentioned
- What changed and why
- Bug fixes and their context
- Design evolution over time

```markdown
### History

| Date | Author | Version | Changes |
|------|--------|---------|---------|
| 17 Feb 86 | MSA | Alpha 1.00 | Initial release |
| 26 Feb 86 | MSA | - | Clean up screen hole usage, implement buffering |
| 06 Mar 86 | MSA | - | Regularize printer port, add command disable bit |
| 10 Mar 86 | MSA | Alpha 2.00 | Extended interface fixed to preserve DBR |
| 26 Mar 86 | MSA | Beta 1.00 | Added large buffer allocation |
...

#### Historical Context

This file was developed during the transition from Apple IIc serial
firmware to the IIgs. Michael Askins (MSA) adapted the //c code,
dealing with the new SCC chip and IIgs memory architecture.

The buffering system went through three revisions (Feb-Mar 86) as
the team discovered edge cases with XON/XOFF flow control...
```

#### Step 3: How Section (Technical)

For EACH routine:

```markdown
#### SerialEntry (line 142, $FF0000)

**Purpose:** Main entry point for serial driver dispatch.

**Entry Conditions:**
- A = function code
- X = parameter (varies by function)
- Y = slot number (1 or 2)
- DBR = $00
- D = $00
- M/X flags = 8-bit

**Algorithm:**

1. Save registers to screen holes ($478+slot, $4F8+slot, etc.)
2. Validate slot number (must be 1 or 2)
   - If invalid, return with carry set, A = $01 (bad slot)
3. Index into function dispatch table using A
4. Bounds check function code against table size
   - If out of range, return with carry set, A = $02 (bad function)
5. JSR to handler via (table,X)
6. Restore registers from screen holes
7. Return with carry clear on success

**Register Usage:**
```
    ┌─────────┬──────────────────────────────────┐
    │ Register│ Usage                            │
    ├─────────┼──────────────────────────────────┤
    │ A       │ Function code in, error code out │
    │ X       │ Parameter in, preserved          │
    │ Y       │ Slot number in, destroyed        │
    │ D       │ Must be $00, preserved           │
    │ DBR     │ Must be $00, set to $FF internal │
    └─────────┴──────────────────────────────────┘
```

**Code Walkthrough:**

Line 145-148: Register preservation
```
    PHA             ; Save function code
    PHX             ; Save parameter
    PHY             ; Save slot
    PHP             ; Save processor status
```

Line 150-155: Screen hole setup
The IIgs serial driver uses "screen holes" - unused bytes in the
text screen memory area ($400-$7FF) - to store per-slot state.
This technique was inherited from the Apple IIc...

[Continue with detailed walkthrough]
```

#### Step 4: Why Section (Design)

For significant design decisions:

```markdown
### Design Decisions

#### Why Screen Holes?

The serial driver stores state in "screen holes" rather than
allocating memory because:

1. **Zero allocation overhead** - Firmware runs before Memory Manager
2. **Fixed addresses** - No handle indirection, faster access
3. **Apple II compatibility** - Same technique used since Apple II+
4. **Survives reset** - Screen memory persists across warm reset

**Alternative considered:** The team could have used a dedicated
page of bank $00, but this would have required coordination with
the boot process and reduced compatibility.

#### Why Buffering is Optional

The `BE/D` command enables buffering, but it's not default because:

1. **Memory cost** - Buffer allocation uses ~1K of heap
2. **Latency** - Buffering adds interrupt overhead
3. **Compatibility** - Some software expects unbuffered behavior

See revision history: buffering was added 26 Feb 86 after user requests,
but made optional after compatibility issues (07 Mar 86).
```

#### Step 5: Diagrams

Create diagrams that **illuminate**, not decorate.

**Good diagram - explains something complex:**
```markdown
### Serial State Machine

```mermaid
stateDiagram-v2
    [*] --> Idle: Power on

    Idle --> Receiving: RxInt
    Receiving --> Idle: Buffer full / XON
    Receiving --> Waiting: XOFF received

    Waiting --> Receiving: XON received
    Waiting --> Idle: Timeout

    Idle --> Transmitting: TxRequest
    Transmitting --> Idle: Buffer empty
    Transmitting --> TxWait: CTS low

    TxWait --> Transmitting: CTS high
    TxWait --> Idle: Timeout
```

This state machine governs interrupt handling. The Waiting state
was added in the 06 Mar 86 revision to handle XON/XOFF properly...
```

**Bad diagram - doesn't add understanding:**
```markdown
```mermaid
graph LR
    A[Input] --> B[Process] --> C[Output]
```
```

#### Step 6: Cross-References

Link to everything relevant:

```markdown
### Cross-References

#### This File Calls
- [BASICIO](./serialdrvr.asm.md#basicio) - Basic I/O dispatch
- [SERINT](./serialdrvr.asm.md#serint) - Interrupt handler
- [Memory Manager NewHandle](../../api/toolbox/MEMORY_MANAGER.md#newhandle) - Buffer allocation

#### Called By
- [Monitor COUT](../Monitor/Monitor.asm.md#cout) - Character output
- [Pascal I/O](./port1.asm.md#pascalio) - Pascal entry point

#### Related Hardware
- [SCC Registers](../../hardware/SCC.md) - Serial chip programming
- [Screen Holes](../../hardware/MEMORY_MAP.md#screen-holes) - State storage

#### Related API
- [Serial Tools](../../api/toolbox/SERIAL_TOOLS.md) - High-level interface
```

#### Step 7: Quality Check

Before marking complete, verify:

- [ ] **History complete?** Every revision from header captured?
- [ ] **Every routine documented?** Including internal helpers?
- [ ] **Why explanations?** Not just "what" but "why this design"?
- [ ] **Diagrams illuminate?** Do they explain something complex?
- [ ] **Cross-refs valid?** Do the links point to real content?
- [ ] **Academic quality?** Would you cite this in a paper?

---

### Time Estimates (Honest)

| File Complexity | Lines | Time for 5/5 |
|-----------------|-------|--------------|
| Simple equates | <200 | 1-2 hours |
| Small routine | 200-500 | 2-4 hours |
| Medium file | 500-1500 | 4-8 hours |
| Large file | 1500-3000 | 8-16 hours |
| Very large (QD, SANE) | 3000+ | 16-40 hours |

**Phase 1 alone (15 files, ~12,000 lines) = 80-120 hours of focused work**

---

### Task Granularity

Each file is ONE task. Within that task:

```
Task: Annotate GSToolbox/MM/mm.asm

Subtasks:
  □ 1. Deep read and comprehension
  □ 2. Extract history from header
  □ 3. Document entry points (NewHandle, DisposeHandle, etc.)
  □ 4. Document internal routines (FindSpace, CompactMem, etc.)
  □ 5. Explain memory manager design decisions
  □ 6. Create handle lifecycle diagram
  □ 7. Create heap structure diagram
  □ 8. Add all cross-references
  □ 9. Quality check against criteria
  □ 10. Mark complete only when 5/5
```

**Do not start the next file until current file is 5/5.**

---

### What "Academic Detail" Means

From the Serial.aii source, line 87-90:
```
*      08 Jan 87  MSA  Fix Status call so that a char does not  *
*                       appear ready if erroneous               *
```

**Surface-level annotation:**
> "Fixed a bug in the status call."

**Academic-detail annotation:**
> The Status call ($0B) originally reported characters ready even when
> the SCC had flagged a framing or parity error. This caused applications
> to read corrupt data without knowing it was corrupt.
>
> The fix (line 1847-1862) now checks the SCC's Read Register 1 (RR1)
> for error flags before reporting character availability. If errors
> are present, the status call returns "not ready" and sets an error
> flag in the screen hole at $778+slot.
>
> This was a subtle bug because:
> 1. Errors are rare in normal operation
> 2. The SCC doesn't latch errors - you must check before reading
> 3. Most test cases used clean data
>
> The comment "the lack of error latching of the SCC" refers to the
> Zilog Z8530's design choice to clear error flags on data read,
> making error detection timing-critical.

---

### Summary

1. **One file at a time** - Full focus until 5/5
2. **Deep read first** - Understand before documenting
3. **Academic detail** - Publication quality
4. **All four dimensions** - How, Why, History, Diagrams
5. **Quality gate** - Don't proceed until verified 5/5
6. **Honest time** - Budget hours, not minutes

## Appendix: Legacy Inline Annotation Method (Deprecated)
## Annotated Apple IIGS System 6.0 Source Code

This directory contains heavily annotated versions of the original Apple IIGS System 6.0 source code. The goal is to make this 1980s firmware fully understandable to a modern developer who has never seen 65816 assembly or Apple II hardware.

### Annotation Methodology

For each source file in `docs/source/IIGS.601.SRC_ORIGINAL/`, this legacy method
produced up to THREE outputs:

---

### Output 1: Annotated Source File (same filename)

Preserves ALL original code exactly while adding dense educational comments.

#### Rules

- **Preserve ALL original code EXACTLY** — every instruction, label, directive, and original comment must remain unchanged
- Add NEW comments using semicolons (`;`) that explain:
  - What each routine does (purpose, not just instruction-by-instruction)
  - Entry/exit conditions (register sizes, expected values, carry flag meaning)
  - Hardware registers being accessed (what chip, what bits mean)
  - Algorithm logic (WHY this sequence of operations achieves the goal)
  - Bit field layouts for magic numbers
  - Cross-references to other routines and how they interact
- Add section separators using `═══` box-drawing lines between logical blocks
- Add a file-level header block explaining overall purpose and architecture
- When a value like `#$30` is used with `SEP`/`REP`, explain which flags are being set
- When I/O addresses are accessed, name the hardware register and its function
- Explain "why" not just "what" — e.g., "read twice because first read clears latch"
- For conditional assembly (`IF`/`ENDIF`), explain what each variant does and why
- For data tables, explain the format and how entries are consumed
- Include ASCII art diagrams in comments for complex data flows when helpful

#### Annotation Density Target

Every instruction that isn't self-evident from its mnemonic should have an explanatory comment. Every routine should have a block comment before it explaining:
- Purpose (one sentence)
- Algorithm (numbered steps if non-trivial)
- Entry conditions (register widths, expected values)
- Exit conditions (register widths, carry flag meaning, clobbered registers)
- Hardware dependencies (what chips/registers are accessed)

---

### Output 2: Companion Markdown (filename.md)

Standalone documentation readable without the source code.

#### Structure

1. `# Title` — one-line description
2. `## Purpose` — what this file does in the system
3. `## Architecture/Hardware` — ASCII art block diagrams showing:
   - System bus connections
   - Register maps with bit-level layouts
   - Memory maps with address ranges
   - Data flow between components
4. `## [Section for each major routine/test]` — for each:
   - What it tests/does
   - Algorithm explanation (numbered steps)
   - Diagram if the concept is spatial/temporal
   - Error codes produced
   - Hardware prerequisites
5. `## Key Design Decisions` — why non-obvious choices were made
6. `## Historical Notes` — authors, dates, codenames, factory references

#### Style

- Use `┌───┐` Unicode box drawing for diagrams
- Use tables for register maps, error codes, parameters
- Explain hardware concepts a modern developer wouldn't know (e.g., what "annunciators" are, how 65816 bank switching works, what the DOC chip does, why the CPU has variable-width registers)
- Include enough context that the `.md` file is readable WITHOUT the source
- Liberal use of ASCII art — architecture diagrams, memory maps, timing, data flow

---

### Output 3: Directory Overview (one per subdirectory)

Named after the component (e.g., `Diagnostics.md`, `Serial.md`).

#### Contents

- Module purpose and role in the system
- Authors and dates
- Operating modes / feature summary (with ASCII tables)
- Architecture flow diagram
- Test/routine summary table
- File listing with one-line descriptions
- Build dependencies (include tree)
- Key technical highlights
- Historical notes (codenames, factory locations, hardware revisions)

---

### File Processing Guidelines

#### For Long Files (>200 lines)

Process in segments to avoid truncation:
1. Read the full original file first to understand total structure
2. Write the complete annotated version in one pass
3. After writing, verify ALL labels from the original are present in the output
4. If context limits force segmented processing, ensure segments overlap by 5-10 lines to prevent gaps

#### Verification Checklist

After writing each annotated file:
- [ ] All original labels (`EQU *` lines) are present
- [ ] All original instructions are preserved verbatim
- [ ] All original comments (`;` and `*` prefix) are preserved
- [ ] Section separators (`═══`) appear between every logical block
- [ ] File header block explains purpose, architecture, and environment
- [ ] Every routine has entry/exit documentation
- [ ] Hardware registers are identified by name and address
- [ ] Magic numbers have bit-field explanations
- [ ] Cross-references to other files/routines are included

---

### Progress Tracking

#### Completed Components ✓

| Component | Files | Status | Notes |
|-----------|-------|:------:|-------|
| **GSFirmware/** | 3 | ✓ | BuildFFROM, Firmware.Equates.aii, Firmware.macros.aii |
| **GSFirmware/Diagnostics/** | 6 | ✓ | Complete ROM diagnostic test suite |
| **GSFirmware/AD3.5Driver/** | 8 | ✓ | 3.5" disk driver with IWM/SWIM interface |
| **GSFirmware/Applesoft/** | 3 | ✓ | BASIC interpreter (13,668 lines annotated) |
| **GSFirmware/ATALK/** | 3 | ✓ | AppleTalk LAP/DDP networking |
| **GSFirmware/Monitor/** | 19 | ✓ | ROM monitor, Control Panel, slot arbiter |
| **GSFirmware/Serial/** | 6 | ✓ | Z8530 SCC serial port driver |
| **GSFirmware/SmartPort/** | 8 | ✓ | SmartPort protocol driver |
| **Debugger/** | 13 | ✓ | GSBug system debugger |
| **BASIC.SYSTEM/** | 8 | ✓ | ProDOS 8 command interpreter |
| **GSInfo/** | 10 | ✓ | Reference documentation (memory map, BRAM, resources) |
| **GS.OS/** | 26 | ✓ | Core operating system (boot, kernel, FSTs, drivers, NDAs) |
| **GSToolbox/** | 33 | ✓ | System toolbox libraries (Tools #01-38) |
| **A.U.G/** | 11 | ✓ | Applications (Finder, Installer, Control Panels, CDRemote, etc.) |

**Total: 162 documentation files across all components**

#### Component Details

##### GS.OS (26 files)
Core operating system components including:
- Boot sequence (ProBoot)
- Kernel (GS.OS.md overview)
- Device Dispatcher
- Cache Manager
- Loader (OMF executable loading)
- Bank Zero routines
- File System Translators (ProDOS, HFS, MS-DOS, AppleShare, HighSierra)
- Device drivers (SCSI, Console, Printer, Modem)
- Desk accessories (Control Panel, Note Pad, Puzzle)

##### GSToolbox (33 files)
All 38 system toolbox libraries including:
- Tool Locator, Memory Manager, Misc Tools
- QuickDraw, QDAux (graphics)
- Event Manager, Window Manager, Menu Manager
- Control Manager, Dialog Manager, LineEdit
- Scrap Manager, Desk Manager
- Resource Manager, Font Manager
- Sound Manager, Note Synthesizer, Note Sequencer, MIDI Synth
- Print Manager, Text Tools, SANE (floating-point)
- Scheduler, Media Control Tool, and more

##### A.U.G (11 files)
User applications and utilities:
- Finder (desktop file manager)
- Installer (script-driven system installer)
- ADU (Advanced Disk Utility)
- Control Panel with CDEVs
- CloseView (screen magnification)
- EasyAccess (Sticky Keys, Mouse Keys)
- GSCalcNDA (calculator)
- CDRemote (CD player control)
- VideoMix (video overlay)
- Apple.Bowl (bowling game with BASIC compiler)

---

### Technical Context

#### Target Hardware
- **CPU**: WDC 65C816 (16-bit extension of 6502)
- **Clock**: 1.024 MHz (slow) / 2.8 MHz (fast)
- **RAM**: 256KB-8MB (bank-switched, 64KB per bank)
- **ROM**: 128KB (banks $FE-$FF)
- **Architecture**: 24-bit address bus, 8/16-bit data bus

#### Key 65816 Concepts for Annotators
- Register widths are dynamically configurable (M flag=accumulator, X flag=index)
- Bank register (B/DBR) selects which 64KB bank for absolute addressing
- Direct page (D register) can be relocated anywhere in bank $00
- Native mode vs. emulation mode (6502 compatibility)
- SEP/REP instructions change processor flags (including register widths)

#### Apple IIGS Hardware Subsystems
- **Mega II**: Apple IIe compatibility chip (I/O, video modes, sound)
- **FPI**: Fast Processor Interface (speed control, I/O slow-down)
- **VGC**: Video Graphics Controller (super hi-res, border color)
- **DOC**: Ensoniq 5503 Digital Oscillator Chip (wavetable synthesis)
- **Sound GLU**: Gate Logic Unit bridging CPU to DOC
- **SCC**: Zilog Z8530 Serial Communications Controller (2 ports)
- **ADB/FDB**: Apple Desktop Bus controller (keyboard, mouse)
- **RTC/NVR**: Real-Time Clock with battery-backed CMOS RAM
