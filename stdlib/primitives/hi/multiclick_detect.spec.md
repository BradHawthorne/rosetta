# prim.hi.multiclick_detect — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.multiclick_detect`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Window Manager / TaskMaster). No Apple code copied.
> ROLE: TaskMaster's double/multi-click detector. On every button-down, TaskMaster asks this routine to decide whether the new click continues a click STREAK with the previous one, and it maintains a running click count in the task record "for free" so the application can read `clickCount` == 2 (double), 3 (triple), … A click extends the streak only if it lands both SOON ENOUGH after the previous click (a 32-bit `when − lastClickWhen` delta measured against the live `_GetDblTime` interval) and NEAR ENOUGH to it (a small asymmetric pixel bounding box around the previous click point). Otherwise the count resets to 1. It is opt-in per call via the `tmMultiClick` task-mask bit, and the timing/spatial reference point SLIDES to the current click each time, so a triple-click requires each consecutive pair — not just the first and last — to pass both gates.

## ALGORITHM
Input is a pointer to the (extended) task record in `A` (low word) / `X` (high word). The routine pushes that pointer, then builds a stack-resident direct page (`phd` / `tsc` / `tcd`) so `[<@taskRec]` reaches the pushed record pointer for every field access. All registers are trashed; the record is updated in place.

1. OPT-IN GATE: read the high word of the task mask (`taskMask+2`) and `and #tmMultiClick`; if the bit is clear, `@exit` immediately — no field is read or written, the count is not even initialized.
2. FIRST-USE SHORTCUT: read `clickCount`; if it is 0 (the application zeroes it the first time it uses the record), branch straight to `@singleClick` — this click starts a fresh streak.
3. TIME GATE (32-bit): compute `delta = when − lastClickWhen` as a full 32-bit subtract — low word (`when` − `lastClickWhen`) into `X`, then high word (`when+2` − `lastClickWhen+2`) with borrow into `A`.
   - If the high word of `delta` is non-zero, the clicks are ≥ 65536 ticks apart (or `when` ran backwards) ⇒ `@singleClick` (streak broken).
   - Else fetch the current double-click interval with `_GetDblTime` and compare it against the low word of `delta`: if `GetDblTime < delta` (too slow) ⇒ `@singleClick`; otherwise the timing qualifies.
4. SPACE GATE (asymmetric box, both axes must pass): using `Δ = lastClick − where` (previous point minus this click's point):
   - VERTICAL: `A = (lastClicky − where.y) + 2`; if `A >= 7` (unsigned) ⇒ `@singleClick`. Accepts `Δy ∈ [−2, +4]` — a 7-pixel band.
   - HORIZONTAL: `A = (lastClickx − where.x) + 3`; if `A >= 11` (unsigned) ⇒ `@singleClick`. Accepts `Δx ∈ [−3, +7]` — an 11-pixel band.
5. STREAK EXTEND: both gates passed ⇒ load `clickCount`, `inc a`, and fall into the store (2 = double, 3 = triple, …).
6. `@singleClick`: set `clickCount := 1`.
7. `@storeClick`: write the (incremented or reset) count back to `clickCount`, then SLIDE THE ANCHOR — copy `when` (long) into `lastClickWhen` and `where` (the Point long) into `lastClicky`/`lastClickx` via the local `@moveLong` helper, so the next click is measured against THIS one.
8. `@exit`: restore the caller's direct page (`pld`) and drop the saved record pointer (`plx` / `plx`), then `rts`.

## DATA MODEL
- Input: extended-task-record pointer in `A` (low) / `X` (high). Called by TaskMaster's button-down handler only when a button-down actually occurred.
- Event-prefix fields (shared with the EventRecord layout at the front of the task record): `when` (long — tick timestamp), `where` (Point long — mouse location; `where+y1` = vertical/low word, `where+x1` = horizontal/high word).
- Task-mask: `taskMask` (long); the `tmMultiClick` bit (`$0008`) lives in its HIGH word (`taskMask+2`).
- Streak state (extended-record fields, verified equates): `lastClickWhen` (long) @ `TaskMask+4`; `clickCount` (word) @ `lastClickWhen+4`; `lastClicky` (word) @ `taskData4+4` and `lastClickx` (word) @ `lastClicky+2` — the two together form the previous-click Point. `exTaskRecSize = lastClickx+2`.
- `_GetDblTime` (Misc Tool Set): returns the current system double-click interval, in ticks, as a LONG — the routine reserves two result words (`pha` / `pha`) and pulls both back, `pla` taking the low word into `A` and `plx` taking the HIGH word into `X` where it is DISCARDED; only the low word is compared (`cmp 1,s`) against the low word of the delta. This is the timing threshold. It is read LIVE each call, so a control-panel change takes effect immediately.
- `@moveLong` helper: copies a 32-bit long between two record fields (source index in `Y`, dest index + 2 in `X`); used to slide both the timestamp and the Point anchors.

## INVARIANTS
- OPT-IN, ZERO-TOUCH WHEN OFF: the entire mechanism is gated on the `tmMultiClick` bit in `taskMask+2`; when the caller has not requested multi-click handling the routine touches nothing — `clickCount` and the anchors are left exactly as the application left them. [channel: input (task mask) → side-effect (none)]
- APP-OWNED FIRST-USE INIT: a `clickCount` of 0 is treated as "first use" and starts the streak at 1; the application is responsible for zeroing `clickCount` the first time it uses a task record (documented in the routine header). [channel: side-effect (clickCount)]
- 32-BIT DELTA WITH HIGH-WORD-ZERO GUARD: the click interval is `when − lastClickWhen` computed across both words with borrow; the high word of the result MUST be 0 before the threshold compare even happens, so any interval ≥ 65536 ticks (or a backwards `when`) is rejected without consulting `GetDblTime`. [channel: internal]
- LIVE THRESHOLD, "TOO SLOW ⇒ RESET": the low word of the delta is compared to the low word of the freshly-read (LONG) `_GetDblTime` result — its high word is pulled into `X` and discarded, so only the low words meet at `cmp 1,s`; the streak continues only while `GetDblTime(low) >= delta(low)`, i.e. the click arrived within the user's configured double-click speed. [channel: input (GetDblTime) → output (streak / reset)]
- ASYMMETRIC SPATIAL SLOP BOX (7 tall × 11 wide, both axes required): with `Δ = lastClick − where`, the click must satisfy `Δy ∈ [−2,+4]` AND `Δx ∈ [−3,+7]` (from the literal `+2 / cmp #7` and `+3 / cmp #11` unsigned tests). The box is deliberately NOT centered on the previous point — it tolerates slightly more up/left travel than down/right. [channel: input (where vs lastClick) → output (streak / reset)]
- ACCUMULATE-OR-RESET-TO-1: passing both gates does `clickCount := clickCount + 1` (unbounded upward — triple, quadruple, …); failing EITHER gate does `clickCount := 1`. There is no separate "double vs single" flag — the streak length IS the count. [channel: side-effect (clickCount)]
- SLIDING (CHAINED) ANCHOR: after every button-down `when → lastClickWhen` and `where → lastClick{y,x}` are copied unconditionally, so each click is measured against the IMMEDIATELY PRECEDING one, not the streak's first click; an N-click streak requires all N−1 consecutive pairs to pass. [channel: side-effect (lastClickWhen / lastClickx / lastClicky)]

## IMPROVEMENT
none

## EVIDENCE
`ckDoubleClick PROC EXPORT` (GSToolbox/WindMgr/task.asm) — header: "Set the appropriate double click fields in the taskrecord … Called only when there has been a button down. ClickCount field must be set to zero by application first time record is used." Verified sequence:
- DP frame: `phx / pha` (save record ptr), `phd / tsc / tcd` — `[<@taskRec]` addresses the pushed pointer.
- Opt-in gate: `ldy #taskMask+2 / lda [<@taskRec],y / and #tmMultiClick / beq @exit`.
- First-use: `ldy #clickCount / lda [<@taskRec],y / beq @singleClick`.
- 32-bit delta + high-word guard: `ldy #when … sec … ldy #lastClickWhen / sbc … tax / ldy #when+2 … ldy #lastClickWhen+2 / sbc … bne @singleClick`.
- Threshold: `phx / pha / pha / _GetDblTime / pla / plx / cmp 1,s / pla / bcc @singleClick` (double-click speed less than the between-clicks time ⇒ reset).
- Y-slop: `ldy #lastClicky … sec … ldy #where+y1 / sbc … clc / adc #2 / cmp #7 / bcs @singleClick`.
- X-slop: `ldy #lastClickx … sec … ldy #where+x1 / sbc … clc / adc #3 / cmp #11 / bcs @singleClick`.
- Accumulate vs reset: multi path `ldy #clickCount / lda / inc a / bra @storeClick`; `@singleClick lda #1 / ldy #clickCount`; `@storeClick sta [<@taskRec],y`.
- Slide anchor: `ldy #when / ldx #lastClickWhen+2 / jsr @moveLong` and `ldy #where / ldx #lastClicky+2 / jsr @moveLong`; `@moveLong` copies a long within the record.
- Teardown: `@exit pld / plx / plx / rts`.
- Field equates (GSToolbox/WindMgr/WindMgrEquates.asm): `lastClickWhen equ TaskMask+4`, `clickCount equ lastClickWhen+4`, `lastClicky equ taskData4+4`, `lastClickx equ lastClicky+2`, `exTaskRecSize equ lastClickx+2`, `tmMultiClick equ $0008`.
- Call site (task.asm): the button-down handler `ck_butt` does `lda <InputTaskRecPtr / ldx <InputTaskRecPtr+2 / jsr ckDoubleClick   Set double-click fields.` before dispatching the button. (Source is CR-terminated; cited by LABEL, not line number.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (TaskMaster; GSToolbox/WindMgr/task.asm, `ckDoubleClick`; field equates from GSToolbox/WindMgr/WindMgrEquates.asm). The threshold is read from the Miscellaneous Tool Set via `_GetDblTime`. Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured TaskMaster's event routing but not the click-streak detector living in the button-down path). Cross-refs: `prim.hi.checkbox_radio_toggle` / `InvertIfNecessary` (the sibling TaskMaster "free" content-click behavior in the same file), `prim.hi.modal_window_confine` (another TaskMaster button-down gate), `prim.hi.granular_drag_select` (GSTextEdit's `DoSelectText`, whose inline click-classifier is a SIBLING reimplementation of this WindMgr detector — its own ±2 px `MouseRect` + `MouseTime`/`_GetDblTime` window + `MouseKind` promotion produces the `ClickKind` that drag-select engine consumes), `prim.system.anchored_rate_limit` (the `_WaitUntil` timing-anchor idiom this parallels for spacing rather than debouncing).
