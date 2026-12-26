# prim.io.mfm_timing_param_load -- CANONICAL SPEC (kernel / spec-only)

TAGS: {level: kernel, form: spec-only}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

DOMAIN: io/
**ALGORITHM.** Load the ISM's 16 internal MFM **timing parameters** (the window/threshold values for the
15.6672 MHz FCLK pulse-decoder) selected by the head's RADIUS ZONE, with a write-then-readback-verify-in-
sequence protocol. (1) **zone select:** map the cylinder (0..79) through `mfmCylZones` (a {boundary, group-
offset} table: cyl<40 -> group0, cyl<80 -> group1) to a 16-byte parameter group in `mfmParams`. (2) **write:**
`Mode0W := $18` resets the parameter auto-increment counter to 0, then write all 16 params to `IsmParmsW` IN
SEQUENCE (the chip auto-increments the internal address each write); a 0 param terminates. (3) **verify:**
reset the counter again, READ all 16 back from `IsmParmsR` and compare in sequence; mismatch -> rewrite, retry
up to 5x; persistent mismatch -> carry-set error. The parameters are time values pre-scaled `(t-2)*2+halfbit`
(e.g. Time1=31.5, Time0=15.5, Early/Norm=$57, Late/Norm=$97, the LLS/LLL/LSS/... cell-window thresholds).
**DATA MODEL.** mfmCylZones[{40,17},{80,34},...], mfmParams[16+16] (two radius groups), retry=5, the
`(n-2)*2+bit` encoding. **INVARIANTS.** - parameters MUST be written AND read in strict sequence (the chip
has one auto-incrementing internal address pointer, reset by `$18`->Mode0W); - the readback-verify retry is
mandatory (a partial write = wrong decode window = unreadable track); - the zone selection is by cylinder
RADIUS (the CLV-recording timing changes with radius even on MFM). **EVIDENCE.** SetMFMParms + mfmCylZones +
mfmParams (subroutines.aii). This is a *distinct* idiom from `glu_register_port` (which has the dummy-first-
read pipeline) -- here the verify is a full 16-element sequence compare with a write-retry ladder, and the
selection is radius-zoned. **RELEVANCE.** the parameter set defines the exact MFM cell timing any decoder
must assume when reading a 1440K stream. occ.1.

## PROVENANCE
AppleDisk 3.5 (AD3.5) ROM driver -- Mike Askins (Unidisk-3.5 base), G.A. (unified Sony/Phoenix 3.5 1985-87), John Arkley (JOA, Rev-3.0 Rev-D IIgs FDHD/SuperDrive + ISM/SWIM MFM 1440K 1988); Apple 1985-91. Owned-redrawn; no byte-copy. (occ. 1)
