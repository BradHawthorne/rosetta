# prim.io.drive_presence_toggle -- CANONICAL SPEC (kernel / spec-only)

TAGS: {level: kernel, form: spec-only}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

DOMAIN: io/
**ALGORITHM.** Detect whether a drive is physically connected on an enable line, with no dedicated "present"
sense bit, by a **direction-toggle confirm**: write DIRIN (point head in), read the direction sense -- must
read in; write DIROUT, read -- must read out; write DIRIN again, read -- must read in. Three consistent
toggles ? a real drive is responding to control writes (carry clear); any mismatch ? no drive (carry set).
**Configure** drives this across both enable lines, assigning UnitID ($40 = needs-ID) and counting
DrvToAssign, ejecting blank/dummy media, and probing the FDHD bit. **DATA MODEL.** DIRINADR/DIROUTADR sense
addresses, UnitID {$00 none, $40 needs-ID, $80+ assigned}, DrvToAssign/UnitCnt. **INVARIANTS.** - presence is
inferred from the drive ECHOING a written control state (no presence pin); - the three-way toggle defeats a
floating line reading a stable value. **EVIDENCE.** IS35drive + Configure (subroutines.aii). occ.1.

---

## PROVENANCE
AppleDisk 3.5 (AD3.5) ROM driver -- Mike Askins (Unidisk-3.5 base), G.A. (unified Sony/Phoenix 3.5 1985-87), John Arkley (JOA, Rev-3.0 Rev-D IIgs FDHD/SuperDrive + ISM/SWIM MFM 1440K 1988); Apple 1985-91. Owned-redrawn; no byte-copy. (occ. 1)
