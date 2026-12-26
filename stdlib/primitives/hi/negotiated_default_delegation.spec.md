# prim.hi.negotiated_default_delegation — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.negotiated_default_delegation`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Control Manager). No Apple code copied.
> ROLE: The manager/defproc negotiated-default protocol. Before running a built-in behavior, the Control Manager sends the message to the control's own definition procedure (CMDispatch) and inspects the RETURN WORD: nonzero = "the defproc handled it, skip my default"; zero = "the defproc declined, run my built-in fallback." The decision is made purely from the defproc's returned value — there is no side flag. Because each stage of an interaction is negotiated independently, a custom CDEF can override any single step (compute the drag rect, set up the drag, perform the whole drag, reposition) and INHERIT the manager's stock behavior for every step it declines. A do-nothing defproc (returns 0 to everything) gets the complete standard tracking machinery for free.

## ALGORITHM
The pattern is one three-instruction idiom repeated at every delegation point: load the message/task in X, `jsr CMDispatch` (which returns the defproc's result word in A/X), then branch on that word — `tax; bne <skip-default>` (or `cmp #0; beq <default>`). Nonzero routes past the manager's built-in fallback; zero falls through into it.

TrackControl's indicator path threads four negotiations in sequence:
1. `dragCntl` (task 7) — ask the defproc to perform the entire indicator drag itself. Save the return, `cmp #0; beq @NotSuper`; if nonzero AND the control is a super control (CtlProc+2 high bit set), promote the returned high word to the reported part code (RetCode). Then `pla; bne exit`: nonzero → the defproc did the whole drag, done. Zero → fall through to the manager's default drag sequence.
2. `thumbCntl` (task 6, "setup for dragging") — `tax; bne call_drag`: nonzero → the defproc set up the drag parameters, skip the manager's `setup_drag`; zero → `jsr setup_drag` (manager default) first.
3. The manager then runs `get_dragrect` + `_DragRect` (the gray-outline track) and computes the deltas.
4. `posCntl` (task 5, "dragging complete with delta") via CMDispatch2 — `tax; bne exit1`: nonzero → the defproc repositioned/redrew itself, skip; zero → `jsr reposition` (manager default). Either way it finishes at `exit1 → do_action`.

get_dragrect is the same shape one level down: send `calcCRect` (task 1, "compute the drag RECT"); `tax; bne exit` — nonzero → the defproc filled in the drag rect itself; zero → the manager's built-in fallback dereferences the control and copies CtlRect (whole control) or Thumb (indicator, selected by the param+2 high bit) into drag_rect.

## DATA MODEL
- MESSAGE/TASK code (X on entry to CMDispatch): the defproc verb. Relevant negotiated verbs are `calcCRect`=1, `posCntl`=5, `thumbCntl`=6, `dragCntl`=7 (equates.asm); `autoTrack`=8 is the action callback used elsewhere. The full space runs drawCntl(0)..autoTrack(8)+.
- CMDispatch contract: IN {X = task, Ctlptr = control pointer, A = param, Y = param+2}; OUT {A = low word of returned value, X = high word}. The returned WORD is the negotiation channel.
- RETURN-WORD polarity: 0 = DECLINE (manager runs its default); nonzero = OVERRIDE (defproc handled this step). For the `dragCntl` super-control case the nonzero high word (X) doubles as a refined part code written to RetCode.
- Manager-owned fallbacks (invoked only on a 0 return): `setup_drag`, `reposition`, and get_dragrect's CtlRect/Thumb copy — each a self-contained default implementation of that step.

## INVARIANTS
- ZERO-DECLINES / NONZERO-OVERRIDES, UNIFORM POLARITY: every delegation point tests the defproc's return word with the same idiom (`tax; bne` or `cmp #0; beq`) and the same meaning — 0 means "run the built-in default," nonzero means "the defproc already did it." No message inverts this. [channel: internal — defproc return word drives manager control flow]
- RETURN-WORD IS THE ONLY CHANNEL: the default-vs-delegate choice is made solely from CMDispatch's A/X result (contract OUT a=low/x=high); the manager consults no defproc-set global, no dirty flag, and no separate handled bit. [channel: internal (ABI return register)]
- PER-STEP INDEPENDENT DELEGATION: an interaction is decomposed into separately negotiated stages (calcCRect drag-rect, thumbCntl setup, dragCntl whole-drag, posCntl reposition); a defproc may override any subset and inherit the manager default for the rest — it is not all-or-nothing. [channel: internal]
- SELF-CONTAINED DEFAULT PER STEP: each declined stage has a complete manager-owned fallback (setup_drag / get_dragrect CtlRect|Thumb copy / reposition), so a control whose defproc returns 0 for everything still tracks and drags correctly with zero custom code. [channel: side-effect — visual drag / control state]
- SUPER-CONTROL PART-CODE FEEDBACK: on `dragCntl`, a nonzero return from a super control additionally promotes the returned high word to the reported part code (RetCode) before deciding done-vs-default. [channel: side-effect (RetCode output)]

## IMPROVEMENT
none

## EVIDENCE
ControlMgr.asm (GSToolbox/ControlMgr): `CMDispatch` PROC EXPORT (L4297) with the header contract "OUT: a = low word of returned value / x = high word of returned value" (L4271-4272) and the super/standard/custom routing (RealCMDispatcher L4316, standardDispatch L4366). `TrackControl` PROC (L3204): the `indicator` path (L3288) sends `dragCntl` via CMDispatch (L3292-3293), `cmp #0; beq @NotSuper` (L3295-3296), super-bit RetCode promotion (L3297-3300), `pla; bne exit` (L3301-3302); the default drag sequence sends `thumbCntl` (L3310-3311) with `tax; bne call_drag` else `jsr setup_drag` (L3312-3315); after `_DragRect` it sends `posCntl` via CMDispatch2 (L3345-3346) with `tax; bne exit1` else `jsr reposition` (L3347-3350), finishing at `exit1 jsr do_action` (L3352). `get_dragrect` PROC (L4068): sends `calcCRect` via CMDispatch (L4088-4089), `tax; bne exit` (L4090-4091), else copies CtlRect/Thumb into drag_rect (L4096-4112). Message/task equates: `drawCntl`=0, `calcCRect`=1, `posCntl`=5, `thumbCntl`=6, `dragCntl`=7, `autoTrack`=8 (equates.asm L265-273; calcCRect/autoTrack also CtlCustomEqus.asm L81/L88). (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (GSToolbox/ControlMgr/ControlMgr.asm; equates.asm). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Steven Glass is credited in the CMDispatch change history (L4277-4291). Cross-refs: `prim.hi.polymorphic_defproc_ref_resolve` (how CMDispatch resolves the defproc reference before the call), `prim.hi.control_track_loop` (the tracking loop this protocol brackets), `prim.system.sentinel_action_callback_ladder` (the sibling 0/-1 sentinel scheme for the action callback), `prim.system.plugin_declared_record_size` (the same "ask the defproc, then act" delegation applied to instance size).
