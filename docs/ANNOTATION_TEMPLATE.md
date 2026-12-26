# Annotation Template - 13 Dimensions

**Purpose.** This is the human-readable, 13-dimension annotation standard for the owned
prose reference corpus recovered from Apple IIgs source. Pages annotated to this standard
cover the thirteen dimensions below; the recovered annotation pages under `docs/api/gsos/`
(52 to date) follow it, with `docs/rom/` and `docs/hardware/` coverage planned. It shares
intent with the machine-readable
[Pass 2 annotation schema](design/PASS2_ANNOTATION_SCHEMA.md)
(`<module>.pass2.json`, the planned `docs/annotated/` tree) — both are evidence-backed
and cold-read-testable — but differs in medium: this template produces human-facing
Markdown, while the Pass 2 schema emits structured JSON for tooling and RAG. The
underlying source is recovered by CIDAR (`deasmiigs`) in the mechanical Pass 1.

**IMPORTANT:** All annotation files MUST follow this exact structure. A stable, uniform
shape lets downstream consumers — humans, `romiigs`' reference browser and its RAG /
AI-annotation features, and cross-referencing tooling — parse and reuse the information
reliably.

**Do not deviate from this template.** This file *is* the annotation format spec. For
repository-wide documentation conventions and the overall docs layout that apply beyond
annotation files, see [`README.md`](README.md).

---

## Template

```markdown
# {filename} - Complete Annotation

## File Information

| Field | Value |
|-------|-------|
| **Source** | `{source_path}/{filename}` |
| **Phase** | {phase_number} - {phase_name} |
| **Lines** | {line_count} |
| **Bank** | ${XX} or N/A |
| **Status** | 5/5 Complete |

---

## RAG Summary (Machine-Readable)

| Field | Value |
|-------|-------|
| **Component** | {component/subsystem} |
| **Primary Role** | {one-sentence purpose} |
| **Key Entry Points** | {Label1 ($XXXX), Label2 ($XXXX)} |
| **Key Data Structures** | {names} |
| **Tool Calls** | {Tool# + function names} |
| **Hardware** | {chips/addresses} |
| **Error Codes** | {$XXXX list} |
| **Banks/Segments** | {banks/segments/ROM region} |
| **Dependencies** | {files/components} |
| **Build Outputs** | {segment/resource/output type} |
| **Keywords** | {comma-separated tags} |

---

## Dimension Coverage

| Dimension | Status | Notes |
|-----------|--------|-------|
| 1. How | ✓ | |
| 2. Why | ✓ | |
| 3. History | ✓ | |
| 4. Diagrams | ✓ | |
| 5. Dependencies | ✓ or N/A | |
| 6. Dependents | ✓ or N/A | |
| 7. Hardware | ✓ or N/A | |
| 8. Memory Model | ✓ or N/A | |
| 9. Error Paths | ✓ or N/A | |
| 10. Compatibility | ✓ or N/A | |
| 11. External Refs | ✓ or N/A | |
| 12. Known Issues | ✓ or N/A | |
| 13. Modern Notes | ✓ or N/A | |

---

## 1. How (Technical)

### Overview

{What this file does, its role in the system, high-level architecture}

### Entry Points

| Address | Label | Description |
|---------|-------|-------------|
| ${XXXX} | {label} | {description} |

### Routines

#### {RoutineName} (line {XXX})

**Purpose:** {What it does}

**Entry Conditions:**
- A = {value/meaning}
- X = {value/meaning}
- Y = {value/meaning}
- D = {direct page base}
- DBR = {data bank}
- M flag = {0=16-bit, 1=8-bit}
- X flag = {0=16-bit, 1=8-bit}

**Exit Conditions:**
- A = {value/meaning}
- X = {preserved/destroyed/value}
- Y = {preserved/destroyed/value}
- Carry = {0=success, 1=error}
- Stack = {effect}

**Algorithm:**
1. {Step one}
2. {Step two}
3. {Step three}

**Code Walkthrough:**
```
Line XXX: {explanation of non-obvious code}
Line YYY: {explanation of non-obvious code}
```

{Repeat for each routine}

### Contracts & Side Effects

| Aspect | Details |
|--------|---------|
| Preconditions | {required state, register widths, mode flags} |
| Postconditions | {guarantees on return} |
| Global State Touched | {globals, vectors, memory-mapped registers} |
| Interrupt/DBR/DP Assumptions | {assumptions and required state} |
| I/O Side Effects | {visible external effects} |
| Reentrancy/Thread Safety | {reentrant or not, why} |

### Data Structures

#### {StructureName}

```
Offset  Size  Name        Description
┌────────────────────────────────────────────────────┐
│ +0     2    field1      {description}              │
├────────────────────────────────────────────────────┤
│ +2     4    field2      {description}              │
├────────────────────────────────────────────────────┤
│ +6     2    field3      {description}              │
└────────────────────────────────────────────────────┘
Total: {N} bytes
```

### ABI / Calling Convention

| Parameter | Location | Notes |
|-----------|----------|-------|
| {param} | {stack/reg} | {size, order, calling convention} |

### Data Formats & ABI Semantics

| Format/ABI | Layout/Encoding | Notes |
|------------|-----------------|-------|
| {format} | {fields/bit layout} | {endianness, alignment, versioning} |

### Constants

| Name | Value | Meaning |
|------|-------|---------|
| {CONST} | ${XX} | {description} |

### Usage Sequences & Examples

| Scenario | Call Sequence | Expected Outcome |
|----------|---------------|------------------|
| {scenario} | {labels/tools in order} | {result/state} |

---

## 2. Why (Design Decisions)

### Design Rationale

{Why was this component designed this way?}

### Constraints

{What constraints drove the design?}
- Memory: {constraint}
- Speed: {constraint}
- Compatibility: {constraint}
- Hardware: {constraint}

### Trade-offs

| Decision | Alternative | Why This Choice |
|----------|-------------|-----------------|
| {decision} | {alternative} | {rationale} |

### Design Patterns

{What patterns are used and why?}

---

## 3. History

### File Evolution

| Date | Author | Version | Changes |
|------|--------|---------|---------|
| {YYYY-MM-DD} | {name} | {version} | {changes} |

{Extract EVERY entry from source file header}

### Academic Context

**Era:** 1986-1992 Apple IIgs development

**Hardware Context:**
{What hardware capabilities/limitations existed?}

**Industry Context:**
{What else existed at the time? How does Apple's approach compare?}

**Why These Choices Made Sense:**
{Explain decisions in historical context}

**Contemporary Documentation:**
{What documentation existed at the time?}

---

## 4. Diagrams

### State Machine

```
    ┌─────────┐
    │  IDLE   │
    └────┬────┘
         │ event
         ▼
    ┌─────────┐
    │ ACTIVE  │
    └────┬────┘
         │ done
         ▼
    ┌─────────┐
    │  IDLE   │
    └─────────┘
```

### Memory Layout

```
    Bank $XX
    ┌─────────────────┐ $XX0000
    │ {region}        │
    ├─────────────────┤ $XX1000
    │ {region}        │
    └─────────────────┘ $XXFFFF
```

### Call Flow

```
    Caller
       │
       ▼
    ┌─────────┐
    │ Entry   │
    └────┬────┘
         │
    ┌────┴────┐
    ▼         ▼
┌───────┐ ┌───────┐
│ PathA │ │ PathB │
└───────┘ └───────┘
```

---

## 5. Dependencies (What This Calls)

| Component | Tool # | Functions Used | Purpose |
|-----------|--------|----------------|---------|
| {component} | ${XX} | {function list} | {why called} |

### External Files

| File | Relationship |
|------|--------------|
| {file.asm} | {imports/includes/calls} |

---

## 6. Dependents (What Calls This)

| Component | Context |
|-----------|---------|
| {component} | {how/why it calls this} |

### Stability Note

{What would break if this interface changed?}

---

## 7. Hardware Interfaces

| Chip/Device | Address | Register | Purpose |
|-------------|---------|----------|---------|
| {chip} | ${XXXX} | {reg} | {purpose} |

### Timing Requirements

{Critical timing constraints}

### Hardware Quirks

{Undocumented behavior, workarounds needed}

### Performance & Timing Budget

| Path | Cycles/Latency | Constraint | Notes |
|------|----------------|-----------|-------|
| {hot path} | {cycles} | {deadline/Hz} | {timing risks} |

---

## 8. Memory Model

### Bank Usage

| Bank | Purpose | Size |
|------|---------|------|
| ${XX} | {purpose} | {size} |

### Stack Requirements

- Maximum depth: {N} bytes
- Contents: {what gets pushed}

### Direct Page Usage

| Offset | Name | Purpose |
|--------|------|---------|
| ${XX} | {name} | {purpose} |

### Buffer Allocation

{How buffers are allocated - handles vs pointers, sizes, etc.}

---

## 9. Error Handling

### Error Detection

{How errors are detected}

### Error Codes

| Code | Name | Meaning | Recovery |
|------|------|---------|----------|
| ${XXXX} | {name} | {meaning} | {recovery} |

### Error Propagation

{How errors are passed to callers}

---

## 10. Compatibility

### System Requirements

| Version | Support | Notes |
|---------|---------|-------|
| System 5.0 | {Yes/No/Partial} | {notes} |
| System 6.0 | {Yes/No/Partial} | {notes} |
| System 6.0.1 | {Yes/No/Partial} | {notes} |

### API Changes

| Version | Change | Impact |
|---------|--------|--------|
| {version} | {change} | {what breaks} |

### Backward Compatibility

{What provisions exist for older software?}

### Build & Integration Context

| Item | Value |
|------|-------|
| Build Inputs | {makefile/rez scripts, headers, macros} |
| Outputs/Segments | {segments, resources, output type} |
| Linker/Loader | {link scripts, tool flags} |
| ROM Bank Mapping | {bank/region mapping} |
| Build-Time Switches | {defines, options} |

---

## 11. External References

### Apple Documentation

| Document | Section | Relevance |
|----------|---------|-----------|
| IIgs Toolbox Ref | Ch. {X}, pp. {XXX-YYY} | {topic} |
| IIgs Hardware Ref | Ch. {X}, pp. {XXX-YYY} | {topic} |
| Tech Note #{XXX} | | {topic} |

### Third-Party Documentation

| Source | Reference |
|--------|-----------|
| {source} | {reference} |

### Verification & Evidence

| Evidence | Type | Source/Location | Result |
|----------|------|-----------------|--------|
| {item} | {test/emulator/round-trip} | {path/link} | {pass/fail/notes} |

---

## 12. Known Issues

**IMPORTANT:** This dimension is a key value-add of annotation work. We are performing code review on 35+ year old code with fresh eyes. Document EVERYTHING you find.

### Documented Issues (from source)

| Issue | Location | Source | Severity | Workaround |
|-------|----------|--------|----------|------------|
| {issue} | Line {XXX} | {source} | {High/Med/Low} | {workaround} |

**Source Key:**
- `Header` - Documented in source file header
- `Comment` - Mentioned in source code comment
- `BRC #XXXXX` - Apple Bug Report number
- `TN #XX` - Apple Tech Note

### Discovered Issues (found during annotation)

**These are NEW findings not in original documentation - high value for future work.**

| Issue | Location | Type | Severity | Analysis |
|-------|----------|------|----------|----------|
| {issue} | Line {XXX} | {type} | {High/Med/Low} | {detailed analysis} |

**Type Key:**
- `Bug` - Logic error, incorrect behavior
- `Race` - Race condition, timing issue
- `Boundary` - Edge case, boundary condition failure
- `Overflow` - Buffer/integer overflow potential
- `Incomplete` - Unfinished feature, TODO
- `Inefficiency` - Performance issue, unnecessary work
- `Workaround` - Hack compensating for other issue
- `Undocumented` - Behavior differs from documentation

### Future Work Recommendations

Based on discovered issues, recommended areas for improvement:

| Priority | Area | Issue | Suggested Fix |
|----------|------|-------|---------------|
| {High/Med/Low} | {area} | {issue reference} | {fix approach} |

---

## 13. Modern Notes

### Emulator Behavior

| Emulator | Accuracy | Notes |
|----------|----------|-------|
| KEGS | {High/Med/Low} | {notes} |
| GSplus | {High/Med/Low} | {notes} |
| MAME | {High/Med/Low} | {notes} |

### Preservation Relevance

{Why this matters for preservation, what modern developers need to know}

### Reimplementation Notes

{Guidance for anyone reimplementing this functionality}

---

## Cross-References

### Related Files

| File | Relationship |
|------|--------------|
| [{file}](../{path}/{file}.md) | {relationship} |

### API Documentation

| API | Link |
|-----|------|
| [{API}](../../api/{path}.md) | {description} |

### Hardware Documentation

| Hardware | Link |
|----------|------|
| [{hardware}](../../hardware/{path}.md) | {description} |
```

---

## Template Rules

1. **Every section header must match exactly** - AI parsing depends on it
2. **Use tables where shown** - Consistent structure enables extraction
3. **Include the RAG Summary table** - Used for romiigs RAG + reference browsing
4. **ASCII diagrams only** - No Mermaid in annotation files (save for end-user reference docs)
5. **Fill N/A for inapplicable dimensions** - Don't omit sections
6. **Line numbers in code references** - Enable source navigation
7. **All cross-references must be valid links** - Test them

---

## Quality Checklist

Before marking a file complete:

- [ ] All 13 dimension sections present
- [ ] Every routine documented with entry/exit conditions
- [ ] Every design decision has rationale
- [ ] History extracted from source header completely
- [ ] Diagrams illuminate (not decorate)
- [ ] All dependencies/dependents identified
- [ ] Hardware interfaces fully documented (if applicable)
- [ ] Error codes and handling documented
- [ ] External references cite specific pages/sections
- [ ] Known issues include any discovered during annotation
- [ ] Modern notes provide emulator/preservation guidance
- [ ] All cross-reference links work
- [ ] Would pass academic peer review
