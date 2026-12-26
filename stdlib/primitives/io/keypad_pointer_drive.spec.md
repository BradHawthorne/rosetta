# prim.io.keypad_pointer_drive — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.keypad_pointer_drive`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn distillation (GS/OS 6.0.1 A.U.G/EasyAccess). No Apple code copied.

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Drive the system pointer from the numeric keypad (the MouseKeys behavior):
a state machine that (a) ARMS via a guarded chord — only when a hot-key (keypad Clear) is pressed WITH a
modifier combination (Apple+Shift) does it turn on; otherwise the hot-key passes through; (b) while armed,
maps each keypad scancode to a pointer action and EATS the key (returns the null keycode so the keystroke
does not also type), installing a VBL task to integrate motion (see `pointer_velocity_ramp`); (c) DISARMS
on the hot-key alone and removes the VBL task. The keypad → action map: the 8 ring keys (1-4,6-9) set
4 direction bits (`H±`, `V±`) — diagonals set two; keypad-5 = mouse button (down on press, up on release,
edge-detected via a button-state word); keypad-`.` = button up; keypad-`*` = a one-shot "pixel multiplier"
prefix (the NEXT keypad digit 1-9 sets pixels-per-press, 0→10). Direction bits are cleared on each fresh
movement-key down so only the current key's vector applies. Movement keys also reset the velocity-ramp
phase timers (a new press restarts delay/accel).

**DATA MODEL.** `armed` flag; `MouseDirection` (4 bits: V+ $1, V- $2, H+ $4, H- $8); `ButtonState` (a
two-shadow word: `mbNewButton0 $8000` = requested this frame, `mbOldButton0 $4000` = last-reported — the
edge detector); `pixelsPerPress` (the per-press increment, default 1, set by the `*`-prefix); `multiOn`
(the pixel-multiplier-prefix latch). The keypad scancodes are equates (`kcPAD_0..9`, `kcPAD_5`=button,
`kcPAD_PERIOD`, `kcPAD_MULTIPLY`, `kcPAD_CLEAR`=hot-key). The eaten keystroke is replaced by `nullKey $FF`.

**INVARIANTS.**
- ARM is CHORD-GATED: the hot-key turns the mode on ONLY with the required modifier combo live (read from
  the hardware modifier register); the bare hot-key (no chord) passes through unchanged — so the mode never
  arms accidentally and the hot-key stays usable.
- An armed mode EATS its keys (returns nullKey) so a keypad press drives the pointer and does NOT also emit
  a character — the consumer must honor the null return as "consumed".
- BUTTON state is EDGE-DETECTED through a two-shadow word (requested vs last-reported) so a held button is
  reported once down / once up, never repeatedly.
- DIRECTION is recomputed per movement-key-down (cleared first) — only ONE movement key's vector is active
  at a time (diagonals come from a single key that sets two bits, not from two simultaneous keys).
- The keypad-`*` MULTIPLIER is a ONE-SHOT prefix: it latches, the next digit sets `pixelsPerPress`, then it
  self-clears (`0` maps to `10`). A second `*` cancels and resets the increment to 1.
- ARMING installs the motion VBL task; DISARMING removes it (lifecycle symmetric — no orphan task).
- Non-sequential keypad scancodes are normalized before the 0-based index math (the `kcPAD_8` adjust).

**EVIDENCE.** `MouseKeys`: ROM-01 gate (`cpy #adbVerROM03; bge skip`), the turn-on chord (`cmp #kcPAD_CLEAR`
… `GetKeyModBits; and #kmMask; cmp #kmShift+kmApple; beq turnOn`), `turnOn` (`sta MouseKeysOn`, init,
`_SetHeartBeat MouseVBLTask`), `turnOff` (`_DelHeartBeat`). `KeypadFilter`: the keycode classify
(`cpx #kcPAD_PERIOD/…/kcPAD_9+1/kcPAD_0/kcPAD_MULTIPLY`), the `*` one-shot (`MKMultOn` latch + second-`*`
reset), button edge (`mbNewButton0 tsb/trb ButtonState` → `UpdateMouse newButton`), the 8-direction map
(`mdVPlus/mdVMinus/mdHPlus/mdHMinus tsb MouseDirection` over keypad 1-9, `kcPAD_8` non-sequential adjust),
the eat (`lda #nullKey`), and the per-press timer reset (`sta MKLastTick; stz MKDelayPassed/MKAccelPassed/
SubPixTotal/SubPixDelta`). `EasyAccess.equ` the `kcPAD_*` + `md*` + `mb*` equates.

**PROVENANCE.** GS/OS 6.0.1 Easy Access `EasyAccess.aii` `MouseKeys`/`KeypadFilter` — Don J. Brady, Apple
1989-1990.

---

## PROVENANCE
EasyAccess - Brady/JLM-Mensch/DAL (Apple 1989-91). Owned-redrawn.
