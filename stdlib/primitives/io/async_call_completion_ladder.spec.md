# prim.io.async_call_completion_ladder — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.async_call_completion_ladder`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Every GS/OS AppleTalk command returns through a shared completion ladder
that unifies sync and async semantics. The handler stores its result code into the user command block's result
field, calls `RamPermit` (re-enable AppleTalk interrupts), then: if the call was SYNCHRONOUS, returns to the
dispatcher; if ASYNC and still BUSY (result high bit set), returns (the user polls); if ASYNC and DONE, reads
the user-supplied IO-completion vector from the block and (if non-zero) tail-calls it via `RamGoComp`. The
"busy" sentinel ($spbusy/$papbusy/$zipbusy, all with the high bit set) doubles as "not yet complete".

**DATA MODEL.** the user command block carries `{async:byte, command:byte, result:word, iocomp:long, ...}`.
result high-bit set = busy/incomplete. `accumexit`(store result + permit) → `chkiocmp`(sync? done?) →
`callcomp`(read iocomp, RamGoComp). `RamForbid`/`RamPermit` bracket atalk-IRQ-sensitive sections;
`RamGoComp` invokes the user completion in the right context.

**INVARIANTS.**
- The result word is written BEFORE RamPermit (so an IRQ can't see a half-updated block).
- The high bit of the result IS the busy flag; a positive (cleared-high-bit) result = complete.
- IO-completion is called only when async AND done AND the iocomp vector is non-zero (zero = no callback).
- `RamForbid`/`RamPermit` are balanced across the call (forbid on entry, permit on exit) — an unbalanced pair
  deadlocks AppleTalk interrupts.

**EVIDENCE.** ASP `accumexit`/`chkiocmp`/`callcomp` (`sta [cmdlist],y result / RamPermit / lda [cmdlist] bpl
goback / bmi goback busy / RamGoComp`); identical `accumexit`/`chkiocmp`/`callcomp` in ZIP and PAP. The
`spbusy`/`papbusy`/`zipbusy` = $7FF/$8FF/high-bit constants.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
