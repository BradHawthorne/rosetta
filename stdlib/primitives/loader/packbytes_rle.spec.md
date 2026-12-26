# prim.loader.packbytes_rle — CANONICAL SPEC (the Apple PackBytes 4-command RLE codec)

**CANONICAL PRIMITIVE:** `prim.loader.packbytes_rle`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `loader/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Misc Toolset PackBytes/UnPackBytes (Eagle I.
> Berns, 1985-86). Owned-redrawn. The canonical Apple run-length codec used by SHR/Apple-Preferred
> picture files and resources: a 4-command byte stream that compresses both single-byte runs AND
> 4-byte (one SHR pixel-quad) runs, the two granularities the IIgs 320/640 pixel format needs. No
> byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The packed stream is a sequence of (control-byte, data) groups. The control byte's TOP TWO BITS select
the command; the low 6 bits are a count (0..63 meaning 1..64):
- `00xxxxxx` : 1..64 LITERAL bytes follow, copied verbatim (the all-different run).
- `01xxxxxx` : repeat the next 1 byte (1..64 times) — a single-byte run.
- `10xxxxxx` : repeat the next 4 BYTES (1..64 times) — a 4-byte (SHR pixel-quad) run.
- `11xxxxxx` : repeat the next 1 byte, FOUR times each, (1..64) times — a single byte expanded to 4n
  copies (the dense solid-color quad case).

PACK scans the source: ISIT44 tests for a 4-aligned 4-byte match (the quad-run detector); LOOKAT4
classifies 1..4 consecutive equal bytes. The packer prefers the densest command (the C0/11 quad-of-one
or the 10 four-byte run) and MERGES with the previous command where legal (e.g. extending a prior
literal run up to its 64 cap, or coalescing into a prior C0). It tracks a destination END bound and
stops cleanly when the output buffer is nearly full (BufSize-5 guard) — the packer is RESUMABLE: it
returns the bytes consumed + produced so the caller can loop (pack a 32K picture in 1K chunks).

UNPACK is the inverse dispatch on the same two control bits (BIT TEMP-1 reads the V/N flags): literal
copy, 1-byte repeat, 4-byte repeat, or 4x-byte repeat, each bounded by the remaining output COUNT and
the input END. Both update the caller's PicPtr/PicSize VARs and return the actual length.

## DATA MODEL

- packed group: `{ ctrl:byte (cmd:2 | count:6), data: 0/1/4 bytes by command }`.
- the 4 commands keyed by ctrl[7:6]: 00=literal, 01=rep1, 10=rep4, 11=rep(1)x4.
- the API is RESUMABLE: in = {srcPtr VAR, srcSize VAR, dstPtr, dstSize}; out = bytesProduced + the VARs
  advanced/reduced; loop until srcSize==0.

## INVARIANTS

- the count field is BIASED: stored 0..63 == 1..64 actual (so a zero count is one unit, never empty).
- the two run granularities (1 byte and 4 bytes) exist BECAUSE the SHR pixel format packs 4 pixels per
  longword — the 10/11 commands compress a solid pixel-quad efficiently (the codec is pixel-format-aware).
- PACK is RESUMABLE and self-bounding: it never writes past dstSize-5 and returns consumed/produced so a
  caller can stream arbitrarily large pictures through a fixed buffer (the documented Read/Write loop).
- PACK COALESCES with the previous command (extends a prior literal/quad run up to the 64 cap) — the
  output is locally optimal, not just greedy-per-group.
- the error code on both is 0 (the 5-Mar-87 SEG fix — pack/unpack never fail with a nonzero error; a
  too-small buffer just stops early and the caller loops).
- UNPACK dispatches on ctrl[7:6] via the 65816 V/N flags of the control byte (BIT) — a compact branch.

## EVIDENCE

misc.tools.asm PACKBYTES: the `ISIT44` 4-match test, `LOOKAT4` (returns X=1..4 equal), the CNT4S quad-run
counter, the `ORA #$80`/`ORA #$C0`/`ORA #$40` command tagging, the prior-command coalesce (`LDA
[PREV],Y / AND #$C0 / CMP #$C0`), the `BufSize-5` end guard, the resumable PicPtr/PicSize VAR update.
UNPACKBYTES: `BIT TEMP-1 / BMI REP4 / BVS REP1` command dispatch, REP1/REP41/REP44/DIFF, the
count-bounded JOIN copy. The format comment block (the 4 %00/%01/%10/%11 cases) is the author's spec.
EIB 1985-86; SEG 5-Mar-87 error-code fix.

## PROVENANCE

GS/OS 6.0.1 Misc Toolset misc.tools.asm PackBytes/UnPackBytes — Eagle I. Berns (EIB, original
10-Dec-85), Steven Glass (SEG, error-code fix 5-Mar-87). (C) Apple 1985-1987. occ. 1. MODE-S; no Apple
code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the 4-command pixel-aware RLE {pack(resumable, coalescing), unpack(flag-dispatch)}. DIRECTLY
reusable in any asset/picture path — SHR/Apple-Preferred-Format images and resources are PackBytes
encoded, so an image-ingest path decodes through exactly this codec.
