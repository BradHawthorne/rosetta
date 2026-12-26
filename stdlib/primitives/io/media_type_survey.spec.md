# prim.io.media_type_survey -- CANONICAL SPEC (structural / spec-only)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

DOMAIN: io/
**ALGORITHM.** Determine, at runtime, WHAT volume is in the drive (400K SS GCR / 800K DS GCR / 720K /
1440K MFM / unknown). (a) **MountVol:** assume-failure (set voltype unknown), read /DIP -- if no media,
return Offline; if the drive is an FDHD (UFfdhd bit), read the **media bit** (`MediaAdr`) -- HD media ?
double-sided 1440K MFM, set UFmfm+UFdblsided and voltype; else fall to GCR survey. (b) **ID1MegVol** (GCR
survey): recal to track 0, read an address field (`rdaddr`) with 3 non-timeout retries; the address field's
format byte carries the double-sided bit -> 400K (SS) vs 800K (DS). (c) the verdict is stored as the low-5-bit
voltype in volsts and the UnitFlags mode bits (UFfdhd/UFmfm/UFdblsided/UFchukwait). **SetDrivMode** is the
companion: for an FDHD drive, read the drive's current GCR/MFM mode and, if wrong for the volume, write
DrivMFMadr/DrivGCRadr and re-verify (BRK on failure). **DATA MODEL.** UnitFlags {b7=dblsided,b6=MFM-as-of-
last,b5=FDHD,b4=NO-chuckwait}; volsts voltype index {0=unknown,2=400K,4=800K,6=1440KMFM,8=720K,A=1440K1:1,
C=800K2:1}; VolSizeTbl (voltype->block count). **INVARIANTS.** - voltype is discovered by READING the disk
(address-field format byte for GCR, the FDHD media sense line for MFM), never assumed; - an FDHD drive's
GCR/MFM mode must be set to match the volume before motor-on; - a chuckwait (longer first-access motor-up) is
forced after any DIP transition. **EVIDENCE.** MountVol/ID1MegVol/SetDrivMode (subroutines.aii) + the
VolSizeTbl + the voltype equates. occ.1. **RELEVANCE.** any layer that maps blocks to on-disk geometry
must classify the volume the same way.

## PROVENANCE
AppleDisk 3.5 (AD3.5) ROM driver -- Mike Askins (Unidisk-3.5 base), G.A. (unified Sony/Phoenix 3.5 1985-87), John Arkley (JOA, Rev-3.0 Rev-D IIgs FDHD/SuperDrive + ISM/SWIM MFM 1440K 1988); Apple 1985-91. Owned-redrawn; no byte-copy. (occ. 1)
