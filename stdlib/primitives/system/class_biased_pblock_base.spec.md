# prim.system.class_biased_pblock_base — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.class_biased_pblock_base`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 System Call Manager). No Apple code copied.
> ROLE: A once-per-call address fixup that lets ONE body of system-call code service both parameter-block dialects. GS/OS accepts a call in two classes: class 0 = the legacy ProDOS 16 record (no leading count), class 1 = the native GS/OS record (a pCount word prepended at offset 0). The two records are otherwise field-compatible but shifted by that leading 2-byte field. Rather than fork every field accessor, the SCM keeps a `class` selector pre-scaled to the byte-width of that prefix (0 for class 0, 2 for class 1) and, on entry, adds it to the caller's raw block pointer to produce a normalized base (`pb_ptr`) whose field offsets are then class-agnostic. Consumed by set_prefix / get_prefix / get_version and siblings.

## ALGORITHM
`set_ptr` loads the 32-bit caller parameter-block pointer (low word + high word), clears carry, adds the `class` selector (0 or 2) to the low word, ripples carry into the high word (`iny` past the `bcc`), and stores the sum as the normalized base `pb_ptr`. Every downstream field read/write then uses a single fixed offset via `[pb_ptr],y` — the same literal for class 0 and class 1 — because the bias has already absorbed the class-1 pCount prefix. A twin idiom appears at a few call sites that keep the raw base instead and add `class` to the per-field literal offset (`lda #field; clc; adc |class`), reaching the identical normalized address; both forms consume the same pre-scaled selector. Class 0 makes the add a zero-bias identity, so `pb_ptr == param_blk_ptr` and the ProDOS-16 layout is honored byte-for-byte with no separate branch.

## DATA MODEL
- `class`: a 16-bit selector holding `2 * subclass` — {0 = class 0 / ProDOS 16, 2 = class 1 / GS/OS}; numerically equal to the byte-width of the class-1 leading pCount word.
- `param_blk_ptr`: 32-bit raw pointer (bank:offset) to the caller's parameter block, exactly as passed by the dispatcher.
- `pb_ptr`: 32-bit normalized base = `param_blk_ptr + class`; a direct-page pointer (`equ hand`).
- field offsets (prefix-number, pathname pointer, version, ...): constants measured FROM the normalized base, so they are identical for both classes.

## INVARIANTS
- SELECTOR IS PRE-SCALED TO THE PREFIX WIDTH: `class` carries `2 * subclass`, which for the two live classes is exactly {0, 2} = the byte size of the class-1 pCount word; the single add both SELECTS the dialect and MEASURES the skip. [channel: input (class) -> output (base offset)]
- NORMALIZE ONCE, ACCESS UNIFORMLY: the class bias is applied a single time at call entry so every field accessor downstream uses one class-agnostic offset, never a per-field class test. [channel: internal]
- 32-BIT CARRY PROPAGATION: the bias is a low-word `adc` with carry rippled into the high word (`bcc`/`iny`), so a block whose low word crosses a 64K bank boundary still resolves to the correct 32-bit address. [channel: internal]
- CLASS 0 IS THE ZERO-BIAS IDENTITY: for ProDOS-16 calls `class = 0`, so `pb_ptr == param_blk_ptr` and the legacy layout is reached with no distinct code path. [channel: input (class) -> output (base offset)]
- TWO IDIOMS, ONE SELECTOR: base-biasing (`pb_ptr`) and per-field offset-biasing (`#field + class`) coexist across the SCM and MUST agree; both draw the same `class`, so a wrong selector corrupts every field of the call at once. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
SCM.src `set_ptr` proc (L9577-9590): `lda <param_blk_ptr` / `ldy <param_blk_ptr+2` / `clc` / `adc |class` / `bcc class0` / `iny` / `sta <pb_ptr` / `sty <pb_ptr+2`. The `class` variable is declared `class DC.W 0000 ;2 * subclass number` (L4796); `pb_ptr equ hand` (L1088, 4 bytes, direct page). Consumers each `jsr set_ptr` then access fixed offsets through the normalized base: `set_prefix` (L9285, then `ldy #pblk_09_pfxnum` / `lda [<pb_ptr],y` L9289-9290), `get_prefix` (L9393, then `#pblk_09_pfxnum` L9397 and `#pblk_09_pname` L9411 via `[<pb_ptr],y`), `get_version` (L9858, then `ldy #pblk_2a_version` / `sta [<pb_ptr],y` L9859-9861). The twin per-field idiom is visible at `set_prefix` L9302-9304 (`lda #pblk_09_pname` / `clc` / `adc |class`). The class-1 pCount-at-offset-0 that the +2 bias skips is corroborated by the many `lda [<param_blk_ptr]` pcount reads (e.g. L3721, L7130, L11624). (The task's cited "~L4377" was an approximate anchor; the real `set_ptr` body is L9577 — verified by direct read, source-line-confirmed. Recovered by the PASS-2 kernel DEPTH re-walk.)

## PROVENANCE
GS/OS 6.0.1 System Call Manager (gsos.os / SCM.src, `set_ptr`). Apple 1988-90. occ. 1 (NEW; the SCM's dual-ABI parameter-block base fixup that unifies class-0 ProDOS-16 and class-1 GS/OS param records, recovered by the PASS-2 kernel DEPTH re-walk, 2026-07-06). Cross-refs: `set_prefix` / `get_prefix` / `get_version` (the biased-base consumers) and the FST call-dispatch class handling that sets `class = 2 * subclass`.
