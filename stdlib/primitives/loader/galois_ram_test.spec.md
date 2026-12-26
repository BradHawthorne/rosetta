# prim.loader.galois_ram_test — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.loader.galois_ram_test`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `loader/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral, owned-redrawn).** An exhaustive RAM self-test using a maximal-length pseudorandom
(Galois LFSR) sequence so every memory cell is written and read back with a non-trivial, position-dependent
pattern (catching stuck-at, address-decode, and coupling faults a simple checkerboard misses). Generate a 16-bit
LFSR from a primitive polynomial (`P(X)=X^16+X^12+X^3+X+1`: shift the 16-bit word left, and on a carry-out XOR
the tap mask `$0B`/`$10` into the two bytes); write the sequence as words across all RAM (skipping the I/O page
and reserved holes), regenerate the IDENTICAL sequence and compare, then repeat with the INVERTED sequence
(`EOR #$FF`) to exercise the opposite bit states. A separate **ROM verify** uses two stamped checks (from the
`rom_checksum_stamp` build tool): a 16-bit summed checksum that should total to zero with the stored correction
word, and per-2K CCITT-16 CRC words. On any mismatch the card flashes an LED error code (the BRKSTALL/long-short
flash language) and reports failure to the host through the mailbox.

**DATA MODEL.** the 16-bit LFSR state (`zp1`/`zp2`), the tap masks ($0B/$10), the skip-holes (I/O page $0A,
the `$7B`-and-above I/O window), the forward + inverted passes, the ROM checksum/CRC words (from
`rom_checksum_stamp`), the LED error-flash codes.

**INVARIANTS.**
- the LFSR is a MAXIMAL-length (primitive-polynomial) sequence so the pattern is non-repeating across the whole
  RAM — a position-dependent test, not a constant fill.
- the SAME seed regenerates the SAME sequence for the read-back compare (the generator IS the expected-value
  oracle — no stored golden needed).
- the I/O page and reserved holes are SKIPPED (writing them has side effects) — the test address walk steps over
  them explicitly.
- two passes (sequence + inverted) exercise both bit states of every cell.
- the ROM verify is the COMPLEMENT of the build-time `rom_checksum_stamp` (the stamper stores a correction word
  so the running sum verifies to zero) — the two are a matched build/runtime pair.

**EVIDENCE.** SelfTest.aii `Memory_test`/`@MT*`/`@MTC*` (the LFSR fill+compare+invert passes), `CRC_ROM`/
`Checksum_ROM` (the ROM verify), the `ck_add*` host-checksum; NuMustang.aii `BRKSTALL`/the LED flash codes;
checksum.c (the build-time stamper this verifies against).

## PROVENANCE
John O. Arkley (JOA, card firmware 1991) + Todd Rudin (checksum.c + self-test 1991); disk-codec layer inherits SmartPort/AD3.5 lineage (M.Askins, R.Montagne, G.A.); (C) Apple 1991. MODE-S owned-redrawn, no Apple code copied. occ. 1.
