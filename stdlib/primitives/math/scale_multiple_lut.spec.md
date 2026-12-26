# prim.math.scale_multiple_lut — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.math.scale_multiple_lut`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `math/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

Given a rational scale factor p/q (here wantSize/bestSize) reduced ONCE by an unsigned divide into quotient+remainder, build a small LUT of rounded-UP integer multiples: for byte value i in 0..maxB, accumulate the fractional part (bucket += remainder; when bucket >= q, increment the integer carry and subtract q), and store T[i] = running integer * i rounded up. ScaleByte then maps any small non-negative value v<=maxB to its scaled image by one indexed load (T[v]) instead of a multiply+divide per call. maxB = max(ascent,descent,leading,fbrExtent,fRectMax) bounds the table. The win: a font scale touches dozens of small metric values that repeat; memoizing the rational multiply trades a tiny table build for O(1) per-value scaling.

## DATA MODEL

inputs p=wantSize, q=bestSize; quotient+remainder from _UDivide; table base ScaledBytesPtr, lastSBIndex = 2*(maxB+2); ScaleByte input value in A (<=maxB), output scaled value in A.

## INVARIANTS

- rounding is round-UP (ceil) via the bucket=q-1 pre-seed for the +1-pixel-per-char compensation; matches the font scaler's deliberate over-allocation of strike width.
- ScaleByte values MUST be non-negative and <= maxB (the table is bounded; the routine is 'a mite twitchy', context-only).
- T[0]=0 always; entries are 2 bytes each, index = value*2.
- the divide is done ONCE; every subsequent scale is a single indexed load (no per-call division).

## EVIDENCE

InitByteScaler (the bucket/lastQuo accumulation loop) + ScaleByte (asl/tay/lda [ptr],y) in scale.asm; consumed throughout SetNewHdrVals/CalcNewFntSz for every metric.

## PROVENANCE

GS/OS 6.0.1 FontMgr scale.asm InitByteScaler/ScaleByte — Bennet Marks. (c)Apple 1987. occ.1. MODE-S, owned-redrawn.

## IMPL (LAYER 2)

- **form**: asm
- **artifact**: math/scale_multiple_lut.macros.asm
- **note**: _BuildScaleLUT (bucket accumulator) + _ScaleByLUT (indexed load); HOT kernel co-located spec.

---
