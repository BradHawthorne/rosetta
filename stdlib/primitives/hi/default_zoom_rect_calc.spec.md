# prim.hi.default_zoom_rect_calc — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.default_zoom_rect_calc`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Window Manager, standard window defProc). No Apple code copied.
> ROLE: The window's default-geometry solver. Given ONLY the window's two live regions (structure + content) and the live desktop bounds, it derives the window's own chrome thickness (per side, per axis) and from that computes two defaults on demand: the default maximum grow size and the default zoom/full RECT. The governing idea — the zoom rect is the CONTENT rectangle that makes the window's STRUCTURE region exactly fill the usable desktop — so a window zooms to fill the screen accounting for its own title bar / borders / scroll bars, whatever their thickness. Each output is filled only when the caller left it zero (sentinel = "use the default"), so app-supplied max-grow or zoom rects are never clobbered.

## ALGORITHM
`setDefFull` runs in three stages, all in window-global coordinates.

1. **Measure chrome (per axis).** `getRgnBounds wstrucRgn` puts the structure bounds in `w_wrect`; `cloneRect` copies them into `w_rect`. `getRgnBounds wcontRgn` overwrites `w_wrect` with the content bounds. Loop `lop410` runs the two axes (`ldx #2` → horizontal x1/x2 pair, then `dex dex` → vertical y1/y2 pair): (a) content extent = `cont.hi − cont.lo`, stashed in the `w_wrect` hi slot; (b) total border thickness = `(struc.hi − struc.lo) − content extent`, stashed in the `w_rect` hi slot; (c) leading border = `cont.lo − struc.lo` (top border height / left border width), stashed in the `w_rect` lo slot. After the loop `w_rect` holds, per axis, `{lo = leading border, hi = total border}`.

2. **Solve max content against the desktop.** `getDeskBounds` (`_Desktop` command 2 → the desktop region's `Rgn_Bounds`, which excludes the menu bar) loads `w_wrect` with the usable desktop rect. Loop `lop411` (same two-axis walk) computes `max content extent = (desktop.hi − desktop.lo) − total border`, stored back into the `w_rect` hi slot. Now `w_rect` per axis = `{lo = leading border, hi = max content size}`.

3. **Emit the three defaults, each gated on a zero sentinel.** `wmaxheight`: if the record field is nonzero leave it, else write `w_rect` vertical-size. `wmaxwidth`: same with the horizontal size. `wfull` (whole RECT gated by the single word `wfull+y2` being zero): full top = `desktop.top + leading-top-border`; full bottom = `full top + max height`; full left = `desktop.left + leading-left-border`; full right = `full left + max width`. Returns carry clear (no error).

Two Window Manager entry points fall into `setDefFull` as a tail (`brl`): `hSetMaxGrow` (after storing the caller's max height/width — recompute any left-zero default) and the zoom-rect setter (after moving a new zoom RECT into `wfull` — recompute a left-zero default zoom rect).

## DATA MODEL
- **Rect layout** `{y1, x1, y2, x2}` = `{top, left, bottom, right}` at offsets `0,2,4,6`. The two-axis walk uses `ldx #2` then `dex dex` so `x=2` visits the horizontal pair (`x1`,`x2` → width) and `x=0` visits the vertical pair (`y1`,`y2` → height). The "hi" slot (`y2`/`x2`) is reused in place to carry a computed *size* rather than a coordinate.
- **Scratch:** `w_wrect` and `w_rect` are two direct-page rects (both trashed on exit, per the header contract). `w_rect` is the accumulator: `{lo = leading border, hi = border-then-max-content}`; `w_wrect` holds successively the struc bounds, the content bounds, then the desktop bounds.
- **Inputs (read via handle `w_wind`):** `wstrucRgn`, `wcontRgn` (region handles), plus the sentinel fields `wmaxheight`, `wmaxwidth`, `wfull` (RECT).
- **External input:** desktop region from `_Desktop` (cmd 2), field `Rgn_Bounds`.
- **Outputs (written into the window record):** `wmaxheight`, `wmaxwidth`, `wfull` — each only if it was zero on entry.

## INVARIANTS
- **ZERO-SENTINEL DEFAULT FILL:** each of the three outputs is written ONLY when its current field is zero; a nonzero field means "caller-supplied, leave alone". The whole `wfull` RECT is gated by a single sentinel word (`wfull+y2`), so a partially-filled rect is never mixed with computed values. [channel: side-effect]
- **BORDER = STRUC − CONT, PER SIDE AND PER AXIS:** total border thickness (per axis) = structure extent − content extent; leading (top/left) border = content origin − structure origin. Computed independently for the horizontal and vertical axes by the single `ldx #2` two-pass loop — the routine never assumes a fixed chrome size, so it is correct for any defProc's frame. [channel: internal]
- **ZOOM RECT MAKES THE STRUCTURE FILL THE DESKTOP:** the full/zoom RECT is emitted in CONTENT coordinates such that, when the window is grown to it, its STRUCTURE region exactly spans the usable desktop — origin = desktop origin + leading border, size = desktop extent − total border. [channel: internal]
- **GEOMETRY TRACKS THE LIVE DESKTOP:** desktop bounds come from `_Desktop`'s current region (menu-bar-excluded), not a constant — so the max-grow limit and zoom rect reflect the desktop as it is at call time (resolution / menu-bar state). [channel: external-input]

## IMPROVEMENT
none

## EVIDENCE
`WDefProc.asm` (GSToolbox/WindMgr), routine `setDefFull` (ENTRY `setDefFull`; header comment "Set default maximum grow size and full size and position", documenting the three zero-sentinel inputs `wmaxheight`/`wmaxwidth`/`wfull+y2`). Border derivation: loop `lop410` (`ldx #2` two-axis walk) computing content extent, `(struc extent) − (content extent)` = total border, and `cont.lo − struc.lo` = leading border. Desktop solve: `jsr getDeskBounds` then loop `lop411` computing `(desktop extent) − border` = max content. Emit: `wmaxheight` guard at `ok410`, `wmaxwidth` guard at `ok411`, `wfull` RECT built between `ok411`/`exit410` (`desktop.top + border.top`, `+ max height`, `desktop.left + border.left`, `+ max width`). Helpers: `getRgnBounds` (deref region handle → `enter1` → copy `Rgn_Bounds` into `w_wrect`), `cloneRect` (`w_wrect` → `w_rect`), `getDeskBounds` (`_Desktop` cmd 2 → handle → `Rgn_Bounds` → `w_wrect`). Consumers: `hSetMaxGrow` (`brl setDefFull` "Check to set default max grow") and the zoom-rect setter (`brl setDefFull` "Check to set default zoom RECT", after moving the new RECT into `wfull` via `hGetZoomRect`). Source-line-verified against the CR-normalized copy; labels (not line numbers) are authoritative.

## PROVENANCE
GS/OS 6.0.1 Window Manager (WDefProc.asm — "routines common to standard window defProcs", written by Dan Oliver), routine `setDefFull`. Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.hi.window_zoom_state_swap` (the zoom toggle that reads/writes `wfull` this fills), `prim.hi.window_frame_geometry` (`docRgns`, which builds the `wstrucRgn`/`wcontRgn` this measures).
