# prim.io.gcr_decode_6and2 — CANONICAL SPEC (GCR 6-and-2 group-code nibble decode + rolling checksum)

**CANONICAL PRIMITIVE:** `prim.io.gcr_decode_6and2`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (RDADDR address-field decode +
> DIRECT_READ data-field decode, derived 02-Feb-89 from the TenSpeed/ROM sources). Owned-redrawn. The
> cycle-exact, real-time floppy-stream decoder. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A 3.5"/5.25" GCR track stores bytes as "nibbles" — disk bytes whose top bit is always 1 and which contain no
illegal bit patterns (no two adjacent zeros except bit 7; at least one adjacent-ones pair). 6-and-2 encoding
packs each group of THREE 8-bit data bytes into FOUR disk nibbles: three nibbles carry the low 6 bits of each
byte, and one "extras" nibble carries the top 2 bits of all three. Decoding is therefore done in a
THREE-BYTE-AT-A-TIME loop.

**Denibblize:** a 256-entry table `DNIBTAB` (aligned so valid codes $96..$FF map; invalid codes are excluded)
inverts disk-nibble -> 6-bit value: `LDA DNIBTAB,X`. The "extras" nibble indexes three small shift tables
`ASHIFT/BSHIFT/CSHIFT` (each entry = the 2 top bits in position 7..6) that are OR'd onto the 6-bit value to
reconstitute the full byte: `byte = (DNIBTAB[low] OR SHIFT[extras]) EOR running_checksum`.

**Rolling checksum:** a 3-byte running checksum (CSUMA/B/C) is folded across the stream by EOR/ADC: each decoded
byte is `EOR`'d against the running value to recover the plaintext, then `ADC`'d into the next checksum lane.
After the field, the three checksum bytes read off disk must equal the three computed lanes — else DCSERROR.

**Field framing:** find 3 sync marks (ADRMARKS `$96,$AA,$D5` for the address field, DATAMARKS `$AD,$AA,$D5`
for data) by a byte-scan with timeout; after the payload, two BITSLIP marks (`$DE,$AA` / `$FF,$AA,$DE`) confirm
framing — mismatch = DBSERROR (bit-slip). Address field: 5 denibblized info bytes (sector/track/side/format +
checksum). Data field: 512 (or 524 Mac) bytes + 3 checksum bytes.

**Real-time constraint:** the read loop is HAND-CYCLE-COUNTED (the comments annotate `;(6-9,11)` etc.). Each
`LDA >L6CLR / BPL *-3` waits for the next disk byte; the decode+store between waits MUST fit inside one
bit-cell window or bytes are lost. This is why the loop is unrolled into A/B/C phases and why the code LAYOUT is
position-critical (see prim.io.timing_critical_codegen).

## DATA MODEL

DNIBTAB (256B, $96-biased), ASHIFT/BSHIFT/CSHIFT (64B each, 2-bit-in-top placement), CSUMA/B/C (the 3 checksum
lanes, overlaid onto drvr_tran_cnt zero-page during the read), SECTINFO[5] (decoded address field),
ADRMARKS/DATAMARKS/BSMARKS (the sync/bitslip mark triples).

## INVARIANTS

- 3 data bytes <-> 4 disk nibbles (6-and-2); the extras nibble carries all three byte's top-2-bits.
- DNIBTAB is page-end-aligned and $96-biased; an out-of-range nibble decodes to an invalid value caught by the
  checksum, not by a bounds check (the table IS the validity gate).
- the running checksum is BOTH the de-XOR key (recover plaintext) AND the integrity check (final compare) — one
  mechanism, two jobs.
- the inner loop is cycle-bounded: decode+store must complete within one bit-cell; the unroll into A/B/C phases
  exists to meet that bound.
- field framing requires both leading sync marks AND trailing bitslip marks; failing either is a distinct error
  (timeout / bitslip / checksum / wrong-sector) so the retry ladder can choose its response.

## EVIDENCE

RDADDR (address field) in AD3.5.read; DIRECT_READ (data field, bank-1) in AD3.5.directRD; the tables in
AD3.5.data + AD3.5.directRD. Cycle annotations throughout. "Derived from TenSpeed Sources Feb 2 1989."
The U.S. Patent #4,564,941 (group-coded recording) is cited in the bank-1 copyright string.

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver GCR decode — JOA (27-Feb-89, the bank-1 direct-read port from TenSpeed/ROM).
(C) Apple 1989-1991. occ. 1 in this piece (the address and data decoders share the technique). MODE-S; no Apple
code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: a `_gcr_denib` table-load macro + a `_gcr_checksum_fold` 3-lane EOR/ADC macro; the decoder body is
cycle-locked and would be hand-authored against the spec. This is DELEGATED to firmware unless the implementation
emulates the raw GCR stream — in which case this is the decode contract.
