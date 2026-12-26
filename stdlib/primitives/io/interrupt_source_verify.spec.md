# prim.io.interrupt_source_verify — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.interrupt_source_verify`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Verify that a hardware interrupt SOURCE fires, sets the right status flag, and (where timed) fires at the right rate — one source at a time. (1) SEI; save the current interrupt-manager vector (INTMGRV+1..+3) and install a LOCAL ISR (patch_vector_intercept) that does the minimum: latch the interrupt-status register into a RAM var, increment an arrival counter (CusIRQCnt), clear/ack the source, RTI. (2) Enable exactly ONE source: for the Mega-II, write the INTEN enable bit (VBL = %00001000, 1/4-sec = %00010000) after clearing its latch (STZ CLRVBLINT); for the VGC, write the VGCINT bit (1-sec = %00000100, scan-line = %00000010 after setting the per-line IRQ-enable bit in the $9D00 scan-line table); for the SCC zero-count, program the baud generator + WR15 int-on-zero-count. (3) CLI and spin a BOUNDED timeout (a nested DEC CNT1/CNT2[/CNT3] loop) waiting for CusIRQCnt to reach the expected arrival number — a source that never fires times out to a per-source error code rather than hanging. (4) On arrival, assert the LATCHED status register has the expected source bit set (CusIRQsts AND mask == mask) — proving the right source fired, not a spurious one; the scan-line variant also walks every scan line and confirms each line's IRQ fires in order. (5) For the timed baud source, capture the free-running counter value at the 1st and 2nd IRQ and assert the DELTA falls within +/- LIMIT of the expected period (the crystal/timebase is correct). (6) SEI; restore INTMGRV; carry = verdict. Each source carries its own error code so the fail names which interrupt failed and whether it was a timeout or a wrong-flag.

## DATA MODEL
INTMGRV (the saved/restored interrupt-manager vector, +1..+3 = addr/bank); the local ISR latch CusIRQsts (the captured INTFLAG/VGCINT/SCC-status), CusIRQCnt (arrival count), CusLineNo (scan-line cursor); the enable registers INTEN (Mega-II VBL/qtr), VGCINT/SCANINT (VGC 1-sec/scan), the $019D00 per-scan-line IRQ-enable table; bounded counters CNT1..CNT3; for the baud test STCNT1..4 = the inter-IRQ counter snapshots + Zer1/Zer2 +/- LIMIT tolerance windows. Per-source error codes in ErrCode1.

## INVARIANTS
- exactly ONE interrupt source is enabled per measurement — enabling several at once would make the arrival-counter ambiguous about which source fired
- the wait is ALWAYS bounded (a nested DEC-counter timeout) so a dead source yields a clean per-source error code, NEVER a hang — the same bounded-spin discipline as hw_register_handshake
- arrival is necessary but NOT sufficient: after the count is reached, the LATCHED status register must be re-checked for the EXPECTED source bit (CusIRQsts AND mask == mask) to prove the RIGHT source fired and not a spurious/aliased one
- the local ISR must ACK/clear its source (STZ INTEN / clear the scan-line IRQ bit / reset ext-status) before RTI so the same interrupt does not re-fire immediately and inflate the count
- INTMGRV is saved before and restored after on BOTH the pass and the fail path (even an error path JSRs the restore) — leaving a diagnostic ISR installed would corrupt the live system
- for a TIMED source (baud/zero-count) the verdict needs not just arrival but a DELTA-in-tolerance check between consecutive IRQs — proving the timebase RATE, not merely that it fires
- the scan-line variant sets the per-line IRQ bit in the $9D00 table, fires, confirms, clears that bit, advances to the next line — each line is proven independently and the table bit is restored

## EVIDENCE
MEGATstIRQ / VGCTstIRQ / SCANTST + the MEGAIntHnd / VGCIntHnd local handlers in DIAG.TESTS.aii (the INTMGRV save/install/restore, the INTEN/VGCINT/SCANINT one-source enable, the bounded CNT1/CNT2/CNT3 timeout, the CusIRQsts AND-mask flag check, the per-scan-line $019D00 table walk); BaudIRQ + ZerIRQHnd (the inter-IRQ delta-in-LIMIT tolerance window) in the BAUD_SWITCH section. The per-source error codes (1..8) are explicit.

## PROVENANCE
Karl Grabe (KG), J.R. (JR), R.Carr, Ray Montagne (RBM), Gus Andrade (GA), Fern Bachman (FAB), BS Soh, M.S. Askins (MSA); (C) Apple 1985-1989. MODE-S owned-redrawn. occ. 1.
