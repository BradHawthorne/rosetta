# prim.hi.deferred_call_out_of_callback — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.deferred_call_out_of_callback`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Scrap Manager). No Apple code copied.
> ROLE: Callback-reentrancy deferral. A state-mutating Toolbox call that is illegal to make from inside a draw/content callback is NOT made there. Instead the callback, while drawing, MEASURES the value it wants (the window's new data size), compares it to the last-APPLIED value cached in a manager-owned slot, and — only if it changed — stashes the new value plus raises a single dirty flag, performing no mutation. The actual state-mutating call is issued LATER from the event loop, after the draw callback has fully returned to a re-entrancy-safe context, then the flag is cleared. Concretely: the clipboard window's content-draw proc computes a desired `_SetDataSize` extent but cannot call `_SetDataSize` mid-draw (it would resize the window's data area and scrollbars, re-entering the draw); it stashes `NewDataWidth`/`NewDataHeight` + `inc NewDataSizeFlag`, and the post-`TaskMasterDA` tail flushes one `_SetDataSize`. This decouples "I know the new size" (cheap, synchronous, inside the callback) from "apply the new size" (deferred, once, in the safe outer frame).

## ALGORITHM
The mechanism has three participants over a shared {flag, width, height} slot triple owned by the Scrap Manager.

1. CALLBACK CONTEXT SET-UP. The clipboard window is created with `_NewWindow2` passing `UpdateClipWindow` as the window's content-draw proc (`pushlong #UpdateClipWindow` in the NewWindow2 parameter block over `clipWindTemplate`). The window is an accessory-style window driven by `ClipActionProc`, whose action table routes action code 1 (`eventAction`) to `doEvent`. `doEvent` calls `_TaskMasterDA`; on an update event TaskMaster drives the Window Manager, which in turn calls the content-draw proc `UpdateClipWindow` — so `UpdateClipWindow` runs strictly INSIDE the update/draw cycle with "Port already set to my window."

2. MEASURE-AND-STASH (`UpdateGuts`, called from `UpdateClipWindow`). On entry it zeroes the per-draw accumulators `dataHeight`/`dataWidth`, then draws the scrap contents — first offering the owning app a chance via `_SendRequest` (`systemSaysDoClipboard`, draw mode), else falling through the built-in `displayTable` renderers. Drawing accumulates the actual rendered extent into `dataWidth`/`dataHeight`. It then computes the DESIRED window data size = (`clipHorOffset` + `dataWidth`, `clipVertOffset` + `dataHeight`) and compares it to the cached, last-applied `NewDataWidth`/`NewDataHeight` (`cmp NewDataHeight` / `cpx NewDataWidth`). If unchanged it returns having done nothing. If changed it stores the new values (`stx NewDataWidth` / `sta NewDataHeight`) and raises the dirty flag (`inc NewDataSizeFlag`). Critically it does NOT call `_SetDataSize` — the source comments that this is forbidden from inside the content-draw proc.

3. FLUSH (`UpdateDataSize`, called from `doEvent` immediately after `_TaskMasterDA` returns — i.e. after the whole update/draw callback has unwound back to the outer event frame). It tests `lda NewDataSizeFlag / beq @exit`; if a size is pending it saves the port, `_SetPort`s to the clip window, calls `_SetDataSize` with the stashed `NewDataWidth`/`NewDataHeight`, clears the flag (`stz NewDataSizeFlag`), and restores the port. This is now safe: the mutation of the window's data area / scrollbars happens outside any draw.

4. INVALIDATE-ON-CLOSE (`CloseClipboard` tail). After `_CloseWindow`, the code zeroes the cached size (`stz NewDataWidth` / `stz NewDataHeight`) so the next open re-applies a data size. Without this, the stale cache would compare equal on the first draw of the reopened window and suppress the initial `_SetDataSize`.

## DATA MODEL
- `NewDataSizeFlag` (dc.w 0) — the single dirty flag. 0 = clean (nothing to flush); non-zero = a new data size is pending. Raised with `inc` (so it is boolean-by-nonzero, not a meaningful count), tested with `beq`/branch-on-nonzero, cleared with `stz`.
- `NewDataWidth` (dc.w 0), `NewDataHeight` (dc.w 0) — the stashed desired data size, one slot each (not a queue), last-writer-wins. Doubles as the cache of the last-APPLIED size, since the compare in step 2 reads the same words.
- `dataWidth`, `dataHeight` — per-draw scratch accumulators of the measured content extent, zeroed at each `UpdateGuts` entry.
- `clipHorOffset`, `clipVertOffset` — the content-area margins added to the measured extent to derive the window data size.
- The illegal-in-callback call is `_SetDataSize` (a window/data-area mutator); the safe outer frame is `doEvent`, one return level above `_TaskMasterDA`.

## INVARIANTS
- CALLBACK-SAFE DEFERRAL: the state-mutating call (`_SetDataSize`) is NEVER issued from inside the content-draw proc; the callback only stashes {values + flag}, and the mutation is issued exactly once from the event-loop tail after the draw has fully returned. The source states this outright ("Can't call SetDataSize from inside the content draw proc"). [channel: side-effect]
- SINGLE-SLOT COALESCING: there is exactly ONE flag and ONE {width,height} slot, not a queue; if the callback runs and re-stashes several times before the next flush, they collapse to one deferred call using the LATEST measured size. [channel: internal]
- COMPARE-BEFORE-DIRTY (idempotent stash): the flag is raised only when the freshly-measured size differs from the last-applied cached size; an unchanged measure raises nothing, so redundant updates cost no `_SetDataSize` and no scrollbar churn. [channel: internal]
- FLUSH-ONCE-THEN-CLEAR: the flush tests non-zero, applies `_SetDataSize` a single time, then `stz`s the flag — one pending request yields exactly one mutation, and a second flush with no intervening stash is a no-op. [channel: side-effect]
- ORDERED AFTER THE DRAW: the flush is placed after `_TaskMasterDA` in `doEvent`, guaranteeing the content-draw callback (reached through TaskMaster's update handling) has unwound before the mutation runs. [channel: internal]
- CACHE INVALIDATION ON CLOSE: window teardown zeroes the cached width/height so the next open re-applies the data size; without it the stale cache would compare-equal and suppress the first `_SetDataSize`. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
- CALLBACK INSTALL: `scrap.asm` clipboard-open path builds the window with `_NewWindow2`, `pushlong #UpdateClipWindow` supplied as the content-draw proc over `clipWindTemplate` (~L1900–1913).
- CALLBACK BODY: `scrap.asm` `UpdateClipWindow name` (~L2065), header "Port is already set to my window", does `_EraseRect` then `jsr UpdateGuts` (~L2072).
- MEASURE-AND-STASH: `scrap.asm` `UpdateGuts name` (~L2147): `stz dataHeight` / `stz dataWidth`; `_SendRequest` (systemSaysDoClipboard, `srqDataIn`=0=draw) else the `displayTable` renderers; then "If data size changed, set NewDataSizeFlag" — `clc / lda clipHorOffset / adc dataWidth / tax`; `clc / lda clipVertOffset / adc dataHeight`; `cmp NewDataHeight / bne @changed`; `cpx NewDataWidth / beq @unchanged`; `@changed stx NewDataWidth / sta NewDataHeight / inc NewDataSizeFlag`; `@unchanged rts` (~L2215–2233). No `_SetDataSize` in this routine.
- FLUSH: `scrap.asm` `UpdateDataSize name` (~L2852) under the comment "If we computed a new data size for the window, set it now.  (Can't call SetDataSize from inside the content draw proc.)": `lda NewDataSizeFlag / beq @exit`; `_GetPort` / `PushWindPtr` / `_SetPort`; `lda NewDataWidth ... pha` / `lda NewDataHeight ... pha`; `PushWindPtr` / `_SetDataSize`; `stz NewDataSizeFlag`; restore port (~L2852–2888).
- DEFERRED-CALL SITE: `scrap.asm` `doEvent` (~L2771): `_TaskMasterDA` (~L2780), optional `_DrawInfoBar`, then `jsr UpdateDataSize` (~L2793); reached via `ClipActionProc` action table `dc.w doEvent ;1 = eventAction` (~L2687).
- STATE SLOTS: `scrap.asm` `NewDataSizeFlag dc.w 0` / `NewDataWidth dc.w 0` / `NewDataHeight dc.w 0` (L2892–2894).
- INVALIDATE-ON-CLOSE: `scrap.asm` after `_CloseWindow` (~L2610), "added 14-Sep-92 DAL" `stz NewDataWidth` / `stz NewDataHeight` (L2615–2616), matching the file-header note "When closing the clipboard window, zero NewDataWidth and NewDataHeight so we re-set the window's data size the next time we open" (L184–186).
- (Source is CR-terminated; cited by LABEL and verified against the routine bodies, line numbers approximate. Recovered by the PASS-2 Toolbox DEPTH re-walk.)

## PROVENANCE
GS/OS 6.0.1 Scrap Manager (`scrap.asm`; ShowClipboard/clipboard-window logic, Dave Lyons + Steve Stephenson maint), Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). The stash-and-flush pattern that keeps a callback-illegal `_SetDataSize` out of the clipboard window's content-draw proc; the sparse first pass captured the ShowClipboard surface but not the deferred-mutation mechanism. Cross-refs: the Window Manager content-draw callback contract and `_SetDataSize` (the deferred mutation), `prim.hi.deferred_activate_latch` (the sibling single-slot latch-and-flush), and the update-event deferral family (`CheckUpdate` / do-update).
