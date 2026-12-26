# prim.graphics.rect_nudge_onscreen — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.rect_nudge_onscreen`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Menu Manager). No Apple code copied.
> ROLE: The on-screen-nudge geometry helper the Menu Manager uses to keep a pull-down / pop-up menu rect inside its container. A matched pair of single-axis constraint movers — JustifyLeft (slide the rect LEFT when it overhangs the container's right edge) and JustifyRight (slide the rect RIGHT when it overhangs the container's left edge) — that constrain by TRANSLATION, never by clipping or resizing. The rect's WIDTH is invariant across both movers: content is repositioned, never truncated. The pair is applied in a caller-chosen order (order chosen by whether the container's left edge is at the coordinate origin) so that, for a rect too wide to fit, one edge is guaranteed to win. The vertical overflow case is NOT this primitive — the Menu Manager handles a too-tall menu by scrolling (adjustBottom/adjustTop), not by translation.

## ALGORITHM
Two register-parameterized DP movers operate on a shared direct-page rect (`<menurect`), given the container's `a = max-right` and `x = min-left`.

JustifyLeft (overhang-right → slide left):
1. Form `delta = maxRight - menurect.x2`, subtracting one EXTRA (the mover enters the subtract with carry clear — the source's "(One extra.)" — giving a one-pixel right margin).
2. If the subtraction did NOT borrow (`bcs`), the right edge already fits; return `<menurect` unchanged (no-op / idempotent).
3. Otherwise `delta` is negative; add it to BOTH `menurect.x1` and `menurect.x2`, sliding the whole rect left by `|delta|`. The right edge lands at `maxRight - 1`; width is preserved.

JustifyRight (overhang-left → slide right):
1. Push `x` (min-left) to the stack as the working `minX1`.
2. If `menurect.x1 >= minX1` (`bpl`), the left edge already fits; return unchanged (no-op / idempotent).
3. Otherwise recompute `width = menurect.x2 - menurect.x1`, set `menurect.x2 = minX1 + width` and `menurect.x1 = minX1`, sliding the whole rect right so the left edge sits exactly at `minX1`; width is preserved.

Ordered application (the caller wraps both movers around the placement):
- Test the container's left edge: `portRect.x1 == 0 ?`.
- If `portRect.x1 == 0` (container at coordinate origin, e.g. a menu-bar drop-down): apply JustifyRight THEN JustifyLeft — the RIGHT-edge fix runs LAST and wins.
- If `portRect.x1 != 0` (inset container / pop-up; the source's `DoLeftLast` / `CheckLeftSideFirst` path): apply JustifyLeft THEN JustifyRight — the LEFT-edge fix runs LAST and wins.
- Because each mover is a no-op when its edge already fits, the order matters only for a rect wider than the container; the LAST-applied constraint is the one honored, and the caller picks which edge to prioritize.

(NOTE: the call-site inline comments at the ordered-application block label the two `jsr`s with the opposite mover's effect — the movers are named by DIRECTION OF MOVEMENT, so the comments read swapped; this spec describes the CODE behavior, which was verified against the mover bodies.)

## DATA MODEL
- `<menurect`: a direct-page QuickDraw rect `{y1, x1, y2, x2}` (x1 = left, x2 = right); the in/out working rect, mutated in place.
- `a` (accumulator on entry) = container max-right coordinate.
- `x` (index on entry) = container min-left coordinate.
- Container edges are passed in REGISTERS, not hard-coded to the screen — the movers are container-agnostic; the Menu Manager supplies `portRect.x2` / `portRect.x1`.
- JustifyRight borrows two words of stack scratch (`minX1`/`maxX2` equates) for the pushed `x`, and unwinds them (`plx`/`pla`) before return.

## INVARIANTS
- TRANSLATE-NOT-CLIP, WIDTH PRESERVED: both movers change only the rect's ORIGIN; `x2 - x1` is invariant, so on-screen content is repositioned, never truncated or scaled. [channel: side-effect (the DP `<menurect`)]
- IDEMPOTENT / EARLY-OUT WHEN IN BOUNDS: each mover returns the rect untouched when its edge already satisfies the bound (JustifyLeft `bcs exit`, JustifyRight `bpl exit`); re-running either mover on an already-constrained rect is a no-op. [channel: side-effect]
- ONE-PIXEL RIGHT MARGIN: JustifyLeft subtracts an extra 1 (carry-clear SBC, the "(One extra.)" comment), so a slid rect's right edge lands at `maxRight - 1`, not flush at `maxRight`. JustifyRight has no such margin — it pins the left edge exactly to `minLeft`. [channel: side-effect]
- ORDER-DEPENDENT EDGE PRIORITY FOR OVERSIZE RECTS: when the rect is wider than the container, both movers cannot be satisfied; the LAST-applied mover wins. The caller selects the order from `portRect.x1 == 0` (origin container ⇒ right edge wins; inset container ⇒ left edge wins). [channel: internal]
- CONTAINER PARAMETRIC IN REGISTERS: the bound comes from `a`/`x` at entry, not a screen constant, so the same pair constrains any container rect. [channel: input (a = max-right, x = min-left)]

## IMPROVEMENT
none

## EVIDENCE
`JustifyLeft PROC` (menumgr.asm, label index ~6421): header contract `IN: a = max right side, x = minimum left side, <menurect = current menu rect`; the `clc / sbc <menurect+x2` "(One extra.)" overhang compute; `bcs exit100` fit-early-out; `tax` then `adc <menurect+x1` / `adc <menurect+x2` slides both edges by the negative delta. `JustifyRight PROC` (label index ~6449): `minX1 equ 1` stack scratch, `lda <menurect+x1 / cmp minX1,s / bpl exit101` left-fit-early-out; `sbc <menurect+x1` width recompute, `adc minX1,s` into `<menurect+x2`, `sta <menurect+x1` pins left; `plx / pla` unwind. Both are `ENTRY`-exported (label indices ~757-758). Ordered application at two sites: the pop-up placement block (`lda <portRect+x1 / bne CheckLeftSideFirst`; origin path `jsr justifyRight` then `jsr justifyLeft`; inset path reloads `portRect.x1`/`x2` and does `jsr justifyLeft` then `jsr justifyRight`, label indices ~5172-5188), and the pull-down placement block (`lda <portRect+x1 / bne DoLeftLast`, label indices ~6166-6182 — the `DoLeftLast` label confirms the inset path applies the left-edge fix last). Sibling `adjustBottom PROC` (label index ~5595) confirms the vertical overflow case is handled by SCROLL/shrink (`ora #M_SCROLL`, `dec <lastVisItem`), NOT translation — so this primitive is the horizontal-axis translation pair only. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified, CR-terminated source so line numbers drift — labels are authoritative.)

## PROVENANCE
GS/OS 6.0.1 Menu Manager (GSToolbox/MenuMgr/menumgr.asm; `JustifyLeft` / `JustifyRight`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass folded this into the pop-up placement code and never lifted the reusable translate-not-clip constraint pair). Cross-refs: `prim.hi.popup_anchor_placement` (the pull-down/pop-up placement that consumes this pair), `prim.graphics.window_occlusion_clip` (contrast: clip-based constraint vs. this translation-based constraint).
