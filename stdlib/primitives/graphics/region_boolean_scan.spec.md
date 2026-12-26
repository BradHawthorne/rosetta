# prim.graphics.region_boolean_scan — CANONICAL SPEC (Sect/Union/Diff/Xor via dual-source scanline merge with state toggles)

**CANONICAL PRIMITIVE:** `prim.graphics.region_boolean_scan`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II region-operation machinery (rgndefs.equs RgnScan/RgnOp state
> variables; CallTable SectRgn/UnionRgn/DiffRgn/XorRgn). Owned-redrawn. The region Boolean engine — combines two
> regions into one via a coordinated scan-line merge of their inversion-point lists. NET-NEW. Operates on
> `prim.graphics.qd_region_model`; emits through the same packer as `region_scanconvert`.

## ALGORITHM (language-neutral, owned-redrawn)

Sect/Union/Diff/Xor on two regions A,B reduce to ONE generic two-source scan-line merge (RgnScan) parameterized by
a boolean combiner `Op`. The two regions' inversion-point rows are walked in lock-step down V; on each scan line
the two rows are merged horizontally while maintaining a per-source "inside" state toggle:

1. **Shortcut paths first** (the cheap wins): if either region is empty, or their bboxes don't intersect, the
   result is determined without scanning (Sect=empty, Union=the non-empty one, etc). A rectangular region is
   expanded into a "fake" two-point region from its bbox (PtrBaseA/B point at a Scratch expansion) so the scanner
   sees a uniform inversion-point stream regardless of rect/non-rect.
2. **Vertical merge**: NextA/NextB track the next V in each source; Vert advances to min(NextA,NextB); the row(s) at
   that V are merged; a source not changing at this V keeps its current horizontal profile.
3. **Horizontal merge per row** (RgnScan core): walk Src1 and Src2 H-streams in ascending order; State1/State2
   toggle as each source's enter/exit H is consumed; the OUTPUT inside-bit = `Op(State1, State2)` where
   Op ∈ {AND (Sect), OR (Union), A AND NOT B (Diff), XOR (Xor)}; emit an output inversion point whenever the
   combined inside-bit CHANGES. Next1/Next2/OldRight track the merge frontier.
4. The merged inversion points accumulate into a Scratch buffer (5 indexed parts: ScanA..OutScan), then the same
   PACK stage as region_scanconvert produces the final coalesced region (so output is minimal: coalesced rows,
   tight bbox, sorted, double-MaxInt).

The five-way decision (which Op) is the ONLY difference between SectRgn/UnionRgn/DiffRgn/XorRgn — they share the
scanner; this is the region analog of the four raster-ops sharing the slab kernel.

## DATA MODEL

ZP (rgndefs.equs RgnOp/Scan set): `Op` (the combiner selector); `BufHandle`/`BufPtr`/`ListPtr`/`ListMax` (output
inversion list); `NextA`/`NextB`/`Vert` (vertical frontier); `PtrBaseA`/`PtrA`/`PtrBaseB`/`PtrB` (the two source
streams — base is the region OR Scratch for a rect); `ScratchHandle`/`Scratch` + 5 indexes (ScanA/B/C/TempScan/
OutScan work area); `SrcBase1`/`Src1`/`Src2`/`Dst` (the scan routine's inputs); `Next1`/`Next2`/`State1`/`State2`/
`OldRight` (the horizontal merge state — these overlay End2Regions DP that isn't used until drawing). Inputs:
RgnHandleA, RgnHandleB; output: RgnHandleA (in place) or a result handle.

## INVARIANTS

- A rectangular source (size==10) is expanded into a synthetic 2-row inversion stream from its bbox so the scanner
  is uniform — the rect fast-path of qd_region_model is honored at INPUT here.
- State toggles are per-source; the output emits a point only when Op(State1,State2) FLIPS — this guarantees the
  output is already coalesced (no redundant points) before Pack.
- Op is the sole parameter distinguishing the four toolbox calls; the merge is otherwise identical (the
  shared-scanner invariant — changing one Op must not perturb the others).
- Bbox shortcut: non-intersecting bboxes => the result is computed without scanning (Sect empty; Union/Xor =
  concatenation; Diff = A). Empty-source shortcuts likewise.
- The Scratch work area's 5 parts are disjoint indexes into ONE handle (ScanA..OutScan) — a bounded fixed
  partition; overflow grows the handle.

## EVIDENCE

rgndefs.equs documents the RgnOp/RgnScan variable block in detail ("Op operation used in SectRgn… A new handle is
allocated for an inversion point list… NextA and NextB keep track of the vertical scan line… PtrBaseA is either
RgnPtrA or Scratch, the latter if the region is rectangular (in which case we create a fake expanded region from
the bounding box)… State1/State2 state toggle for 1st/2nd scan source… These variables use space in the region
equates not used until drawing occurs"). CallTable.asm exports SectRgn/UnionRgn/DiffRgn/XorRgn as four FPT slots.
The 5-part Scratch (ScanA/ScanB/ScanC/TempScan/OutScan) and SrcBase1/Src1/Src2/Dst confirm the merge topology.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II rgndefs (RGNOP/RGNSCAN/SECTRGN) — QuickDraw II team; Konstantin + Dave (Feb-Mar 1989).
(c) Apple 1985-1989. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — spec-only; cciigs-C on demand

A `graphics/region_boolean.c` with one `rgn_scan(A, B, op, out)` parameterized merge + the bbox/empty shortcuts,
sharing the packer with region_scanconvert. spec-only first.

---
