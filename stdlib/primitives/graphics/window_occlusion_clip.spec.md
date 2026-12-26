# prim.graphics.window_occlusion_clip — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.window_occlusion_clip`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Window Manager). No Apple code copied.
> ROLE: The Window Manager's occlusion-clip kernel — given a target window, compute the region it may safely draw into by walking the front-to-back window chain from the topmost window down to (but NOT including) the target, and DiffRgn-subtracting each higher window's whole structure region from an accumulator region. The result is "everything above this window, punched out" — the window's currently-visible slice under overlapping siblings. Every chrome-draw, info-bar redraw, drag-outline, and move/repair path in the manager clips through this one walk. Folds `prim.graphics.layered_occlusion_subtract` (the `clipabove`/`SubStructLoop` kernel); the `clipVis` form is the same walk applied to the Window Manager port's clip handle.

## ALGORITHM
One linked-list walk, two entry shapes over the same body.

Seed an accumulator region, then walk the z-ordered window chain from the top toward the target, subtracting each higher window's structure region:

1. **Seed the accumulator.** Three seeding disciplines exist:
   - `clipVis` (WDefProc): `_GetWMgrPort`, then read the Window Manager port's `clipRgn` handle — the accumulator IS the live port clip handle (subtraction mutates the port clip in place).
   - `clipabove` (windmgr): `_SectRgn` of the current clip with `GrayRgn` (the desktop) → accumulator bounded to the desktop.
   - `clipgabove` (windmgr): `fullport` = `_CopyRgn GrayRgn → clip`, i.e. seed the accumulator as a fresh copy of the whole desktop.
2. **Pick the start-of-walk (top) window.** `clipVis` calls `_FrontWindow` and subtracts `#wPort` from the returned port pointer to recover the window-record base; `SubStructLoop` reads the manager global `topwind` directly. Both name the topmost window in z-order.
3. **Walk down the chain (`lop1`).** For the current window:
   - (SubStructLoop only) gate on visibility: `ldy #wframe / and #F_VIS / beq nextwind` — invisible windows are skipped. The `clipVis` form omits this gate and subtracts every higher window unconditionally.
   - `_DiffRgn`: accumulator ← accumulator − `[window]wStrucRgn`. The result region handle passed to `_DiffRgn` is the accumulator itself, so the punch-out is in place.
   - Advance: read the next-window pointer at record offset 0 (`ldy #2 / lda [work],y / tax / lda [work]` — the 4-byte `wNext` link) into the cursor.
4. **Terminate at the target.** At `enter1` the cursor is compared to the target window (`cmp <wind / cpx <wind+2`, or `<w_wind`); the loop exits the instant the cursor reaches the target — so the target's OWN `wStrucRgn` is never subtracted. `SubStructLoop` then falls to `testclip` (sets the empty/non-empty flag); `clipVis` falls to `startFrameDraw`.

Net result: the accumulator holds (seed) minus (union of the structure regions of every window strictly in front of the target).

## DATA MODEL
- **Window chain:** a singly-linked front-to-back list. Record offset 0 = `wNext` (4-byte pointer to the next lower window; NIL at the bottom). Manager global `topwind` = the front-most window record.
- **Window record fields:** `wframe`/`wFrame` = frame-flags word (`F_VIS` = visible bit); `wStrucRgn` = handle of the window's structure region (whole window incl. title bar / frame, NOT just content); an embedded GrafPort at offset `wPort` (so `FrontWindow_result − wPort` = record base).
- **Accumulator:** a region handle. In `clipVis` it is the Window Manager port's `clipRgn` field (mutated in place); in `SubStructLoop` it is the caller's `clip`/`rgnptr` region.
- **`GrayRgn`:** the desktop region global — the outer bound of any window's visibility.
- **Target:** `wind` (windmgr) / `w_wind` (WDefProc) = the window to stop at (its structure is preserved; only occluders above it are removed).

## INVARIANTS
- TOP-DOWN, STOP-AT-TARGET: the walk starts at the front-most window and terminates the moment the cursor equals the target, so exactly the windows STRICTLY ABOVE the target are subtracted and the target's own `wStrucRgn` is never punched out. [channel: internal]
- WHOLE-STRUCTURE OCCLUSION: each occluder is removed by its `wStrucRgn` (frame + content), never `contentRgn` — an overlapping window's title bar and border occlude too. [channel: internal]
- VISIBLE-ONLY GATE (SubStructLoop form): `and #F_VIS / beq nextwind` skips hidden windows so they do not clip visible ones; the `clipVis` form omits this gate and subtracts every higher window unconditionally. [channel: input -> output]
- DESKTOP-BOUNDED SEED (clipabove/clipgabove forms): the accumulator is first `_SectRgn`'d with — or `_CopyRgn`'d from — `GrayRgn`, so the visible result can never exceed the desktop. [channel: internal]
- IN-PLACE ACCUMULATOR, ZERO PER-WINDOW ALLOC: `_DiffRgn`'s result region handle is the accumulator itself, so N occluders cost N DiffRgns and no intermediate region allocations; `clipVis` mutates the live WMgr-port clip handle directly. [channel: side-effect]
- EMPTINESS SIGNAL: `SubStructLoop` exits through `testclip`, setting Equal=FALSE when the resulting region is NIL/empty — callers branch on a fully-occluded window without re-scanning. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
- **WDefProc.asm `clipVis`** (`ENTRY clipVis`): `_GetWMgrPort` → `windPtr`; `ldy #clipRgn / lda [windPtr],y` seeds `clipVisRgn` from the WMgr port clip handle; `_FrontWindow` then `sbc #wPort` recovers the record base; `lop1` pushes `clipVisRgn` (src1) + `[windPtr]wStrucRgn` (src2) + `clipVisRgn` (result) and `_DiffRgn`s; `ldy #2` follows `wNext`; `enter1` `cmp <w_wind / cpx <w_wind+2` terminates; falls to `startFrameDraw`. No `F_VIS` gate.
- **windmgr.asm `SubStructLoop`** (`ENTRY SubStructLoop`, PROC body): `lda <topwind` seeds the cursor; `lop1` = `ldy #wframe / and #F_VIS / beq nextwind`, then `pushclip` (src1) + `[work]wstrucRgn` (src2) + `pushclip` (result) + `_DiffRgn`; `nextwind` reads `wNext` at offset 2; `enter1` `cmp <wind / cpx <wind+2` terminates; `exit brl testclip`.
- **windmgr.asm `clipabove`** (`ENTRY clipabove`): `pushGray` + `pushclip` + `pushclip` + `_SectRgn` (clip ∩ desktop) then `brl SubStructLoop`.
- **windmgr.asm `clipgabove`** (`PROC`): `jsr fullport` (= `pushGray / pushclip / _CopyRgn`, seed clip = desktop copy) then `brl SubStructLoop`.
- **Caller anchor:** windmgr.asm drag path — comment `Compute the window's visible structRgn` → `_SetClip` window's `wstrucRgn`, `jsr clipabove` yielding `clip = visible region`; WDefProc.asm `hDrawInfo` `ok1 jsr clipVis` ("Set visRgn to clip windows above").
- Verified against `GSToolbox/WindMgr/windmgr.asm` and `GSToolbox/WindMgr/WDefProc.asm` (CR-terminated; trust the labels above, not line numbers).

## PROVENANCE
GS/OS 6.0.1 Window Manager (GSToolbox/WindMgr/windmgr.asm `SubStructLoop` / `clipabove` / `clipgabove`; GSToolbox/WindMgr/WDefProc.asm `clipVis`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Folds `prim.graphics.layered_occlusion_subtract` (the `clipabove`/`SubStructLoop` kernel — same walk, `topwind`-seeded, F_VIS-gated). Cross-refs: `prim.graphics.occlusion_repaint_walk` (consumes the resulting clip to repaint damage), `prim.graphics.layer_move_blit_repair` (calls `clipabove` to bound its move blit), `prim.graphics.scoped_clip_region_bracket` (the port-clip save/restore this mutates in the `clipVis` form).
