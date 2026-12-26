# prim.graphics.zoom_rect_animate — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.zoom_rect_animate`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `graphics/`

> Owned-redrawn distillation (GS/OS 6.0.1 QuickDraw Auxiliary, WhooshRect). No Apple code copied.
> ROLE: The Toolbox's animated rectangle-zoom "whoosh" — the classic Finder window open/close effect exposed as a QDAux tool call (`WhooshRect`, $1412). Over a fixed 7 steps it tweens between a small rect and a big rect by linearly interpolating all four coordinates in fixed-point, and paints the tween frames with an XOR pen so the effect is entirely NON-DESTRUCTIVE — the screen is left bit-for-bit unchanged. A geometric (not linear) weight schedule spaces the frames to read as an accelerating/decelerating whoosh; a 2-frame XOR trail supplies the motion smear; direction, port target and a feedback beep are flag-selected.

## ALGORITHM
`WhooshRect(flags:LONG, smallRectPtr:LONG, bigRectPtr:LONG)` is the public QDAux entry ($1412). It brackets the body with the tool-busy pair (`incbusy $E10064` … `ToBusyStrip $E10180`, stripping 12 param bytes, X=0 no-error), builds a stack-frame direct page, and returns immediately as a silent no-op if either rect pointer's high word is NIL. Otherwise it snapshots both caller rects into local `bigRect`/`smallRect` (4 words each), saves the current port with `_GetPort`, optionally emits `_SysBeep2` ($8040 zoom-open when flag bit31=1, else $8041 zoom-closed; suppressed entirely by bit29=no-sound), loads Y with the flag high word (bit15=zoom-up direction, bit14=use-current-port), and calls the internal `ZoomRect`. On return it restores the saved port with `_SetPort`.

`ZoomRect` / `Zoom2` set the drawing state and per-direction interpolation constants, then run the animation:
- Port: unless flag bit14 is set, `_GetWMgrPort` + `_SetPort` retargets drawing to the Window-Manager port (rects are in GLOBAL coordinates, drawn above all windows); otherwise the current port is used as-is.
- Pen: `_SetPenSize(2,1)`, `_SetSolidPenPat(15)`, `_SetPenMode(2 = XOR)` — a 2×1 solid XOR pen, so framing the identical rect a second time erases it.
- Direction constants: zoom-DOWN (closing, bit31=0) sets per-step factor `temp1 = FixRatio(3,5) = $0000_9999 ≈ 0.6` and starting blend weight `fract = $0001_0000 = 1.0` (start at bigRect). Zoom-UP (opening, bit31=1) sets `temp1 = FixRatio(5,3) = $0001_AAAA ≈ 1.667` and `fract = $0000_0BF4 ≈ 0.0467` (start near smallRect). The weight is GEOMETRIC: each step multiplies `fract` by `temp1` via `_FixMul`, so successive frames are geometrically spaced.
- Setup: zero the three CONTIGUOUS work rects (workRect1/2/3), set step count = 7, sample the current tick into `timeBetweenRects` with `_WaitUntil(0,0)`.

Main loop `lop2` (7 iterations):
1. `Blender` computes `workRect3` = the current fixed-point interpolation of the two rects.
2. `frameRect(workRect3)` XOR-draws the newest frame.
3. If `workRect1` is non-empty (its X1|X2 nonzero), `frameRect1(workRect1)` XOR-erases the frame from two steps ago.
4. Slide the pipeline: `workRect1 ← workRect2`, `workRect2 ← workRect3` (one 16-byte block copy).
5. Advance the weight: `fract ← FixMul(fract, temp1)`.
6. Pace one tick: `_WaitUntil(timeBetweenRects, $10)` (delay = 16/16 tick ≈ 1/60 s), updating `timeBetweenRects`.
7. `dec temp3`; loop while nonzero.

Teardown: XOR-erase the two frames still on screen (`frameRect1(workRect1)`, then `frameRect(workRect2)`), then `_PenNormal`.

`Blender` computes, for each of the four rect coordinates (Y1,X1,Y2,X2 at offsets 0,2,4,6, iterated high→low): `workRect3[side] = FixRound( fract·bigRect[side] + (1-fract)·smallRect[side] )`. Each term is a `_FixMul` (the integer side supplied as `integer.0` Fixed), the two products are summed with a 32-bit Fixed add on the stack, and `_FixRound` snaps the result to an integer pixel. `fract` is the Fixed weight `zoomtemp2`; `(1-fract)` is computed inline as `1.0 - zoomtemp2`.

`frameRect` / `frameRect1` push a pointer to the named work rect and call QuickDraw `_FrameRect` (`frameRect1` just seeds A with workRect1's address then falls into `frameRect`).

## DATA MODEL
- `flags` (LONG): bit31 = zoom-out/open (small→big) vs zoom-in/close; bit30 = draw in current port (else WMgr port); bit29 = no sound; bits 28-0 reserved (0).
- `smallRect`, `bigRect`: caller Rect pointers in GLOBAL coordinates; NIL in either high word → no-op. Snapshotted into local 8-byte `smallRect`/`bigRect`.
- `temp1` (Fixed, 4 bytes): per-step geometric factor — FixRatio(3,5)=0.6 closing, FixRatio(5,3)≈1.667 opening.
- `zoomtemp2` / `fract` (Fixed, 4 bytes): current interpolation weight; advances ×`temp1` each step (`_FixMul`).
- `temp3` (word): step counter, fixed at 7.
- `temp4` (word): Blender's current rect-coordinate offset.
- `workRect1` / `workRect2` / `workRect3` (three CONTIGUOUS 8-byte Rects): the XOR draw pipeline; contiguity is REQUIRED by the 24-byte zero-clear and the 16-byte slide.
- `timeBetweenRects` (word): previous frame's tick, used to pace via `_WaitUntil`.

## INVARIANTS
- NON-DESTRUCTIVE XOR OVERLAY: every frame is drawn with `SetPenMode(2)=XOR` and a solid pen, and each rect is later erased by re-framing the identical rect — after the call the underlying screen is bit-for-bit unchanged. [channel: side-effect (screen restored to identity)]
- TWO-FRAME MOTION TRAIL: a 3-deep contiguous pipeline draws the newest rect and erases the rect from two steps back each iteration, so exactly two frames are visible at once (the smear that reads as motion); teardown erases the final two so none leak. [channel: side-effect (transient pixels)]
- GEOMETRIC (NON-LINEAR) FRAME SPACING: the blend weight is multiplied by a fixed factor (FixRatio 3/5 closing, 5/3 opening) each of the 7 steps, so frames cluster toward one rect rather than being evenly spaced — this is what gives the whoosh its accelerate/decelerate feel. [channel: internal]
- FIXED-POINT PER-COORDINATE LERP: each side is `FixRound(fract·big + (1-fract)·small)` via SANE/QuickDraw `FixMul`/`FixRound`, integer-pixel output; `(1-fract)` is `1.0 - fract`. [channel: internal]
- GLOBAL-COORD / WMGR-PORT DEFAULT: rects are interpreted in global coordinates and drawn into the Window-Manager port by default (above all windows); flag bit30 redirects to the current port. The caller's port is saved and restored either way. [channel: side-effect (port state preserved)]
- SILENT NIL GUARD: a NIL small- or big-rect pointer makes the whole call a no-op — no draw, no beep, no error (X=0 on strip). [channel: input → control]
- DIRECTION-COUPLED FEEDBACK BEEP: `SysBeep2 $8040` (open) or `$8041` (close) fires once before the animation, chosen by the direction bit, unless bit29 suppresses it. [channel: side-effect (audio)]
- FIXED 7-STEP, TICK-PACED DURATION: the animation is always 7 steps, each paced to ≈1 tick via `WaitUntil`, so its wall-clock duration is independent of the rects' size or distance. [channel: internal (timing)]

## IMPROVEMENT
none

## EVIDENCE
qdaux.asm, source-verified against the actual routine labels (CR-terminated source; labels trusted over line numbers). `import WhooshRect` / dispatch `dc.l WhooshRect-1 ;$1412` (toolset $12 = QDAux, function $14). `WhooshRect procname`: `jsl $e10064` incbusy; the NIL guard (`lda <@bigRect+1 / beq @nilRectangle`, same for `@smallRect+1`); `@copyRects` 8-byte rect snapshot; the sound block (`ldx #$8040` default, `and #$2000` bit29→`@noSound`, `bmi @thisSound` else `inx`→$8041, `phx` / `_SysBeep2`); `ldy @flags+2` / `jsr ZoomRect`; `pld/plb` + `jml $e10180` ToBusyStrip (ldy #12). `ZoomRect name` (temp1/zoomtemp2/temp3/temp4 DP equates) → `jsr Zoom2`. `Zoom2`: direction save (`and #$8000`), port select (`and #$4000` → `@useCurPort` else `_GetWMgrPort`/`_SetPort`), pen setup (`_SetPenSize` 2,1 / `_SetSolidPenPat` 15 / `_SetPenMode` 2), direction constants (`@zoomUp`: `#$AAAA`/`#1` = FixRatio(5,3) and `#$0BF4` weight; else `#$9999` = FixRatio(3,5) and `#1` weight = 1.0). `copyrects`: 24-byte zero-clear (`ldx #22 / stz workRect1,x`), `lda #7 / sta <temp3`, `_WaitUntil(0,0)` → `timeBetweenRects`. `lop2`: `jsr blender`, `lda #workRect3 / jsr frameRect`, the `workrect1+rectX1 ora rectX2 / beq skip1` erase guard + `jsr frameRect1`, the 16-byte `@loop` pipeline slide, `_FixMul` weight bump (`pei <temp1` × `pei <zoomtemp2`), `_WaitUntil(timeBetweenRects,$10)`, `dec <temp3 / bne lop2`. Teardown `jsr frameRect1` / `lda #workRect2 / jsr frameRect` / `_PenNormal`. `frameRect1`/`frameRect` → `pea workRect1>>16 / pha / _FrameRect`. `Blender` `lop200`: `_FixMul(zoomtemp2, bigRect,x)` + `_FixMul(1.0-zoomtemp2, smallRect,x)` + 32-bit stack add (`lda 1,s adc 5,s …`) + `_FixRound` → `sta workrect3,x`, `dex dex / bpl lop200`. `bigRect/smallRect/workRect1/workRect2/workRect3 DS.B 8` (contiguity noted in-source: "1, 2, and 3 must be together"). Header history: "Added WhooshRect call to animate zooming rectangles (stolen [from Finder])", bit30 = not-force-WMgr-port, "return right away if either rectangle pointer" is NIL, bit29 = no sound; in-source credits "Zoom RECT. By Andy Stadler. Optimized by Dan Oliver." (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified.) CALLER EXEMPLAR (FOLD-in from `prim.graphics.zoom_rect_animate`, source-verified in `GSToolbox/Scrap/scrap.asm`): the sample Clipboard app uses `_WhooshRect` as the window open/close whoosh — `ShowMainWindow` builds `bigRect` from `_GetPortRect` then `_LocalToGlobal` on BOTH corners (`#bigRect` and `#bigRect+4`), pushes flags `$8000_0000` (`pea $8000 / pea 0` = zoom-out), the seed `smallRect dc.w 14,14,15,15`, and `bigRect`, and calls `_WhooshRect` IMMEDIATELY BEFORE `_ShowWindow`; `ClipCloseProc` builds `bigRect` the same way, calls `_CloseWindow`, then pushes flags `0` (`lda #0 / pha / pha` = zoom-in) and `_WhooshRect` JUST AFTER the close — so the whoosh tethers the window to the tiny {14,14,15,15} spot it grows from / collapses to. Header change-log granularity (qdaux.asm, DAL): 14-Feb-91 add + "code originally by Andy Stadler, later modified by Dan Oliver and then Andy Nicholas"; 15-Feb-91 bit30 = do NOT force the WMgr port; 9-Mar-91 NIL-pointer early-return + `SysBeep2($8040)` open / `$8041` closed; bit29 = no sound.

## PROVENANCE
GS/OS 6.0.1 QuickDraw Auxiliary (QDAux tool set 18 / $12; qdaux.asm, `WhooshRect` $1412 → `ZoomRect`/`Zoom2`/`Blender`). Apple 1988-92 — the `WhooshRect` toolbox wrapper was added 14-Feb-91 by Dave Lyons (DAL); the underlying zoom engine is credited in-source to Andy Stadler, optimized by Dan Oliver, later modified by Andy Nicholas, and "borrowed from the Finder" (per the 14-Feb-91 DAL header change-log). occ. 2 (occ.1 = NEW, PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass missed this animation entirely; occ.2 = FOLD of `prim.graphics.zoom_rect_animate` 2026-07-07 — the same `WhooshRect` $1412 / `ZoomRect` / `Zoom2` / `Blender` engine, contributing the Scrap Clipboard caller exemplar `ShowMainWindow` / `ClipCloseProc` and the Andy-Nicholas credit; owned-redrawn, no bytes lifted). Cross-refs: sibling QDAux primitives `palette_scb_checkpoint` / `text_fit_ellipsize` / `sibling_toolset_wap_share` (same toolset / shared work-area pointer), the SANE/QuickDraw Fixed-math calls `FixMul` / `FixRound` / `FixRatio` this LERP is built on, and the caller exemplar in Scrap `scrap.asm` (`ShowMainWindow`, `ClipCloseProc`).
