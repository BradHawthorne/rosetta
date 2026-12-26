# prim.system.buffer_overlap_guard -- CANONICAL SPEC (in-place transform overlap admission test)

TAGS: {level: kernel, form: spec-only}  DOMAIN: system/
OWNED -- NO APPLE CODE COPIED. Re-stated from the understood ACE overlap check.
PROVENANCE: GS/OS 6.0.1 ACE Tool 029 -- ace.asm CK1/CK2 (the overlap guard; JAM 5/20/88 fix for BCOETF514 Test 1+2). Jim Merritt (JAM). (C) Apple 1988,1990. occ. 1.

## ALGORITHM (language-neutral)
Before a buffer-to-buffer transform that may run in place, verify the source and destination ranges do not overlap in a way that would corrupt unread input. Given [SrcPtr,SrcEnd) and [DestPtr,DestEnd) as 32-bit pointers:
  - if Src and Dest start at the same address -> allowed only if it is the size-NON-expanding direction (here: only the compress call, where output <= input);
  - if SrcPtr > DestPtr -> illegal iff SrcPtr < DestEnd (dest would overwrite not-yet-read source);
  - if DestPtr > SrcPtr -> illegal iff DestPtr < SrcEnd (same hazard the other way);
  - otherwise OK.
Return a DataOverlap error (carry/errcode) on the illegal cases. The direction exception encodes that a SHRINKING transform (compress) can safely read ahead of where it writes, while a GROWING transform (expand) cannot.

## DATA MODEL
- four 32-bit pointers SrcPtr/SrcEnd/DestPtr/DestEnd; the ranges are [ptr, end).
- a call-direction flag (compress vs expand) gating the equal-start exception.

## INVARIANTS
- the compare is FULL 32-bit (bank word then low word: cmp ptr+2 then cmp ptr) -- a 16-bit-only compare would mis-judge cross-bank buffers.
- the equal-start case is direction-sensitive: same Src=Dest is legal ONLY for the non-expanding direction (ChkComp -> CompCallNum).
- the guard runs AFTER the offsets are applied (SrcOffset/DestOffset added) and AFTER the sizes are computed, so it tests the EFFECTIVE ranges.
- the 5/20/88 fix added the DestPtr>SrcPtr branch (CK2) -- the original guard checked only one direction (BCOETF514 Test 1) -- so BOTH directions must be tested; harvested as the load-bearing completeness invariant.

## EVIDENCE
- CK1/CK2 are the literal two-direction range tests; the ChkComp branch is the compress exception; the dated change-log 'fixes BCOETF514, Test 1 (JAM 5/20/88)' marks the second branch as the bug fix that completes the guard.

## PROVENANCE
GS/OS 6.0.1 ACE Tool 029 -- Jim Merritt (JAM) + Dave Lyons (DAL); (C) Apple 1988,1990. MODE-S owned-redrawn. occ. 1.
