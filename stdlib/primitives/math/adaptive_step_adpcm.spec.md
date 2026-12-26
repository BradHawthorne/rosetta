# prim.math.adaptive_step_adpcm -- CANONICAL SPEC (backward-adaptive DPCM/ADPCM audio codec core)

TAGS: {level: kernel, form: spec-only}  DOMAIN: math/
OWNED -- NO APPLE CODE COPIED. Algorithm + invariants re-stated in our own words from the understood source.
PROVENANCE: GS/OS 6.0.1 ACE (Audio Compression & Expansion, Tool 029/$1D) -- ace.asm. Authors: Jim Merritt (JAM, Apple II Strategic Technologies Engineering), Dave Lyons (DAL, Apple II SW Engineering). (C) Apple Computer 1988,1990. occ. 1.

## ALGORITHM (language-neutral)
A backward-adaptive differential PCM codec for 8-bit unsigned audio samples. State per stream is just TWO scalars: a running reconstructed value MAEDA (the predictor = the previous decoded sample, init = ZeroCrossing $80 = silence midpoint) and an adaptive step-size index IPoint (init: compress=1, expand=0) into a quantization-step LADDER (-> step_index_ladder).

ENCODE (ACECompress, one sample):
  1. delta := sample - MAEDA ; sign bit = (delta < 0) ; mag := |delta|.
  2. quantize mag against the current step IDelt = ladder[IPoint] and its halves IDeltH=IDelt/2, IDeltQ=IDelt/4, IDeltX=IDelt/8 (or /16 in 3-bit): greedily subtract IDelt,IDeltH,IDeltQ setting bits IBit2,IBit1,IBit0 -- a successive-approximation magnitude code of NumBits-1 bits + 1 sign bit (IBit3).
  3. the emitted code IDecM packs {sign, mag-bits} into NumBits (3 or 4) bits.
  4. reconstruct: MAEDA := MAEDA +/- (IBit2*IDelt + IBit1*IDeltH + IBit0*IDeltQ + IDeltX) -- the ENCODER decodes its own output so encoder+decoder predictors stay locked (the defining ADPCM invariant).
  5. adapt: IPoint := clamp(IPoint + IPShift[NumBits][IDecM], 1, ladderMax) -- big codes push the step UP, small codes pull it DOWN (-> step_index_ladder).
  6. write the IDecM code to the output bit-stream (-> subbyte_bitstream_packer).

DECODE (ExpandingMan/Expand3Bit/Expand4Bit, one sample):
  1. read NumBits from the bit-stream (-> subbyte_bitstream_phase_unroll) -> IDecM.
  2. index a PRECOMPUTED table by [IPoint,IDecM]: IDelt-table gives the signed reconstruction increment, IDeltX-table the residual, NewExpIPoint-table the next IPoint (-> precomputed_codec_statemachine).
  3. MAEDA := MAEDA + tableDelta ; clamp to [1,255] (BEQ->1, >=$100->$FF) -- 0 is reserved/avoided.
  4. emit MAEDA as the 8-bit output sample.

## DATA MODEL
- sample: 8-bit unsigned (0..255), $80 = silence (ZeroCrossing).
- MAEDA: the predictor / running reconstructed value (CompMAEDA, ExpMAEDA), clamped [1,255].
- IPoint: step-size ladder index (CompIPoint, ExpIPoint), clamped [1, ladderMax=42].
- NumBits in {3,4} selected by Method param (Method 2 -> 3 bits, Method 1 -> 4 bits).
- code word IDecM: NumBits bits = 1 sign + (NumBits-1) magnitude bits.
- block granularity: 512 input samples per block (BlockSize); NBlks blocks per call.

## INVARIANTS
- ENCODER-DECODES-ITS-OWN-OUTPUT: encode step 4 reconstructs MAEDA using the QUANTIZED code, never the true delta -- so a decoder fed only the codes reproduces the identical MAEDA trajectory. Breaking this (using the unquantized delta) desyncs the predictors and the stream drifts.
- MAEDA clamp is [1,255] not [0,255]: decode forces 0->1 (BEQ @1: lda #1). Value 0 is never produced.
- IPoint clamp is [1, ladderMax]: never 0 (CkIPLLim: dey/bpl, else lda #1), never > ladder count (CkIPULim: cmp (IQUNWPtr)).
- BACKWARD-adaptive: the step index is derived only from already-transmitted codes (no side information) -- decoder needs no extra channel.
- STATE IS TINY: a whole stream resumes from just {IPoint, MAEDA} (the 4 live saxel bytes -> codec_state_handoff) -- the streaming-codec property.
- compress and expand SHARE the PROC (ACECompress falls through to ACEExpand); direction is selected by the live call number (DPToolNum vs CompCallNum $9).
- the sign convention: IBit3 set => subtract; the magnitude is stored ABS via eor #allbits/inc a (two's-complement negate).

## EVIDENCE
- Recovery: the encode arithmetic (FORIBody..EndFORIBody) and the decode table-add (ExpandingMan) are literal inverses around the same ladder; the encoder's reconstruct (AddIt: adc CompMAEDA) IS a decode step, confirming the self-decoding invariant.
- The dated fix 5/20/88 (BCOETF514): the compressed-size computation was shifting by 8 not 3 (size/8 then *3/8) -- a SIZING bug, not a codec-math bug, isolating the codec core as correct since 1.1P.
- Method/NumBits mapping and the 2.67:1 (3-bit) ratio are stated in M16.ACE call numbers + the release notes.

## PROVENANCE
GS/OS 6.0.1 ACE Tool 029 -- Jim Merritt (JAM) + Dave Lyons (DAL); (C) Apple 1988,1990. MODE-S owned-redrawn. occ. 1.
