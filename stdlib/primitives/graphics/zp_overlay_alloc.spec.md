# prim.graphics.zp_overlay_alloc — CANONICAL SPEC (the time-disjoint overlapping zero-page region allocation)

**CANONICAL PRIMITIVE:** `prim.graphics.zp_overlay_alloc`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S distillation of GS/OS 6.0.1 QuickDraw II region.equs / slice.equs / slab.equs / rgndefs.equs / line.equs /
> conics.equs (the chained `equ X+n` direct-page layout with DELIBERATELY OVERLAPPING phases). Owned-redrawn. A
> structural idiom, not a routine: QD packs its many transient working sets into ONE scarce direct page by
> TIME-DISJOINT overlay — variables used by phase A reuse the same DP bytes as phase B's variables, because A and B
> never run simultaneously. NET-NEW (a graphics-domain structural primitive; a memory-discipline pattern).

## ALGORITHM / DISCIPLINE (language-neutral, owned-redrawn)

Direct page on the 65816 is 256 precious bytes (fastest addressing). QuickDraw needs far more than 256 bytes of
working variables across its phases (port state, region build, region scan, region clip-walk, line edges, oval
math, blit slices). The discipline:

1. **Chained sequential allocation**: each equate is `Field equ PrevField + sizeof(PrevField)` so a contiguous
   block is laid out with no gaps and no hand-counted offsets (move a field and everything after shifts
   automatically). Markers (EndOfGlobals, EndOfRegions, End1Regions, End2Regions, EndOfRect, EndofSlab) name
   phase boundaries.
2. **Time-disjoint OVERLAY**: a later phase's block is anchored at an EARLIER phase's end marker that is no longer
   live. E.g. the Region-Operation/Scan variables (`Next1 equ End2Regions`, `State1`, `State2`, `OldRight`)
   explicitly reuse "space in the region equates not used until drawing occurs." The Put/Map, Pack/Sort/Cull, and
   RgnOp/Scan sets are THREE distinct overlays at `EndOfRgnRect` (iptr/jptr/MinH… vs ListPtr/ListMax/NextA… vs
   OLeftEdge/ORightEdge…). The text routines share End1Regions space. SetBufStuff/ForcedFont overlay RgnHandleA.
3. **Documented liveness contract**: each overlay block's header states WHEN its bytes are free ("Here is where it
   is safe for the text routines to share the space", "this zp space that is not used until after any rgndef call
   are complete", "These variables use space in the region equates not used until drawing occurs"). The overlay is
   SOUND only because the liveness windows are disjoint — the contract is the proof.

## DATA MODEL

The QD direct page: a chain of `equ`-defined fields with phase boundary markers (EndOfGlobals @ ~$ , EndOfRegions,
EndOfRect, EndofSlab, EndOfLines, …) and multiple overlay anchors (EndOfRgnRect, End1Regions, End2Regions,
EndOfGlobals). The mapping table (which phase owns which byte range when) IS the model. core.globals1/2 define the
persistent globals (PortSCB..EndOfGlobals); the rest overlay transiently.

## INVARIANTS

- An overlay is SOUND iff the two phases sharing the bytes have DISJOINT liveness windows — re-entrancy or a phase
  that outlives its window into another's corrupts state. This is the load-bearing (and fragile) contract; every
  overlay carries a documented liveness comment that is the proof obligation.
- Chained `equ +size` means a field's size change ripples — never hand-write an absolute DP offset (the chain is
  the single source of truth).
- The persistent globals (PortSCB..EndOfGlobals) are NEVER overlaid; only the transient working sets share.
- Phase markers (EndOfX) are the only legal overlay anchors — anchoring mid-block aliases live data.
- The "be careful with the addressing mode" page-3 note (DirtyDPFlags region): some QD state lives BELOW the DP
  base and needs `<addr,x` with a 512 bias — an overlay-adjacent addressing fence.

## EVIDENCE

region.equs: "Init and Seek Rgn start using RgnPtr… The Text routines can call SetUpPortRegions, use the space
needed by Init and Seek Rgn until these are called", "End2Regions equ StatePtrC ; Here is where rgndefs starts
using this zp space that is not used until after any rgndef call are complete", the NewTBHeight/ForcedFont overlay
of RgnHandleA. rgndefs.equs: three overlapping sets at EndOfRgnRect (Index/SrcY… vs iptr/jptr… vs OLeftEdge…) +
"Next1 equ End2Regions ; … These variables use space in the region equates not used until drawing occurs". slice/
slab/line/rect equs chain off EndofRect/EndofSlab/EndOfRegions. The THeight/TWidth "change in equates from what is
in ROM to get these four back on zero page" note.

## PROVENANCE

GS/OS 6.0.1 QuickDraw II *.equs — QuickDraw II team; GAB/Gary/Bennet (DP layout), Konstantin + Dave (rgndefs
overlays). (c) Apple 1985-1989. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — spec-only (a discipline + the liveness map)

Not code; the deliverable is the overlay/liveness MAP (which phase owns which DP range when) + the chained-equ
discipline. A modern owned QD on a target with more zero-page/registers may FLATTEN the overlays (the liveness
contract becomes moot) — but the map documents WHY the original is correct and what an owned port must preserve if
it keeps the tight DP. spec-only.

---
