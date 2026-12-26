# prim.graphics.scroll_damage_region — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.scroll_damage_region`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> Owned-redrawn distillation (GS/OS 6.0.1 Window Manager, WDefProc `new_origin`). No Apple code copied.
> ROLE: The content-scroll + damage-resolution engine shared by SetOrigin and the document-viewport scrollbar. Given a new (x,y) content origin it (1) snaps the origin, (2) shifts the already-pending damage by the same delta so it keeps tracking the pixels it names, (3) blits the visible content in ONE `_ScrollRect` whose out-parameter IS the newly-exposed strip as a region, then (4) branches on redraw policy: an installed app content-draw proc => repaint ONLY the exposed strip immediately (in the caller's bank/DP, clipped by a temporary visRgn swap); no proc => convert the strip to global and UnionRgn it into the window's updateRgn for the normal update cycle. The temp region is always freed on the single exit.

## ALGORITHM
`new_origin` (IN: A = new Y origin, X = new X origin, `w_wind` = window ptr) runs as one straight-line routine with two policy tails.

1. Save the new Y origin. Force the new X origin to the window's alignment grid (`AND worgn_mask`) — only X is snapped, because a horizontal scroll blit must stay byte/pixel aligned while a vertical scroll is per-scanline. Save the snapped X origin.
2. Compute deltas as `old − new`: `deltax = x_origin − newX`, `deltay = y_origin − newY`; write the new origins back into the window's `x_origin`/`y_origin` fields.
3. `_OffsetRgn` the window's accumulated `wupdateRgn` handle by `(deltax, deltay)` — pending damage moves with the content so it still refers to the correct pixels after the scroll.
4. `_NewRgn` a temp region handle (`tempRgn`) to receive the clobbered/exposed area.
5. `_GetPort` (save caller port) then `hStartDrawing` to switch into the window's content port. Form the pointer to the port RECT to scroll (`wPort + GP_PortRect`, local coords).
6. `_ScrollRect(rect, deltax, deltay, tempRgn)` — the single blit that moves the retained pixels AND writes the newly-exposed region into `tempRgn`. The blit and the damage discovery are one operation.
7. Redraw-policy branch: read the middle 16 bits of the 4-byte `wContDraw` pointer (`ldy #wContDraw+1`) as a cheap non-null test.
   - **Deferred (wContDraw null):** `_OffsetRgn` `tempRgn` by `(−boundsRect.x1, −boundsRect.y1)` to convert the clobbered strip from port-local to global, then `_UnionRgn` it into `wupdateRgn`. The exposed strip is now pending for the normal update-event cycle. Fall to exit.
   - **Immediate (wContDraw set → `redrawClobbered`):** save the port's current `visRgn` handle, then overwrite `wPort.visRgn` with `tempRgn` so every subsequent draw call auto-clips to exactly the exposed strip. Load the `wContDraw` proc address, `phd/phb`, switch the data-bank and direct-page registers to the CALLER's context (`callerDataB`/`callerDpage` from `globals`), `jsl longCall` to invoke the app content-draw, then restore bank/DP and restore the original `visRgn` handle.
8. `exit`: `_DisposeRgn tempRgn` (single free — reached on BOTH tails, so the region is never orphaned even when the app owns the draw), `zeroOrigin` (reset the port origin to 0,0), `_SetPort` (restore the caller's port), `rts`.

Callers: `hSetOrigin` (the SetOrigin toolbox call) and `TaskScroll` (the scrollbar action proc, which derives the new origin from the scrollbar delta and clamps X ≥ 0) both jsr into this one engine.

## DATA MODEL
- Inputs: A = new Y origin, X = new X origin, `w_wind` = window pointer.
- DP scratch (`w_work`-based): `newYorigin`, `newXorigin`, `tempRgn` (region handle), `deltay`, `deltax`.
- Window-record fields: `x_origin`/`y_origin` (content origin), `worgn_mask` (X-origin alignment grid), `wupdateRgn` (accumulated-damage region handle), `wContDraw` (4-byte app content-draw proc pointer), and the embedded `wPort` GrafPort — `GP_PortRect` (rect to scroll), `boundsRect` (local↔global mapping), `visRgn` (clip during immediate redraw).
- Globals: `callerDataB`, `callerDpage` (caller bank/DP stashed on manager entry, consumed by the immediate-redraw callback); `longCall` trampoline.
- `tempRgn` is the single transient allocation; it holds the `_ScrollRect` out-parameter (the exposed strip) and is disposed on exit.

## INVARIANTS
- SCROLL AND DAMAGE ARE ONE OPERATION: `_ScrollRect` both moves the retained pixels and returns the newly-exposed strip into `tempRgn`; there is no separate damage computation — the region the blit could not fill IS the repaint set. [channel: internal]
- PENDING DAMAGE TRACKS THE SCROLL: the accumulated `wupdateRgn` is `_OffsetRgn`'d by the SAME `(deltax, deltay)` as the content BEFORE scrolling, so already-queued damage keeps naming the pixels it referred to. [channel: side-effect (update region)]
- POLICY BRANCH ON wContDraw: a non-null app content-draw proc redraws ONLY the exposed strip immediately (visRgn swapped to the clobbered region so drawing self-clips, invoked in the caller's bank/DP); a null proc defers by unioning the (globalized) strip into `wupdateRgn` for the normal update cycle. Only these two tails exist. [channel: output (pixels vs. deferred region)]
- SINGLE-EXIT REGION LIFETIME: `tempRgn` is `_NewRgn`'d once and `_DisposeRgn`'d exactly once at the shared `exit`, reached by BOTH tails — no orphan even on the app-draw path (the 21-May-89 Steven Glass fix). [channel: internal]
- X ORIGIN GRID-SNAPPED: only the X origin is masked to `worgn_mask` so the horizontal blit stays aligned; Y is unconstrained (per-scanline). [channel: internal]
- COORDINATE + PORT DISCIPLINE BALANCED: the scroll runs inside the window's content port (`hStartDrawing`), the clobbered strip is converted port-local→global (`_OffsetRgn` by the negated `boundsRect` origin) before union into the global `wupdateRgn`, and the port origin is reset to 0,0 (`zeroOrigin`) with the caller's port restored (`_SetPort`) on exit. [channel: side-effect (port state)]

## IMPROVEMENT
none

## EVIDENCE
WDefProc.asm `new_origin` PROC (LABEL `new_origin`): DP equates `newYorigin`/`newXorigin`/`tempRgn`/`deltay`/`deltax`; X-origin grid-snap `AND worgn_mask`; delta compute `x_origin/y_origin − new`; `_OffsetRgn` of `wupdateRgn` by the deltas; `_NewRgn` → `tempRgn`; `_GetPort` + `hStartDrawing`; the `wPort+GP_PortRect` scroll-rect setup; `_ScrollRect` with `tempRgn` as the exposed-region out-parameter; the `ldy #wContDraw+1 / lda [<w_wind],y / bne redrawClobbered` policy test; the deferred tail (`_OffsetRgn` by negated `wPort+boundsRect` x1/y1 to globalize, then `_UnionRgn` into `wupdateRgn`); the `redrawClobbered` tail (save/replace `wPort+visRgn` with `tempRgn`, `phd/phb` + switch to `callerDataB`/`callerDpage` from `globals`, `jsl longCall` the `wContDraw`, restore visRgn); the shared `exit` (`_DisposeRgn tempRgn`, `zeroOrigin`, `_SetPort`, `rts`). Callers `hSetOrigin` (LABEL `hSetOrigin`, `jsr new_origin`) and `TaskScroll` (LABEL `TaskScroll`, derives new origin from scroll delta, clamps X ≥ 0, `jsr new_origin`). The 21-May-89 change-history note documents the exit-time dispose fix. Source-line-verified against WDefProc.asm; labels trusted over line numbers (CR-terminated source).

## PROVENANCE
GS/OS 6.0.1 Window Manager (WindMgr / WDefProc.asm, `new_origin`; callers `hSetOrigin`, `TaskScroll`). Apple 1988-92. occ. 1 (NEW; the shared content-scroll + damage-resolution engine under SetOrigin and the document-viewport scrollbar — recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07). Cross-refs: `prim.hi.viewport_scroll_model` (the document-viewport scrollbar engine, co-distilled from the same `WDefProc.asm`; its `TaskScroll` drives and DELEGATES into this canonical `new_origin` engine — this spec is the single home for the scroll+damage routine, not re-described there), `prim.hi.dirty_region_invalidate` (the `wupdateRgn` accumulation this feeds via UnionRgn), `prim.graphics.scoped_clip_region_bracket` (the visRgn swap the immediate tail performs), `prim.system.app_context_callback` (the bank/DP switch + longCall the immediate tail uses).
