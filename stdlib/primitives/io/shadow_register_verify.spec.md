# prim.io.shadow_register_verify — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.shadow_register_verify`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Prove the IIgs SHADOW register ($C035) hardware actually controls the fast-RAM->slow-RAM auto-shadow of the display pages. (1) Enable shadowing of the target text page (clear the SHADOW inhibit bit for that page: text page 1 = bit pattern $09, page 2 = $28). (2) Write pattern #1 directly to the page address in fast banks $00 and $01 (the [ShdStrt],Y 24-bit store). (3) INHIBIT shadowing (set the page's SHADOW bit), then write pattern #2 to the same fast-bank addresses. (4) VERIFY: with shadowing having been on for pattern #1, the value should have been mirrored into the slow Mega-II banks $E0/$E1; check that the slow banks hold pattern #1 (the shadow happened) while the fast banks hold pattern #2 (the later un-shadowed write stayed local) — i.e. confirm the shadow copied when enabled and did NOT copy when inhibited, across all four banks $00/$01/$E0/$E1. A mismatch means the shadow register bit does not actually gate the hardware copy. (5) Restore SHADOW. The test also exercises the CYAREG power-on-clear (POC, bit 6) bit: read-clear-confirm-cleared, read-set-confirm-set, restore — proving that control bit is R/W. Per-page error codes (page1=1, page2=2, CYAREG-POC=4, FDB-call=3).

## DATA MODEL
SHADOW ($C035, the per-region shadow-inhibit register; bit per display region); ShdStrt (the 24-bit page base, +2 = bank), ShdData (the expected pattern), ShdBit (the page's SHADOW mask: $09 page1 / $28 page2); ShadPatt1/ShadPatt2 ($5A5A/$A5A5); the four banks $00/$01/$E0/$E1; CYAREG bit6 = the POC control. Output: per-region error code in TST_STATUS+1.

## INVARIANTS
- the test proves shadowing in BOTH senses: a value written with shadowing ENABLED must APPEAR in the slow Mega-II banks ($E0/$E1), and a value written with shadowing INHIBITED must NOT — testing only one direction would miss a stuck shadow bit
- the writes use 24-bit indirect-long [ShdStrt],Y so the SAME pattern is placed in the fast banks ($00/$01) and the slow banks are checked separately — the shadow is a bank-to-bank hardware copy, so the test must address both sides explicitly
- text page 2 shadowing is only tested on machines that have it (key-micro version >= 6 = Gyro); a base IIgs skips the page-2 leg — the test gates on the detected hardware
- the SHADOW register is restored (STZ SHADOW = shadow-all) on exit so the test does not leave display shadowing disabled (which would break the screen)
- the CYAREG POC bit is proven R/W by the clear-confirm-cleared / set-confirm-set / restore sequence — a control bit that read-only-returns-its-reset-value would false-pass a naive single read
- the test terminates with RTL and a carry verdict (the 1989 MSA fix) so it integrates with the sequencer's pass/fail contract — an earlier RTS/stack-bug version did not

## EVIDENCE
SHADOW_TST / ShdText / ShdWrite / ShdVerfy + the CYAREG POC sub-test read in full in DIAG.TESTS.aii; the SHADOW-clear-enable / write-patt1 / SHADOW-set-inhibit / write-patt2 / verify-across-$00/$01/$E0/$E1, the [ShdStrt],Y 24-bit access, the version-gated page-2 leg, the CYAREG bit6 clear/set/restore, and the RTL+carry contract (MSA 6-Feb-89) are explicit. SHADPATT1/2 + SHDxxx equates in DIAG.MACROS.aii.

## PROVENANCE
Karl Grabe (KG), J.R. (JR), R.Carr, Ray Montagne (RBM), Gus Andrade (GA), Fern Bachman (FAB), BS Soh, M.S. Askins (MSA); (C) Apple 1985-1989. MODE-S owned-redrawn. occ. 1.
