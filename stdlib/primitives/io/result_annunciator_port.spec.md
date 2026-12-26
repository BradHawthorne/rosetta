# prim.io.result_annunciator_port — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.result_annunciator_port`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Report board-test status to an external burn-in / final-system-test fixture over out-of-band hardware lines (no display required). Two logical signals, each a 2-state line toggled by a paired set/clear softswitch, and each duplicated on a disk-port phase line so a fixture can wire to either the game-I/O connector or the disk port: PASS/FAIL.LED = annunciator AN0 (SETAN0 to assert pass, CLRAN0 to assert fail) + disk-phase-1 ($C0E3 hi / $C0E2 lo); POWER.ON/OFF (a.k.a. test-in-progress / ready-to-power-down) = annunciator AN1 (CLRAN1 = power-on/in-progress, SETAN1 = power-off/ready) + disk-phase-2 ($C0E4 / $C0E5). A write (STZ or a store) to the chosen softswitch address flips the line. The protocol: at test START drive FAIL + IN-PROGRESS (assume-bad) so any hang/crash leaves the fixture reading 'failed, still running'; on a clean test pass drive PASS; at the end of a burn-in cycle set the {AN0=verdict, AN1=ready-to-power-down} pair so the controller knows it may cut power without trashing NVR. The 2x2 truth table {pass/fail} x {continue/ready} encodes four fixture-observable states from two lines.

## DATA MODEL
PASS_LED=SETAN0 / FAIL_LED=CLRAN0 (+ $C0E2/$C0E3 disk-phase-1); POWER_ON=CLRAN1 / POWER_OFF=SETAN1 (+ $C0E4/$C0E5 disk-phase-2). Each is a $C0xx address; a store toggles it. No readback — these are output-only status lines.

## INVARIANTS
- the FAIL line is driven TRUE at the start (assume-bad) and only flipped to PASS on a verified clean pass — so a crash/hang reads as a fail to the fixture, never a false pass (the same assume-bad invariant the sequencer relies on)
- each logical signal is MIRRORED on both an annunciator and a disk-port phase line so a fixture can connect to either harness (Singapore used AN0/AN1, Cork used disk phases) — both must be driven identically
- the two lines encode FOUR states via a truth table (pass/fail x continue/ready-to-power-down) — the second line's meaning (ready-to-power-down) gates whether the fixture may cut power, so it must not be asserted until NVR is safely written
- these are WRITE-ONLY softswitch lines (a store toggles the latch) — there is no readback; the host cannot confirm the line state, so the protocol is fire-and-forget and the assume-bad default is the safety net
- the power-off/ready signal must be asserted ONLY after the NVR result journal is written, or the fixture could power down mid-write and corrupt NVR

## EVIDENCE
PASS_LED/FAIL_LED/POWER_ON/POWER_OFF + the *_D disk-port duplicates ($C0E2..$C0E5) equated in DIAG.MACROS.aii (with the AN0/AN1 truth table in the header comment); the assume-bad start (STZ FAIL_LED before the loop), the STZ PASS_LED on clean pass, and the STZ POWER_OFF only after WR_BI_NVR are explicit in DIAG.ROM.SEQ.aii.

## PROVENANCE
Karl Grabe (KG), J.R. (JR), R.Carr, Ray Montagne (RBM), Gus Andrade (GA), Fern Bachman (FAB), BS Soh, M.S. Askins (MSA); (C) Apple 1985-1989. MODE-S owned-redrawn. occ. 1.
