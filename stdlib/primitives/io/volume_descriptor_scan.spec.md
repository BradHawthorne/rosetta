# prim.io.volume_descriptor_scan -- CANONICAL SPEC (the ISO-9660 / High-Sierra volume-descriptor-sequence probe)

**CANONICAL PRIMITIVE:** `prim.io.volume_descriptor_scan`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn study of the GS/OS 6.0.1 High Sierra FST (`id_disk`, Bryan Atsatt).
> A CD-ROM identifies itself not by a fixed-offset boot block but by a **volume descriptor sequence**: a run
> of 2K sectors starting at sector 16, each a descriptor, terminated by a sentinel type byte. The probe scans
> the sequence, recognizes the format by an embedded signature string, validates a tower of structural fields
> (standard-structure version, descriptor type, logical block size, file-structure version), and on the first
> standard Primary descriptor self-identifies the format (HS vs ISO + Apple-extensions / XA sub-flags).

---

## ALGORITHM (language-neutral, owned-redrawn)

The probe walks sectors from a fixed **start sector** (16) upward, one descriptor per sector:

**(1) Read the candidate descriptor** (with the id-in-progress flag set so the device layer treats a
disk-switch leniently -- see `prim.io.disk_switch_retry_recover`). A read error that means "volume too small"
is *promoted* to an unknown-volume (a bounce-able) error so the OS tries another FST.

**(2) Match the format signature.** Compare a fixed in-sector field against the two known signature strings
('CDROM' for High Sierra, 'CD001' for ISO-9660); the match selects the format and sets the format flag
(ISO bit). The signature offset differs by format, so the two are tried in turn.

**(3) Validate a structural tower** (each step a gate; a failure means "not this format / not standard"):
  - **standard-structure version** == 1,
  - **descriptor type** == 1 (the Standard File Structure / Primary Volume Descriptor),
  - **logical block size** ? {512, 1024, 2048} (low byte 0, high byte one of the three),
  - **file-structure standard version** == 0-or-1.

**(4) On the first *standard* descriptor**, self-identify sub-format: scan the System-Use / system-ID region
for the Apple-Extensions signature (sets the Apple + ProDOS-transformation flags) and, for ISO, the CD-ROM-XA
label (sets the XA flag) -- see `prim.io.sysuse_ext_decode`. Then hand off to volume-record construction.

**(5) Termination.** If a descriptor is neither HS nor ISO standard, check its type byte for the **sequence
terminator** sentinel (255): a terminator means the scan is exhausted -> unknown-volume; otherwise bump the
sector and loop. A non-recognizable, non-terminator descriptor is simply skipped (forward-compatible: the
sequence may carry descriptor types this reader does not understand).

The pattern: **fixed start + per-record signature recognition + a structural validation tower + a sentinel
terminator + forward-skip of unknowns.** It is the removable-optical analog of a boot-sector probe, but
sequence-structured rather than single-block.

## DATA MODEL

- start sector (16), 2K descriptors, a per-format signature string + its in-sector offset.
- the validation tower fields (version / type / block-size / file-version), per-format offsets.
- a terminator sentinel type byte (255).
- output: the format flag (ISO/HS) + sub-flags (Apple-ext, ProDOS-xform, XA); on success a hand-off to
  build the volume control record.

## INVARIANTS

- **Scan from a fixed start, not offset 0.** Descriptors begin at sector 16 (the system area precedes them).
- **Signature selects format; the offset of every later field then depends on the format** (this is what
  feeds `prim.io.format_offset_dispatch_table`).
- **The validation tower is ordered and total** -- each gate rejects to "unknown" or "not standard"; only a
  descriptor passing all gates is accepted. (A too-small-volume read error becomes unknown-volume so it
  bounces to the next FST, not a hard error.)
- **Terminator-bounded, forward-skipping.** Unknown non-terminator descriptors are skipped (don't abort);
  only the explicit terminator (255) ends the scan as a failure. This is forward-compatible by construction.
- **id-in-progress leniency.** Reads during the probe set an id flag so the device layer retries a
  disk-switch in place (you are merely *finding* what disk is present).

## EVIDENCE

`id_disk`: `ldx #vol_start` (16); per-sector `sector_read` with `id_disk_flag` set; `drvr_bad_block` ->
`unknown_vol`. Signature compares vs `hs_string` 'CDROM' (end offset vol_id_end_0) and `iso_string` 'CD001'
(vol_id_end_1). Validation: vol_version==1, vol_type==1, vol_blk_size ? {512/1024/2048} (high-byte compare),
vol_file_ver 0-or-1. `check_apple_ext`/`check_xa` on success. `not_standard`: AND #$00ff, cmp #vol_terminator
(255) -> unknown, else inx + loop. Distinct from `prim.io.fs_format_signature_match` (a single fixed-offset
magic compare with no sequence/tower/terminator).

## PROVENANCE

GS/OS 6.0.1 High Sierra FST (`id_disk`/`hs_string`/`iso_string`/`vol_*` equates) -- Bryan Atsatt; the
too-small->unknown bounce fix by Cary Farrier (CAF). (C) Apple 1987-1992. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: a probe loop = (start sector, K {signature, offset, validation-tower} format descriptors,
terminator sentinel). A CD/ISO/Joliet mount instantiates it; adding Joliet/UDF is a new format
descriptor + (for Joliet) a supplementary-volume-descriptor type arm.
