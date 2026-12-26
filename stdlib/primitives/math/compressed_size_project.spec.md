# prim.math.compressed_size_project -- CANONICAL SPEC (fixed-bit-rate output-size projection)

TAGS: {level: kernel, form: spec-only}  DOMAIN: math/
OWNED -- NO APPLE CODE COPIED. Re-stated from the understood ACE size computation.
PROVENANCE: GS/OS 6.0.1 ACE Tool 029 -- ace.asm (the block->byte size projection; JAM 5/20/88 'mea culpa' fix for BCOETF514 Test 2). Jim Merritt (JAM). (C) Apple 1988,1990. occ. 1.

## ALGORITHM (language-neutral)
For a fixed-bit-rate codec, the output size is a constant fraction of the input size, computable without a general divide. ACE: inputBytes = NumBlks * 512 (a left shift, since 512 = 2^9 -- here byte-placed then asl); then compressedBytes = inputBytes * NumBits / 8, evaluated as inputBytes >> 3 (=/8) then multiplied by NumBits (3 or 4) via REPEATED ADD: take size/8, double it (=2/8), then add one more eighth to reach 3/8 (3-bit, NumBits=3) or stop at 4/8=1/2 (4-bit). The AddEighth loop adds size/8 the right number of times. The result is the dest-buffer size the codec will fill, used both to allocate output and to bound the overlap guard.

## DATA MODEL
- NumBlks (block count), 512 = BlockSize, NumBits in {3,4}.
- SrcSize = NumBlks<<9; the codec fraction = NumBits/8.
- a 32-bit running TempValue accumulating the eighths.

## INVARIANTS
- the divide is /8 = >>3, NOT >>8: the original code shifted by 8 (mistaking /8 for a byte shift) -- the 5/20/88 fix (BCOETF514 Test 2) corrects >>8 to >>3. This is THE load-bearing invariant (the size must be exactly inputBytes*NumBits/8) harvested from the change log.
- the *NumBits multiply is done by repeated add of the /8 quantity (2 or 3 adds), avoiding a general multiply -- valid because NumBits is small and known.
- the shift is full 32-bit (lsr high / ror low cascade) so large streams size correctly.
- compress sizes the DEST (compressed, smaller); expand sizes from the same machinery but the roles swap (SaveDSize vs EndCSize select which of Src/Dest gets the computed size) -- the fraction direction follows the call.

## EVIDENCE
- the literal comment 'Put SrcSize, shifted right three bits (JAM 5/20/88 - before, was mistakenly shifting by 8) ... Mea culpa, mea maxima culpa!!! This fixes Bug # BCOETF514, Test 2' is the dated fix that pins the /8 invariant.
- the AddEighth loop with the '#3' termination is the repeated-add multiply-by-NumBits.

## PROVENANCE
GS/OS 6.0.1 ACE Tool 029 -- Jim Merritt (JAM) + Dave Lyons (DAL); (C) Apple 1988,1990. MODE-S owned-redrawn. occ. 1.
