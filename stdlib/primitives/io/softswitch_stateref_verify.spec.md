# prim.io.softswitch_stateref_verify — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.softswitch_stateref_verify`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
A table-driven verifier of the //e/Mega-II softswitch bank AND its STATEREG ($C068) mirror. The table SOFT_TAB holds, per softswitch, a {CLEAR address, SET address, READ address} triple (all $C0xx low bytes indexed off IOADR). For each entry: (1) write the SET address to assert the switch; read the READ address and ASL it so the soft-switch's bit-7 status drops into carry — BCC means the switch did NOT set (fail). (2) For the lower-numbered switches that have NO STATEREG bit, just write the CLEAR address and re-ASL the read (BCS == failed to clear), then advance. (3) For the 8 high switches that DO mirror into STATEREG: walk a single mask bit (ASL A each iteration aligns the mask to the next STATEREG bit); TRB the mask against STATEREG (test-and-reset) and confirm it WAS set, ASL the read softswitch to confirm STATEREG cleared the switch, TSB it back (test-and-set) and confirm the switch re-set — i.e. prove the STATEREG bit and the softswitch are the SAME hardware bit, bidirectionally. One bit (the language-card/page-2 group, mask %00001100) is tested INVERTED because its STATEREG sense is opposite. A NOT_SW ($FF) marker in a table slot means 'no softswitch here, skip'. On any mismatch, record the in-error STATEREG mask in A -> TST_STATUS+1 and the failing read-softswitch address low byte in X -> TST_STATUS+2, restore STATEREG to a normal value, set carry. On full pass, restore STATEREG to $0C and return carry-clear.

## DATA MODEL
SOFT_TAB = N x DC.B {clr, set, read} (the $C0xx low bytes), the last 8 entries tagged with their STATEREG bit (STATE_7..STATE_0); IOADR = the $C000 page base for indexed access; the walking STATEREG mask in A (ASL'd one bit per entry); STATEREG = $C068 (the Mega-II combined state register). Output: TST_STATUS+1 = STATEREG bit at fault, TST_STATUS+2 = failing read-softswitch low byte.

## INVARIANTS
- a softswitch is proven by SET-then-read-asserts-set AND CLEAR-then-read-asserts-clear — testing only one direction would miss a stuck switch
- the 8 STATEREG-mirrored switches are cross-checked BIDIRECTIONALLY: changing STATEREG must change the softswitch read AND changing the softswitch must change STATEREG — proving they are one hardware bit, not two that merely happen to agree at reset
- the page-2 / language-card group (mask %00001100) is tested with INVERTED sense because its STATEREG bit polarity is opposite the softswitch — a verifier that assumed uniform polarity would false-fail it
- a NOT_SW ($FF) marker in a table slot is skipped (some table positions hold a STATEREG-only bit like ROMBANK with no readable softswitch) — the verifier must not probe a non-existent switch address
- the read uses ASL on the softswitch's read-status address to move bit-7 (the live state) into carry — the //e/IIgs convention that a read softswitch returns its state in bit 7
- STATEREG is restored to a sane value ($0C / 'normal') on BOTH the pass and fail paths — the verifier must not leave the machine in a weird softswitch state

## EVIDENCE
SOFT_SW / NEXT_SW / CLR_SW / STATE_INV / MEGA_SOFT_ER + the SOFT_TAB triples (SETINTC3ROM/SETSLOTC3ROM/RDC3ROM ... SETSLOTCXROM/SETINTCXROM/RDCXROM) read in full in DIAG.TESTS.aii; the set/ASL-read/clear/ASL-read verify, the TRB/TSB STATEREG bidirectional cross-check, the %00001100 inverted-bit exception, the NOT_SW skip, and the TST_STATUS fail-report are explicit.

## PROVENANCE
Karl Grabe (KG), J.R. (JR), R.Carr, Ray Montagne (RBM), Gus Andrade (GA), Fern Bachman (FAB), BS Soh, M.S. Askins (MSA); (C) Apple 1985-1989. MODE-S owned-redrawn. occ. 1.
