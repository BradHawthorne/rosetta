# prim.hi.accessibility_hotkey_filter -- CANONICAL SPEC (keyboard-interrupt accessibility command filter)

**CANONICAL PRIMITIVE:** `prim.hi.accessibility_hotkey_filter`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S source-input distillation of CloseView GS (Don J. Brady 1989-91). Owned-redrawn.
> An accessibility tool must be drivable HANDS-FREE from anywhere, independent of the foreground application. Install
> a filter at the keyboard-INTERRUPT vector that, gated by a modifier combination, maps specific keys to tool
> commands, CONSUMES the keystroke (clears the hardware key strobe, returns 'handled' so the OS never sees it), and
> DEFERS the command via a change-flag word handled later at a safe (event) time -- so an IRQ-context filter never
> does heavy work.

## ALGORITHM (language-neutral, owned-redrawn)

1. INSTALL via GetVector/SetVector on the keyboard-interrupt handler (saving the original for chaining), in 8-bit
   mode (the IRQ context).
2. ON EACH KEY IRQ: read the modifier register. If the tool's command modifier (Apple+Option) is held AND key
   equivalents are enabled, read the key; map it (o=on/off, x=magnify, up=power-up, down=power-down, i=invert) to
   a CHANGE BIT; OR the bit into a pending Change word; clear the key strobe; return carry-clear ('I handled it').
3. A SECOND modifier gate (a bare key, no Apple/Control) sets an insertion-bar-track request (for text following).
4. NON-COMMAND keys: chain to the original handler unchanged (the tool is invisible to ordinary typing).
5. DEFERRED dispatch: at the next safe time (the event-loop refresh), CheckForChanges reads the Change word and
   applies each set bit (toggle on/off, flip magnify/invert, step power up/down) -- so the IRQ does no real work.

## DATA MODEL

- The keyboard-interrupt vector (saved original for chaining).
- The modifier register, the key register, the key-strobe-clear register.
- A Change bit-word (cfOnOff/cfMagnify/cfPowerUp/cfPowerDown/cfInvert) = the deferred command queue.
- an enable flag (key equivalents on/off).

## INVARIANTS

- I1: a recognized command key is CONSUMED (strobe cleared + carry clear); the OS never sees it. (oracle: side-effect)
- I2: a non-command key chains to the original handler unchanged. (oracle: output)
- I3: the IRQ filter does NO heavy work -- it only sets change bits; the action is deferred to event time. (oracle: state)
- I4: the command modifier (Apple+Option) gates the map; without it, ordinary typing is untouched. (oracle: output)
- I5: install is idempotent and reversible (saved original restored on unpatch). (oracle: revert-residue)

## EVIDENCE

KeyFilter (the modifier gate, the o/x/up/down/i map -> Change bits, the KBDSTRB clear, the carry-clear return, the
chain-to-real for non-commands, the bare-key IBar-track gate). PatchKeys/UnPatchKeys (GetVector/SetVector install +
idempotent check). CheckForChanges (the deferred change-bit dispatch). owned-redrawn, MODE-S.

## PROVENANCE

GS/OS 6.0.1 CloseView GS Patches.aii (Don J. Brady 1989-91). (C) Apple 1989-1992. occ. 1 (cross-refs
prim.io.interrupt_event_source + prim.io.journal_tap). MODE-S; owned-redrawn.
