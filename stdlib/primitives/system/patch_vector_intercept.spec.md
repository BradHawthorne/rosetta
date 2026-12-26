# prim.patch.vector_intercept — CANONICAL SPEC (save-then-install a raw RAM/firmware vector + chain to original)

**CANONICAL PRIMITIVE:** `prim.patch.vector_intercept`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Tool.Setup vector patches (GSToolbox/Patch). Owned-redrawn.
> Sibling of `prim.patch.fpt_overlay` (FPT registry) but for a raw RAM/firmware VECTOR.

## ALGORITHM (language-neutral)

Patch a single low-level RAM/softswitch/firmware vector additively: capture the original target into a save cell FIRST, install our address (interrupt-safe when the vector is async — bracketed php/sei..plp), and have our code chain to / restore the saved original. The general form of FixSysBeep (BellVector), the $E10094 ToBram patch, and CtlBootInit's LLToolboxVector replacement (which then table-dispatches: own a few messages, fall through to OrigLLToolboxVector for the rest).

## DATA MODEL

a global vector cell (a long pointer the firmware/OS jsl/jml's through); an Orig<Name>Vector save cell; our handler (often a dispatch root with a jmp(table,x) that defaults to the saved original).

## INVARIANTS

- capture the original BEFORE overwrite (revert-hygiene).
- interrupt-safe edit (php/sei .. plp) for async vectors.
- the handler chains to / can restore the saved original.
- dispatch-root form: own selected cases, default to the original.

## EVIDENCE

Patch3/install.asm (FixSysBeep: save BellVector -> install NewSysBeep), Patch3/ControlMgr.pch (CtlBootInit/MyLLToolboxVector: save LLToolboxVector, jmp(LLTable,x) dispatch, default OrigLLToolboxVector), Setup/setup.asm (DoCommonPatches: $E10094 ToBram patch under sei).

## PROVENANCE

GS/OS 6.0.1 GSToolbox/Patch — Dave Lyons (DAL); Steven Glass (framework). (c) Apple 1986-1992. occ. many. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: stays delegated until the heap-delta oracle channel + a silicon-reverify mark (rule 5) cover the system-wide vector.

---
