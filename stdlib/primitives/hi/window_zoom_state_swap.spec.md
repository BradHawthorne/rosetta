# prim.hi.window_zoom_state_swap — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.window_zoom_state_swap`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Window Manager). No Apple code copied.
> ROLE: The zoom/unzoom state toggle that lives inside the window defproc. A single defproc message (`wZoomWindow`, sent by the public `ZoomWindow` call) flips a window between its "standard" (user) size/position and its "full" (zoomed) size/position by toggling ONE flag bit and exchanging ONE stashed geometry slot with the live geometry — there is never a separate "standard rect" and "zoom rect" kept side by side. The off-screen state always lives in `wfull` (rect) + `woldYOrg`/`woldXOrg` (scroll origin); each toggle swaps it with the current state, clamps the origin to the new size, and resizes the window to the newly-restored rect. A companion guard (`ckZoom`, fired at the start of any window move) cancels the zoomed state and re-captures the current geometry as the next zoom target, so dragging a zoomed window redefines the toggle rather than springing back.

## ALGORITHM
`ZoomWindow` (windmgr.asm, tool call `$270E`) is the public entry: it sends the `wZoomWindow` request to the window's defproc via `callProc2`, which lands in `hZoomWindow` (WDefProc.asm). `hZoomWindow`:
1. FLIP THE FLAG FIRST. Read the frame-flags word `wframe`, `eor #F_ZOOMED`, store it back — the bit's NEW value is what selects direction for the rest of the routine.
2. CHOOSE THE ORIGIN PATH FROM THE NEW FLAG. `and #F_ZOOMED`: if the bit is now SET (`skip1`, going TO zoomed) it calls `saveWOrigin` — a one-way COPY of the current `y_origin`/`x_origin` into `woldYOrg`/`woldXOrg` (preserving the standard-size scroll origin). If the bit is now CLEAR (un-zooming) it instead calls `swap_origin` — an EXCHANGE of the live origin pair with the stashed pair (restoring the standard origin while parking the zoomed origin for next time).
3. SWAP THE RECT (both directions, `skip2`). `saveWRect` reads the current content bounds via `getRgnBounds wcontRgn` into DP scratch `w_wrect`, then walks the four rect words (`lop2`, x2 down to y1) performing an in-place exchange: `w_rect` (DP) receives the OLD `wfull` (the rect to apply now) and `wfull` receives the current content bounds (the state to return to on the next toggle).
4. CLAMP THE ORIGIN. Derive the new content width (X = `w_rect+x2 - w_rect+x1`) and height (A = `w_rect+y2 - w_rect+y1`), then `ck_origin` resets the origin if the new size would run it past the data area.
5. APPLY. Push a `0` redraw flag (`pea 0` = redraw the whole content), push `w_rect` (the rect to apply) via `pushrect`, push the window's port pointer, and `_ResizeWindow`; that makes the content = `w_rect` and repaints. Return `clc` (no error).

`ckZoom` (WDefProc.asm) is called from `hStartMove` at the start of a MoveWindow / DragWindow. It reads `wframe & F_ZOOMED`; if the window is not zoomed it exits (`beq exit`). If zoomed, it clears `F_ZOOMED` (`eor`), then calls `saveWRect` (so `wfull` now holds the current, pre-move zoomed geometry = the next zoom target) and `saveWOrigin` (parking the zoomed origin). It issues NO `_ResizeWindow` — `ckZoom` only re-labels the stored state, so the imminent move lands with the flag cleared and the toggle re-anchored at the current geometry.

## DATA MODEL
- `wframe` — window-record frame-flags word; `F_ZOOMED` = $0002 ("TRUE = window is full") is the toggle bit (`_F_ZOOMED` = $FFFD is its clear mask).
- `wfull` — 8-byte RECT at doc-record offset 220, in QuickDraw field order `y1,x1,y2,x2` (per the WindMgr rect equates `y1`=0, `x1`=2, `y2`=4, `x2`=6). The SINGLE stash slot for the opposite (off-screen) size/position; also settable by the app and initialized by `setDefFull` (see cross-refs).
- `y_origin` (232) / `x_origin` (234) — the live content scroll origin.
- `woldYOrg` (258) / `woldXOrg` (260) — the stash slot for the opposite scroll origin.
- `wcontRgn` — content-region handle; `getRgnBounds wcontRgn` yields the current content bounds.
- `w_rect` / `w_wrect` — defproc direct-page scratch rects: `w_rect` = the rect to apply after the swap, `w_wrect` = the freshly-fetched current content bounds.
- defproc command `wZoomWindow` (defproc request index 28) — dispatched from the public `ZoomWindow` ($270E) call into `hZoomWindow`.

## INVARIANTS
- SINGLE-SLOT SWAP, NOT DUAL STORAGE: only `wfull` + `woldYOrg`/`woldXOrg` hold the off-screen geometry, and `saveWRect` is a symmetric in-place exchange (`wfull` ↔ current content bounds), so one field pair round-trips zoom↔unzoom with no separate "standard" and "zoomed" records ever coexisting. [channel: internal]
- FLAG-FIRST, THEN DIRECTION: `hZoomWindow` `eor`s `F_ZOOMED` BEFORE branching, and the flag's post-toggle value is the sole selector of the origin path (save vs swap); the stored flag and the applied geometry can never disagree. [channel: side-effect (wframe)]
- ASYMMETRIC ORIGIN HANDLING: zooming COPIES the current origin into the stash (`saveWOrigin`, one-way — there is no prior zoomed origin worth preserving on the way in); un-zooming EXCHANGES it (`swap_origin`) so the zoomed origin survives for a subsequent re-zoom. [channel: internal]
- RESIZE IS THE ONLY VISIBLE EFFECT: the toggle paints nothing itself — after the swap, `ck_origin` clamps the origin to the new size and `_ResizeWindow` (with a `0` full-content redraw flag) applies `w_rect`; the content resize/redraw is what carries the change to the screen. [channel: side-effect -> HW-bus (screen repaint via ResizeWindow)]
- A MOVE CANCELS THE ZOOM: `hStartMove → ckZoom` clears `F_ZOOMED` and re-captures the current (pre-move) rect+origin as the next zoom target (`saveWRect`/`saveWOrigin`, no resize), so dragging a zoomed window turns the drag position into the new "standard" state and re-anchors the toggle instead of snapping back. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
WDefProc.asm: `hZoomWindow` PROC (label ~L2677) — `ldy #wframe` / `eor #F_ZOOMED` / `sta`, then `and #F_ZOOMED` / `bne skip1`; un-zoom path `jsr swap_origin`; `skip1 jsr saveWOrigin`; `skip2 jsr saveWRect`; content width/height from `w_rect+x2 - x1` and `w_rect+y2 - y1` → `jsr ck_origin`; `pea 0` + `pushrect` + port ptr → `_ResizeWindow`; `clc` / `rts`. `saveWOrigin` (label ~L2744) copies `y_origin`→`woldYOrg`, `x_origin`→`woldXOrg`. `saveWRect` (label ~L2768) does `getRgnBounds wcontRgn` then `lop2` swapping `wfull` ↔ `w_wrect` across the four rect words. `swap_origin` (label ~L2889) calls `swap_word` on `y_origin`/`woldYOrg` then `x_origin`/`woldXOrg`. `ckZoom` (label ~L2858) gates on `wframe & F_ZOOMED` (`beq exit`), `eor #F_ZOOMED` to clear, then `saveWRect` + `saveWOrigin`, no resize; it is invoked by `hStartMove` (label ~L2834, `jsr ckZoom`). windmgr.asm: `ZoomWindow` PROC (label ~L6888) `lda #wZoomWindow` / `jsr callProc2`; dispatch slot `DC.L ZoomWindow-1 ;$270E` (~L744); `ResizeWindow` PROC (~L6185) clones the passed rect and `sizeguts`-resizes the content. Equates (WindMgrEquates.asm): `F_ZOOMED`=$0002 / `_F_ZOOMED`=$FFFD (~L221/240); rect field order `y1`=0,`x1`=2,`y2`=4,`x2`=6 (~L86-89). Window-record field offsets (WDefProc.asm header ~L96-111): `wfull`=220, `y_origin`=232, `x_origin`=234, `woldYOrg`=258, `woldXOrg`=260. Source is CR-terminated so line numbers drift — the LABELS above are authoritative. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (WindMgr — WDefProc.asm `hZoomWindow`, `saveWOrigin`, `saveWRect`, `swap_origin`, `ckZoom`, `hStartMove`; windmgr.asm `ZoomWindow`, `ResizeWindow`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the zoom/unzoom geometry toggle the sparse first pass did not capture). Cross-refs: `prim.hi.momentary_box_track` (the TrackZoom title-bar box tracker that decides WHEN to call `ZoomWindow`), `prim.hi.default_zoom_rect_calc` (`setDefFull`, which computes the default `wfull` this toggle swaps in), and `prim.graphics.layer_move_blit_repair` (the MoveWindow path whose `hStartMove` fires `ckZoom`).
