# prim.hi.control_part_draw_dispatch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.control_part_draw_dispatch`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Control Manager, scroll-bar defProc). No Apple code copied.
> ROLE: The scroll-bar defProc's SECOND-tier draw dispatcher. The Control Manager first dispatches on the defProc MESSAGE (`scroll_proc` -> `scroll_task_list`) so `drawCntl` reaches `scroll_draw`; `scroll_draw` then does a NESTED jump table on the PART code (`param & $7F`) that routes to a per-part leaf drawer — whole-control / thumb / up-arrow / down-arrow / page(no-op). A control is thus repainted either wholesale (part 0) or one part at a time from the SAME leaf primitives, letting live tracking redraw just the thumb or just an arrow without touching the rest of the bar. Two independent jump tables in series: message -> part.

## ALGORITHM
Tier 1 (message dispatch, `scroll_proc`): guard `cmp #ctlWinStateChange+1 / bcc / brl null_ret` (out-of-range message returns 0), then `asl a / tax / jmp (scroll_task_list,x)`. Message `drawCntl` (0) lands on `scroll_draw`.

Tier 2 (part dispatch, `scroll_draw` — the primitive): (1) `jsr CheckForVis` — reads `CtlFlag`; if `ctl_invis` is set, CheckForVis pops the extra return word and returns to the Control Manager, so `scroll_draw` never draws. (2) If the control is `partOfExtendedList` (`ctlFlag & $0040`), it forces a focus-frame refresh via `_CallCtlDefProc ctlChangeActivity`, preserving/restoring `state` around the call. (3) `jsr SetupColor` establishes `<colorptr`. (4) The nested jump table: `lda <param / and #$7F / asl a / tax / jmp (part_list,x)`.

`part_list` (9 words): `draw_all`(0) / `draw_thumb`(1) / `0`(2) / `0`(3) / `0`(4) / `draw_up1`(5) / `draw_down1`(6) / `null_ret`(7) / `null_ret`(8). The `& $7F` FOLDS the thumb: `THUMB_PART = 129 = $81`, and `$81 & $7F = 1`, so the high-bit-tagged thumb part lands on index 1; the arrow parts (`UP_PART=5`, `DOWN_PART=6`), the page parts (`UPP_PART=7`, page-down=8) and whole-control(0) already sit in range and pass through unmasked. Slots 2/3/4 hold `DC.W 0` — no real part code indexes them. Unlike Tier 1, Tier 2 does NOT bounds-clamp `param`.

Leaf behavior (the same primitives Tier 2 selects): `draw_all`(0) — if the control is inactive, one `drawrect` in the inactive color; otherwise `jsr inner_scroll` (page region + thumb, promoting the thumb color to the page when view >= data so the bar collapses to a plain rectangle) then, reading the `CtlFlag` arrow bits (`UP_FLAG/DOWN_FLAG/LEFT_FLAG/RIGHT_FLAG`), draws each present arrow via `draw_up2/draw_down2/draw_left2/draw_right2`. `draw_up1`(5)/`draw_down1`(6) — dereference the handle, test `CtlFlag & DIR_SCROLL`; if horizontal, the vertically-named entry redirects to `draw_left2`/`draw_right2`, so the part INDEX is orientation-agnostic and the glyph is chosen at the leaf. Page parts (7/8) `null_ret` (returns `a=x=0`): the page region is repainted only as a side effect of `draw_all`/`inner_scroll`, never as a standalone on-demand part.

## DATA MODEL
- message task code (`a`): index into `scroll_task_list` (20-word table, 0..`ctlWinStateChange`=19); range-guarded before dispatch.
- part code (`<param`, low byte significant): masked `& $7F`, `asl`, indexes `part_list` (9 words). Real inputs: `0` (whole control), `THUMB_PART`=129 -> index 1, `UP_PART`=5, `DOWN_PART`=6, `UPP_PART`=7, page-down=8.
- `part_list`: 9-entry word jump table; slots 2/3/4 = `DC.W 0` (never indexed); page slots 7/8 = `null_ret`.
- `CtlFlag` bits consumed: `ctl_invis` (visibility gate), `partOfExtendedList` ($0040, focus-frame path), `DIR_SCROLL` ($0010: 0=vertical,1=horizontal), `UP_FLAG`/`DOWN_FLAG`/`LEFT_FLAG`/`RIGHT_FLAG` ($01/$02/$04/$08: which arrows exist).
- `<colorptr`: set by `SetupColor` before the jump; every leaf drawer reads it (and must read the color table before any memory-moving call).

## INVARIANTS
- TWO-TIER DISPATCH (message THEN part): `scroll_proc` selects the DRAW task off the message; `scroll_draw` re-dispatches on the part code. Two independent `jmp (table,x)` in series, not one flat table. [channel: internal]
- VISIBILITY GATE RUNS FIRST: `CheckForVis` precedes all drawing; when `ctl_invis` is set it pops the caller's return address and no part is painted — nothing reaches the screen. [channel: side-effect (screen)]
- MASK FOLDS THE THUMB INTO A COMPACT TABLE: `& $7F` maps `THUMB_PART` ($81) to index 1 while whole-control(0) and arrow/page parts (5-8) pass through, so one 9-entry table covers every real part code. It is a deliberate encoding, not an incidental sign-strip. [channel: internal]
- PART DISPATCH IS UNGUARDED — CALLER CONTRACT: unlike the message tier (`brl null_ret` on out-of-range), `scroll_draw` does NOT clamp `param`; slots 2/3/4 are `DC.W 0` and any index > 8 runs off the table, so correctness relies on the Control Manager only ever passing a valid part code (0/1/5/6/7/8, thumb as $81). [channel: internal]
- PAGE PARTS ARE ON-DEMAND NO-OPS: parts 7/8 (page up/down) route to `null_ret`; the page region is repainted only inside `draw_all`/`inner_scroll`, never as a standalone part draw. [channel: side-effect (screen)]
- COLOR SETUP PRECEDES EVERY LEAF: `SetupColor` establishes `<colorptr` before the jump, and each leaf assumes it valid — the central reason the color setup was hoisted here rather than into the individual draw routines. [channel: internal]
- ORIENTATION RESOLVED AT THE LEAF, NOT THE INDEX: the same part index (5/6) draws up/down OR left/right per the `DIR_SCROLL` flag (`draw_up1` -> `draw_left2` when horizontal), so one part code serves both bar orientations. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
Control Manager `defprocs.asm`, scroll-bar defProc. Tier-1 message dispatch: `scroll_proc` (`cmp #ctlWinStateChange+1 / bcc / brl null_ret`; `asl a / tax / jmp (scroll_task_list,x)`) and the `scroll_task_list` word table (entry 0 = `scroll_draw`). Tier-2 part dispatch: `scroll_draw` (`jsr CheckForVis`; the `ctlFlag & $0040` extended-list `_CallCtlDefProc ctlChangeActivity` branch; `jsr SetupColor`; `lda <param / and #$7F / asl a / tax / jmp (part_list,x)`) and the `part_list` `DC.W` table (`draw_all / draw_thumb / 0 / 0 / 0 / draw_up1 / draw_down1 / null_ret / null_ret`). Leaves: `draw_all` + `inner_scroll` (inactive-vs-active, `UP_FLAG/DOWN_FLAG/LEFT_FLAG/RIGHT_FLAG` arrow composition, view>=data collapse); `draw_up1`/`draw_down1` (the `CtlFlag & DIR_SCROLL` redirect to `draw_left2`/`draw_right2`); `null_ret` (`lda #0 / tax`); `CheckForVis` (`bit #ctl_invis` -> `ply` pop-caller-RTS). Equates (`equates.asm`): `UP_PART=5`, `DOWN_PART=6`, `UPP_PART=7`, `THUMB_PART=129`, `UP_FLAG=$0001`/`DOWN_FLAG=$0002`/`LEFT_FLAG=$0004`/`RIGHT_FLAG=$0008`, `DIR_SCROLL=$0010`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified — the CR-terminated source is line-drifting, so labels are authoritative.)

## PROVENANCE
GS/OS 6.0.1 Control Manager (ControlMgr / defprocs.asm; `scroll_proc` / `scroll_task_list` / `scroll_draw` / `part_list`). Apple 1988-92 (Steven Glass, Harry Yee, Dave Good et al. per the source change log). occ. 1 (NEW; the scroll-bar defProc's two-tier message->part draw dispatch, recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07 — the sparse first pass did not capture the nested part-level jump table). Cross-refs: `prim.hi.control_part_hittest` (the symmetric part-code PRODUCER — `scroll_hit` returns the same 0/5/6/7/8/`THUMB_PART` codes this dispatcher consumes), `prim.hi.composite_control_part_layout` (`scroll_init` builds the sub-part rects the leaves fill), `prim.hi.control_key_equivalent_match` (a sibling `scroll_task_list` message handler).
