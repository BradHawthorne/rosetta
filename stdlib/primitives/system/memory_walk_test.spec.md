# prim.system.memory_walk_test — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.memory_walk_test`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Four destructive memory-hardware integrity walks, each proving a different fault class, all cross-bank via 24-bit indirect-long [loc],y where loc+2 = the bank under test. (1) MOVING-INVERSIONS (DoMoviTest): for a pattern that cycles through bit values, fill the [begin,end) range with P; then walk addresses upward read-verifying P and overwriting with ~P on a sub-stride (mod~ alternation); then walk upward again read-verifying ~P; advancing the pattern (EOR #$FF / ASL) each outer pass. The directional read-old / write-new / read-new sequence catches address-decode faults and adjacent-cell coupling that a static fill-and-check misses. (2) DATA-LINE (RAM_DATA in DOC, ZPInd bit-walk in zero-page): hold one address fixed and walk a single set bit through all 8 (or 16) positions, writing and reading each — a stuck or shorted DATA line shows as a position that won't hold its bit. (3) ADDRESS-LINE (DOC_RAM): clear all RAM, write a unique marker ($A5) at the test address 2^k, then scan and assert the marker is found at EXACTLY 2^k and nowhere else (with an auto-increment-offset adjustment) — a short or open between two address lines makes the marker alias to a wrong cell; repeat for every power-of-two address (ASL the test address). (4) The (bank,address) FAIL REPORT: on the first miscompare, EOR the read value with the expected to isolate the failing bits, store the bank in ErrCode1 and the failing address/pattern in ErrCode2, set carry, return — so the sequencer's status bytes name exactly which bank and which line failed.

## DATA MODEL
loc (3-byte indirect-long base: loc+2 = bank), RamBegAddr/RamEndAddr (range), thedata/flip (pattern + its inverse), mod~ (the moving-inversion alternation stride), a bank table (BANKtbl = $00,$01,$E0,$E1 + expansion banks $02..$0F keyed on key-micro version >= 6). DOC variant uses the Sound-GLU window (sgaddrl/sgcontrol/sgdata) instead of [loc],y. Output: ErrCode1=bank, ErrCode2=failing address-or-bit.

## INVARIANTS
- moving-inversions reads the OLD value and writes the NEW value in the SAME directional pass (read-P-then-write-~P ascending, then read-~P ascending) — the read-before-write coupling is the whole point; a fill-then-verify loses the address-decode coverage
- the address-line test must clear ALL of RAM first, then place ONE marker, then prove the marker appears at EXACTLY the test address (no aliasing) — finding the marker at the right place is necessary but NOT sufficient; it must be ABSENT everywhere else
- every cross-bank access uses 24-bit indirect-long [loc],y with the bank in loc+2 — a test that used a 16-bit address would silently test the current bank repeatedly instead of the intended bank
- the test is DESTRUCTIVE — it overwrites the bank under test; the sequencer runs it only on work RAM (and zero-page tests save+restore the byte under test: PHA the original, walk, PLA-restore)
- the fail report isolates the failing BITS by EOR(read, expected) so a single stuck data line is named, not just 'a mismatch'
- I/O shadowing must be turned OFF (or the softswitch bank accessed correctly) before walking banks $E0/$E1 so the test hits RAM and not shadowed I/O — RAM_ADDR explicitly saves SHADOW, sets it to %01111111, walks, then restores
- expansion banks ($02..) are tested only when the key-micro version reports a machine that has them (>= 6 = Gyro/1M); on a base IIgs the walk stops at the onboard banks

## EVIDENCE
DoMoviTest / MoviRamTest / DoZpageInd in DIAG.TESTS.aii (the read-old/write-new/read-new moving-inversion, the mod~ alternation, the [loc],y cross-bank); RAM_DATA / DOC_RAM (the data-line walking bit and the address-line marker-alias test) in DOC.TESTS.aii; RAM_ADDR (the SHADOW save/clear/restore + the writeit/cmpit per-bank fill-and-verify across BANKtbl) in DIAG.TESTS.aii; the ErrCode1=bank/ErrCode2=addr fail shape (Error8/Error16/CmpError) is explicit.

## PROVENANCE
Karl Grabe (KG), J.R. (JR), R.Carr, Ray Montagne (RBM), Gus Andrade (GA), Fern Bachman (FAB), BS Soh, M.S. Askins (MSA); (C) Apple 1985-1989. MODE-S owned-redrawn. occ. 1.
