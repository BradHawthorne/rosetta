# prim.hi.update_visrgn_swap_bracket — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.update_visrgn_swap_bracket`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Window Manager). No Apple code copied.
> ROLE: The Window Manager's update-drawing bracket — BeginUpdate/EndUpdate temporarily install the DAMAGED area as the port's visRgn so that every QuickDraw call issued between them auto-clips to exactly the pixels that need repainting. BeginUpdate intersects the window's accumulated updateRgn with its live visRgn and then SWAPS the two region HANDLES between the port's visRgn field and the window record's updateRgn field (a two-slot stack exchange, never a region-data copy); it also saves and re-targets the current port to the window's own port. EndUpdate swaps the two handles back, empties the (now-consumed) update region, and restores the caller's port. A global WindowUpdateCount tracks bracket nesting depth. The point is safety: the drawing code between the brackets can paint the whole content and QuickDraw silently discards everything outside the damage.

## ALGORITHM
`BeginUpdate(portPtr)` runs `setup` (acquire the Window Manager reentrancy mutex via IncBusyFlg, switch to the WMgr direct page, and resolve the passed port pointer to the window record `<wind` via get_wptr), increments the global `WindowUpdateCount`, then calls `startupdate`. `startupdate` does three things: (1) `_OffsetRgn` the window's `wupdateRgn` by the window port's bounds origin (`wport+GP_Bounds`) to bring the accumulated damage from global into port-LOCAL coordinates; (2) `_SectRgn(visRgn, updateRgn -> updateRgn)` so the update region becomes `updateRgn ∩ visRgn` (drawing can never escape the real visible area even if the app over-invalidated); (3) `jsr swapRgn` to exchange the visRgn and updateRgn handles, then `save_port` to stash the caller's current port. Back in BeginUpdate, `get_portptr` + `_SetPort` re-targets QuickDraw's current port to the window's own port, and control returns via `pop4bytes`.

`swapRgn` is a pure HANDLE exchange using the stack as a two-slot temp: `pushandle` pushes the port's visRgn handle (`wport+GP_VisRgn`), `pushandle` pushes the window's `wupdateRgn` handle, then two `pla` pairs store the pulled handles back CROSSED — the updateRgn handle lands in `wport+GP_VisRgn` and the visRgn handle lands in `wupdateRgn`. Because `_SectRgn` wrote its result into the region OBJECT reached through the updateRgn handle, after the swap the port's visRgn points at the damaged-area region while the original full visRgn region object is parked (untouched) in `wupdateRgn`.

`EndUpdate(portPtr)` runs `setup`, decrements `WindowUpdateCount`, then calls `finiupdate`: `jsr swapRgn` exchanges the handles back (port's visRgn regains its original region object; the damaged-area region object returns to `wupdateRgn`), `_SetEmptyRgn(wupdateRgn)` empties the now-repainted damage, and `restore_port` re-installs the caller's saved port. `save_port`/`restore_port` are nesting-safe: `save_port` captures `old_port` only on the first nest (when `old_port` is zero) and bumps `save_cnt`; `restore_port` `_SetPort`s back only when `save_cnt` decrements to zero.

## DATA MODEL
- `wupdateRgn` (window record): RgnHandle for the window's accumulated damage; the exchange partner and the drawing clip during the bracket.
- `wport+GP_VisRgn` (embedded GrafPort): RgnHandle for the port's visible region; holds the damage clip while the bracket is open, the original visRgn otherwise.
- `wport+GP_Bounds` (embedded GrafPort): the port bounds origin used by `_OffsetRgn` to convert the update region from global to port-local coordinates.
- `WindowUpdateCount`: a global word (added 24-Sep-90 DAL; inline, non-ROMmable) counting nested Begin/EndUpdate depth.
- `old_port` / `save_cnt` (WMgr direct page): nesting-safe saved caller port + nest counter for save_port/restore_port.
- stack: the two-slot temporary the handle exchange (`swapRgn`) runs through — never a region buffer.

## INVARIANTS
- HANDLE SWAP, NOT DATA COPY: the visRgn⇄updateRgn exchange moves two RgnHandle values through the stack in O(1); `_SectRgn` targets the update handle's region object, so the ORIGINAL visRgn region object is never mutated and is restored intact by the symmetric swap. [channel: internal]
- DAMAGE-CLIP INSTALLED AS VISRGN: between BeginUpdate and EndUpdate the port's visRgn is `updateRgn ∩ visRgn` (port-local), so ALL QuickDraw drawing auto-clips to exactly the damaged, actually-visible pixels — draw-everything-safely. [channel: side-effect]
- GLOBAL→LOCAL NORMALIZATION: `_OffsetRgn` shifts the accumulated update region by the window port's bounds origin before intersecting/installing, so the installed clip is in the port's local coordinate system. [channel: internal]
- SYMMETRIC BRACKET + PORT RETARGET: BeginUpdate saves the caller port (nesting-safe via save_cnt/old_port) and `_SetPort`s to the window's port; EndUpdate restores it. finiupdate BOTH swaps the handles back AND `_SetEmptyRgn`s the update region so the consumed damage is cleared. [channel: side-effect]
- NESTED-UPDATE DEPTH COUNTER: `WindowUpdateCount` is incremented on BeginUpdate and decremented on EndUpdate, tracking bracket nesting as a global. [channel: internal]
- REENTRANCY MUTEX + WMGR DP: `setup` takes IncBusyFlg and switches to the Window Manager's direct page, resolving the passed port pointer to `<wind` before any region field is touched. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
windmgr.asm `BeginUpdate` PROC (label BeginUpdate): `jsr setup`, inc `WindowUpdateCount`, `jsr startupdate`, `get_portptr` + `_SetPort`, `phb`/`brl pop4bytes`. `startupdate` (EXPORT): `_OffsetRgn` of `wupdateRgn` by `wport+GP_Bounds+x1` ("Make update local to window"), `_SectRgn` with visRgn+updateRgn into `wupdateRgn` ("Put the intersection of vis and update into update"), `jsr swapRgn`, `jsr save_port`. `EndUpdate` (EXPORT): `jsr setup`, dec `WindowUpdateCount`, `jsr finiupdate`. `finiupdate` (EXPORT): `jsr swapRgn`, `pushandle` `wupdateRgn` + `_SetEmptyRgn` ("Empty the update region"), `brl restore_port`. `swapRgn` (label): `pushandle wport+GP_VisRgn` then `pushandle wupdateRgn`, then two `pla` pairs storing crossed into `wport+GP_VisRgn` and `wupdateRgn` ("Switch the visRgn and updateRgn handles"). Helpers verified: `save_port`/`restore_port` PROCs (save_cnt/old_port nesting), `setup` PROC (`jsl IncBusyFlg`, `tcd` to WMgr DP, get_wptr), `pushandle`/`pushWlong` PROC. WindowUpdateCount declared at label WindowUpdateCount (proc export, "added 24-Sep-90 DAL"). Cross-refs consumed by this bracket: `prim.hi.dirty_region_invalidate` (InvalRect/InvalRgn accumulate `wupdateRgn`), `prim.hi.update_event_scan` (CheckUpdate emits the update event), `prim.hi.window_update_bracket` (do_update2 drives BeginUpdate/EndUpdate around the app content-draw callback). (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (WindMgr/windmgr.asm; BeginUpdate/startupdate/EndUpdate/finiupdate/swapRgn). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07) — the standard update-region drawing bracket that installs the damage as the port visRgn by a zero-copy handle swap; the sparse first pass captured the damage accumulation (dirty_region_invalidate) and the update-event scan (update_event_scan) but not the visRgn-swap bracket that ties them to actual clipped drawing. Cross-refs: `prim.hi.dirty_region_invalidate`, `prim.hi.update_event_scan`, `prim.hi.window_update_bracket`, `prim.graphics.scoped_clip_region_bracket` (the general port-region swap this specializes for updates).
