# prim.io.media_survey_probe — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.media_survey_probe`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral, owned-redrawn).** Identify an unknown disk's FORMAT by trying each candidate
encoding/geometry in turn until a valid address mark is found. `SurveyLcl`: with the motor running and the head
recalibrated, try to read a GCR address mark (4 retries); if found, read the interleave/two-sided fields from
the address header to distinguish 400K-SS / 800K-DS-4:1 / 800K-DS-2:1 and set unitmode/voltype/totblks. If no
GCR mark and the drive is an FDHD, switch the drive + SWIM to MFM mode (`tryMFM`), reconfigure the ISM zone
parameters, and retry for an MFM mark to identify 720K-DD / 1440K-HD. The probe order is GCR-first then MFM,
each with bounded retries; a found mark's address-header fields (interleave, two-sided, format byte) drive the
final type classification via lookup tables (`DfltMode`/`TotBlks`).

**DATA MODEL.** `unittype` (AD35/FDHD/remote), `unitmode` (the IWM/ISM mode bits), `voltype` (400K/800K/720K/
1440K codes), the `DfltMode`/`TotBlks` classification tables, `VolIntrlv`/`twosided`/`FmtFnd` (the address-header
fields read back), `errcnt` (per-mode retry budget).

**INVARIANTS.**
- the probe is GCR-first then MFM (the common case is GCR; MFM is only tried on FDHD drives) — order matters
  for speed and to avoid mis-detecting.
- the media TYPE is derived from the address-header fields of a successfully-read mark, NOT assumed — the
  interleave + two-sided + format bits classify the volume.
- a mode switch (GCR↔MFM) requires reconfiguring BOTH the drive (MFM-mode command) AND the SWIM/ISM zone
  parameters before the retry (the `swim_mode_handshake` + `SetMFMParms` consumer).
- each mode gets a bounded retry budget; exhaustion of all modes → "no readable mark" → eject-the-non-volume.

**EVIDENCE.** Reset.Init.Idle.aii `SurveyLcl`/`Is35`/`ConfigLcl` + `tryMFM` + `DfltMode`/`TotBlks` tables;
DrivSubrs.aii `MountVol` (the survey caller). Consumes `swim_mode_handshake`/`stepper_seek`/`gcr_decode_6and2`/
`ism_fifo_codec`/`block_geometry_map`.

## PROVENANCE
John O. Arkley (JOA, card firmware 1991) + Todd Rudin (checksum.c + self-test 1991); disk-codec layer inherits SmartPort/AD3.5 lineage (M.Askins, R.Montagne, G.A.); (C) Apple 1991. MODE-S owned-redrawn, no Apple code copied. occ. 1.
