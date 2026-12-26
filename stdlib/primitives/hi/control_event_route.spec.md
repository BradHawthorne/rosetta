# prim.hi.control_event_route — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.control_event_route`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Control Manager, SuperControl). No Apple code copied.
> ROLE: The Control Manager's single-event delivery policy — route ONE task event to exactly one control in a window's super-control list under a two-phase "offer" order. Phase 1 broadcasts the event to every VISIBLE super control that wants events but is NOT focus-eligible (so a Return/Escape/keyboard-equivalent reaches a default or Cancel button before the text field the caret sits in); Phase 2 falls back to the single ACTIVE (focused) control. The first control whose defproc claims the event wins and the walk stops. A caller-set ActiveOnlyFlag collapses this to Phase 2 only. This is the routing brain behind TaskMaster's keystroke dispatch to the extended (super) control set.

## ALGORITHM
`SendEventToControl` takes {TaskRecPtr, WindowPtr, ActiveOnlyFlag} and returns a boolean word. It first `CMStartup`s and pre-clears the result to FALSE ("assume the worst"), then resolves the target window via `UseThisWindPtr` (a zero WindowPtr means the front window); a bad window bails to `exit`.

If `ActiveOnlyFlag` is nonzero it branches straight to `TryActive` (Phase 2). Otherwise it runs **Phase 1 — the non-focus broadcast**: `GetFirstSuperControl` seeds the walk (carry-set = no super controls -> exit), then the `Loop`/`SkipThisOne` cursor advances with `GetNextSuperControl` while the carry stays clear. For each super control it applies a three-part skip filter read from `CtlMoreFlags`/`ctlFlag`:
- `FCtlCanBeActive` set  -> SKIP (this control is focus-eligible, i.e. an edit field; it is reserved for Phase 2).
- `FCtlWantEvents` clear  -> SKIP (the control does not ask to see raw events).
- `ctlInVis` (ctlFlag bit $0080) set  -> SKIP (invisible control; added 16-Apr-91 DAL).
A control that survives all three is offered the event by `SendIt`; if it claims it (nonzero result) the walk short-circuits to `FinishUp`.

**Phase 2 — the active-control fallback** (`TryActive`): `FindActiveGuts` scans the same super-control list for the one control whose `CtlMoreFlags` has `FCtlActive` set; if there is none the call is done with FALSE. Otherwise that one control is offered the event via `SendIt`; a zero result ends the call with FALSE.

`SendIt` is the leaf: it loads the caller's task-record pointer, dispatches message `ctlHandleEvent` (13) to the control's defproc through `CMDispatch`, and latches the returned value as the boolean result (nonzero = "I consumed this event"). On a claim, `FinishUp` marshals the winner back into the caller's task record — accepting control's handle -> `TaskData2`, the defproc's own return value -> `TaskData3`, the control's `CtlID` -> `TaskData4` — and the boolean word output is set TRUE. Exit pops the 10 input bytes via `CMpop10Bytes`.

## DATA MODEL
- Inputs (10 bytes on the CM frame): `TaskRecPtr` (LONG), `WindowPtr` (LONG, 0 => front window), `ActiveOnlyFlag` (WORD boolean).
- Output: a boolean WORD (`BooleanResult`) — TRUE iff some control consumed the event.
- Per-control gate fields: `CtlMoreFlags` word bits `FCtlActive` ($8000, the focused control), `FCtlCanBeActive` ($4000, focus-eligible/edit field), `FCtlWantEvents` ($2000, opts into event broadcast); `ctlFlag` byte bit `ctlInVis` ($0080, invisible).
- Walk cursor: `ctlHand`/`CtlPtr`, advanced by `GetFirstSuperControl`/`GetNextSuperControl`, which iterate the window's control list (GetFirstCtl / Next_Ctl) and admit only controls that pass `IsItSuper` — legacy/simple controls are invisible to this router. Exhaustion returns carry-set with `NoCtlError` / `NoSuperCtlError`.
- Dispatch message: `ctlHandleEvent` (= 13) sent to the control defproc via `CMDispatch`.
- Result side-channel: `TaskData2` (handle), `TaskData3` (defproc result), `TaskData4` (CtlID) in the caller's `NewTaskRecord`.

## INVARIANTS
- TWO-PHASE OFFER ORDER: non-focus want-events controls are asked BEFORE the active/focused control; only if none of them claims the event does the active control get it. This is what lets a default/Cancel button intercept Return/Escape ahead of the text field holding the caret. [channel: input(event) -> output(which control)]
- PHASE-1 SKIP FILTER IS AN AND OF THREE GATES: a Phase-1 candidate must be NOT `FCtlCanBeActive`, MUST be `FCtlWantEvents`, and MUST be visible (`ctlInVis` clear); failing any one skips to the next super control without dispatching. [channel: internal]
- FIRST CLAIMANT WINS, WALK SHORT-CIRCUITS: the moment `SendIt` returns nonzero the scan stops (Phase 1 -> FinishUp, Phase 2 -> FinishUp); at most one control ever sees the event dispatched-and-claimed. [channel: internal]
- SUPER-CONTROLS ONLY: the walk is over the super-control subset (`IsItSuper` gate inside GetFirst/NextSuperControl); simple controls never receive events through this router. [channel: internal]
- ACTIVEONLYFLAG COLLAPSES TO PHASE 2: a true flag skips the entire broadcast and offers the event solely to the active control. [channel: input -> control-flow]
- ZERO WINDOWPTR MEANS FRONT WINDOW: `UseThisWindPtr` substitutes the front window when the caller passes a null pointer. [channel: internal]
- RESULT MARSHALLING ON A CLAIM: only on acceptance are the winner's handle, defproc result, and CtlID written to TaskData2/3/4; a no-claim path leaves the boolean FALSE and does not touch those fields. [channel: side-effect]
- DISPATCH IS MESSAGE 13 TO THE DEFPROC: every offer is a `CMDispatch` of `ctlHandleEvent` (13) — the router never inspects event semantics itself; the defproc decides consumption. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
Control Manager `SuperControl.asm`. `SendEventToControl PROC EXPORT` (label ~L492): `stz BooleanResult` pre-clear; `jsr UseThisWindPtr / bcs exit`; `lda ActiveOnlyFlag / bne TryActive` (L564-565). Phase-1 `Loop` (L570): reads `NewCtlRecord.CtlMoreFlags`, `and #FCtlCanBeActive / bne SkipThisOne` (L571-574), `and #FCtlWantEvents / beq SkipThisOne` (L576-578), `ldy #NewCtlRecord.ctlFlag / and #$0080 / bne SkipThisOne` (invisible skip, "16-Apr-91 DAL", L580-585); `jsr SendIt / lda BooleanResult / bne FinishUp` (L587-590); `SkipThisOne: jsr GetNextSuperControl / bcc Loop` (L591-593). Phase-2 `TryActive` (L595): `jsr FindActiveGuts / bcs Done`, `jsr SendIt / lda BooleanResult / beq Done` (L596-601). `FinishUp` (L604) writes `ctlHand -> TaskData2`, `BooleanResult -> TaskData3`, `CtlID -> TaskData4` (L608-631); `exit brl CMpop10Bytes` (L634). Leaf `SendIt` (L641): `ldx #ctlHandleEvent / jsr CMDispatch / sta BooleanResult` (L644-646). Walk: `GetFirstSuperControl PROC` (L1089) `jsr GetFirstCtl / jsr IsItSuper`, secondary entry `GetNextSuperControl` (L1133) `Next_Ctl` + `IsItSuper` loop, carry-set with `NoSuperCtlError`/`NoCtlError` (L1140-1149). `FindActiveGuts` (L1274): GetFirst/NextSuperControl loop filtering `and #FCtlActive` (L1279-1282), `noCtlActiveError` when none. Equates: `ctlHandleEvent equ 13`, `FCtlActive equ $8000`, `FCtlCanBeActive equ $4000`, `FCtlWantEvents equ $2000` (SuperEquates.asm L22/L53-55); `ctlInVis EQU $0080` (CtlCustomEqus.asm L71). Header comment (L500-508) states the two-phase intent in Apple's own words. Source-line-verified against the CR-terminated original (labels authoritative; line numbers indicative).

## PROVENANCE
GS/OS 6.0.1 Control Manager (ControlMgr / SuperControl.asm, `SendEventToControl`). Apple 1988-92 (Steven Glass 04/17-Nov-88 change history; DAL invisible-skip fix 16-Apr-91). occ. 1 (NEW; the super-control two-phase event router — non-focus-broadcast then active-fallback — recovered by the PASS-2 Toolbox DEPTH re-walk, 2026-07-07; the sparse first pass captured the per-control event handoff but not this window-level routing policy). Cross-refs: `prim.hi.focus_ring_traverse` (MakeNextControlActive — the active/super-control ring this router's Phase 2 targets), `prim.hi.control_key_equivalent_match` (nor_event ctlHandleEvent — the defproc-side care-bit match that decides claim/no-claim), `prim.hi.polymorphic_defproc_ref_resolve` (CMDispatch — the dispatch this router drives).
