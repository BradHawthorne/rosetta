# prim.graphics.screen_damage_detect — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.screen_damage_detect`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.graphics.screen_damage_detect`  {level: kernel, form: spec-only}  DOMAIN: graphics/

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** Detect when ANOTHER application has written straight to screen RAM over your
area (bypassing the GrafPort/visRgn — a "BOZO app") so you can redraw. You cannot rely on update events (a
direct screen writer generates none), so DIRECTLY SAMPLE the screen-bank pixels at your frame's edges: (1) abort
the check if the mouse is down or an event is pending (a menu/selection could legitimately be drawing) — never
trip during interactive drawing; (2) abort if the screen is in the alternate bank AND screen-shadowing is OFF
(CloseView/the magnifier is active — you'd read the wrong memory; check the SHADOW register $E1C035 bit 3);
(3) compute the byte address of your frame's top and bottom scan lines in screen RAM (row = 160·y for SHR,
mode-shifted for 320 vs 640 pixel packing), read the actual pixels at your left/right edges, and compare to the
known frame pattern (here: a non-black frame). If the sampled pixels are not your frame, you are DIRTY → redraw.

**DATA MODEL.** `ScreenBank` (the screen's bank, $E1 or $E0/$01). `SHADOW` = $E1C035 (shadow register; bit 3 =
shadowing off). Screen base `$2000` in the screen bank. Row stride = 160 bytes (a·128 + a·32 = 160a). The frame
rect (RgnToRect of the windoid region). masterSCB & mode640 selects the pixel-packing shift (320 = 4bpp, 640 =
2bpp → an extra LSR of the edge offsets).

**INVARIANTS.**
- NEVER trip while the mouse is down or an event is pending (would false-positive on legitimate menu/drag draw).
- Guard against CloseView: if the screen is in the alternate bank and shadowing is off, abort (the sample would
  read the wrong bank) — `improvement: bugfix-encoded`.
- The row address is 160·y (SHR scanline stride); edge offsets are pixel-packing-shifted by mode (320 vs 640).
- The check is a sample (corners/edges), not a full compare — cheap, run on null events.

**EVIDENCE.** `Window.a` `DirtyWindoid` (`_Button`/`_EventAvail` abort; `ScreenBank cmp #$00E1` + `>SHADOW & $08`
CloseView guard; edge compute `and #$FFFE`, mode640 LSR; `TestIt` top+bottom). `TestIt` (`a*128 + a*32 = 160a`
row, `pea $E1E1; plb; plb`, `lda |Screen,y` sample + neighbor `Screen±8` confirm). `Mouse.a`/`Window.a` SHADOW
=$E1C035, ScreenBank from GetPortLoc, Screen base $2000.

**PROVENANCE.** GS/OS 6.0.1 Video Keyboard `Window.a` `DirtyWindoid`/`TestIt` — Don J. Brady, Apple 1989-92. occ. 1.

## PROVENANCE
GS/OS 6.0.1 aug.videokeyboard (owned-redrawn, no Apple code copied). occ. 1.
