# prim.system.memory_preflight_probe — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.memory_preflight_probe`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 TextEdit). No Apple code copied.
> ROLE: A prove-then-run allocation guard that makes a whole SEQUENCE of heap allocations failure-atomic without a check at every call site. Before running several small allocations that individually skip their error return, allocate ONE worst-case-sized block (here 4K) up front as a probe. If the probe succeeds, immediately free it and run the entire allocation run unchecked — the successful probe proves the heap holds at least the worst-case total, so none of the follow-on allocations can fail. If the probe fails, bail cleanly BEFORE touching any real state: record the memory error for the caller's filter proc and return a null/zero result. Here it guards TextEdit control-record initialization (`do_init`, the control defProc's initialize message).

## ALGORITHM
`do_init` is the defProc message-3 (initialize) handler. It runs in four ordered phases:

1. **Parameter gate (before any memory).** Preload the failure code (`ldx #teInvalidPCount`) and range-check the parameter count field: valid is 7..23 excluding 14 and 15 (`cmp #7 / blt errorExit`, `cmp #23+1 / bge errorExit`, `cmp #14 / beq errorExit`, `cmp #15 / beq errorExit`). An out-of-range count jumps to the SHARED `errorExit` with X still holding `teInvalidPCount`, so a bad parameter bails without ever allocating.
2. **Probe.** Load the worst-case size (`lda #4*1024`) and call `GetSmallHandle` — a thin wrapper that calls `_NewHandle` with the manager's UserID and zero attributes. On success it returns carry-clear (`bcc enoughMemory`). On failure `GetSmallHandle`'s `error` path does `tax` (moves the `_NewHandle` error code into X, OVERWRITING the preloaded `teInvalidPCount`) and returns carry-set.
3. **Fail path (`errorExit`).** Carry-set falls through to `errorExit`: `SetLastErrorCode` stores X (the memory error code, or `teInvalidPCount` from the param path) into `TERecord.LastErrorCode` so the TextEdit filter proc can see "out of memory"; then `lda #0 / tax / rts` returns the zero sentinel (A=X=0 = init-failed). No partial record state has been created.
4. **Success path (`enoughMemory`).** `KillHandle` immediately `_DisposeHandle`s the 4K probe ("kill the 4K handle to leave space") — the block is returned to the heap BEFORE the real work. The record fields are then initialized and the UNCHECKED allocation run (`allocateHandles`) executes: `GetNewSuperHandle` (LineSuper), `GetNewSuperHandle` (StyleSuper), `NewBlockList`, and `GetSmallHandle #1` (the input handle) — none of these results are checked at the call site in `do_init`, because the 4K probe already proved sufficient free memory.

## DATA MODEL
- **probe size:** a compile-time worst-case constant (`#4*1024` = 4096) chosen to bound the peak SUM of the subsequent unchecked allocations. It is a single scalar, not per-allocation accounting.
- **probe handle:** transient; it exists only across the `GetSmallHandle` → `KillHandle` window and is never stored in the record.
- **error register (X):** carries the failure code into the shared `errorExit` — `teInvalidPCount` on the param path, or the `_NewHandle` error code that `GetSmallHandle`'s `error: tax` places there on the memory path.
- **result (A/X):** the init return; 0 = failed (bad param OR out of memory), nonzero = initialized.
- **`TERecord.LastErrorCode`:** the record slot `SetLastErrorCode` writes (special-casing the out-of-memory code `$0201`) so the filter proc can read the failure reason.

## INVARIANTS
- **PROBE SIZE ≥ WORST-CASE SEQUENCE TOTAL:** the up-front block (4K) must be at least the peak memory the follow-on unchecked allocations demand; the correctness of "skip every later check" rests entirely on this one constant bounding the real total. If the sequence ever grows past the probe, the guard silently under-covers. [channel: internal]
- **PROBE FREED BEFORE THE REAL ALLOCATIONS:** on the success path `KillHandle` disposes the probe (at `enoughMemory`) BEFORE `GetNewSuperHandle` et al. run — the probe reserves space only long enough to prove it exists, then hands it back so it does not itself consume the budget it just validated. [channel: side-effect]
- **CLEAN BAIL ON PROBE FAILURE (failure-atomic):** the fail path creates NO partial record state — it only records the error (`SetLastErrorCode` into `TERecord.LastErrorCode`) and returns the zero sentinel; the `allocateHandles` run is never entered, so there are no half-built super-arrays to leak or unwind. [channel: side-effect]
- **PARAM VALIDATION PRECEDES THE PROBE:** the count-field range gate runs first and shares `errorExit`, so an invalid parameter bails without allocating anything; memory is touched only after the parameters are known valid. [channel: input -> control-flow]
- **ONE EXIT, RIGHT CODE PER CAUSE:** both bail causes converge on `errorExit` with the correct code already in X — the param path preloads `teInvalidPCount`; the memory path lets `GetSmallHandle`'s `error: tax` overwrite X with the true `_NewHandle` code — so a single exit reports the right reason for either failure. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
GSToolbox/TextEdit source, source-line-verified against the CR-terminated `.aii` labels (line numbers drift; labels are authoritative):
- `defproc.aii` — `do_init PROC` (reached via `dc.w do_init` = defProc message 3). The param gate `ldx #teInvalidPCount` + `cmp #7 / blt errorExit`, `cmp #23+1 / bge errorExit`, `cmp #14 / beq errorExit`, `cmp #15 / beq errorExit`; the probe `lda #4*1024 / jsr GetSmallHandle / bcc enoughMemory`; the fail path `errorExit jsr SetLastErrorCode / lda #0 / tax / rts`; the success path `enoughMemory jsr KillHandle` (comment "kill the 4K handle to leave space"); the unchecked `allocateHandles` run — `GetNewSuperHandle` (LineSuper), `GetNewSuperHandle` (StyleSuper), `NewBlockList`, `lda #1 / jsr GetSmallHandle` (input handle) — with no carry check at any of those call sites.
- `memory.aii` — `GetSmallHandle` (`ldx #0` → `GetLargeHandle`/`GetSpecialHandle` → `_NewHandle`; `bcs error`; `error tax / pla / pla / rts` returns carry-set with the `_NewHandle` code in X; success `PullAX / rts` carry-clear) and `KillHandle` (`PushAX / _DisposeHandle / tax / rts`; carry from `_DisposeHandle`).
- `record.aii` — `SetLastErrorCode` (`txa / beq exit2`; `sta [RecordPtr] TERecord.LastErrorCode`; `cpx #$0201` out-of-memory special-case) — stores the X error code where the filter proc reads it.
- `super.aii` — `GetNewSuperHandle` — one of the sequence allocations whose result `do_init` deliberately does NOT check at the call site (the probe stands in for those checks). (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified.)

## PROVENANCE
GS/OS 6.0.1 TextEdit (GSToolbox/TextEdit — `defproc.aii` `do_init`, the TextEdit control defProc's initialize message; helpers in `memory.aii` and `record.aii`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.system.growable_output_handle` (a re-deref-on-grow allocation idiom in the same family), `prim.system.inactive_service_mimic_error` (graceful degradation / mimic-the-dispatcher-error posture).
