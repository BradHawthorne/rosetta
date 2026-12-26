# prim.hi.tab_focus_traversal — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.tab_focus_traversal`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 TextEdit control defproc + Control Manager MakeNextControlActive). No Apple code copied.
> ROLE: The keyboard-focus rotor for editable-control forms/dialogs. When a TextEdit control (used as an in-window control) receives a TAB keystroke, this behavior chooses — keyed on the control's own `fTabSwitch` opt-in bit — between two dispositions: (a) treat TAB as a literal character and insert it, or (b) advance the front window's TARGET (the control that owns the keyboard) round-robin to the next eligible control, then tell that new target to prepare for input (select-all its text). If the control is the only eligible target, the TAB is silently consumed and focus stays put. This is the classic "Tab hops between text fields, Shift/Command-Tab hops backward, Tab into a field selects all" dialog navigation, expressed at the defproc + target-chain layer rather than by the application.

## ALGORITHM

The TextEdit control defproc's event entry (`do_event`, defproc message 13) first rejects the event if the control is invisible (→ return "not handled", A=X=0), then reads `EventRecord.what` and routes key-down / auto-key events to `doKey` (null → idle, `wInSpecial` → the cut/copy/paste/clear menu path, anything else → not-handled).

`doKey` isolates the low byte of `EventRecord.message` (the character) and branches on TAB:

1. **Not TAB** → `@checkCommandKey`: if the Command modifier is set in the message and the key is not one TE actually consumes under Command (left/right/up/down arrow, delete), the defproc declines the event (→ not-handled) so the menu manager / application can act on the Command combo; otherwise it falls through to `insertKey`.
2. **TAB, `fTabSwitch` clear** (`GetTEHighFlags` AND `fTabSwitch` == 0) → `insertKey`: `DoKeystroke` inserts TAB as an ordinary character. Focus does not move.
3. **TAB, `fTabSwitch` set** → advance the target: call the Control Manager's `_MakeNextCtlTarget` — the front-window target-ring walker owned in full by `prim.hi.focus_ring_traverse` (it steps to the next eligible super-control and returns that control's handle). This defproc owns only the *result-consuming* half: it stashes a copy of its OWN handle (in `TempLong`) and compares it against the returned handle:
   - **Returned == self** (`beq gotTheEvent`): the walker handed back the same handle, so no move occurred. The TAB is consumed with focus unchanged and no handoff message is sent.
   - **Returned != self** (`@notSame`): focus moved to a different control. `_CallCtlDefProc(newTarget, #CtlHandleTab, 0)` sends the `CtlHandleTab` message (defproc message 17) to the NEW target so it can initialize for freshly-received focus. For a TextEdit target, `do_handletab` select-all-hilights the entire field (selection start 0 → text length, inverted) and marks the selection active, so the user can type over the contents. The TAB is then consumed.
4. `gotTheEvent`: in every handled disposition (inserted, moved, or self-consumed) the defproc returns "handled" (A=X=$FFFF); only invisibility, an unrouted event type, or a declined Command combo return 0.

Traversal direction (forward vs. the Shift/Command-Tab reverse hop) is decided INSIDE the walker, not here: `MakeNextControlActive` reads the keyboard modifier latch itself and, on the Command bit, cycles the target ring backward. See `prim.hi.focus_ring_traverse` for that mechanism — this defproc is direction-agnostic and only reacts to whichever handle it gets back.

## DATA MODEL

- `fTabSwitch` = `$0100`, one bit of the TextEdit record's initial-parameter flags word, stored in the high word of `TERecord.TextFlags` (read by `GetTEHighFlags` as `TERecord.TextFlags+2`). Per-control opt-in: set → TAB navigates; clear → TAB is text.
- `RecordHandle` — this control's own handle; doubles as the self-identity token for the post-walk comparison (stashed in `TempLong`).
- The front window's TARGET-RING mechanics — eligibility (`FCtlCanBeActive` set in `CtlMoreFlags` AND the `CtlFlag` `$0080` invisible bit clear), how the ring is stepped/wrapped, the `FCtlActive` active-marker move, and the `$E0C025` forward/backward direction read — are NOT owned here; they belong to `prim.hi.focus_ring_traverse` (`MakeNextCtlTarget`). This defproc only supplies its own handle and consumes the single handle the walker returns.
- `CtlHandleTab` — control-defproc message 17; the "you just received focus by Tab" notification. In the TE defproc it maps to `do_handletab`.

## INVARIANTS

- **PER-CONTROL OPT-IN.** Exactly one bit (`fTabSwitch`, `$0100`) selects Tab-as-navigation vs. Tab-as-character; a control with the bit clear inserts a literal TAB and never moves focus. Navigation is never forced on a plain text field. [channel: input → behavior-selection]
- **WALKER IS DELEGATED.** The round-robin advance to the next `FCtlCanBeActive`-and-visible control (skipping ineligible ones, wrapping the ring), the single-eligible case where the walker returns the SAME handle with no activation messages, and the Command-key backward cycle are all owned by `prim.hi.focus_ring_traverse` (`MakeNextCtlTarget`); this primitive calls it and does not re-implement it. [channel: internal]
- **SELF-COMPARE GATES THE OUTCOME.** The defproc stashes its own `RecordHandle` (in `TempLong`) and compares it to the handle `MakeNextCtlTarget` returns: equal ⇒ `beq gotTheEvent`, the TAB is swallowed with focus unchanged and NO handoff message is sent; not-equal ⇒ a real move, so it proceeds to the `CtlHandleTab` handoff. This defproc-side gate — not the walker's internals — is what this primitive owns about the no-move case. [channel: side-effect]
- **FOCUS HANDOFF NOTIFIES THE NEW TARGET.** On an actual move, the incoming control receives `CtlHandleTab` (message 17) via `_CallCtlDefProc`; a TextEdit target reacts by select-all-hilighting its whole field and activating the selection, so a subsequent keystroke replaces the contents. [channel: side-effect]
- **HANDLED-FLAG DISCIPLINE.** Insert, move, and self-consume all return handled ($FFFF); only invisibility, an unrouted event `what`, or a Command combo TE will not use return 0, so those pass through to the app / menu manager. The Tab path never both consumes and lets the event escape. [channel: output — event-handled flag]

## IMPROVEMENT
none

## EVIDENCE

TextEdit `GSToolbox/TextEdit/defproc.aii`:
- `do_event` PROC (defproc `MessageTable` slot 13; slot 17 = `do_handletab`, slot 14 = `do_target`): `AreWeInvisible` → `notHandled`; `EventRecord.what` dispatch (`keyDownEvt`/`autoKeyEvt` → `doKey`, `nullEvt` → `doIdle`, `wInSpecial` → `doMenu`).
- `doKey`: `and #$00FF` / `cmp #TAB`; on TAB `jsr GetTEHighFlags` / `and #fTabSwitch` / `beq insertKey`; else `PushZLong RecordHandle` / `PushLongSpace` / `_MakeNextCtlTarget` / `PullAX`, then the self-compare through `TempLong` (`cmp TempLong` / `cpx TempLong+2` / `beq gotTheEvent`); `@notSame` → `PushWord #CtlHandleTab` / `PushLong #0` / `_CallCtlDefProc` → `gotTheEvent`. `insertKey` → `DoKeystroke`. `gotTheEvent` → `lda #$FFFF` / `tax`. `@checkCommandKey` (dated 20-Sep-91 DAL) declines Command combos except arrows/delete.
- `do_handletab` PROC: `IsTheSelectionACaret` / `UnhilightSelection`, then extends selection start→0 and end→`GetTextLength` with `InvertSelection`, and sets `TERecord.SelectionState` = `$FFFF` (select-all-hilight + activate).
- `GetTEHighFlags` (`GSToolbox/TextEdit/record.aii`): returns `TERecord.TextFlags+2`.
- `fTabSwitch equ $0100` (`GSToolbox/TextEdit/GlobalEquates`, "masks for the initial parameter flags field").

Control Manager `GSToolbox/ControlMgr/SuperControl.asm` — the `MakeNextControlActive` (ROM `MakeNextCtlTarget`) target-ring walker this defproc calls is DISTILLED SEPARATELY as `prim.hi.focus_ring_traverse` (the eligibility gate, ring wrap, same-handle-with-no-activation-message, `$E0C025` Command-reverse read, and `ctlChangeActivity` notify all live there). Not re-owned here — see that spec for the walker evidence.

## PROVENANCE

GS/OS 6.0.1 TextEdit (control definition procedure, `defproc.aii` / `record.aii`) + Control Manager (`SuperControl.asm`, `MakeNextControlActive`). Apple 1988-92 (the `do_event` Command-key guard dated 20-Sep-91 DAL; the `MakeNextControlActive` backward-cycle 22-Aug-91 DAL; the `makeTarget` non-target activation change 15-Oct-92 DAL). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.hi.focus_ring_traverse` (`MakeNextCtlTarget` — the target-ring walker whose returned handle this defproc consumes; the round-robin / same-handle / Command-reverse mechanics are owned there, not here), `prim.hi.defproc_dispatch` / `prim.hi.defproc_handoff` (the defproc message plumbing this rides on), `prim.hi.dialog_item_as_control` (the form-of-controls context), `prim.hi.editable_text_model` / `prim.hi.text_selection_model` (the select-all the handoff triggers).
