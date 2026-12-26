# prim.hi.invalidate_self_defer_redraw — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.invalidate_self_defer_redraw`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Control Manager, Static Text control defproc). No Apple code copied.
> ROLE: The retained-mode "don't draw now, mark dirty" reflex for a widget defproc. When a control receives a message that its APPEARANCE (not its geometry) may have changed — here `ctlWinStateChange`, fired when the owning window activates/inactivates — the defproc does NOT repaint inline. It InvalRects its OWN `ctlRect` into the window's updateRgn and returns, so the pixels are regenerated exactly once by the normal window-update cycle (the update event → BeginUpdate/visRgn-swap → do_draw path). Repaint policy and repaint mechanism are decoupled: the state-change handler only decides "I am now stale"; the update machinery decides "when and clipped to what" to redraw.

## ALGORITHM
The static-text defproc entry (`StatTextProc`) range-checks the incoming message code against `ctlWinStateChange+1` (20): in-range codes (`blt ShiftIt`, i.e. 19 and below) index `ActionTable` directly, while any out-of-range code falls through to `lda #6`, forcing it to slot 6 = `do_nothing` (a null-event handler that returns 0/0) rather than to `ctlWinStateChange`. It then dispatches with `asl a / tax / jsr (ActionTable,x)`. Slot 19 of `ActionTable` routes `ctlWinStateChange` to `do_ChangeState`.

`do_ChangeState` runs entirely from the already-locked, already-dereferenced control-record pointer (`CtlPtr`, set up once on defproc entry):
1. Load the control's flag word: `ldy #NewCtlRecord.ctlFlag / lda [<CtlPtr],y`.
2. `and #fTextCanDim` — gate on the "this control's look depends on active state" bit ($0008). If clear, fall straight to `@exit` (no invalidation, no draw).
3. If set, build a 24-bit pointer to the control's OWN bounds field: `lda <ctlPtr / clc / adc #NewCtlRecord.ctlRect / tax` (low word, offset added) and `lda <ctlPtr+2 / adc #0` (high word, carry-propagated). Push it high-word-then-low (`pha / phx`) and call `_InvalRect`. The Window Manager unions that rect (local coordinates) into the current window's updateRgn.
4. `@exit`: return `a=0, x=0` — the defproc's "nothing to report" result, whether or not anything was invalidated.

No pixels are touched here. The actual dim rendering is a SEPARATE concern in `do_draw`: its `CleanUp` tail, when invoked with a NEGATIVE draw-parameter high word (`lda <ctlParam+2 / bpl @noDim` — a sign-bit test; Apple's caller passes $FFFF) and `fTextCanDim` set, does `_SetPenMask` (a 50% checkerboard `$55,$aa,…`) then `_FillRect` with a white pattern over the same `ctlRect`. So the state change only schedules that draw; the update cycle performs it.

## DATA MODEL
- `CtlPtr` (LONG, DP): pointer to the control record, dereferenced and locked once at `StatTextProc` entry (locked for every message except `recSize`); stable for the duration of `do_ChangeState`.
- `NewCtlRecord.ctlFlag` (word in the record): carries `fTextCanDim` ($0008) — the per-control opt-in that this widget's appearance is active-state dependent.
- `NewCtlRecord.ctlRect` (rect embedded in the record, local/port coordinates): the widget's own bounds; the exact and only region invalidated.
- `ActionTable`: the defproc's 20-entry message jump table; index 19 = `do_ChangeState` = `ctlWinStateChange`.
- The window's updateRgn (owned by the Window Manager, mutated only indirectly via `_InvalRect`): the dirty-region accumulator this primitive feeds.

## INVARIANTS
- NO INLINE DRAW ON STATE CHANGE: the handler never issues a QuickDraw drawing call; its sole effect is to enlarge the window's updateRgn. The visible dim/undim is deferred to the next `do_draw` (update-event) pass. [channel: side-effect (updateRgn) — explicitly NOT HW-bus / not screen]
- OPT-IN GATED ON fTextCanDim: only a control whose look depends on active state ($0008 set) invalidates; otherwise the handler is a pure no-op that returns 0/0. This preserves the pre-6.0 behavior (static text that looks identical active vs inactive simply ignores the message). [channel: input (ctlFlag) → control flow]
- SELF-BOUNDED INVALIDATION: it marks exactly its OWN `ctlRect` (built as `ctlPtr + offsetof(ctlRect)`), in the port's local coordinates that `InvalRect` expects — never a wider or a foreign region. [channel: side-effect (scoped to the control's bounds)]
- IDEMPOTENT / DRAW-ONCE: because the redraw is coalesced into the updateRgn, repeated `ctlWinStateChange` messages just re-union the same rect (harmless), and the eventual repaint happens once, clipped to the accumulated damage, via the normal update bracket. [channel: internal]
- FIXED DEFPROC RESULT: `do_ChangeState` always returns `a=0, x=0` up through `StatTextProc`'s `ReturnValue`, satisfying the Control Manager's "message handled, no value" contract regardless of the gate outcome. [channel: output (defproc return value)]

## IMPROVEMENT
none

## EVIDENCE
`StatTextProc.asm` (GSToolbox\ControlMgr): `do_ChangeState PROC` (added 1-Dec-91 DAL) — `ldy #NewCtlRecord.ctlFlag / lda [<CtlPtr],y / and #fTextCanDim / beq @exit`; the pointer build `lda <ctlPtr / clc / adc #NewCtlRecord.ctlRect / tax` + `lda <ctlPtr+2 / adc #0 / pha / phx / _InvalRect`; `@exit lda #0 / tax / rts`. Equate `fTextCanDim equ $0008`. Dispatch: `StatTextProc` `cmp #ctlWinStateChange+1 / blt ShiftIt / lda #6 … asl a / tax / jsr (ActionTable,x)`, and `ActionTable` `DC.W do_ChangeState  19 ctlWinStateChange (1-Dec-91 DAL)`. The deferred draw it schedules: `do_draw`'s `CleanUp` — `lda <ctlParam+2 / bpl @noDim … and #fTextCanDim / beq @noDim / _SetPenMask (@dimmedMask $55,$aa,…) / _FillRect (@whitePatt)` over the same `ctlRect`. Header change log corroborates the arc: 28-Mar-89 "ctlWinStateChange … ignored since this control does not look any different active vs inactive"; 27-Oct-91 DAL adds `fTextCanDim` ("makes text dim when it goes inactive"); 1-Dec-91 DAL "When a Stat Text control with fTextCanDim gets a ctlChangeWinState message, it must invalidate itself." `_InvalRect` = Window Manager dirty-region API (see `prim.hi.dirty_region_invalidate`). Source-line-verified (CR-terminated file; cited by LABEL, not line number).

## PROVENANCE
GS/OS 6.0.1 Control Manager (Static Text control defproc, `StatTextProc.asm`, `do_ChangeState`). Apple 1988-92 (routine authored 1-Dec-91 by Dave Lyons atop Steven Glass's 1988-89 defproc). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured the Window-Manager-side dirty-region API and the Control-Manager-side activate-invalidate filter, but not the defproc-side "invalidate self, defer redraw" reflex). Cross-refs: `prim.hi.dirty_region_invalidate` (the InvalRect/updateRgn accumulation API this feeds), `prim.hi.deferred_activate_invalidate` (the Control-Manager-side counterpart that invalidates a window's control rects on activate rather than drawing them), `prim.hi.window_update_bracket` / `prim.hi.update_event_scan` / `prim.hi.update_visrgn_swap_bracket` (the machinery that turns the invalidation into the eventual clipped redraw).
