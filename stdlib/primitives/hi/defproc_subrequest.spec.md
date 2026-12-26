# prim.hi.defproc_subrequest — CANONICAL SPEC (extend-a-defproc-without-a-new-message: paired Set*/Get* sub-requests)

**CANONICAL PRIMITIVE:** `prim.hi.defproc_subrequest`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Window Manager wCallDefProc. Owned-redrawn.
> Functional-own (NOT skinned — tail-forwarded); the structural reason the look-only fence holds (wCallDefProc
> carries semantic state, wDraw carries pixels).

## ALGORITHM (language-neutral, owned-redrawn)

A defproc protocol reserves ONE generic message code (WindMgr: wCallDefProc=10) as an ESCAPE. Instead of adding a new top-level message every time the object grows a property, the manager packs a SECONDARY request number plus its args into a small proc-list record and sends the single escape message; the defproc switches a SECOND time on the secondary request. The request space is organized as paired accessors — a Set<X>/Get<X> pair per property (wSetOrgMask/wGetOrgMask, wSetMaxGrow/wGetMaxGrow, wSetScroll/wGetScroll, wSetPage/wGetPage, wSetOrigin/wGetOrigin, wSetDataSize/wGetDataSize, wSetZoomRect/wGetZoomRect, wSetTitle/wGetTitle, wSetColorTable/wGetColorTable, wSetFrameFlag/wGetFrameFlag, wSetInfoRefCon/wGetInfoRefCon, wSetInfoDraw/wGetInfoDraw) interleaved with action verbs (wZoomWindow, wStartDrawing/wStartMove/wStartGrow/wNewSize, wDrawInfo, wTask).

## DATA MODEL

the escape proc-list record {request#WORD, defProcID#WORD(0=this defproc), newParam(args)} (WindMgr: callProcList in the manager globals), passed by pointer as the escape message's param.

## INVARIANTS

- the secondary request space is FROZEN-AND-ADDITIVE — new properties append new Set/Get pairs, never renumber existing ones (the IN-PLACE extensibility guarantee).
- every Set has a Get (symmetric accessor invariant) so the property is round-trippable.
- defProcID=0 means 'this object's own defproc'; a non-zero ID targets a sub-defproc (the title/info-bar CDEFs).

## EVIDENCE

WindMgrEquates wCallDefProc + the 34-entry wSetOrgMask..wTask request enum; windmgr.asm callProc/callProc2 marshals exactly {request#, 0, newParam} into callProcList and dispatches wCallDefProc; WDefProc docCallDefProc is the secondary switch. The Set*/Get* pairing is visible in the enum ordering.

## PROVENANCE

GS/OS 6.0.1 WindMgr v3.2 WindMgrEquates.asm + windmgr.asm callProc + WDefProc.asm docCallDefProc — Dan Oliver; aux-info requests Dave Lyons (19-Jan-91). (c) Apple 1986-1993. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: an owned defproc emits/consumes the same proc-list. A skin/bridge MUST tail-forward wCallDefProc unchanged (it is functional, not presentational).

---
