# prim.io.synthetic_key_injection — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.synthetic_key_injection`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.io.synthetic_key_injection`  {level: structural, form: spec-only}  DOMAIN: io/

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** To make a software source (an on-screen keyboard, a macro player, an
input-replay harness) deliver keystrokes that are INDISTINGUISHABLE from a physical key press, inject the raw
key event at the lowest shared point: the ADB micro-controller's key-event command, NOT the toolbox event queue.
(1) DOWN: build a 1-byte data packet = the device's RAW scancode (NOT ASCII — the hardware scancode, e.g. ADB
`$00`=A, `$35`=Esc), and issue the micro's `keyCode` command with {byte-count=1, data-ptr, command}. The micro
then runs its normal auto-key path → posts a keyDown event (with the CURRENT real modifier state) into the
Event Mgr queue exactly as if the user pressed the key. (2) UP: set the "key up" bit (bit 7, `$80`) on the same
scancode byte and re-issue the keyCode command → the micro posts the matching keyUp. A "key press" = a DOWN then
an UP. Because injection is at the micro, the synthetic event inherits the live hardware modifier register, gets
the real auto-repeat/dead-key/key-translation treatment downstream, and needs no toolbox-event fabrication.

**DATA MODEL.** Input: a RAW hardware scancode (1 byte) + an up/down selector. The ADB command is the micro's
key-event opcode (`keyCode`). The up bit is `$80` OR-ed into the scancode. No event record is built by the
caller — the micro+firmware build it. Contrast `journal_tap` (replays a CAPTURED toolbox-level read through the
JournalPtr vector) and `event_queue`/PostEvent (fabricates a toolbox event directly): this injects one layer
BELOW both, so all downstream firmware processing (modifiers, translation, repeat) applies for free.

**INVARIANTS.**
- The injected byte is a RAW SCANCODE, never ASCII — the ASCII is derived downstream by the key-translation path
  from the live modifier state (so the SAME injected scancode yields different ASCII under shift/option/a foreign
  keymap, exactly like a real key).
- DOWN and UP are SEPARATE commands; a held synthetic key = a DOWN with no UP until release (enables auto-repeat
  and chords). The injector OWNS the pairing (every injected DOWN must get a matching UP at release, or the host
  sees a stuck key — see the `KeyShutDown` "release any keys that are down" sweep).
- Injection must reconcile with the REAL hardware modifier state (see `hw_modifier_reconcile`): a synthetic
  caps-lock latch can desync from the physical caps key.
- The injector must NOT fire destructive system chords silently (the Ctrl+Apple+Esc CDA-menu guard) — a chord
  the SOURCE refuses to pass is a required policy hook.

**EVIDENCE.** `Key.a` `PostKey`: `sta temp` / `_SendInfo keyCode` with `{pea 1, pea temp>>16, pea temp, pea
keyCode}` for down; for up, `lda #$0080 / tsb temp` then re-`_SendInfo`. `Key.equ` `keyDown=2/keyUp=1/keyPress=3`,
the ADB raw-scancode equates (`_A=$00`,`_ESC=$35`,…). `SelectKey` calls `PostKey` with `ldx #keyDown`;
`ReleaseKey`/`KeyShutDown` with `ldx #keyUp`. `KeyShutDown` sweeps all keys with kDown set and posts keyUp so no
synthetic key is left stuck. RESOLVES `journal_tap`'s playback-source edge (a real injection source) +
`event_queue`'s producer edge (these land in PostEvent's pool via the micro).

**PROVENANCE.** GS/OS 6.0.1 Video Keyboard `Key.a` `PostKey`/`SelectKey`/`ReleaseKey`/`KeyShutDown` — Don J.
Brady, Apple 1989-92. occ. 1.

## PROVENANCE
GS/OS 6.0.1 aug.videokeyboard (owned-redrawn, no Apple code copied). occ. 1.
