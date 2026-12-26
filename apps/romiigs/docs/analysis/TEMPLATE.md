# [Component Name] Analysis

## Overview

Brief description of the component and scope of this analysis.

**Source Files Reviewed:**
- `GSToolbox/xxx/file.asm`
- `GSToolbox/xxx/other.asm`

**Documentation Reference:** COMPONENT.md

---

## Weaknesses Identified

### 1. [Weakness Title]

**Severity:** Critical / High / Medium / Low
**Impact:** What breaks or suffers
**Location:** `source_file.asm:123` or `$FC1234`

**Description:**

Explain the problem clearly. What's wrong? Why is it wrong?

**Evidence:**

```asm
; Show the problematic code
        lda     someValue
        sta     wrongPlace      ; Bug: should be otherPlace
```

Or show measurements:
```
Test case: Allocate 1000 handles
ROM04: 2.3 seconds
Expected: 0.8 seconds
```

**Root Cause:**

Why does this happen? Design flaw? Oversight? Historical constraint?

**Proposed Fix:**

```asm
; Corrected code
        lda     someValue
        sta     otherPlace      ; Fixed: correct destination
```

**Compatibility Impact:**

- Applications affected: None / Few / Many
- Behavior change visible: Yes / No
- Risk level: Low / Medium / High

---

### 2. [Another Weakness]

(Same structure)

---

## Performance Observations

### [Bottleneck Title]

**Current Performance:** X cycles (Y ms at 2.8MHz)
**Theoretical Minimum:** A cycles
**Achievable Target:** B cycles
**Potential Improvement:** N%

**Analysis:**

Why is it slow? What's taking the cycles?

```
Cycle breakdown:
  Parameter validation:  45 cycles
  Lock acquisition:     120 cycles  ← Bottleneck
  Core operation:        80 cycles
  Unlock:               120 cycles  ← Bottleneck
  Return path:           35 cycles
  Total:                400 cycles
```

**Optimization Strategy:**

1. Reduce lock contention by X
2. Inline the common path
3. Use lookup table instead of calculation

**Code Change:**

```asm
; Before: 120 cycles
        jsr     AcquireLock

; After: 40 cycles (inline, single-caller case)
        lda     lockFlag
        bne     @contended
        inc     lockFlag
        ...
```

**Trade-offs:**

- Code size: +24 bytes
- Complexity: Slightly higher
- Risk: Low (internal change only)

---

## Missing Features

### [Feature Title]

**Use Case:**

Why would this be valuable? What can't applications do today?

**Implementation Complexity:** Low / Medium / High

**Proposed API:**

```
NewFunction ($xx)
─────────────────────────────────────────
Input:
    PUSH:WORD   parameter1
    PUSH:LONG   parameter2

Output:
    A = result
    Carry clear = success, set = error

Errors:
    $xxxx = error description
```

**Implementation Notes:**

How would this be implemented? What existing code can be leveraged?

---

## Bugs Found

### Bug #1: [Short Description]

**Severity:** Critical / High / Medium / Low
**Discovered:** During documentation of [section]
**Apple Tech Note:** TN.xxxx (if documented) or "Not documented"

**Reproduction:**

Steps to trigger the bug.

**Expected Behavior:**

What should happen.

**Actual Behavior:**

What actually happens.

**Root Cause:**

```asm
; The problematic code
        cmp     #value
        bcc     @branch         ; Bug: should be bcs
```

**Fix:**

```asm
        cmp     #value
        bcs     @branch         ; Corrected
```

**Workaround (for applications):**

How applications can avoid triggering this today.

---

## Recommendations Summary

| # | Issue | Severity | Fix Complexity | Priority | Target |
|---|-------|----------|----------------|----------|--------|
| 1 | [Issue] | High | Low | P1 | ROM5 |
| 2 | [Issue] | Medium | Medium | P2 | ROM5 |
| 3 | [Issue] | Low | High | P3 | Sys6.1 |
| 4 | [Issue] | Medium | Low | P2 | ROM5 |

---

## ROM5 Implications

Changes appropriate for ROM5 (must maintain API compatibility):

1. **[Change]** — Internal optimization, no API change
2. **[Change]** — Bug fix, corrects documented behavior
3. **[Change]** — New function number, extends capability

## Orchard 6.1 Implications

Changes appropriate for Orchard 6.1:

1. **[Change]** — OS-level enhancement leveraging ROM5
2. **[Change]** — Application-level change in Finder/utilities

## Not Recommended

Changes we considered but rejected:

1. **[Change]** — Why: Too risky / breaks compatibility / not worth it

---

## Open Questions

Things we're uncertain about that need more investigation:

1. Why does [thing] work this way? Intentional or bug?
2. Is [behavior] documented anywhere?
3. What's the performance impact of [proposed change]?

---

## References

- Apple Tech Note #xxx: [Title]
- IIGS Hardware Reference, Chapter X
- Related analysis doc
- Source: `path/to/source.asm`

---

*Analysis by: Claude (with human review)*
*Last Updated: [Date]*
*Related Documentation: COMPONENT.md*
