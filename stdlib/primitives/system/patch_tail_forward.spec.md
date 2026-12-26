# prim.patch.tail_forward — CANONICAL SPEC (additive wrapper: prologue then jml to the original floor entry)

**CANONICAL PRIMITIVE:** `prim.patch.tail_forward`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Tool.Setup ROM-patch wrappers (GSToolbox/Patch). Owned-redrawn.
> The asm realization of ADR-0007 'tail-call the real GS/OS defproc' (the drawCntl(0)-only bridge) and the
> ADR-0009 wrap-forward. MERGE-candidate with `prim.hi.defproc_dispatch` (the bridge field cites this mechanism).

## ALGORITHM (language-neutral)

The additive-wrapper idiom: a patch intercepts a call, does its own work in a prologue, then unconditionally jumps (jml) to the original (saved or hard ROM) entry point so the floor's behavior still runs. The wrapper ADDS, never replaces. Realizes additive-never-subtractive at the instruction level and is the construction that makes ADR-0007's skin look-only (the bridge tail-forwards every non-draw message untouched).

## DATA MODEL

an owned prologue + a saved/hard original entry address; the stack/registers are handed to the floor exactly as it expects.

## INVARIANTS

- always tail-jump to the floor (never swallow the call).
- stack/regs handed to the floor unmodified.
- save the original BEFORE overwrite when forwarding through a vector.
- the prologue is presentation/pre-process only — must not mutate the semantic state the floor relies on (for a draw-class wrap, ADR-0007 amend-A).

## EVIDENCE

Patch3/ControlMgr.pch (CtlStartUp jml $fd9100, CtlNewRes jml $fd91d6, HiliteControl jml $fd94aa 'original ... entry point in ROM'), Patch3/Locator.pch (TLShutDown jml $fe0342, MessageCenter jml $fdc13e).

## PROVENANCE

GS/OS 6.0.1 GSToolbox/Patch — Dave Lyons (DAL). (c) Apple 1986-1992. occ. many. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the mechanism the defproc bridge field cites.

---
