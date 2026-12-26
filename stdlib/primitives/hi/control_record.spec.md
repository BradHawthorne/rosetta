# prim.hi.control_record — CANONICAL SPEC (the standard 62-byte control-record model)

**CANONICAL PRIMITIVE:** `prim.hi.control_record`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation of the GS/OS 6.0.1 Control Manager equates.asm/SuperEquates.asm.
> The DATA MODEL half `prim.hi.cdef_dispatch` operates on; the frozen 62-byte legacy layout targeted by STATE-diff hashing.

## ALGORITHM / DATA MODEL (language-neutral, owned-redrawn)

A standard control is a heap record threaded into its window's control list. The canonical field layout (owned names; offsets re-derived, NOT copied):

```
CtlNext   (long)   next control in the window's list
CtlOwner  (long)   owning window/grafport
CtlRect   (8)      bounding rectangle (y1,x1,y2,x2 words)
CtlFlag   (byte)   class flags incl. the invisible bit (CTL_INVIS=$80)
CtlHilite (byte)   highlighted part / inactive marker (255 = inactive)
CtlValue  (word)   current value (within min..max)
CtlProc   (long)   handle/pointer to the CDEF (the dispatch target)
CtlAction (long)   action procedure
CtlData   (long)   class-private data
CtlRefCon (long)   caller's reference value
CtlColor  (long)   color-table pointer
Thumb     (8)      scroll-bar thumb rect (class-specific tail)
PageRegion(8)      scroll-bar page region (class-specific tail)
```

NormalCtlSize = CtlColor+4 is the base record; class-specific tails (Thumb/PageRegion for scroll bars; a title handle + embedded color table for super/template controls) extend it — which is why recSize(12) is class- and template-dependent. Part codes (BUTT_PART=2..THUMB_PART=129) and the per-class color-table sub-layouts are part of the model.

## INVARIANTS

- CtlProc is the single dispatch indirection — the manager NEVER hard-codes class behavior; everything routes through this handle.
- The base record through CtlColor+4 is a FROZEN contract surface: a skinned-vs-unskinned STATE-diff hashes these fields and asserts byte-identity (pixels may differ, record must not). A re-impl may not drop/reorder a field (additive-only; tails extend, the base is frozen).
- CtlHilite=255 => inactive (a sentinel, not a part code); CtlFlag.CTL_INVIS => draw skipped.
- CtlValue is constrained to [setParams min, max].

## EVIDENCE

The DSect 0 control-record block + the color-table/part-code/flag equates in equates.asm.

## PROVENANCE

GS/OS 6.0.1 Control Manager equates.asm/SuperEquates.asm — Steven Glass, David A. Lyons, Harry Yee. (c) Apple 1986-1991. occ. 1. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only; a Pascal/C record interface on demand. Pairs with `prim.hi.cdef_dispatch`.
