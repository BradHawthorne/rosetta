# prim.io.format_option_registry -- CANONICAL SPEC (structural / spec-only)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

DOMAIN: io/
**ALGORITHM.** Build, and validate-against-drive-capability, the list of **format options** a drive can offer.
(a) **GetFmtOpt:** pre-fill the user buffer with zero, emit an entry-count + display-count header, then for
each supported media (FDHD ? {AD1440K1}, else {AD800K2, AD400K}) call **BldFMTentry** which writes a 16-byte
descriptor from `FmtFlags[]` (interleave n:1 in the high nibble, Kbytes size, and 3 format-class flag bits
Univ/Appl/NonAppl) + `VolSizeTbl[]` (block count + Kbyte size) and CHAINS related entries (the FmtFlags hi
byte points to an alternate-interleave refnum -> recurse, bumping the displayed/total counts). (b) **SetFmtOpt:**
validate the option number (range, even-only), set the per-drive `FmtOption[]`, derive sides + interleave from
the table, accept a caller interleave override (1..8), and for MFM options VERIFY the drive is an FDHD (else
CodeError, reset to default). ResetFmt/Set800KFmt restore the GCR default (DS, 4:1). **DATA MODEL.** FmtFlags
table (interleave|size|flags + related-refnum byte), VolSizeTbl, FmtOption[drive], Interleave, Formsides,
the 16-byte entry layout {refnum@0, flags@4, size@6, kbytes@10/14, displaybits@12}. **INVARIANTS.** - a format
option is a self-describing 16-byte record; related options chain via the refnum byte; - MFM options are
gated on FDHD capability; - the default (no SetFmt) is GCR 800K DS 4:1. **EVIDENCE.** GetFmtOpt/SetFmtOpt/
BldFMTentry/ResetFmt/FmtFlags (subroutines.aii). occ.1.

## PROVENANCE
AppleDisk 3.5 (AD3.5) ROM driver -- Mike Askins (Unidisk-3.5 base), G.A. (unified Sony/Phoenix 3.5 1985-87), John Arkley (JOA, Rev-3.0 Rev-D IIgs FDHD/SuperDrive + ISM/SWIM MFM 1440K 1988); Apple 1985-91. Owned-redrawn; no byte-copy. (occ. 1)
