# prim.hi.control_key_equivalent_match — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.control_key_equivalent_match`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Control Manager, standard SimpleButton/check/radio CDEF). No Apple code copied.
> ROLE: The keyboard-equivalent matcher inside the button-family CDEF's ctlHandleEvent (message 13). When a keyDown/autoKey event is offered to a button, checkbox, or radio control, it decides whether the keystroke is THIS control's registered key equivalent using a modifier CARE-BIT mask (test only the modifier bits the control declares it cares about) and a two-slot key list (key1 OR key2). On a match it flashes the control like a click (HiliteControl on, then off) and reports the event consumed. This is what lets a keypress — a default button's Return, a Command-key equivalent, etc. — fire a control exactly as a mouse hit would.

## ALGORITHM
`nor_event` (the simple-button task-table slot for ctlHandleEvent = message 13) runs a short accept-or-reject ladder, rejecting to `DontWantIt` at the first failure:
1. ACTIVE GATE: read the control's `ctlHilite` byte; if it is $FF (inactive/disabled) the control never claims a key — reject.
2. EVENT-KIND GATE: read `event.what` (`oWhat` through `param`); accept only `keyDownEvt` or `autoKeyEvt`; any other event code — reject.
3. MODIFIER CARE-BIT MATCH: load `event.modifiers`, mask to the high byte (`and #$FF00` — the keyboard-modifier bits), AND that with the control's `ctlKeyModsCareBits` ("which modifiers matter"), then compare the result to `ctlKeyMods` (the required modifier state). Bits not set in the care mask are ignored. Any difference — reject.
4. KEY MATCH: load the packed key word (`ctlKey1` in the low byte, `ctlKey2` in the high byte). Compare the low byte (key1) to `event.message` (`oMessage`, the typed character); if equal → `WantIt`. Otherwise swap the high byte down (`xba`) and compare key2; if neither key equals the character — reject.
5. ON MATCH (`WantIt`): derive the part code from the control's type discriminator — `ctlProc+3` byte masked to $7F (0/2/4) indexes the `WhichPart` word table → button=2, check=3, radio=4 — then FLASH: `_HiliteControl(partCode)` immediately followed by `_HiliteControl(0)`, a momentary press feedback identical to a click. Return TRUE ($FFFF in both A and X) meaning "event handled/consumed."
6. ON ANY REJECT (`DontWantIt`): return FALSE (0 in A and X).

Owned-redrawn navigation note: the three key-equivalent fields are reached by stepping Y BACKWARD across the contiguous record layout — from `ctlKeyModsCareBits`, `dey dey` lands on `ctlKeyMods`, another `dey dey` lands on `ctlKey1` — rather than reloading a fresh offset each time, so the adjacent field packing is load-bearing.

## DATA MODEL
- Control-record fields (all live in the `ctlReserved` region of `NewCtlRecord`, packed contiguously): `ctlKey1` (byte, primary key char) @ `ctlReserved`; `ctlKey2` (byte, alternate key char) @ +1; `ctlKeyMods` (word, required modifier state) @ +2; `ctlKeyModsCareBits` (word, mask of which modifier bits matter) @ +4. Also `ctlHilite` (byte @ record offset $11; $FF ⇒ inactive) and `ctlProc` (long @ $14; the `+3` byte's low 7 bits = the standard-type discriminator 0/2/4).
- Event record (via `param`): `oWhat` (event-code word), `oMessage` (long; the key character in its low byte for key events), `oModifiers` (word; keyboard-modifier flags in its high byte).
- `WhichPart`: a 3-entry word table mapping type index {0,2,4} → part code {2,3,4}.
- Match predicate: `((event.modifiers & $FF00) & ctlKeyModsCareBits) == ctlKeyMods` AND (`event.message.lo == ctlKey1` OR `event.message.lo == ctlKey2`), gated on `ctlHilite != $FF` and event ∈ {keyDown, autoKey}.

## INVARIANTS
- CARE-BIT MODIFIER MASK: the match tests only the modifier bits the control declares it cares about — `(eventMods & careBits) == ctlKeyMods` — so "don't-care" modifiers are ignored. A control can demand exactly Command, or Command+Option, or be modifier-agnostic (careBits=0 with ctlKeyMods=0 matches any modifier state). [channel: input (event.modifiers) -> output (match / no-match)]
- TWO-SLOT KEY LIST, OR SEMANTICS: a control carries two key equivalents (`ctlKey1`, `ctlKey2`, packed in one word); a keystroke matches if it equals EITHER, and only the low byte of `event.message` (the character) is compared. [channel: internal]
- ONLY KEYDOWN/AUTOKEY, ONLY ACTIVE CONTROLS: the matcher ignores every non-key event and every control whose `ctlHilite == $FF`; a disabled control never claims a keystroke. [channel: input (event.what / ctlHilite) -> output]
- MATCH ⇒ MOMENTARY FLASH + CONSUME: a successful match produces click-equivalent visual feedback (`HiliteControl` part, then `HiliteControl` 0) and returns TRUE, so the event is consumed exactly once by the first matching control the Control Manager offers it to. [channel: side-effect (screen hilite) + output (handled flag)]
- CONTIGUOUS-FIELD BACKWARD WALK: the three key-equivalent fields are stored adjacently so the matcher steps Y back (careBits −2→ mods −2→ key1) instead of reloading offsets; the `{ctlKey1,ctlKey2 | ctlKeyMods | ctlKeyModsCareBits}` layout is part of the contract. [channel: record-layout]

## IMPROVEMENT
none

## EVIDENCE
`defprocs.asm` `nor_event` proc — reached from the simple-button task table via `dc.W nor_event-1   13 Handle events`. The active gate `ldy #NewCtlRecord.ctlHilite / lda [ctlPtr],y / and #$00FF / cmp #$00FF / beq DontWantIt`; the event-kind gate `ldy #oWhat / lda [param],y / cmp #keyDownEvt / beq TryThisOne / cmp #autoKeyEvt / bne DontWantIt`; the care-bit modifier match `ldy #oModifiers / lda [param],y / and #$FF00 / ldy #NewCtlRecord.ctlKeyModsCareBits / and [ctlPtr],y / dey / dey / cmp [ctlPtr],y / bne DontWantIt`; the two-slot key match `dey / dey / lda [ctlPtr],y / tax / and #$00FF / ldy #oMessage / cmp [param],y / beq WantIt / txa / xba / and #$00FF / cmp [param],y / bne DontWantIt`; `WantIt` deriving the part via `ldy #NewCtlRecord.ctlProc+3 / lda [ctlPtr],y / and #$007F / tax / lda >WhichPart,x` (`WhichPart` = `dc.w 2 / 3 / 4`), the paired `_HiliteControl` (part, then #0) flash, and `lda #$FFFF` handled-return; `DontWantIt` returns 0. Field layout from `CtlCustomEqus.asm` `NewCtlRecord`: `ctlKey1 equ ctlReserved / ctlKey2 equ ctlKey1+1 / ctlKeyMods equ ctlKey2+1 / ctlKeyModsCareBits equ ctlKeyMods+2`, with `ctlHilite ds.b 1` (offset $11) and `ctlProc ds.l 1` (offset $14). The store side (`@JoinKeyEquiv` in the simple-button init) copies the template's `{KeyMods, careBits, key1/key2}` into these same fields, corroborating the semantics. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (Tool016, standard SimpleButton/check/radio CDEF), `defprocs.asm` `nor_event` + `CtlCustomEqus.asm` `NewCtlRecord`. Apple 1988-92 (David A. Lyons / Steven Glass — the event(13) CDEF message and key-equivalent support). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured the CDEF dispatch shape but not the keyboard-equivalent matcher living inside ctlHandleEvent). Cross-refs: `prim.hi.cdef_dispatch` (the message trampoline that routes message 13 to `nor_event`), `prim.hi.control_record` (the record whose `ctlReserved` holds these fields), `prim.hi.menukey_accelerator_scan` (the MenuMgr sibling that resolves menu-bar keyboard accelerators).
