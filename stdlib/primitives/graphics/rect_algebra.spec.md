# prim.graphics.rect_algebra — CANONICAL SPEC (SectRect/UnionRect/PtInRect/Pt2Rect/InsetRect/OffsetRect + the stack-as-DP toolbox frame)

**CANONICAL PRIMITIVE:** `prim.graphics.rect_algebra`
**TAGS:** `{level: structural, form: c}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II utils.asm (SetRect/OffsetRect/InsetRect/SectRect/UnionRect/
> PtInRect/Pt2Rect + AddPt/SubPt/EqualPt). Owned-redrawn. The toolbox rect/point algebra — the geometric vocabulary
> apps + the toolbox use (distinct from the internal MakeMinRect fast clamp; these are the documented pascal-ABI
> toolcalls). NET-NEW. Also captures the `tsc/phd/tcd` stack-as-direct-page param-access idiom (a tool_callframe
> sibling — bump tool_callframe occ).

## ALGORITHM (language-neutral, owned-redrawn)

A family of small geometric toolcalls, each a pascal-ABI routine that sets direct page to the stack (`tsc; phd;
tcd`) so the long pointer params are addressable as DP locals, computes, and exits via EndCallN (callee-pops N
bytes):

- **SetRect(r, l,t,r,b)**: store the four coordinates into the rect.
- **OffsetRect(r, dh,dv)**: add (dv,dh) to all four edges (translate).
- **InsetRect(r, dh,dv)**: add (dv,dh) to top/left, subtract from bottom/right (shrink/grow; negative insets grow).
- **SectRect(r1,r2,out) -> bool**: out = intersection (max of top/left, min of bottom/right); return TRUE if the
  result is a valid non-empty rect, else FALSE and ZERO the out rect.
- **UnionRect(r1,r2,out)**: out = the bounding rect (min of top/left, max of bottom/right).
- **PtInRect(pt,r) -> bool**: TRUE iff pt.v in [top,bottom) and pt.h in [left,right) (signed, half-open).
- **Pt2Rect(ptA,ptB,out)**: out = the rect with the two points as opposite corners.
- **AddPt/SubPt/EqualPt**: point arithmetic.

These are the PUBLIC, byte-frozen toolbox surface (their result shapes are the ABI other code depends on).

## DATA MODEL

Stack params (pascal, L->R, callee-pops): long pointers to rects/points + word results. The `tsc/phd/tcd` idiom
makes the stack the direct page so `[R1Pointer],y` reads the param-pointed rect. Results: a word boolean (TRUE
$FFFF / FALSE 0) for the predicate calls, written to the reserved result slot; EndCall8/EndCall12 pops the right
byte count.

## INVARIANTS

- SectRect returns FALSE AND zeroes the out rect on an empty intersection (the documented contract — callers test
  the boolean before using out).
- PtInRect is HALF-OPEN: pt is in iff `top <= v < bottom AND left <= h < right` (the 27-May-86 fix changed a BCS to
  BPL for the signed bottom test) — an off-by-one here is a classic hit-test bug.
- All comparisons are SIGNED 16-bit (coordinates can be negative).
- InsetRect with a negative inset GROWS the rect (no clamping); SetRect/OffsetRect have no validity check.
- The EndCallN byte count must match the param block size (the pascal callee-pops contract — tool_callframe).
- The boolean result is $FFFF (TRUE) / $0000 (FALSE), not 1/0 — the QD/toolbox boolean convention.

## EVIDENCE

utils.asm: SectRect (`tsc;phd;tcd`; max top/left via `bpl`; min bottom/right via `bmi`; validity test -> TRUE or
ABadRect zeroes + FALSE; `jmp EndCall12`); UnionRect (min top/left, max bottom/right; EndCall12); PtInRect (the
half-open signed tests + the 27-May-86 BPL fix note; EndCall8); Pt2Rect (corner assignment; EndCall12);
OffsetRect/InsetRect (the add/sub edge loops). All use the stack-as-DP frame + EndCallN.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II utils.asm — QuickDraw II team. (c) Apple 1985-1986. occ. 1 (+ tool_callframe bump for the
tsc/phd/tcd+EndCallN frame). MODE-S; no Apple code copied.

## IMPL (LAYER 2) — `graphics/rect_algebra.c` (cciigs, pascal ABI, on demand)

A small cciigs file with `pascal`-keyword wrappers (the toolbox callee-pops ABI) for each call; the SectRect/
PtInRect half-open + signed semantics carried as the load-bearing invariants. Default `form: c` (structural, not a
hot kernel). Test: SectRect/PtInRect over an edge-case rect/point grid (empty, touching, half-open boundary).

---
