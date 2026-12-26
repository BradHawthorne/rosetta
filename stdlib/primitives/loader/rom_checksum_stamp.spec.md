# prim.loader.rom_checksum_stamp — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.loader.rom_checksum_stamp`
**TAGS:** `{level: kernel, form: c}`  **DOMAIN:** `loader/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral, owned-redrawn).** A POST-LINK build tool that stamps a fixed-size ROM image with
self-verifying integrity words: (1) sum every byte into a running checksum, then compute a 16-bit CORRECTION
word = `~checksum + 1` (two's complement) and store it at a fixed offset so that re-summing the whole image
(including the correction word) totals to zero — a running checksum the firmware can verify against zero at
power-on. (2) Compute per-2K-block CCITT-16 CRCs (`G(X)=X^16+X^12+X^5+1`, the bit-serial shift-and-conditional-
XOR-$1021) and store the 15 CRC words in a fixed table region, so each 2K section is independently verifiable.
The tool preserves the bytes that follow the checksum slot (re-emitting them after the stamp) so the stamp is
position-exact and the rest of the image is untouched.

**DATA MODEL.** the 32K ROM image, the byte-sum checksum + the `~sum+1` correction word at $7FF8/9, the 15
per-2K CCITT-16 CRC words at $7FDA.., the bit-serial CRC ($1021 polynomial), the standard-vs-internal checksum
reports.

**INVARIANTS.**
- the correction word is `~sum + 1` so the TOTAL (data + correction) sums to zero — the runtime check is "sum
  the whole image; expect zero" (no stored expected value beyond the embedded correction).
- the CRC is the standard CCITT-16 (`$1021`, the mark-the-feedback-on-bit15-XOR-data-bit bit-serial form),
  per-2K so a fault is localized to a 2K section.
- the stamp is position-exact: the bytes after the checksum slot are re-emitted unchanged (the tool must not
  shift the image).
- this build tool is the MATCHED PARTNER of the runtime `galois_ram_test` ROM verify (one stamps, the other
  checks).

**EVIDENCE.** checksum.c (the full stamper: the per-2K CRC loop, the `~checksum+1` correction, the $7FDA/$7FF8
layout, the change-log vs0.0→vs1.1). Header dated 13-Mar→13-Sep-1991, Todd Rudin.

## PROVENANCE
John O. Arkley (JOA, card firmware 1991) + Todd Rudin (checksum.c + self-test 1991); disk-codec layer inherits SmartPort/AD3.5 lineage (M.Askins, R.Montagne, G.A.); (C) Apple 1991. MODE-S owned-redrawn, no Apple code copied. occ. 1.
