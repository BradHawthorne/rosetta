# prim.io.clock_register_bitwalk — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.clock_register_bitwalk`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Verify every bit of a multi-byte value-holding hardware register (the real-time clock) is independently writable + readable, WITHOUT permanently disturbing it. (1) SAVE the live value (read the clock via the TOREADTIME toolbox call, stash the 32-bit time). (2) Set a write image to %...0001 (LSB), then for each of 32 bits: write the image (TOWRITETIME), read it back (TOREADTIME), compare — on a mismatch, RE-WRITE-AND-RE-READ ONCE (a real second may have incremented the clock between write and read, a false miss) and only then declare an error if it still differs; shift the 1-bit up (ROL through both 16-bit words) and repeat until the bit walks out of the 32-bit field. (3) RESTORE the saved value (TOWRITETIME the original time). The single-bit walk proves each clock data line independently; the re-read retry distinguishes a real fault from a benign clock-tick race.

## DATA MODEL
CLKWDATA (the 32-bit write image, a single walking 1-bit), CLKRDATA (the read-back), the saved original (BRAM_WORK); the access is via the toolbox TOREADTIME/TOWRITETIME (the clock is reached through the DS-clock handshake = hw_register_handshake, not directly). Output: carry-set on a confirmed mismatch.

## INVARIANTS
- the live clock value is SAVED before and RESTORED after — a test of the real-time clock must not leave a bogus time set
- a write/read mismatch is RETRIED once before being called a failure, because the clock may have ticked (incremented) between the write and the read — a single compare would false-fail on the natural increment
- a single 1-bit is walked through all 32 positions (ROL across the two 16-bit words) so each data line is proven INDEPENDENTLY — a multi-bit pattern could mask a shorted pair
- the register is reached through the toolbox clock calls (TOREADTIME/TOWRITETIME), i.e. on top of the DS-clock handshake — the bit-walk is a layer ABOVE hw_register_handshake, not a direct port poke
- the high word is also compared (CLK_CONT checks CLKRDATA+2 vs CLKWDATA+2) so the walk covers the full 32-bit field, not just the low word

## EVIDENCE
CLOCK + WR_RD_CMP_TIME read in full in DIAG.TESTS.aii; the TOREADTIME save, the LSB-seed + per-bit TOWRITETIME/TOREADTIME compare, the once-only re-read retry (the 'repeat as a second may have incremented' comment), the ROL CLKWDATA / ROL CLKWDATA+2 32-bit walk, and the TOWRITETIME restore are explicit.

## PROVENANCE
Karl Grabe (KG), J.R. (JR), R.Carr, Ray Montagne (RBM), Gus Andrade (GA), Fern Bachman (FAB), BS Soh, M.S. Askins (MSA); (C) Apple 1985-1989. MODE-S owned-redrawn. occ. 1.
