# prim.io.nvr_result_journal — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.nvr_result_journal`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Persist board-test results across power cycles in battery-backed NVR, as a contract between three actors: a PRE-burn-in fixture (writes the validation signature + the test mask + cycle count into NVR), the diagnostic (reads + validates the mask, runs, writes back results), and a POST-burn-in fixture (reads which test failed, its error code, and on which cycle). FLOW: (1) on burn-in entry, copy the NVR image to bank-0 RAM (a 65816 MVN block move from the $E1 NVR buffer, itself filled by the DS-clock extended-RAM read path = hw_register_handshake); (2) gate on the 3-byte VALID_CHK signature ('KRG') — a mismatch means NVR was never set up or is bad, which is a HARD FAIL (the diag refuses to run an unvalidated mask); (3) load the alternate test mask + CYCLES_MAX from the validated record; (4) per cycle, accumulate results: OR each failed-test's bit into BI_FAILMASK, set BI_FIRSTF to the cycle number on the FIRST fail only, set BI_LASTF on EVERY fail, increment BI_COUNTER (cumulative) and BI_PASSES (clean cycles); (5) at the end of the required cycles, write the whole record back to NVR (MVN to the $E1 buffer, then the DS-clock extended-RAM WRITE) — UNLESS running self-diagnostics-in-burn-in (SELF/SW0), in which case NVR is NEVER written (a user self-test must not consume the board's burn-in journal). A single-byte tests may also save/restore their NVR slice around a destructive NVR test (BAT_RAM saves BRAM to a temp, tests, restores).

## DATA MODEL
the NVR record (NVR_BEG..NVR_END): BI_STATUS(4)=last test# + errcodes, BI_FAILMASK(2)=OR of all failed-test bits, BI_COUNTER(2)=cumulative cycle count, BI_PASSES(2)=clean cycles, BI_FIRSTF(2)/BI_LASTF(2)=cycle numbers of first/last fail, CYCLES_MAX(2)=programmed cycles, VALID_CHK(3)=the 'KRG' signature, BI_ALT_MASK(2)=the programmable test mask. NVR is physically reached through the DS-clock chip's extended-RAM command (the $E1 BRAMBUFFER staged by TOREADBR/TOWRITEBR / XTNDBRAM).

## INVARIANTS
- the test mask + counters are TRUSTED only if VALID_CHK matches the signature ('KRG') — an unvalidated NVR is a hard fail, never silently run with a default; the signature is the contract handshake between the pre-BI fixture and the diag
- BI_FIRSTF is written ONCE (only when it is still zero) so it captures the FIRST fail cycle; BI_LASTF is written on EVERY fail so it captures the LAST — the two together bound the failure window across a long burn-in
- a fail OR's its bit into BI_FAILMASK (accumulate, never overwrite) so the record names EVERY test that failed across all cycles, not just the most recent
- NVR is NEVER written when running self-diagnostics (SELF/SW0 active) — a user self-test must not corrupt the board's burn-in journal; the write is gated on the burn-in-not-self condition
- the journal is staged through a bank-$E1 buffer and moved with a 65816 MVN, because the physical NVR is only reachable byte-at-a-time through the DS-clock extended-RAM handshake (it is not directly addressable) — the record contract sits ON TOP of hw_register_handshake
- a destructive NVR self-test (BAT_RAM) must SAVE the live NVR contents to a temp buffer, run, and RESTORE — the result journal's own storage must survive a test of that storage

## EVIDENCE
the NVR record layout (BI_STATUS..BI_ALT_MASK + VALID_CHK + NVR_BEG/NVR_END) in DIAG.MACROS.aii; RD_BI_NVR_88_66 / WR_BI_NVR_66_88 (the MVN to/from BRAMBUFFER + TOREADBR/TOWRITEBR, the self-test no-write gate), the VALID_MASK 'KRG' signature gate (BAD_NVR), the BI_FIRSTF-once / BI_LASTF-every-fail / BI_FAILMASK-OR accumulation, and the BAT_RAM save/restore (READ_NVR/WRITE_NVR around the destructive test) all read in full in DIAG.ROM.SEQ.aii + DIAG.TESTS.aii.

## PROVENANCE
Karl Grabe (KG), J.R. (JR), R.Carr, Ray Montagne (RBM), Gus Andrade (GA), Fern Bachman (FAB), BS Soh, M.S. Askins (MSA); (C) Apple 1985-1989. MODE-S owned-redrawn. occ. 1.
