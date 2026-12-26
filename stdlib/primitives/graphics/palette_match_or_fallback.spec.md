# prim.graphics.palette_match_or_fallback — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.palette_match_or_fallback`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> Owned-redrawn distillation (GS/OS 6.0.1 Control Manager Toolbox). No Apple code copied.
> ROLE: The Control Manager's adaptive scroll-bar page-color picker — it chooses the gray used for a scroll bar's page (track) region by inspecting the LIVE color palette on screen instead of assuming a fixed color. At resolution-init time it branches on video mode: in 640 mode it takes a fixed pattern ($00C0 = solid palette color 12); in 320 mode it reads the SCB actually in effect at mid-screen (scanline 100) to learn which of the 16 SHR palettes is live, scans that palette's 16 color words for one of four acceptable medium grays ($0555/$0666/$0777/$0888), and — if found — emits a solid reference to that palette slot ($00X0, X = the matched entry index) so the scroll gray re-derives from the same live slot; if NONE of the 16 is an acceptable gray it degrades gracefully to a 50%-checkerboard dither pattern ($010F) that reads as gray under any palette. The chosen word is stored idempotently into the default scroll-bar color table (page-region interior), and only when it actually changed does it schedule a one-shot deferred RefreshDesktop so live scroll bars repaint.

## ALGORITHM
Pick a UI color from the live palette, or fall back to a dither, then store-if-changed.

1. `_GetMasterSCB`; test the mode bit `and #$0080`. If set (640 mode) → result word = `myScrollPatt640` ($00C0, a solid reference to palette color 12) and skip the search — go straight to STORE.
2. 320 mode: `pea 100 / _GetSCB` — read the Scan Control Byte in effect at scanline 100 (mid-screen). `and #$000f` isolates the palette selector (0..15). Shift left five times (`asl a` ×5 = ×32) to form the BYTE offset of that palette's 16-word color table inside the SHR color RAM based at `$e19e00` (16 words = 32 bytes per palette); `tax`.
3. SEARCH: `ldy #16`; loop the palette's 16 color words. `@search lda $e19e00,x` reads a color word and compares it, in order, to the four acceptable grays `$0555 / $0666 / $0777 / $0888` (RGB444 words with equal R=G=B nibbles at levels 5–8); any `beq @found` wins. Otherwise `@noGood inx / inx` (advance one word), `dey / bne @search`.
4. MISS: after all 16 entries fail, `lda #$010f` — the checkerboard/dither fallback (colors 1 and F).
5. `@found`: `txa / asl a / asl a / asl a / and #$00f0`. Since X = entry×2, X×8 = entry×16 = entry<<4, masked to the nibble → `$00X0`, a solid reference to the matched palette slot X.
6. STORE (`@storeNewValue`): `cmp >scroll_color+12` then `sta >scroll_color+12` (page-region interior of the default scroll-bar color table). If the value was unchanged (`beq @noChange`) return with no further effect. If it changed, `pushlong #refreshDeskTask / _AddToRunQ` — enqueue a single self-removing `$a55a` run-queue task that later calls `_RefreshDesktop(0)` when safe; `rts`.

## DATA MODEL
- Master SCB bit 7 (`$0080`): video mode (1 = 640, 0 = 320) — the only bit this routine reads from the master SCB.
- Per-scanline SCB low nibble (`$000f`): selects which of the 16 SHR color palettes is active on that line; probed at scanline 100.
- `$e19e00`: base of the SHR color-table RAM (16 palettes × 16 colors × 2 bytes = 512 bytes); a palette's table base = palette# × 32; each of its 16 entries is a `$0RGB` color word.
- Acceptable-gray set = `{$0555, $0666, $0777, $0888}` — the "likely-looking" medium grays (equal R/G/B nibbles, levels 5–8).
- Dither fallback = `$010F` — the old checkerboard pattern (a two-color 1↔F dither that reads as gray at any palette).
- `myScrollPatt640` = `$00C0` (equ) — the fixed 640-mode result (solid palette color 12). (`myScrollPatt320` = `$0010` is also defined but this routine does not use it.)
- Result word format `$00X0` = a solid reference to palette color index X — the same "$00X0 = color X for this part" encoding used by every entry of `scroll_color` (outline `$0000`, arrow `$00F0`, …).
- `scroll_color` — the default scroll-bar control color table; word 6 (byte offset +12) = "Page region interior" — the ONLY entry this routine mutates.
- `refreshDeskTask` — a run-queue task record: `dc.l 0` (reserved), `dc.w 0` (run as often as possible), `dc.w $a55a` (signature), `dc.l 0` (reserved); its entry runs `_RefreshDesktop(0)` and removes itself from the queue.

## INVARIANTS
- LIVE-PALETTE-DRIVEN, NOT A FIXED ASSUMPTION: the gray is chosen by reading the SCB actually in effect at mid-screen (scanline 100) and the palette RAM that SCB selects, so the scroll-bar gray follows whatever palette is currently live rather than a compiled-in color. [channel: HW-bus — reads $E1 SCB via _GetSCB/_GetMasterSCB and the $e19e00 color table]
- MODE-GATED SEARCH: only 320 mode scans the palette; 640 mode short-circuits to the fixed `$00C0` with no search (its palette handling differs). [channel: input → output]
- BOUNDED ACCEPTABLE-SET, FIRST-MATCH-WINS: it accepts ONLY one of exactly four grays ($0555/$0666/$0777/$0888), scanning the 16 entries in index order and taking the first that matches — a small hand-picked whitelist, not a nearest-color search. [channel: internal]
- GRACEFUL DITHER FALLBACK — NEVER FAILS: if no palette entry is an acceptable gray, the routine yields the `$010F` checkerboard pattern instead of erroring, so a usable "gray" always results regardless of palette contents. [channel: internal → output]
- RESULT REFERENCES THE SLOT BY INDEX, NOT THE COLOR VALUE: `$00X0` names the matched palette slot X, so a later edit to that slot re-tints the scroll bar without re-running the match; the fallback `$010F` and the 640 `$00C0` are likewise slot/pattern references, keeping every result in the color table's uniform encoding. [channel: output]
- IDEMPOTENT STORE + CHANGE-GATED DEFERRED REFRESH: the page color is compared before it is stored, and the one-shot `$a55a` `refreshDeskTask` is enqueued (deferred, self-removing `_RefreshDesktop`) ONLY when the value actually changed — an unchanged result stores the same bytes and schedules no repaint. [channel: side-effect — scroll_color table + the system run queue]

## IMPROVEMENT
none

## EVIDENCE
ControlMgr `ControlMgr.asm`: `ComputeScrollColor proc export` (~L5387) — `_GetMasterSCB` then `and #$0080 / beq @320` (mode gate); the 640 path `lda #myScrollPatt640 / bra @storeNewValue` (`myScrollPatt640 equ $00c0`, ~L324); `@320` does `pha / pea 100 / _GetSCB / pla / and #$000f` (palette selector) then `asl a` ×5 (comment `*32 = index into color stuff`) `/ tax`; `ldy #16 / @search lda $e19e00,x / pha`; the four `cmp #$0555 / cmp #$0666 / cmp #$0777 / cmp #$0888` each `beq @found`; `@noGood pla / inx / inx / dey / bne @search`; miss → `lda #$010f / bra @storeNewValue`; `@found pla / txa / asl a / asl a / asl a / and #$00f0` (→ `$00X0`); `@storeNewValue cmp >scroll_color+12 / sta >scroll_color+12 / beq @noChange` (idempotent) then `pushlong #refreshDeskTask / _AddToRunQ` on change; `@noChange rts`. The header comment (~L5371–5385) states the contract verbatim: "Look for a good gray in a likely-looking color palette. If we can't find one, then use $010F (the old checkerboard pattern). If we find one, use $00x0." `scroll_color` table (~L6845): word 6 (+12) annotated "Page region interior." `refreshDeskTask` (~L5457): `dc.w $a55a` signature, entry `_RefreshDesktop`, self-removing. Callers: `newResGuts proc` (~L5310) `jsr ComputeScrollColor` from both the `mode320` and 640 init branches. (Recovered by the PASS-2 Toolbox DEPTH re-walk; label-verified against source — line numbers approximate because the source is CR-terminated and drifts.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (`GSToolbox/ControlMgr/ControlMgr.asm`, `ComputeScrollColor`; callers `newResGuts`; data `scroll_color` / `myScrollPatt640` / `refreshDeskTask`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the live-palette-scan-or-dither-fallback scroll-bar page-color picker; the sparse first pass missed the adaptive-color mechanism). Cross-refs: `prim.hi.idempotent_visual_set` (the compare-before-store guard), `prim.system.self_removing_deferred_task` (the `$a55a` `refreshDeskTask`), `prim.graphics.procedural_dither_pattern` / `prim.graphics.pattern_synth` (the `$010F` checkerboard dither the miss path emits).
