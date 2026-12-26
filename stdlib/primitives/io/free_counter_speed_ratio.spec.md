# prim.io.free_counter_speed_ratio — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.free_counter_speed_ratio`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Measure CPU clock speed relative to an independent hardware timebase, with no real-time clock needed. (1) Read the free-running vertical video counter VERTCNT (which advances at a constant video rate regardless of the FPI fast/slow setting). (2) Spin reading VERTCNT until it CHANGES — this aligns the measurement to a counter-tick boundary. (3) Snapshot the new value, then run a tight INX loop comparing VERTCNT to the snapshot, counting iterations (X) until VERTCNT changes again. X is now proportional to (CPU speed / video-counter rate): more CPU iterations per video tick == faster CPU. (4) The caller brackets a known mode: set CYAREG bit7 (FPI FAST) -> FIND_SPEED -> assert X within FAST_LIM (a low/high pair); then clear CYAREG (SLOW) -> FIND_SPEED -> assert X within SLOW_LIM. Out of the fast window with bit7 set == 'stuck slow'; out of the slow window with bit7 clear == 'stuck fast'. The measurement deliberately ALSO captures the FPI's mandatory slow-down when accessing the Mega-II video counters, so the limits are calibrated to the real (not nominal) speed. Fail records which section (1=fast,2=slow) in TST_STATUS+1 and the bad measured value in TST_STATUS+2.

## DATA MODEL
VERTCNT = the vertical video line counter (a free-running, CPU-speed-independent timebase); X = the iteration count per tick (the speed proxy); CYAREG bit7 = the FPI fast/slow control; FAST_LIM/SLOW_LIM = (low,high) acceptance windows (compile-time, board-calibrated). Output: X (speed), or TST_STATUS+1=section / +2=bad value on fail.

## INVARIANTS
- the reference MUST be a free-running counter that is INDEPENDENT of CPU speed (the video counter runs off the video clock) — measuring CPU speed against a CPU-derived timebase would be circular and read constant
- the measurement aligns to a tick edge FIRST (spin until the counter changes) before counting, so the count window is a whole tick, not a partial one — otherwise the first measurement is short by a random fraction
- the acceptance is a WINDOW (low,high), not an exact value — clock tolerance + the FPI's video-access slow-down make an exact count impossible; the test must allow a calibrated band
- the same measurement intentionally includes the FPI's slowdown-on-video-counter-access, so the limits are tuned to observed behavior — a 'speed test' that bypassed that quirk would mis-calibrate
- fast vs slow is verified as TWO separate measurements with TWO windows — a single measurement could not distinguish 'stuck fast' from 'stuck slow'

## EVIDENCE
FIND_SPEED + FPI_SPEED (LBL00/NOW_SLOW/BAD_SPEED) read in full in DIAG.TESTS.aii; the read-VERTCNT / spin-until-change / INX-while-equal / return-X loop, the CYAREG bit7 fast-set + STZ slow, and the FAST_LIM/SLOW_LIM dual-window acceptance with the section/value fail report are explicit. FAST_LIM=$191A / SLOW_LIM=$0C0D equates are in DIAG.MACROS.aii.

## PROVENANCE
Karl Grabe (KG), J.R. (JR), R.Carr, Ray Montagne (RBM), Gus Andrade (GA), Fern Bachman (FAB), BS Soh, M.S. Askins (MSA); (C) Apple 1985-1989. MODE-S owned-redrawn. occ. 1.
