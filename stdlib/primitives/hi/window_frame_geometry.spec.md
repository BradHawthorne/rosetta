# prim.hi.window_frame_geometry — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.window_frame_geometry`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Window Manager, standard document-window defproc). No Apple code copied.
> ROLE: The `wCalcRgns` half of the window defproc — turn a window's CONTENT rectangle into its two stored regions (content + structure/frame) by accreting one chrome element per frame-flag bit. The content region is the pristine content bounds; the structure region is that same rect grown per-side (frame outline all around, title/info bars on top, scroll-bar gutters on right/bottom), each addition gated on a single bit of the `wFrame` word. Both are stored back into the window record as rectangular regions. This is pure geometry — the SAME defproc flow then falls through into control creation (the sibling `prim.hi.frame_control_factory`), which is out of scope here.

## ALGORITHM
The Window Manager sends the standard defproc the `wCalcRgns` message (task code 2 in `taskTable`) whenever a window's regions must be (re)derived — at creation, move, resize, or zoom. The `docRgns` handler runs:

1. **Derive content bounds in global coords.** `getGlobalRect` reads the port's `GP_PortRect` and subtracts the port `boundsRect` origin, promoting the content rectangle from port-local into the global (desktop) frame the Window Manager composites in; the result lands in the working rect `w_wrect`.
2. **Clone to a mutable frame rect.** `cloneRect` copies `w_wrect` into `w_rect`; content height/width (`contentH`/`contentW`) are saved for the downstream control factory.
3. **Emit the content region.** `_RectRgn` sets the window record's `wContRgn` handle from the untouched `w_rect` — the content region is the exact content bounds, a rectangle.
4. **Grow the SAME rect into the frame, one chrome element per flag bit** (`w_rect` is mutated in place):
   - Read `wFrame` into a local (`frame`). If any of `F_RSCRL|F_BSCRL|F_GROW` is set, `_GrowSize` yields the grow-box `growWidth`/`growHeight`; otherwise the query is skipped (`skip404`).
   - `skip404`: `_InsetRect` `w_rect` by `(-lineW, -1)` — a NEGATIVE inset EXPANDS the rect outward on all four sides by the window outline (horizontally by the WMgr-global `lineW`, vertically by 1).
   - Title bar (`skip400` gate): tested on the SIGN bit (`bpl skip400`, since `F_TITLE = $8000`). If present, raise the top: `w_rect.y1 -= titleHeight`, then `inc a` — the `+1` shares one line with the neighbor below.
   - Info bar (`skip401` gate): if `F_INFO`, `w_rect.y1 -= wInfoHeight` then `inc a` (share top line). `wInfoHeight` is a per-window field (read via `[w_wind]`); `titleHeight`/`lineW` are WMgr globals (read via `[globals]`).
   - Right scroll bar (`skip402` gate): if `F_RSCRL`, `w_rect.x2 += growWidth` then `-= lineW`.
   - Bottom scroll bar (`skip403` gate): if `F_BSCRL`, `w_rect.y2 += growHeight` then `dec a`.
5. **Emit the structure region.** `skip403`: `_RectRgn` sets `wStrucRgn` from the accreted `w_rect` — the structure region strictly encloses the content region.

Accretion order is fixed: outline (all sides) → title (top) → info (top, stacked above the title) → right-scroll (right) → bottom-scroll (bottom). After emitting `wStrucRgn` the defproc falls through into frame-control creation (`prim.hi.frame_control_factory`).

## DATA MODEL
- `w_wind`: window-record pointer. Fields touched: `wFrame` (flags word), `wContRgn`/`wStrucRgn` (region handles, outputs), `wInfoHeight` (info-bar height), and the `wport` GrafPort prefix (`GP_PortRect`, `boundsRect`).
- `frame`: local copy of `wFrame`. Bits consumed: `F_TITLE $8000` (sign), `F_RSCRL $1000`, `F_BSCRL $0800`, `F_GROW $0400`, `F_INFO $0010`. (`F_CLOSE $4000` / `F_ZOOM $0100` are read by the control factory, not the geometry.)
- `w_wrect`: content bounds in global coords (from `getGlobalRect`).
- `w_rect`: working rect — starts equal to the content bounds, then mutated in place into the structure/frame bounds.
- `growWidth`/`growHeight`: grow-box dimensions from `_GrowSize`; `growWidth` feeds the right-scroll extent, `growHeight` the bottom-scroll extent.
- WMgr globals (via `[globals],y`): `lineW` (frame line width), `titleHeight` (title-bar height).
- `contentH`/`contentW`: saved content dimensions, carried into the downstream control factory.
- Outputs: `wContRgn` handle ← `RectRgn(content bounds)`; `wStrucRgn` handle ← `RectRgn(accreted frame bounds)`.

## INVARIANTS
- CONTENT IS THE PRISTINE BASE, STRUCTURE IS ITS SUPERSET: `wContRgn` is emitted from the untouched content bounds FIRST; the same rect (`w_rect`) is then grown in place and emitted as `wStrucRgn`. Both are rectangular (`_RectRgn`), and struc ⊇ cont by construction. [channel: side-effect (writes wContRgn then wStrucRgn handles in the window record)]
- ONE CHROME ELEMENT PER FLAG BIT, ACCRETED PER-SIDE: each element is added only if its `wFrame` bit is set, and each adds to a specific side — outline inset all-around (`skip404`), title + info to the TOP (`skip400`/`skip401`), right-scroll to `x2` (`skip402`), bottom-scroll to `y2` (`skip403`). The top can be raised twice (title then info stack). [channel: input (wFrame) → geometry]
- TITLE PRESENCE TESTED ON THE SIGN BIT: `F_TITLE = $8000`, so title presence is a one-instruction `bpl` on the flags word rather than an AND-mask. [channel: internal]
- SHARED FRAME LINES: after each of the title and info top-raises, an `inc a` ("share top line") backs the edge off by one, so a bar's border coincides with its neighbor's frame line instead of double-drawing; the bottom-scroll `dec a` is the symmetric case on `y2`. [channel: side-effect (region bounds → chrome visual parity)]
- GROW-BOX SIZE QUERIED ONLY WHEN NEEDED, ALWAYS BEFORE USE: `_GrowSize` is skipped unless `F_RSCRL|F_BSCRL|F_GROW`; `growWidth`/`growHeight` are consumed only under `F_RSCRL`/`F_BSCRL` (a subset of that gate), so a scroll extent never reads an uninitialized grow dimension. [channel: internal]
- REGIONS ARE PORT-DERIVED, PROMOTED TO GLOBAL: `getGlobalRect` subtracts the port `boundsRect` origin from `GP_PortRect`, so both stored regions live in the global desktop coordinate frame, independent of the port's local origin. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
`WDefProc.asm`, `docRgns` handler (dispatched as `wCalcRgns` = task code 2 in `taskTable`, `DC.W docRgns 2 "Compute struc and content regions"`):
- `getGlobalRect` (`PROC`): `w_wrect = wport.GP_PortRect − wport.boundsRect origin` (four `lda [w_wind],y / sec / sbc [w_wind],y` per corner).
- `cloneRect` (`PROC`): copies `w_wrect` → `w_rect`; `contentH`/`contentW` saved from `w_rect.y2−y1` / `x2−x1`.
- `_RectRgn` into `wcontRgn+2` (the content region).
- Grow gate: `lda [w_wind],#wframe; and #F_RSCRL+F_BSCRL+F_GROW; beq skip404`; else `_GrowSize` → `growHeight`/`growWidth`.
- `skip404`: `_InsetRect` with `−lineW` (`eor #$FFFF / inc a`) and `pea $FFFF` (−1) — "Expand window RECT by width of frame."
- Title: `lda <frame; bpl skip400`; `w_rect.y1 = y1 − titleHeight`, `inc a "Share top line"`.
- `skip400` (info): `and #F_INFO; beq skip401`; `w_rect.y1 = y1 − [w_wind]:wInfoHeight`, `inc a`.
- `skip401` (right scroll): `and #F_RSCRL; beq skip402`; `w_rect.x2 = x2 + growWidth − lineW`.
- `skip402` (bottom scroll): `and #F_BSCRL; beq skip403`; `w_rect.y2 = y2 + growHeight`, `dec a`.
- `skip403`: `_RectRgn` into `wstrucRgn+2` (the structure region).
- Flag/field equates (`WindMgrEquates.asm`): `F_TITLE $8000`, `F_CLOSE $4000`, `F_RSCRL $1000`, `F_BSCRL $0800`, `F_GROW $0400`, `F_ZOOM $0100`, `F_INFO $0010`; `wStrucRgn`/`wContRgn` handle offsets; `lineW`/`titleHeight` as WMgr-global offsets. `wInfoHeight` field equate in `WCtlDef.asm` / `WDefProc.asm`.
- Boundary: after `skip403`'s `_RectRgn`, `docRgns` falls through (`GetPort` → `and #(all frame flags); bne ok403; brl setDefFull`) into control creation `ok403/ok404/makeInfo/makeVScroll/makeGrow/makeHScroll` — that half is the sibling `prim.hi.frame_control_factory`, NOT part of this primitive.

Source-line-verified against the CR-terminated `WDefProc.asm` (labels trusted over line numbers).

## PROVENANCE
GS/OS 6.0.1 Window Manager (`GSToolbox/WindMgr/WDefProc.asm`, `docRgns` / `wCalcRgns` message of the standard document-window defproc). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07; the sparse first pass captured the control-factory half but not the region-geometry accretion). Cross-refs: `prim.hi.frame_control_factory` (the control-creation continuation of the same defproc flow), `prim.hi.default_zoom_rect_calc` (`setDefFull` — derives per-side border thickness as struc-minus-cont, the inverse of this accretion), `prim.hi.window_record` (the wContRgn/wStrucRgn/wFrame field model).
