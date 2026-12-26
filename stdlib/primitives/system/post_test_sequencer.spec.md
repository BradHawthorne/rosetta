# prim.system.post_test_sequencer — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.post_test_sequencer`
**TAGS:** `{level: structural, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A ROM power-on self-test (POST) sequencer that runs a table of independent hardware tests under a per-test enable mask and a uniform pass/fail return contract. SETUP: clear E0/E1 work RAM, install a death-vector fail-trap (death_trap_intercept), assume-fail (turn the FAIL annunciator on so an early hang reads as fail), and decide BURN-IN vs SELF-TEST from a hardware mode input (DIAGTYPE softswitch $C046, active-low; or SW0/SW1 buttons). In burn-in, restore the test mask + cycle count from NVR (nvr_result_journal) after validating its signature; in self-test use a fixed compile-time SELF_MASK. DISPATCH LOOP (per test): reset the stack; load the next (routine) pointer from the length-prefixed TST_TAB; compute the 1-based test number (= NO_TESTS - TST_COUNT + 1) into TST_STATUS[0]; ROR the mask one bit into carry — BCC => this test is DISABLED, skip it (carry CLEAR on the skip path means the sequencer treats a skipped test as PASSED); else advance the border color, print 'test running' (so a crashing test leaves its number on screen), set FPI fast, and JMP (TST_PTR) into the test in native-16. The test returns by RTL with carry = its verdict and TST_STATUS+1..+3 = its fail code. PASS: re-enable shadowing, show progress, decrement the counter, loop. FAIL: set the FAIL annunciator, rotate a 1 into BI_FAILMASK at the failed test's bit position, print the staggered status; in BURN-IN continue to the next test + record (test#, errcodes, first-fail-cycle, last-fail-cycle) to NVR; in SELF-TEST print 'System Bad: AABBCCDD', emit a 6KHz fail tone, send the code to serial Port-1, and HANG (STP) with the message on screen. COMPLETION: in self-test a pass -> 'System Good' + a 1KHz tone + wait for Open-Apple to re-run; in burn-in, after CYCLES_MAX cycles, write status to NVR and either loop continuously (SW0 low) or STP to await power-down via the power-off annunciator. An EXT_SEQ entry just past the table lets external disk software supply its own mask in C and enter the same loop.

## DATA MODEL
TST_TAB = DC.B (count*2) then N x DC.W (routine in bank $FF, RTL-returning) + one trailing DC.W EXT_SEQ; TST_MASK (16-bit, bit i enables test i, LSB first); TST_COUNT/NO_TESTS (decrementing counter / total); TST_STATUS[0..3] = {test#, errcode1, errcode2, errcode3}; BI_FAILMASK (OR of all failed-test bits); CYCLE_COUNT/CYCLES_MAX, BI_COUNTER/BI_PASSES/BI_FIRSTF/BI_LASTF (burn-in journal counters). The carry flag is the per-test verdict channel; the border color (CLOCKCTL) is a per-test visual progress channel.

## INVARIANTS
- EVERY test obeys the contract: return via RTL, carry CLEAR = pass, carry SET = fail, with the fail detail in TST_STATUS+1..+3 — the sequencer is blind to a test's internals and reads ONLY the carry + status bytes
- a DISABLED test (its mask bit 0) is treated as PASSED (the skip path leaves carry clear) — masking off a test must never look like a failure
- the pointer table is a length-prefixed DC.W of RTL-returning routines so it is CROSS-BANK callable — disk diagnostic software can look up TST_TAB and JSL any single test from any bank (the RTL contract is what makes per-test reuse possible)
- the FAIL annunciator is turned on at the START (assume-bad) and only cleared on a clean pass — a hang/crash mid-test therefore reads as a FAIL to the outside world, never a false pass
- the test number is written to TST_STATUS[0] and printed BEFORE the test runs, so a test that crashes (never returns) still leaves its identifying number on screen
- a death-vector fail-trap (SYSDMGRV) is installed so a SysDeath inside any test is converted into a clean test-fail (errcode 01) rather than the ROM death screen — the sequencer owns the failure path even when a test faults
- in burn-in the test mask comes from NVR and is gated by a 3-byte validation signature ('KRG'); a bad/missing signature is itself a hard fail (BAD_NVR) — the sequencer will not run an unvalidated mask

## EVIDENCE
ST_SEQ_B / NXT_TST / DO_TEST / TST_FAIL / TEST_PASS / END_TST_SEQ / EXT_SEQ read in full in DIAG.ROM.SEQ.aii; the ROR TST_MASK -> BCC-skip (carry-clear=passed-skip), the JMP (TST_PTR) native-16 entry + RTL+carry return contract, the TST_STATUS[0]=test# before-run write, the BI_FAILMASK rotate-1-into-bit, the burn-in vs self-test split on DIAGTYPE, and the EXT_SEQ external-mask entry are all explicit. The TST_TAB length-prefixed DC.W table is in DIAG.aii.

## PROVENANCE
Karl Grabe (KG), J.R. (JR), R.Carr, Ray Montagne (RBM), Gus Andrade (GA), Fern Bachman (FAB), BS Soh, M.S. Askins (MSA); (C) Apple 1985-1989. MODE-S owned-redrawn. occ. 1.
