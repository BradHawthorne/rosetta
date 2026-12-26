# prim.system.atomic_volatile_snapshot — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.atomic_volatile_snapshot`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 GSTextEdit, idle path). No Apple code copied.
> ROLE: The interrupt-atomic snapshot primitive — read (or copy-out) a multi-word volatile that an asynchronous interrupt mutates, bracketing ONLY the raw multi-byte load/store between `php`/`sei` and `plp` so the CPU IRQ line is masked for exactly that window. The low and high words are then guaranteed to belong to the same value (no carry-torn read where one half is pre-increment and the other post-increment). `plp` restores the CALLER's prior interrupt state rather than force-enabling, so the guard nests safely. All arithmetic and 32-bit compares run OUTSIDE the bracket on the private frozen copy, keeping the critical section to the bare word moves.

## ALGORITHM
The volatile is the 32-bit system heartbeat `TickCnt`, advanced ~60x/sec by the VBL/heartbeat IRQ. Three consumers in `DoIdleEvent` snapshot it identically: push+mask the interrupt state (`php` / `sei`), move both words of `TickCnt` with plain long loads/stores, then `plp` to restore. Because interrupts are masked for the whole move, the two-word read order is free and the result is coherent. Everything downstream (adds, 32-bit magnitude compares, branches) is done against the private copy AFTER the bracket closes — never by re-reading the live counter. (1) `doFixBlocks` reads the high word then the low word into the A:X register pair and does a 32-bit compare against `BlockListTickCount` outside the guard. (2) The caret next-flip path copies both words into direct-page `TempPtr`, closes the guard, then compares `TempPtr` (frozen now) against the precomputed next-flip deadline `TempLong`. (3) The blink time-stamp variant is a snapshot-and-store: inside one guard it reads both words of `TickCnt` and writes them straight into the record's `CaretTime` field, so that persisted stamp is itself a coherent (non-torn) snapshot for the next idle cycle.

## DATA MODEL
- `TickCnt` (32-bit, absolute/long address `>TickCnt` / `>TickCnt+2`): the hardware-maintained heartbeat tick counter — the volatile under guard. The VBL IRQ increments it asynchronously, so a mid-read increment (worst case a low-word `$FFFF`→`$0000` carry into the high word) would tear an unguarded read.
- private frozen copy: the A:X register pair (`doFixBlocks`), a direct-page long `TempPtr` (caret compare), or a persisted record field `TERecord.CaretTime` (the store variant).
- processor status `P` with the `I` (IRQ-disable) bit: pushed by `php`, forced set by `sei`, and restored to its prior value by `plp` — the mask is a save/restore, not a set/clear.

## INVARIANTS
- INTERRUPT-MASKED MULTI-WORD ATOMICITY: the multi-byte load/store sits entirely between `sei` and `plp`, so no VBL/heartbeat IRQ can advance `TickCnt` between the low-word and high-word access; both halves always come from one coherent value (no carry-torn read). [channel: HW-bus (the volatile is advanced by the hardware VBL interrupt) + side-effect (CPU I-flag masking)]
- RESTORE-NOT-FORCE (RE-ENTRANT/NESTABLE): the bracket uses `php`…`plp`, restoring the caller's PRIOR interrupt-enable state rather than an unconditional `cli`/`sei` pair — so invoking it inside an already-interrupts-off context does not prematurely re-enable interrupts on exit. [channel: side-effect (interrupt state preserved across the bracket)]
- MINIMAL CRITICAL SECTION: only the raw word moves are guarded; the `+CaretTime` addition and every 32-bit magnitude compare run OUTSIDE the `sei` window against the private frozen copy (A:X / `TempPtr` vs `TempLong`), bounding IRQ latency to a couple of loads. [channel: internal]
- READ-ORDER IRRELEVANCE INSIDE THE GUARD: because interrupts are masked, the word read order is free — `doFixBlocks` reads high-then-low while the caret path reads low-then-high, both correct — unlike a lock-free double-read scheme that must fix an order and re-check for a mid-read carry. [channel: internal]
- SNAPSHOT-THEN-DECIDE: every consumer computes against the frozen copy and never re-reads the live volatile mid-logic, so the tick value cannot shift under a comparison or branch; the store variant likewise commits a coherent snapshot into `CaretTime` for the next idle pass. [channel: internal + side-effect (record write)]

## IMPROVEMENT
none

## EVIDENCE
`idle.aii` `DoIdleEvent` proc, source-line-verified against labels `doFixBlocks`, `doBlink`, `@CaretTimeOK`, `mustBlink`, `@setIt`, `done`:
- `doFixBlocks`: `php` / `sei` (comment "disable interrupts for this") / `lda >TickCnt+2` / `tax` / `lda >TickCnt` / `plp` (comment "restore interrupt status"), then a 32-bit compare `cmpl BlockListTickCount` on the A:X snapshot.
- caret next-flip compare (`@CaretTimeOK`): after computing the deadline into `TempLong`, `php` / `sei` / `lda >TickCnt` → `sta TempPtr` / `lda >TickCnt+2` → `sta TempPtr+2` / `plp`; the `TempPtr+2` vs `TempLong+2` and `TempPtr` vs `TempLong` compares (`blt done` / `bne mustBlink`) execute AFTER the bracket.
- blink time-stamp store (`mustBlink` → `@setIt`): `php` (comment "save the interrupt state") / `sei` / `lda >TickCnt` → `sta [RecordPtr],y` (`y = TERecord.CaretTime`) / `iny` / `iny` / `lda >TickCnt+2` → `sta [RecordPtr],y` / `plp` — one guard spanning both the read of `TickCnt` and the two-word write into the record.
Cited as evidence only (label + mnemonic fragments); no routine copied. (Recovered by the PASS-2 Toolbox DEPTH re-walk; the sparse first pass over TextEdit missed this idle-loop concurrency idiom.)

## PROVENANCE
GS/OS 6.0.1 GSTextEdit (idle.aii, `DoIdleEvent`). Apple 1988-92 (file header "Copyright Apple Computer, Inc. 1988-89"; change history through 9-Feb-92 Dave Lyons / Dave Good). occ. 1 (NEW; the interrupt-atomic torn-read guard around the VBL-updated `TickCnt`, recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07). The same idiom is the general critical-section primitive any GS/OS code uses to read a hardware-maintained multi-word global coherently.
