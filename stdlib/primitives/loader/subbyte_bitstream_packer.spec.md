# prim.loader.subbyte_bitstream_packer -- CANONICAL SPEC (rolling-accumulator sub-byte bit-field writer)

TAGS: {level: kernel, form: spec-only}  DOMAIN: loader/
OWNED -- NO APPLE CODE COPIED. Technique re-stated from the understood ACECompress PutValue.
PROVENANCE: GS/OS 6.0.1 ACE Tool 029 -- ace.asm ACECompress. Jim Merritt (JAM). (C) Apple 1988,1990. occ. 1.

## ALGORITHM (language-neutral)
The encode-side counterpart of the sub-byte reader: pack a stream of N-bit codes (N in {3,4}) into a byte buffer. A rolling word accumulator (TempValue) and a bit-position counter (BitNow, 0..7) hold the partially-filled byte. To emit a code:
  1. shift the code left by BitNow (a small unrolled shift ladder, ShiftLoop, avoids a variable shift) so it aligns with the current fill position;
  2. OR-merge it into the accumulator (tsb TempValue -- test-and-set the bits);
  3. advance BitNow by N; if BitNow crosses 8, mask it back to (BitNow AND 7), STORE the completed low byte to the destination (8-bit store), shift the accumulator down (xba), and advance the destination byte index. The byte is flushed lazily -- only when a full 8 bits have accumulated, so codes that straddle a byte boundary are split correctly across two stores.

## DATA MODEL
- TempValue: 16-bit rolling accumulator (low byte = the byte being filled, high byte = carry into the next).
- BitNow: current fill bit-position in [0,8).
- ByteNow / DestPtr: destination byte cursor (DestPtr+2 bumped on byte-index wrap).
- code width N selected by NumBits (Method).

## INVARIANTS
- a byte is stored ONLY when BitNow crosses 8 (cmp #8/blt DonePutOut) -- never partially; the final partial byte's flush is the caller's block-boundary responsibility.
- BitNow is kept in [0,8) by `and #7` after every cross -- the modulo keeps alignment.
- the store is 8-bit (sep #$20 / sta [destptr],y / rep #$20) inside an otherwise-16-bit routine -- the width switch is bracketed and restored.
- the shift is unrolled (ShiftLoop dey-ladder) not a variable shift -- a speed choice; the result is identical to `code << BitNow`.
- this writer and subbyte_bitstream_phase_unroll are EXACT inverses over the same packing -- a round-trip must be lossless at the bit level.

## EVIDENCE
- the ShiftLoop/EndShift then `tsb TempValue` then the BitNow `adc/cmp #8/and #7` flush is the literal accumulator described; the 8-bit `sta [destptr],y` bracketed by sep/rep confirms the width switch.

## PROVENANCE
GS/OS 6.0.1 ACE Tool 029 -- Jim Merritt (JAM) + Dave Lyons (DAL); (C) Apple 1988,1990. MODE-S owned-redrawn. occ. 1.
