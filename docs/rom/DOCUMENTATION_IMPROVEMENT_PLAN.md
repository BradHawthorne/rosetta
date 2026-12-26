# ROM Knowledge Base Documentation Improvement Plan

## Goal
Bring all ROM documentation to consistent 5/5 academic quality with:
- Historical context (why this exists, what problem it solved)
- Architecture diagrams (how components interact)
- Complete technical reference (addresses, equates, functions)
- Usage patterns (how software uses these components)
- Cross-references (how components relate to each other)

## Quality Standards

Each documented component must have:

### Main Document (COMPONENT.md)
- [ ] Overview with key capabilities
- [ ] Historical context (authors, dates, evolution)
- [ ] Architecture explanation with ASCII diagrams
- [ ] Data structure documentation
- [ ] API reference with stack frames
- [ ] Common usage patterns with code examples
- [ ] Error codes with descriptions
- [ ] Cross-references to related components
- [ ] Notes on edge cases and gotchas

### EQUATES.md
- [ ] Tool/component identification
- [ ] Function numbers (complete list)
- [ ] Constants and magic numbers
- [ ] Bit flags with individual bit meanings
- [ ] Structure offsets
- [ ] Error codes
- [ ] System globals addresses

### FUNCTION_MAP.md
- [ ] ROM address for each function
- [ ] Internal helper functions
- [ ] Entry point documentation
- [ ] Calling conventions with examples

---

## Phase 1: Audit & Assessment (Current State)

### 1.1 Inventory Complete
| Bank | Components | Files | Lines | Lines/Component | Quality |
|------|------------|-------|-------|-----------------|---------|
| $FC | 10 | 30 | 6,328 | 632 | Good |
| $FD | 30 | 90 | 21,210 | 707 | Good |
| $FE | 3 | 9 | 2,219 | 739 | Good but incomplete |
| $FF | 7 | 22 | 8,527 | 1,218 | Good but gaps |

### 1.2 Identified Gaps

#### Priority 1 - Critical Missing Components
| Component | Bank | Source Available | Effort | Impact |
|-----------|------|------------------|--------|--------|
| Slot 3 Video ROM | $FF | C3XXCODE.aii | Medium | High |
| Slot 4 Mouse ROM | $FF | C4XXCODE.aii | Medium | High |
| AppleTalk Stub | $FF | PORT7.aii | Low | Medium |
| Common Routines | $FE | tl/*.asm | High | Critical |
| CPU Vectors | $FF | COPYRIGHT.VCTRS.aii | Low | Medium |

#### Priority 2 - Enhancement Needed
| Component | Bank | Current State | Needed |
|-----------|------|---------------|--------|
| Slot 1/2 Serial | $FF | Referenced in Serial docs | Dedicated section |
| Slot 5 SmartPort | $FF | Referenced in SmartPort | Dedicated section |
| Slot 6 Disk II | $FF | Not documented | New documentation |
| Tool Patch Mechanism | $FE | Not documented | New documentation |

#### Priority 3 - Cross-Reference Gaps
- Tools appearing in multiple banks need cross-reference docs
- System boot sequence documentation
- Interrupt handling flow documentation

---

## Phase 2: Slot ROM Firmware Documentation

### 2.1 Research Phase
- [ ] Read all C*XXCODE.aii source files
- [ ] Identify Pascal 1.1 protocol requirements
- [ ] Document Apple II/IIe compatibility requirements
- [ ] Map entry points to ProDOS/GS/OS usage

### 2.2 Slot 3 - 80-Column Video Firmware
**Source:** `GSFirmware/Monitor/C3XXCODE.aii`
**Authors:** R. Auricchio (1981), E. Beernink (1984), F. Bachman (1985-87)

Sub-tasks:
- [ ] Document historical evolution (Apple IIe → IIGS)
- [ ] Explain Pascal 1.1 Firmware Protocol
- [ ] Document BASIC IN#/PR# entry points
- [ ] Document AUXMOVE/XFER routines (128K support)
- [ ] Explain $C800 space claiming mechanism
- [ ] Create entry point map
- [ ] Create equates file
- [ ] Quality review against standards

### 2.3 Slot 4 - Mouse Firmware
**Source:** `GSFirmware/Monitor/C4XXCODE.aii`
**Authors:** Fern Bachman, Joe Bo (1984-1989)

Sub-tasks:
- [ ] Document mouse protocol evolution
- [ ] Explain screen hole parameter locations
- [ ] Document Bank $E1 mouse integration
- [ ] Explain SERVEMOUSE interrupt handling
- [ ] Document clamping and positioning
- [ ] Create entry point map
- [ ] Create equates file
- [ ] Quality review against standards

### 2.4 Slot 7 - AppleTalk Stub
**Source:** `GSFirmware/ATALK/PORT7.aii`

Sub-tasks:
- [ ] Document the ROM → RAM redirection
- [ ] Explain why AppleTalk moved to Bank $FE
- [ ] Document signature bytes and identification
- [ ] Create minimal but complete documentation
- [ ] Quality review against standards

### 2.5 Other Slots (1, 2, 5, 6)
- [ ] Audit existing documentation coverage
- [ ] Determine if dedicated docs needed or references sufficient
- [ ] Create slot overview document linking to main component docs

---

## Phase 3: Bank $FE Common Infrastructure

### 3.1 Research Phase
- [ ] Read all GSToolbox/tl/*.asm files
- [ ] Map dispatch mechanism completely
- [ ] Document TPT/FPT/WAPT relationships
- [ ] Understand tool loading from disk vs ROM

### 3.2 Common Routines ($FED200+)
**Source:** `GSToolbox/tl/tl.asm` and related

Sub-tasks:
- [ ] Document EndCall/ErrOut strip routines
- [ ] Document error handling flow
- [ ] Document busy/strip mechanisms
- [ ] Create function map
- [ ] Create equates file
- [ ] Quality review

### 3.3 Tool Dispatch Enhancement
Enhance existing Tool Locator docs:
- [ ] Add dispatch vector table documentation
- [ ] Document tool patching mechanism
- [ ] Document RAM vs ROM tool loading
- [ ] Add Message Center detail
- [ ] Quality review

### 3.4 Bank $FE Overview Document
- [ ] Create bank-level overview showing all regions
- [ ] Document address space allocation
- [ ] Cross-reference to component docs

---

## Phase 4: CPU Vectors & Boot Sequence

### 4.1 CPU Vectors ($FFFFE0-$FFFFFF)
**Source:** `GSFirmware/Monitor/COPYRIGHT.VCTRS.aii`

Sub-tasks:
- [ ] Document all 65816 vectors (RESET, IRQ, NMI, etc.)
- [ ] Explain emulation vs native mode vectors
- [ ] Document boot sequence initiation
- [ ] Create vector table documentation

### 4.2 Boot Sequence Documentation
- [ ] Document cold boot flow
- [ ] Document warm boot flow
- [ ] Document tool initialization order
- [ ] Cross-reference to Tool Locator BootInit

---

## Phase 5: Quality Equalization

### 5.1 Bank $FC Review
For each of the 10 components:
- [ ] Compare against quality standards checklist
- [ ] Add missing historical context
- [ ] Verify all equates documented
- [ ] Verify function map complete
- [ ] Add cross-references

### 5.2 Bank $FD Review
For each of the 30 components:
- [ ] Spot-check 5 representative components
- [ ] Identify systematic gaps
- [ ] Create improvement tasks for gaps
- [ ] Execute improvements

### 5.3 Bank $FF Review
For each of the 7 components:
- [ ] Compare against quality standards
- [ ] Enhance with source code details
- [ ] Add historical context where missing
- [ ] Verify cross-references

---

## Phase 6: Cross-Reference & Integration

### 6.1 Create System-Level Documents
- [ ] ROM Memory Map overview (all banks)
- [ ] Tool numbering and organization
- [ ] Interrupt handling architecture
- [ ] Memory management overview

### 6.2 Cross-Reference Verification
- [ ] Verify all component cross-references work
- [ ] Add missing cross-references
- [ ] Create "See Also" sections

### 6.3 Index Creation
- [ ] Create master index by function
- [ ] Create master index by address
- [ ] Create topic index

---

## Phase 7: Validation & Polish

### 7.1 Technical Review
- [ ] Verify addresses against ROM binary
- [ ] Verify equate values against source
- [ ] Test code examples compile

### 7.2 Quality Review
- [ ] Review all docs against quality checklist
- [ ] Ensure consistent formatting
- [ ] Ensure consistent terminology

### 7.3 Final Polish
- [ ] Fix any identified issues
- [ ] Update README with coverage stats
- [ ] Create change log

---

## Execution Schedule

| Phase | Description | Est. Components | Priority |
|-------|-------------|-----------------|----------|
| 2 | Slot ROM Firmware | 4-5 new docs | High |
| 3 | Bank $FE Infrastructure | 3-4 new docs | Critical |
| 4 | CPU Vectors & Boot | 2 new docs | Medium |
| 5 | Quality Equalization | Review 47 docs | Medium |
| 6 | Cross-Reference | 4-5 new docs | Low |
| 7 | Validation | All docs | Final |

---

## Quality Checkpoints

After each component is documented:
1. Does it explain WHY this exists? (historical context)
2. Does it show HOW it works? (architecture diagrams)
3. Does it document WHAT it does? (API reference)
4. Does it show HOW TO USE it? (code examples)
5. Does it link to RELATED components? (cross-references)

---

## Notes

- Work systematically, one component at a time
- Commit after each completed component
- Don't skip the research phase - read the source first
- Quality over speed - incomplete docs are worse than none
- Historical context requires research beyond just source code
