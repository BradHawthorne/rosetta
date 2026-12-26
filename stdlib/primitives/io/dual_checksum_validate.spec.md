# prim.io.dual_checksum_validate — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.dual_checksum_validate`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Protect a small persistent store (the 250-byte battery-RAM parameter block) with a dual checksum so a corrupt cell is DETECTED, not silently used. CALCCHKSUM: 16-bit mode; accumulator=0; for X from $FA down to 0: ROL A (rotate-left the running sum, so byte position matters — not a plain sum) then ADC the buffer byte; the final sum is the MAIN checksum (kept in X); the SECONDARY checksum = main EOR a fixed constant (CHKSMCNST). On WRITE (WRITEBR): recompute both, store them in the two checksum cells, then commit the block. On READ (READBR): copy the block in, recompute both, and COMPARE against the stored pair; any mismatch sets carry -> READBRBAD, and the caller falls back to defaults (true cold-start) rather than trusting corrupt parameters.

## DATA MODEL
BRAMBUFFER[$FB] (the parameter bytes, excluding the 2 checksum cells); BRAMCHKSUM1 (main), BRAMCHKSUM2 (secondary = main EOR CHKSMCNST); the rotate-add accumulator.

## INVARIANTS
- the sum is ROTATE-add (ROL before ADC), not a plain add — so a TRANSPOSITION of two bytes changes the checksum (a plain sum would not catch it)
- TWO independent checksums (one EOR-derived) must BOTH match — a single-checksum collision is far likelier; the pair makes an accidental pass improbable
- the checksum bytes themselves are EXCLUDED from the range ($00..$FA, the $FB..$FC cells hold the sums) — including them would make the checksum self-referential
- a mismatch is a HARD fallback to defaults (cold-start), never a 'use anyway' — corrupt NVRAM must not propagate bad speed/slot/charset settings into the running system
- write always RECOMPUTES (never trusts a stale stored checksum) so the stored pair always reflects the committed bytes

## EVIDENCE
CALCCHKSUM + WRITEBR + READBR/READBRBAD read in full in BRAM.INTR071.aii; the ROL-then-ADC accumulator, the EOR-constant secondary, the excluded checksum cells, and the carry-set-on-mismatch fallback are explicit.

## PROVENANCE
IIgs ROM battery-RAM (BRAM) parameter validate (Fern Bachman 1985-87, Joe Bo 1987-89). (C) Apple 1985-1989. (occ.1)
