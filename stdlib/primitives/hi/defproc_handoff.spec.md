# prim.hi.defproc_handoff — CANONICAL SPEC (the manager-side definition-procedure HANDOFF)

**CANONICAL PRIMITIVE:** `prim.hi.defproc_handoff`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation of the GS/OS 6.0.1 Window Manager windmgr.asm dispatch.
> The DUAL of `prim.hi.defproc_dispatch` (which is the defproc-side switch); this is the manager-EXTERNAL
> handoff that REACHES the switch — the precise interception point. Cross-manager MERGE-candidate
> (ControlMgr CallCtlDefProc + MenuMgr MDEF call do the identical thing with a different frame).

## ALGORITHM (language-neutral, owned-redrawn)

A toolbox manager realizes a per-object behavior by handing control to that object's OWN definition procedure, whose address lives in a FIELD OF THE OBJECT RECORD (not a static table). The handoff is four steps: (1) LOAD the defproc handle/pointer from the object record at a fixed field offset (WindMgr: wDefProc at window+wPort+170); (2) MARSHAL a fixed pascal-ABI parameter frame onto the stack — result space, the manager-globals pointer, the operation/message word, the object pointer, and the message-specific param pointer; (3) TRANSFER through the loaded address (JSL via a longCall trampoline so a 24-bit handle target works); (4) UNWIND — pull the result word (x/a) and the carry/Y errcode the defproc left. The manager stays class-agnostic: it knows the FRAME and the RESULT shape, never the per-class behavior.

## DATA MODEL

object record with a defproc-pointer field at a known offset; a manager-globals direct-page record holding marshalling scratch; the pascal frame {resultLONG, globalsLONG, opWORD, objLONG, paramLONG}.

## INVARIANTS

- the handoff frame layout is FROZEN — it is the ABI between manager and any defproc, so a custom/replacement defproc MUST honor it (additive-never-subtractive on the frame).
- the manager restores its own port/state around the call (save_port/restore_port bracket).
- the result word is fully-formed for BOTH bit-0 (Pascal) and bit-15 (C) boolean callers (23-Jul-88 fix).
- re-pointing the loaded handle is BEHAVIOR-TRANSPARENT iff the replacement honors the frame + result contract — THIS is what makes a skin a look-only runtime-patch.

## EVIDENCE

windmgr.asm dispatch/dispatch2 is the literal four-step handoff; callProc/callProc2 builds a wCallDefProc proc-list then funnels through the SAME dispatch; the dummy wmgr_wind record is seeded with docDefProc so even the manager's pseudo-window is driven through the handoff.

## PROVENANCE

GS/OS 6.0.1 Window Manager v3.2 windmgr.asm dispatch/dispatch2/callProc — Dan Oliver. (c) Apple 1986-1992. occ. 1. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the bridge entry point a skin re-points to interpose a draw-only skin (drawCntl(0)-only), tail-forwarding every other message untouched. The cross-manager merge (ControlMgr/MenuMgr handoff) is the parameterized-frame fold.
