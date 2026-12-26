# prim.graphics.overlay_port_retarget — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.overlay_port_retarget`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Window Manager). No Apple code copied.
> ROLE: The compositor's "one port, many layers" retarget. Instead of giving every window its own GrafPort in which to draw its frame chrome, the Window Manager keeps ONE shared, manager-owned GrafPort (structured to look like a window record) and RE-AIMS it at each window in turn: switch the current port to the WM port, translate its origin so local (0,0) lands on the target window's on-screen structure origin, offset the WM port's clip region by the same delta, and graft the target window's frame-control handle + frame flags into the shared record so the window defProc draws the right chrome. A symmetric un-retarget (offset the clip back, zero the origin, restore the caller's saved port) leaves the port clean for the next window. This is the mechanism behind StartFrameDrawing / EndFrameDrawing — the bracket every window-frame repaint runs inside.

## ALGORITHM
`moveWMgrOnWind` (given `<wind` = pointer to the target window record) does four things:
1. `setwmgrport` — refcount-save the caller's current port (`save_port`: bump `save_cnt`, and only if `old_port` is still zero capture GetPort into it), then `pushport` the WM's own GrafPort address and `_SetPort` to it. All subsequent drawing now goes through the single shared port.
2. `getwgrect` — read the target window's `wstrucRgn` bounds into `<wrect` (global/screen coordinates of the window's structure region).
3. Retarget origin + clip. Compute the two's-complement negation of `wrect.x1` and `wrect.y1` (`eor #$FFFF / inc a`) and `setTheOrigin` → `_SetOrigin(-x1, -y1)`, so the shared port's local origin now coincides with the window's on-screen structure origin. Then `pushclip` the port's ClipRgn handle and `_OffsetRgn` it by the SAME `(-x1, -y1)` delta so the clip travels with the origin.
4. Graft the window's chrome identity into the shared record: copy the target window's `wFrameCtls` (frame-control list handle) into `wmgr_wind+wControls`, and copy its `wFrame` flags — masked with `#_F_CTL_TIE` — into `wmgr_wind+wFrame`. The shared WM window-record now impersonates the target window for the defProc's benefit.

The caller then draws (frame chrome / defProc dispatch) through the retargeted port.

`moveWMgrBack` un-does it symmetrically: `pushclip` and `_OffsetRgn` the clip back by the negation of the port's own `GP_Bounds` origin (`port+GP_Bounds+x1/y1`, negated), `zeroOrigin` → `_SetOrigin(0,0)`, then `restore_port` (decrement `save_cnt`; only when it returns to zero `_SetPort` the saved `old_port` and clear it).

`StartFrameDrawing` / `EndFrameDrawing` are the public bracket: StartFrameDrawing first builds the occlusion-correct clip (`pushGray` desktop ∩ `wstrucRgn` via `_SectRgn`, then `SubStructLoop` subtracts every visible window above) and then calls `moveWMgrOnWind`; EndFrameDrawing calls `moveWMgrBack` then `fullPort` (`_CopyRgn` the gray desktop region back into the port's clip). Both bracket entries `IncBusyFlg` + switch to the WM direct page first.

## DATA MODEL
- WM globals (reached via `<data`): `wmgr_wind` (LONG) immediately followed by `port` (a 270-byte GrafPort) — laid out so the port "looks like a window record" (equates: `wmgr_wind equ …`; `port equ wmgr_wind+4  BYTE[270]`). This IS the single shared port that gets retargeted.
- WM direct-page scratch: `<wind` (pointer to target window record), `<wrect` (8-byte rect holding the target's `wstrucRgn` global bounds), `<old_port` (LONG — the caller's port captured once), `<save_cnt` (nesting refcount for the save/restore pair).
- Target window record fields READ: `wstrucRgn` (structure-region handle → global bounds), `wFrameCtls` (frame-control list handle), `wFrame` (frame-flags word).
- Shared-record fields WRITTEN each retarget: `port+GP_Bounds` (origin, via `_SetOrigin`), `port+GP_ClipRgn` (offset by the origin delta), `wmgr_wind+wControls` (grafted frame-control handle), `wmgr_wind+wFrame` (target frame flags AND `_F_CTL_TIE`).

## INVARIANTS
- ONE SHARED PORT IMPERSONATES EACH WINDOW IN TURN: there is no per-window GrafPort for frame drawing — a single WM-owned port (`wmgr_wind`+`port`, structured as a window record) is re-aimed at whichever window is being (re)painted. All layers' chrome flows through this one port. [channel: internal]
- ORIGIN + CLIP RETARGET ARE THE SAME DELTA: `_SetOrigin(-strucX1, -strucY1)` maps the port's local (0,0) onto the window's on-screen structure origin, and the port's ClipRgn is `_OffsetRgn`'d by the IDENTICAL `(-x1, -y1)` so drawing and clipping stay coherent. [channel: side-effect (screen-coordinate mapping)]
- SYMMETRIC BRACKET, BALANCED OR CORRUPT: `moveWMgrBack` reverses the clip offset (negation of the live `port+GP_Bounds` origin) and `_SetOrigin(0,0)`; `moveWMgrOnWind`↔`moveWMgrBack` (and `StartFrameDrawing`↔`EndFrameDrawing`) MUST be paired — an unbalanced bracket leaves the shared port with a stale origin/clip that mis-aims the next window's chrome. [channel: internal]
- REFCOUNTED PORT SAVE (REENTRANCY-SAFE): `save_port` captures the caller's real port into `old_port` only on the outermost entry (guarded by `save_cnt`) and `restore_port` re-installs it only when `save_cnt` returns to zero — nested retargets do not clobber the original port. [channel: internal]
- FRAME-CONTROL GRAFT SO THE DEFPROC SEES THE RIGHT CHROME: the shared record's `wControls` is pointed at the target window's `wFrameCtls` and its `wFrame` flags copied (masked `#_F_CTL_TIE`), so the window definition procedure draws the correct frame controls with the correct control-tie state while operating through the borrowed port. [channel: internal]
- FRAME DRAWING IS PRE-CLIPPED TO THE VISIBLE STRUCTURE (StartFrameDrawing): before retargeting, the port clip = `wstrucRgn` ∩ desktop − (all visible windows above via `SubStructLoop`), so chrome painted through the shared port is occluded correctly and only the exposed frame reaches the framebuffer. [channel: HW-bus (final SHR pixels)]

## IMPROVEMENT
none

## EVIDENCE
`windmgr.asm` (WUTIL.ASM append), verified against source labels:
- `moveWMgrOnWind` PROC — `setwmgrport`; `getwgrect` → `<wrect`; the `eor #$FFFF / inc a` origin negation into `setTheOrigin`; `pushclip` + `_OffsetRgn` by the same negated `wrect.x1/y1`; the `wFrameCtls` → `wmgr_wind+wControls` copy and `wFrame AND #_F_CTL_TIE` → `wmgr_wind+wFrame` graft (CR-lines ~8398-8455).
- `moveWMgrBack` PROC — `pushclip` + `_OffsetRgn` by the negated `port+GP_Bounds+x1/y1`, `zeroOrigin`, `brl restore_port` (CR-lines ~8462-8480).
- `setwmgrport` / `wmgrport2` PROC/ENTRY — `save_port` then `pushport` + `_SetPort` (CR-lines ~8543-8554); `save_port`/`restore_port` refcount via `save_cnt`+`old_port` (CR-lines ~8563-8623).
- `StartFrameDrawing` / `EndFrameDrawing` PROCs — `IncBusyFlg`/`tcd`; `pushGray` ∩ `wstrucRgn` `_SectRgn`, `SubStructLoop`, `moveWMgrOnWind`; and `moveWMgrBack` + `fullPort` (`_CopyRgn` gray into clip) (CR-lines ~1727-1778, `fullport` ~2541).
- Shared-port layout — `wmgr_wind`/`port` equates ("Make Window Manager port look like a window record"), `port+GP_ClipRgn` push in `pushclip` (WindMgrEquates.asm; `pushclip` ~CR-line 8990).
(CR-line numbers are approximate — the source is CR-terminated and drifts; the LABELS are authoritative. Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (GSToolbox/WindMgr/windmgr.asm — WFRAME/WUTIL/WSTATIC appends; WindMgrEquates.asm). Apple Computer, Inc. 1988-92 (source header credits Dan Oliver, © 1986-1988). occ. 1 (NEW; the "one shared manager-owned GrafPort retargeted onto each window" compositor mechanism, recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07; the sparse first pass captured the occlusion/repaint walkers but not the port-retarget substrate they all draw through). Cross-refs: `prim.graphics.window_occlusion_clip` (builds the clip this port carries — folds the former `layered_occlusion_subtract`, the F_VIS-gated topwind-seeded subtract), `prim.hi.update_visrgn_swap_bracket` (the visRgn-swap sibling for content updates), `prim.graphics.scoped_clip_region_bracket` (the same borrow-a-region-field idea, one field at a time — the field-swap form that absorbed the former `scoped_port_rgn_swap`).
