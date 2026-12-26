# prim.io.fake_pointer_inject — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.fake_pointer_inject`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G/EasyAccess). No Apple code copied.

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** The pointer-event twin of `synthetic_key_injection`: deliver a synthetic
mouse position + button + modifier state to the system as if it came from the real mouse, by calling the
firmware/toolbox "fake mouse" entry rather than fabricating a toolbox event. Build the call args
{ changed-flag, modifier-bits, x, y, button-status } and invoke `_FakeMouse`; the firmware then updates the
global mouse position/button and posts the appropriate mouse event downstream. A `changed` flag distinguishes
a POSITION update from a BUTTON update so the firmware can post the right event class. The current real
modifier register is read live and passed (so the synthetic click carries the true shift/option state).

**DATA MODEL.** `_FakeMouse` args (pascal order): changed-flag (newPosition $02 / newButton $04), modifier
bits (low byte, from `KEYMODREG`), x (word), y (word), button status (bits 8-15). The button status is the
edge-detected `ButtonState` word (see `keypad_pointer_drive`). Globals updated: `EMXPos`/`EMYPos`
($E100E9/EB) + the button state.

**INVARIANTS.**
- The modifier byte must be read LIVE and passed in the HIGH byte position the firmware expects (the
  6-Jun-91 Dave Lyons fix: a single `XBA` before pushing — without it, modifiers on keyboard-mouse clicks
  were dropped). `improvement: bugfix-encoded` (the XBA modifier fix).
- `changed` selects position-vs-button so the firmware posts the correct event class (a button change with
  the position flag, or vice-versa, posts the wrong event).
- The injected position is the ALREADY-CLAMPED point (`fake_pointer_inject` consumes `signed_axis_clamp`
  output) — injecting an unclamped point would let the synthetic pointer leave the clamp region.
- The button is the EDGE-DETECTED state (new-vs-old shadow) so a held synthetic button isn't re-posted.

**EVIDENCE.** `UpdateMouse`: `pha (changed); jsr ClampXY; jsr GetKeyModBits; xba (the 6-Jun-91 DAL fix);
pha (mods); phx (x); phy (y); lda ButtonState; pha (button); _FakeMouse`; then the new→old button shadow
copy (`and #mbNewButton0 → tsb/trb mbOldButton0`). Call sites: `KeypadFilter` button (`lda #newButton; jsr
UpdateMouse`) and `BumpMouse` move (`lda #newPosition; jsr UpdateMouse`). `EasyAccess.equ`
`newButton/newPosition/mb*` + `EMXPos/EMYPos`.

**PROVENANCE.** GS/OS 6.0.1 Easy Access `EasyAccess.aii` `UpdateMouse` — Don J. Brady (orig.), Dave Lyons
(6-Jun-91 XBA modifier fix), Apple 1989-1991. occ. 1.  improvement: `bugfix-encoded` (the XBA modifier-on-
click fix).


---

## PROVENANCE
EasyAccess - Brady/JLM-Mensch/DAL (Apple 1989-91). MODE-S owned-redrawn. occ. 1.
