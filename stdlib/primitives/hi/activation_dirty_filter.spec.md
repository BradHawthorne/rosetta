# prim.hi.activation_dirty_filter — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.activation_dirty_filter`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Window Manager, DoModalWindow modal event handler). No Apple code copied.
> ROLE: The activate/deactivate DIRTY FILTER — when a window gains or loses focus, walk its control list and mark for repaint ONLY the controls whose appearance actually depends on active state, deciding per-control from a control-TYPE policy (a "never-dims" nak-list + a static-text can-dim exception + a lineEdit target-only rule) and a window-level short-circuit (fCtlTie). Marking = `_InvalRect` of the control's bounds into the window's updateRgn; NOTHING is drawn here, so the repaint folds into the next update event. Turns "activation changed → repaint every control" into "repaint only the state-sensitive minority," eliminating activation flicker on static chrome.

## ALGORITHM
`doActivate` is one link in `DoModalWindow`'s ($640E) event-dispatch chain (doMouseDown → doMenuKey → doCutCopyPaste → **doActivate** → doUpdate). It first GUARDS: if the manager's cached event `code` is not `activateEvt`, it returns carry-SET (unhandled) and the chain falls through to doUpdate. On an activate event it saves the current port (`_GetPort`), reads the target window pointer from the event's `omessage` field, and `_SetPort`s to that window so all invalidation is scoped correctly. It reads the event's `omodifiers` low bit (the activeFlag: 1 = activating, 0 = deactivating); only when ACTIVATING does it additionally fetch and trampoline-call a registered menu-state proc (`_MWSetMenuProc` returns the current proc; a phk/pea/rtl thunk invokes it) to refresh menu enable state.

It then fetches the window's control-list head (`_GetWControls`) and applies the WINDOW-level short-circuit added 23-Mar-93: `_GetWFrame` and test `fCtlTie` ($0008) — if set, control state is independent of window state, so it invalidates NOTHING and exits. Otherwise it walks the singly-linked control list. Per control it dereferences the handle and reads the hi-word of the control's `ctlProc` (via `getCtlProc`, offset `octlProc+2`) as the TYPE discriminator (standard controls carry a pseudo-pointer like $8100…), then applies the filter cascade:

1. **Static text ($8100)** — read `oCtlFlag`; invalidate only if `fTextCanDim` ($0008) is set, else fall through to the nak scan (which skips it).
2. **Nak scan** — compare the type against the `@nak` table {$8100, $8900, $8D00, $87ff}; a match means "never needs invalidating on activation" → skip to the next control.
3. **LineEdit (`editLineControl`)** — invalidate only if this control is the window's TARGET (`octlMoreFlags` high bit set); a non-target line edit is skipped.
4. **Everything else** — invalidate.

To invalidate, it forms a pointer to the control's `octlRect` bounding rect and calls `_InvalRect`, unioning that rect into the window's updateRgn (then re-dereferences the control since the call may move memory). The walk advances via the control's next-link handle (offset 0 of the record) until the link is nil, then restores the saved port (`_SetPort`) and returns carry-CLEAR (handled). Back in `DoModalWindow`, if the caller did not request activate events (`mwWantActivate` clear) the event is fully absorbed and the loop fetches another; otherwise the activate is surfaced to the caller.

## DATA MODEL
- event record: `code` (manager-cached event code, compared to `activateEvt`); `omessage` (long — the window being (de)activated); `omodifiers` (word — low bit = activeFlag, 1 = activate / 0 = deactivate).
- window: `fCtlTie` bit ($0008) in the frame flags (read via `_GetWFrame`) = "control state independent of window state"; control-list head (via `_GetWControls`).
- control record: `ctlProc` hi-word (`octlProc+2`) = the type discriminator (defproc pseudo-pointer); `octlRect` = bounding rect fed to `_InvalRect`; `oCtlFlag` `fTextCanDim` ($0008) for static text; `octlMoreFlags` high bit = target flag (lineEdit selectivity); next-link handle at record offset 0.
- `@nak` table: `dc.w $8100,$8900,$8D00,$87ff` — control types whose appearance never changes with activation (walked back-to-front by `@naklook`).
- caller option: `mwWantActivate` — whether `DoModalWindow` surfaces the activate event after the filter runs, or absorbs it and loops.

## INVARIANTS
- INVALIDATE, NEVER DRAW: the filter only `_InvalRect`s the affected controls' rects into the window's updateRgn; no pixels are touched in this routine, so every activation repaint is deferred to the normal update-event cycle (draw-once). [channel: side-effect (updateRgn)]
- TYPE-KEYED NAK FILTER (base rule, NOT a biconditional): a `ctlProc` hi-word type in the nak set {$8100, $8900, $8D00, $87ff} is the BASE skip rule — these types are treated as never re-dimming on activation. Membership is one-directional, not iff: it is neither sufficient nor necessary for a skip. It is OVERRIDDEN by the static-text-dim exception (a $8100 whose `fTextCanDim` is set IS invalidated despite being in the nak set — checked before the nak scan; see below) and it is not REQUIRED for a skip (a non-target lineEdit is ALSO skipped though it is not in the nak set; see below). [channel: internal]
- STATIC-TEXT DIM EXCEPTION: static text ($8100) is invalidated ONLY when its `fTextCanDim` flag is set; a non-dimming static-text control is treated as nak (skipped). [channel: internal]
- LINEEDIT TARGET-ONLY: a lineEdit (`editLineControl`) is invalidated ONLY when it is the window's target (`octlMoreFlags` high bit set); non-target line edits are skipped. [channel: internal]
- fCtlTie SHORT-CIRCUIT: if the window's `fCtlTie` frame bit is set, control appearance is decoupled from window state and NOT ONE control is invalidated — the whole walk is skipped. [channel: internal]
- PORT-SCOPED: `_GetPort`/`_SetPort` bracket the walk, and `_SetPort`(target window) scopes every `_InvalRect` to the right window's updateRgn; the caller's port is restored on exit. [channel: side-effect (grafport)]
- EVENT-CODE GUARD: the routine acts only on `activateEvt`; any other `code` returns carry-SET so the DoModalWindow chain proceeds to doUpdate — the filter never steals a non-activate event. [channel: input (event code) → control-flow]
- ACTIVATE-ONLY MENU REFRESH: the registered menu-state proc is trampolined only when the activeFlag bit is set (gaining focus); deactivation skips it. [channel: side-effect (menu enable state)]

## IMPROVEMENT
none

## EVIDENCE
`GSToolbox/WindMgr/NewCalls.asm`. `DoModalWindow proc export` ($640E, "new call 22-Jan-91 DAL"): the dispatch chain `jsr doActivate` sits between `doCutCopyPaste` and `doUpdate`, with the post-filter `@didNotActivate` / `mwWantActivate` absorb-or-surface branch (added 20-May-91). `doActivate`: guard `lda code / cmp #activateEvt / beq @a / sec / rts`; `_GetPort` save then `_SetPort` to the window read from `omessage`; the `omodifiers` `lsr a / bcc @noMenuProc` activeFlag gate; the `_MWSetMenuProc` + phk/pea/rtl trampoline on activate; `@noMenuProc _GetWControls`; the fCtlTie short-circuit `_GetWFrame / and #$0008 / bne @exit` (comment "fCtlTie = 1 --> ctl state is independent of window state", added 23-Mar-93). `@loop`: nil-handle test `lda ctlHndl+1 / beq @exit`; `getCtlProc` reads `octlProc+2` hi-word; static-text special-case `cmp #$8100 / bne @notST` then `oCtlFlag / and #$0008 (fTextCanDim) / bne @inval` (added 27-Oct-91); the `@naklook` scan `cmp >@nak,x / beq @nextCtl / dex / dex / bpl @naklook`; `@nak dc.w $8100,$8900,$8D00` (comment "These don't need invalidating ever") followed by `dc.w $87ff` (this fourth entry alone added 20-May-91); lineEdit selectivity `cmp #editLineControl>>16 / bne @inval` then `octlMoreFlags / bpl @nextCtl` (comment "It doesn't need invalidating (not target)"); `@inval` builds the `octlRect` pointer → `_InvalRect` → `jsr getCtlProc` re-deref; `@nextCtl` follows the next-link at record offset 0; `@exit _SetPort / clc / rts`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; label-verified against the CR-terminated source.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (GSToolbox/WindMgr/NewCalls.asm, `DoModalWindow` → `doActivate`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). The first pass captured the raw dirty-region API (`prim.hi.dirty_region_invalidate`) and TaskMaster's `ckactivate`→FutzCtls sibling (`prim.hi.deferred_activate_invalidate`); this DEPTH re-walk recovered the modal path's finer control-TYPE activation policy. Cross-refs: `prim.hi.dirty_region_invalidate` (the InvalRect/updateRgn accumulation this defers into), `prim.hi.deferred_activate_invalidate` (the TaskMaster-side invalidate-not-redraw sibling), `prim.hi.control_class_probe` (the ctlProc-hi-word type read reused as the discriminator), `prim.hi.update_event_scan` (the update cycle that consumes the queued damage).
