# prim.system.wildcard_diacritical_match — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.wildcard_diacritical_match`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> Owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.system.wildcard_diacritical_match` — the `=`/`≈`/prefix-`≈`-suffix string matcher with case+diacritical folding

**TAGS:** `{level: kernel, form: asm}` · domain `system`
**improvement:** bugfix-encoded (the whole-string-vs-substring path; the 26-Jun-91 rewrite)

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. Compare a *source* pattern Pascal-string against a
*dest* Pascal-string with a single optional wildcard, case-insensitively, folding diacriticals.

- A source that is exactly `"="` (one char $3D) or `"≈"` (one char $C5) matches ANY dest.
- Otherwise scan the source for the first `≈` ($C5) wildcard char.
  - **No wildcard:** compare the whole strings (length byte included) for exact (folded) equality.
  - **Wildcard present:** the wildcard stands for "zero or more chars". (a) Pre-check: if `len(dest)+1 < len(source)`
    it cannot match (even substituting the empty string leaves source too long) — fail fast. (b) Match the LEFT part
    (chars before the wildcard) against the head of dest. (c) Compute the RIGHT part length = `srcLen - wildoff`,
    match it against the TAIL of dest at offset `destLen - rightLen + 1`; if that offset underflows, dest is too
    short — fail.
- The character compare folds case (`a..z` → upper via AND $5F) and high-bit diacriticals via a 13-entry
  lower→upper translation table (Inside AppleTalk App. D Table D-2).
- On exit, advance both string cursors past their respective strings (so the caller can compare the NEXT tuple
  field in sequence).

**INVARIANTS (full):**
- (i1) Z-flag-set means MATCH (the caller uses `BEQ` on return). The cursor-advance happens regardless of match.
- (i2) The "=" and "≈" whole-match short-circuits are tested as a 16-bit `(len<<8 | firstChar)` compare ($3D01 / $C501)
  — i.e. a length-1 string whose only char is the wildcard/equals.
- (i3) ToUpper preserves X and only changes A + flags; the diacritical branch is taken on high-bit-set chars only.
- (i4) The diacritical table is 13 pairs; lookup is linear; absolute-long addressing is mandatory (code-bank table).
- (i5) The left/right substring compares share one inner loop (`@cmpsub`) driven by (offset1, offset2, count).

**EVIDENCE:** `ApTalk.aii` — `CmpItem`, `@cmpsub`, `ToUpper` (+ the `@lower`/`@upper` 13-byte tables).

**LAYER-2 (impl form):** `asm` kernel — a tight 65816 string matcher; build-ready (`system/wildcard_match.macros.asm`).

**Note:** general-purpose — NOT AppleTalk-specific (a reusable shell/finder/name matcher); placed in `system/`.

---

## PROVENANCE
GS/OS 6.0.1 AppleTalk (ATP) driver source (owned-redrawn, no Apple code copied).
