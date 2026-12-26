# prim.hi.self_track_sentinel_partcode — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.self_track_sentinel_partcode`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Control Manager: grow-box CDEF + TrackControl). No Apple code copied.
> ROLE: A CDEF hit-test that declares "I will track myself" purely through the part code it returns. The grow-box definition proc, on the testCntl (hit-test) message, returns a SENTINEL part code with the high bit set (`$80`) — instead of its ordinary `GROW_PART` (10) — when the control record's low `ctlFlag` bit marks it self-sizing/resizable. Because the Control Manager treats ANY part code whose bit 7 is set as an "indicator" (drag-tracked, not click-tracked), returning `$80` coerces `TrackControl` into its indicator branch, which dispatches the CDEF's OWN drag routine (`dragCntl` -> `track_grow`, i.e. GrowWindow + SizeWindow) rather than the default highlight-and-select loop. One byte, returned from a hit test, reroutes the manager's entire tracking policy to the control itself.

## ALGORITHM
The CDEF hit test opts into self-tracking by setting bit 7 of its returned part code; the manager keys on that bit.
1. `test_grow` (grow CDEF, dispatch `grow_tasks[2]` = testCntl): read `ctlFlag`, `and #$0001`; if the self-sizing bit is set, load `#$80` ("return a value that will force us to do the tracking") and `rts`; otherwise (`NeverMind`) load `#GROW_PART` (=10) and `rts`.
2. `testpart` (Control Manager, shared subroutine): gate on active + visible + point-in-`CtlRect`, then `ldx #testCntl / jsr CMDispatch2` — the CDEF's returned part code (the `$80` sentinel or `$0A`) comes back in A. `FindControl` and `TestControl` both call `testpart` and hand the RAW part code to the application.
3. `TrackControl`: `jsr testpart` to fetch the starting part, then `ck_indic: tax / and #$0080 / bne indicator` — if bit 7 is set the part is an "indicator" and control takes the "different tracking method" branch. `indicator:` stores the part code as `RetCode` and does `ldx #dragCntl / jsr CMDispatch`, invoking the CDEF's own drag = `grow_tasks[7]` = `track_grow`, which sizes the owning window itself. Part codes with bit 7 clear (the ordinary `GROW_PART`) instead fall into the default click-track loop (`track_loop` -> `ckhit` / highlight / action proc).
4. `track_grow` (the self-track worker): zero the origin, read the window's port rect, read the mouse in global coords, pull the minimum size from `ctlData` (defaults y=50 / x=130), call `_GrowWindow` then `_SizeWindow` on the `ctlOwner` window, restore the origin, and return the part code in A with X = not-aborted.

## DATA MODEL
- Part-code byte: **bit 7 (`$80`) = "indicator / self-track" flag**; the low bits are the part id. `$80` = a pure sentinel (no part id, no ordinary meaning); `GROW_PART` (`$0A`) = an ordinary grow-box hit that wants default handling.
- `ctlFlag` (NewCtlRecord.ctlFlag): **bit 0 = the grow control is self-sizing/resizable** — the single input that drives the sentinel. That bit-0 meaning is a functional label INFERRED from `test_grow`'s bare `and #$0001`; no named source equate christens the grow box's ctlFlag bit 0. `ctlFlag` is a **1-BYTE** field: bits 0-6 = type-/family-specific flags (the radio-button family mask is `family` = `$007F`), bit 7 = `ctlInVis` (invisible, `$0080`). The super-control bit is NOT in `ctlFlag` — it lives in bit 31 of the packed control-type long `ctlProc` (e.g. `growProc` = `$08000000`, super bit `$80000000`), which the manager tests separately via `ldy #ctlProc+2 / bpl`.
- CDEF dispatch tables (`grow_tasks`): index-by-message word tables; the two relevant slots are `testCntl` (2) -> `test_grow` and `dragCntl` (7) -> `track_grow`. Message equates: `testCntl equ 2`, `dragCntl equ thumbCntl+1` (=7), `GROW_PART equ 10`.
- `track_grow` inputs: `ctlData` word0 = minimum y (0 -> default 50), `ctlData`+2 = minimum x (0 -> default 130); `ctlOwner` (long) = the owning window pointer pushed to `_GrowWindow`/`_SizeWindow`.

## INVARIANTS
- HIGH-BIT PART CODE == SELF-TRACK DIRECTIVE: `TrackControl` treats any hit-test part code with bit 7 set (`and #$0080`) as an indicator and routes it to the CDEF's own drag (`dragCntl`), never the default click-track loop; `test_grow` returns `$80` precisely to opt into that route. The tracking policy is selected by one bit of the returned part code, not by control type. [channel: internal (part-code convention -> tracking dispatch)]
- FLAG-GATED SENTINEL: the sentinel is emitted ONLY when `ctlFlag` bit 0 (self-sizing) is set; otherwise the CDEF returns its ordinary `GROW_PART` and the manager does default handling. The self-track behavior is data-driven off one control-record flag bit, so the same CDEF serves both a passive grow icon and an active self-sizing box. [channel: input (ctlFlag) -> output (part code)]
- SENTINEL PROPAGATES UNCHANGED THROUGH FindControl/TestControl: `testpart` returns the CDEF's raw part code to the application, so the very `$80` the manager later keys on is what the app receives and hands back to `TrackControl`. One part-code value simultaneously carries the app-visible "where was the hit" answer and the internal "who tracks it" directive. [channel: side-effect (returned part code)]
- SELF-TRACK OWNS THE WINDOW RESIZE: once the sentinel fires, `track_grow` performs the entire GrowWindow + SizeWindow (global coords, zero origin, minimum size from `ctlData`) itself and reports completion via A/X, bypassing the manager's own drag-rect / thumb / reposition machinery. The manager contributes only the routing decision. [channel: side-effect (window geometry)]

## IMPROVEMENT
none

## EVIDENCE
- ControlMgr `defprocs.asm`, LABEL `test_grow` (proc EXPORT): `ldy #NewCtlRecord.ctlFlag; lda [ctlPtr],y; and #$0001; beq NeverMind; lda #$80` with the in-source comment "return a value that will force us to do the tracking", then `rts`; `NeverMind: lda #GROW_PART` ("Must be hit to get this far.") `rts`.
- ControlMgr `defprocs.asm`, LABEL `grow_proc` / table `grow_tasks`: `DC.W test_grow` at slot 2 ("Common hit test routine"), `DC.W track_grow` at slot 7 ("Drag the indicator"); dispatch is `asl a / tax / jmp (grow_tasks,x)`.
- ControlMgr `ControlMgr.asm`, LABEL `TrackControl` (PROC): `jsr testpart; sta <match; ... ck_indic: tax; and #$0080` ("Is the part an indicator?") `; bne indicator` ("If yes, different tracking method"); `indicator: stx <RetCode; ... ldx #dragCntl; jsr CMDispatch` (invokes the CDEF drag = `track_grow`).
- ControlMgr `ControlMgr.asm`, LABEL `testpart` (ENTRY testpart): active/visible/`CtlRect` gate, then `ldx #testCntl; jsr CMDispatch2` returns the CDEF part code; consumed by LABEL `FindControl` (`lop1: jsr testpart; sta <RetPart`) and LABEL `TestControl` (`jsr testpart; sta <RetPart`).
- ControlMgr `equates.asm`: `testCntl equ calcCRect+1` (=2), `dragCntl equ thumbCntl+1` (=7), `GROW_PART equ 10`.
- ControlMgr `CtlCustomEqus.asm` (NewCtlRecord): `ctlFlag ds.b 1` (a single byte) and `ctlProc ds.l 1` (a long); `family equ $007F` (radio-button family mask, bits 0-6) and `ctlInVis equ $0080` (bit 7 = invisible) both scope `ctlFlag`, while the packed control types (`growProc equ $08000000`, etc.) live in `ctlProc`. The super-control bit is bit 31 of `ctlProc`, which `TrackControl`'s indicator branch (LABEL `indicator`) probes via `ldy #ctlProc+2 / bpl @NotSuper` — confirming that bit is carried in `ctlProc`, not `ctlFlag`.
- ControlMgr `defprocs.asm`, LABEL `track_grow` (proc): reads `ctlData` minimums (defaults `#50` y / `#130` x), `_GrowWindow` + `_SizeWindow` on the `ctlOwner` window (via `PushWindowPtr`), returns the part code in A with X = not-aborted.
(All labels source-verified against the GS/OS 6.0.1 Control Manager source; the CR-terminated source is trusted by LABEL, not by line number.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (ControlMgr: `defprocs.asm` grow-box CDEF `test_grow`/`track_grow` + `ControlMgr.asm` `TrackControl`/`testpart`/`FindControl`/`TestControl`). Apple 1988-92. occ. 1 (the sentinel part-code self-track convention that a hit test uses to hand tracking back to its own CDEF). Cross-refs: `track_grow` (the self-track worker the sentinel routes to), `testpart` (the shared CDEF hit-test dispatch), the general Control-Manager "indicator" (bit-7) part-code convention.
