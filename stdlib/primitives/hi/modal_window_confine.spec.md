# prim.hi.modal_window_confine — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.modal_window_confine`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Window Manager — TaskMaster). No Apple code copied.
> ROLE: TaskMaster's single-event modal confinement policy. When the caller opts in via the `tmModalWindow` feature bit, a button-down that `FindWindow` resolves to anything other than the FRONTMOST window's content region is rewritten to the distinct part code `wNotInModal` ($0023) instead of being dispatched normally. The app's ordinary TaskMaster loop keeps pumping — there is NO nested modal event loop and NO event capture — but every click outside the modal (front) window's content (the menu bar, another window, the desktop, or any window chrome) is bounced straight back to the caller to handle (typically a beep). It confines interaction to one window for one event at a time.

## ALGORITHM
Reached inside TaskMaster's button-down handler (`ck_butt`) after the `TM_FINDW` gate. `ok32` calls `_FindWindow` with the event's `where` point, passing the address of the task record's `taskData` field as the return slot — so `_FindWindow` writes the hit window's pointer into `taskData` and returns the part code in X. Modal confinement then runs BEFORE any menu-bar / system-window / content dispatch:

1. Load the task mask's HIGH word (`theTaskMask+2`) and `and #tmModalWindow`. If zero, branch to `@NoModalWindow` — the feature is off, so nothing is changed and the normal dispatch proceeds.
2. If the bit is set, compare the FindWindow part code in X against `$0013` (`winContent`). If it is NOT a content hit (`bne @NotInModal`), the click landed on the menu bar, a drag/grow/zoom/go-away/info region, a window frame, or the desktop — all forbidden while modal — so fall to `@NotInModal`.
3. If it IS a content hit, call `_FrontWindow` to get the frontmost (i.e. the modal) window pointer, then do a FULL 32-BIT pointer equality between that pointer and the hit-window pointer FindWindow stored in `taskData`: compare the low word (`cmp [InputTaskRecPtr],y` with `y=taskData`), then the high word (`iny/iny`, `txa`, `cmp`). Equal (`beq @InModalWindow`) means the content click is inside the frontmost window and is allowed to continue; any mismatch falls to `@NotInModal` (a content click in a BACKGROUND window's body).
4. `@NotInModal`: `ldx #wNotInModal` and `brl goHome` — return $0023 to the caller, dispatching nothing.
5. `@InModalWindow`: `ldx #$0013` reloads the `winContent` part code, then falls into `@NoModalWindow` so the accepted click flows through the unchanged normal path (`cpx #wInMenuBar` … `next5` common setup … content handling). The check is thus transparent to accepted clicks.

## DATA MODEL
- WmTaskRec fields consumed (offsets are the record's, addressed through `InputTaskRecPtr`):
  - `taskWhere` (Point, $0A) — the button-down location handed to `_FindWindow`.
  - `taskData` (Long, $10) — dual role: `_FindWindow`'s output slot (the hit window pointer) AND the left operand of the 32-bit equality against `_FrontWindow`.
  - `taskMask` (Long, $14) — the feature mask; its HIGH word holds `tmModalWindow`.
- Feature bit: `tmModalWindow = $0040` in the TaskMask high word (= `$00400000` in the full 32-bit mask; one of the "new task master bits"). Prerequisite: `TM_FINDW = $00000004` in the low word must be set for the button-down path to reach FindWindow at all.
- Part codes: `winContent = $0013` (the sole accepted hit class); `wNotInModal = $0023` (the confinement result). The rejected classes are the rest of the FindWindow family — `wInDesk $0010`, `wInMenuBar $0011`, `wInDrag $0014`, `wInGrow $0015`, `wInGoAway $0016`, `wInZoom $0017`, `wInInfo $0018`, `wInFrame $001B`, etc.
- `_FrontWindow` result: the frontmost window pointer, taken to be the modal window.

## INVARIANTS
- OPT-IN GATE, BACKWARD-COMPATIBLE: confinement engages ONLY when `tmModalWindow` ($0040 in `taskMask+2`, the high word) is set; when clear the branch is skipped and TaskMaster's button-down path is byte-for-byte the pre-feature behavior. [channel: input]
- NON-CONTENT HIT ⇒ wNotInModal: any FindWindow part code other than `winContent` ($0013) — menu bar, drag/grow/zoom/go-away/info chrome, a window frame, or the bare desktop — is rewritten to `wNotInModal` ($0023) and nothing is dispatched, so the menu bar and all other windows are inert while modal. [channel: output]
- CONTENT ACCEPTED ONLY FOR THE FRONTMOST WINDOW: a `winContent` hit is confined by a FULL 32-bit pointer equality between `_FrontWindow`'s result and the window pointer FindWindow stored in `taskData`; a content click in any background window's body mismatches and returns `wNotInModal`. [channel: internal]
- TRANSPARENT ON ACCEPT: an accepted click has X reloaded with `winContent` ($0013) and falls through `@NoModalWindow` into the identical normal dispatch (menu-bar test, then content handling) — the confinement adds no observable effect to allowed clicks. [channel: internal]
- SINGLE-EVENT, NON-CAPTURING: the policy is applied inline to ONE already-fetched button-down event; it spins no nested modal loop, holds/consumes no event, and returns control to the app's own TaskMaster/GetNextEvent loop, which decides what to do with `wNotInModal` (e.g. `SysBeep`). [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
`GSToolbox/WindMgr/task.asm`, TaskMaster button-down path: `ck_butt` → `ok32` calls `_FindWindow` after computing `InputTaskRecPtr + TaskData` as the return slot (`adc #TaskData`; the window pointer lands in the record's `taskData`), part code returned in X via `plx`. The modal block: `lda <theTaskMask+2 / and #tmModalWindow / beq @NoModalWindow`; `cpx #$0013 / bne @NotInModal`; `_FrontWindow / pla / plx / ldy #taskData / cmp [InputTaskRecPtr],y / bne @NotInModal / iny / iny / txa / cmp [InputTaskRecPtr],y / beq @InModalWindow`; `@NotInModal: ldx #wNotInModal / brl goHome`; `@InModalWindow: ldx #$0013`; `@NoModalWindow` then falls to `cpx #wInMenuBar … next5`. History comment in the file header: "8/25/89 Mensch — Add tmNoGetNextEvent bit / Add tmModalWindow bit." Equates from `GSToolbox/WindMgr/WindMgrEquates.asm`: `winContent equ $0013`, `wNotInModal equ $0023`, `TM_FINDW equ $00000004`, and the "new task master bits" block `tmModalWindow equ $0040` (high-word bit); task-record fields `taskWhere ($0A)`, `taskData ($10)`, `taskMask ($14)`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified — CR-terminated source, trust labels over line numbers.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (GSToolbox/WindMgr, `task.asm` TaskMaster). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). The sparse first pass captured TaskMaster's dispatch skeleton but not the `tmModalWindow` confinement policy layered onto the FindWindow result. Cross-refs: `prim.hi.layer_parthit_test` (the `FindWindow` part-code hit-test this gates), `prim.hi.menu_reserved_range_router` (the sibling TaskMaster dispatch branch reached only after a click is accepted).
