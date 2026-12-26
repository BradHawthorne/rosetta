# prim.hi.sticky_modifier_latch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.sticky_modifier_latch`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.hi.sticky_modifier_latch`  {level: hi-behavior, form: spec-only}  DOMAIN: hi/

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** A soft set of modifier keys (shift/option/caps/command/control) that a
single pointer can operate without holding multiple keys at once. Each modifier key carries two state bits:
DOWN (currently engaged) and STICKY (latched). Behaviors: (a) a single tap on a modifier engages it while the
pointer is down and releases it on pointer-up (momentary); (b) a DOUBLE-CLICK (two taps within the system
double-click time) LATCHES it sticky (stays engaged hands-free) — the canonical StickyKeys gesture; (c)
pressing any NON-modifier key releases all engaged-but-NOT-sticky modifiers (so "shift, then A" types one
capital then reverts); (d) SHIFT and CAPS have paired-twin coupling — engaging one shift engages its twin's
visual + the modifier set is computed from a normalized combination (`ModifiersToSet`: control overrides all;
shift+caps drops caps). The engaged set is mirrored to a `modState` word and reconciled to the real hardware
(see `hw_modifier_reconcile`). Control and Apple suppress the legend redraw (they don't change the visible
glyphs). CAPS always latches sticky on engage (it is itself a lock).

**DATA MODEL.** Per-key flag word with kDown($8000)/kSticky($4000) hi-nibble state + kModifier/kShift/kOption/
kCaps/kApple/kControl type bits. A `modState` word = the OR of engaged modifier-type bits. `modKeys` = an index
table of the 5 modifier keys (for the "release non-sticky on real key" sweep). `currentKey`/`oldTime`/`newTime`/
`dblTime` for the double-click timing. `ModifiersToSet` = the engaged-set → effective-modifier normalizer.

**INVARIANTS.**
- Double-click within `dblTime` (fetched live via `_GetDblTime`) LATCHES sticky; a single tap is momentary.
- A non-modifier key release clears all DOWN-but-not-STICKY modifiers (and redraws legends if the set changed).
- Shift/caps engage their twin's visual; control+shift+caps normalize per `ModifiersToSet` (control wins; shift
  cancels caps). CAPS is always sticky when engaged.
- The latch state must be reconcilable to the physical modifier register (a soft caps can desync — fix on sync).
- Control and Apple do NOT trigger a legend redraw (no visible glyph change).

**EVIDENCE.** `Key.a` `SelectKey` (set kDown, modState tsb, caps-always-sticky, shift-twin, control/apple skip
redraw), `ReleaseKey` (kMask clear, release non-sticky mods sweep over `modKeys`, ModifiersToSet+redraw on
change), `CheckKey` modifier branch (double-click→sticky via newTime-oldTime<dblTime, shift-twin sticky),
`ModifiersToSet` (control→0, shift+caps→drop caps). `Key.equ` the kDown/kSticky/kModMask/kModTypeMask bits.

**PROVENANCE.** GS/OS 6.0.1 Video Keyboard `Key.a` `SelectKey`/`ReleaseKey`/`CheckKey`/`ModifiersToSet` — Don
J. Brady, Apple 1989-92. occ. 1.

## PROVENANCE
GS/OS 6.0.1 aug.videokeyboard (owned-redrawn, no Apple code copied). occ. 1.
