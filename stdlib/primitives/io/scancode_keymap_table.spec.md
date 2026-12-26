# prim.io.scancode_keymap_table — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.scancode_keymap_table`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.io.scancode_keymap_table`  {level: structural, form: spec-only}  DOMAIN: io/

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Map a hardware scancode to a displayable/typed glyph through a
language-selected, modifier-planed table. The table is indexed by a per-key ORDINAL (the key's position in the
keyboard array, NOT its scancode), and is laid out as N locales, each holding three PLANES — plain, shift, caps
— each plane covering the rows in keyboard order. A locale word-table (`layouts`) selects the active locale's
base by language ID. For a given key and modifier plane, the glyph = `[langMap + planeBase + keyOrdinal]`.
Optionally run each glyph through a per-locale dead-key/translation resource (the Event-Mgr $8021 keyboard
translation table — see `deadkey_xlate`) so the displayed legend matches the live key-translation. A parallel
per-locale scalar table (`decimalPoints`: '.' or ',') captures locale punctuation. (UK reuses USA's table — a
locale alias.)

**DATA MODEL.** `layouts` = word table of N locale-base addresses (klUSA..klCanadian, 10). Each locale = 3
planes × rows of ASCII bytes (DC.B strings). `decimalPoints` = N bytes. The key ORDINAL (0..numTotalKeys-1)
indexes within a plane. `langMap` = the live locale base; the bank is fixed (KeyData). The translation resource
(rKeyTrans $8021) is the second-stage remap (128-entry plain + 128-entry option halves).

**INVARIANTS.**
- Index is the key ORDINAL (array position), not the raw scancode — the scancode lives in the key record; the
  table is positional so the same table serves any physical scancode assignment.
- Three planes (plain/shift/caps); caps differs from shift (caps affects only letters). Option is a SECOND
  dimension via the translation resource's option half, not a 4th plane.
- A locale may ALIAS another (UK→USA) — the `layouts` word simply points at the shared base.
- The per-locale decimal point is a separate scalar table (locale punctuation that isn't a keytop).

**EVIDENCE.** `KeyData.a` `layouts` (10 words), `layoutUSA..Canadian` (3 planes × 5 rows each), `decimalPoints`
(10 bytes). `Key.a` `KeyStartUp` (`asl;tay; lda layouts,y` select locale; `GetASCIIValue` `[<langMap],y`
+ optional `[<kTransArray],y` translate; plain/shift/caps stores into keyLegends at kPlain/kShift/kCaps +kOption).
`Key.equ` klUSA..klCanadian, maxLanguages=10. `KeyData.a` decimalPoints comment "UK has same layout as USA".

**PROVENANCE.** GS/OS 6.0.1 Video Keyboard `KeyData.a` `layouts`/`layout*`/`decimalPoints` + `Key.a`
`GetASCIIValue` — Don J. Brady, Apple 1989-92. occ. 1.

## PROVENANCE
GS/OS 6.0.1 aug.videokeyboard (owned-redrawn, no Apple code copied). occ. 1.
