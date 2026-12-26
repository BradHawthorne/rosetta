# prim.graphics.status_glyph_xor_overlay — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.status_glyph_xor_overlay`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G/EasyAccess). No Apple code copied.

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Draw a small persistent status indicator (a few-pixel state glyph) on top
of arbitrary screen content WITHOUT a backing store, by drawing in **XOR (mode-2) mode** so a second draw of
the SAME glyph erases it cleanly (restores whatever was underneath). State change = XOR-erase the OLD glyph,
then XOR-draw the NEW glyph (a "blit pump" gated on `oldGlyph != newGlyph`). The draw uses a raw pixel-image
copy to the port (`PPToPort`) at a fixed screen corner, and is **resolution-aware** — it reads the master
SCB to detect 320 vs 640 mode and adjusts the destination X and the image row-width accordingly. It saves
and restores the current port around the draw (it borrows the menu-bar port so the glyph sits in the menu
bar). The redraw is hooked off the event/menu-bar calls so the glyph survives screen repaints.

**DATA MODEL.** A `locInfo` {SCB, image-ptr, row-bytes}, a `bounds` rect, a `destPt`, and N small bitmaps
(here: blank / on / sticky / lock 5×8 glyphs). `newImage`/`oldImage` (the change detector). The master SCB
($80 bit = 640) selects the 320/640 metrics.

**INVARIANTS.**
- XOR DRAW IS SELF-ERASING: drawing the same glyph twice in mode-XOR restores the background exactly — so no
  save-under buffer is needed (the cheap overlay technique). Erase-old-then-draw-new on every change.
- THE PUMP IS GATED ON CHANGE: only redraw when `newImage != oldImage` (else the XOR would flicker/erase).
- RESOLUTION-AWARE METRICS: read the master SCB live; in 320 mode halve the X position and the image
  row-width (the same glyph, addressed for the narrower mode) — a fixed 640 metric would mis-place/garble
  the glyph in 320.
- PORT-NEUTRAL: GetPort/borrow-the-target-port/SetPort-draw/SetPort-restore so the overlay never disturbs
  the caller's grafPort.
- REDRAW-ON-REPAINT: the overlay is re-asserted from the patched GetNextEvent/DrawMenuBar so a host repaint
  (which would clobber the glyph) is followed by a re-draw (occ-bump `screen_damage_detect`).

**EVIDENCE.** `ShowState`: `_GetPort; _GetMenuMgrPort; _SetPort`; the 640-vs-320 branch (`_GetMasterSCB;
and #$0080; bne pp` → 640 metrics else `picX/2`, `picDH/2`); `_PPToPort {locInfo, rect, pt, 2(modeXOR)}`;
`_SetPort` restore. `MyGetNextEvent` change-pump (`lda NewImage; cmp PicImage; beq exit; _MenuStatus
(menu-mgr started?); jsr ShowState (undraw); copy NewImage→PicImage; jsr ShowState (redraw)`).
`MyDrawMenuBar` re-asserts after the real DrawMenuBar. The 4 glyph bitmaps (`OnImage/StickImage/LockImage`
+ blank) + `PicLocInfo` ($80 SCB) + `PicRect`/`PicPt`.

**PROVENANCE.** GS/OS 6.0.1 Easy Access `EasyAccess.aii` `ShowState`/`MyGetNextEvent`/`MyDrawMenuBar` — Don
J. Brady, Apple 1989-1990. occ. 1.  improvement: `none`.

---

## PROVENANCE
EasyAccess - Brady/JLM-Mensch/DAL (Apple 1989-91). MODE-S owned-redrawn. occ. 1.
