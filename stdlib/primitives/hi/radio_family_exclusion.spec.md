# prim.hi.radio_family_exclusion — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.radio_family_exclusion`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Control Manager, standard radio-button CDEF). No Apple code copied.
> ROLE: The radio-button def-proc's mutual-exclusion enforcer. When a standard radio control is set ON, it walks its owning window's control list, finds the one OTHER already-ON member of the SAME family (radio group), and turns that member OFF — so at most one button per family is ever selected. The write side of the radio-group contract; its read-only counterpart (which member is on) is `prim.hi.radio_family_select_scan` (FindRadioButton). A turn-OFF costs nothing (no scan).

## ALGORITHM
`radio_set` is the `ctlNewValue` task of the radio CDEF (`radio_proc` dispatches task index 9 -> `radio_set`). It runs in two phases.

1. DRAW, THEN DECIDE. It first calls `radio_draw` to paint the just-set button in whatever new state it now holds (on or off). It then dereferences the control handle and reads `CtlValue`. The value is copied into X as the CDEF's return flag. If the value is 0 (the button was turned OFF), it returns immediately — turning a button off cannot violate exclusivity, so no family scan is done.

2. ENFORCE EXCLUSIVITY (turn-ON only). It stashes the just-set control's own handle (`tempCtl`) as an identity token, extracts its family number = `CtlFlag & $007F` into the scratch `work`, then rewinds the cursor to the head of the window's control list (`owControls` field of the window record) and dereferences it. `lop1` repeatedly calls `next_radio` to find the next ON member of that family:
   - `next_radio` first re-dereferences the node the cursor CURRENTLY sits on (`Ctlhand`, not the node after it) and steps forward with `next_Ctl` only when a gate FAILS — so evaluation begins at the current node, not the one past it — applying three gates to each node it visits: (a) it must be the BUILT-IN radio CDEF: `CtlProc` low word == 0 AND (`CtlProc` high word & $7FFF) == $0400 (= `radioControl` $84000000 with the super-control bit masked off); (b) its family `CtlFlag & $007F` must equal `work`; (c) its `CtlValue` must be non-zero. The first node passing all three is returned (equal flag FALSE); an exhausted list returns equal flag TRUE.
   - On no match, `radio_set` returns. On a match, it compares the found handle against the saved `tempCtl`. If they are equal, the match IS the button just set — it is skipped (`next_Ctl` to the following node, continue `lop1`). If they differ (`gotit`), a DIFFERENT family member is on: its `CtlValue` is written to 0; then, unless that member's `CtlFlag` has `CTL_INVIS` ($0080) set, its hilite `state` is cleared, its enclosing rect is rebuilt (`CMsetrect`), and `radio_draw` repaints it OFF. `radio_set` then returns WITHOUT resuming the scan — one victim is sufficient (see INVARIANTS).

The control list is a null-terminated singly-linked chain: each control's first field (`CtlNext`, offset 0) is the handle of the next control; `next_Ctl` walks it and signals list-end (equal flag TRUE) when that handle is $00000000.

## DATA MODEL
- Window record: `owControls` ($CA) = handle of the head control (the list root). At least one control is guaranteed present when this runs.
- Control record (relevant fields): `CtlNext` (LONG, offset 0) = next-control handle; `CtlFlag` (byte) whose low 7 bits (`family` mask $007F) = radio group number and whose bit $0080 = `CTL_INVIS`; `CtlValue` (WORD) = on/off state (0 = off); `CtlProc` (LONG) = def-proc tag, with high word $0400 = radio (`$8000` = super-control bit, masked off before the compare).
- DP scratch: `familyNum` (= `work`, the group being enforced), `tempCtl` (the just-set control's own handle, the self-identity token), `Ctlhand`/`Ctlptr` (the moving list cursor and its dereferenced pointer), `state`/`data` (the CDEF's hilite-state slot for the victim's redraw).

## INVARIANTS
- TURN-OFF IS FREE: setting a radio value to 0 does NO family scan — it repaints the button off and returns the value in X. Exclusion is a turn-ON-only cost. [channel: internal]
- FAMILY = LOW 7 BITS OF CtlFlag: group identity is `CtlFlag & $007F`; the `CTL_INVIS` bit ($0080) sits above the family mask, so a control's visibility never changes its group membership. [channel: internal]
- THREE-GATE SIBLING FILTER: a node counts as a family sibling only if it is the built-in radio CDEF (CtlProc low word == 0 AND (CtlProc high word & $7FFF) == $0400), its family == the just-set family, AND its CtlValue != 0. The `& $7FFF` deliberately masks off the super-control tag bit ($8000), so BOTH radio proc-ref encodings pass gate (a) — the classic `radioProc` ($04000000) and the super-control `radioControl` ($84000000) — i.e. a super-control radio is a MATCHED sibling, not skipped. Skipped are only custom defprocs (CtlProc low word != 0), non-radio built-ins ((high word & $7FFF) != $0400), off controls, and other-family controls. [channel: internal]
- SELF-SKIP BY HANDLE IDENTITY: the scan starts at the list head and WILL re-encounter the just-set button (it is on and in-family); it is recognized by comparing the cursor handle against the saved `tempCtl` and stepped past via `next_Ctl`, so a control can never turn ITSELF off. [channel: internal]
- SINGLE VICTIM (INDUCTIVE AT-MOST-ONE): on the FIRST other on-sibling found, `radio_set` clears it and returns without resuming the scan — correct because exclusivity is re-established on every set, so at most one other member is ever on to begin with. [channel: side-effect]
- MUTATE-ALWAYS, REDRAW-IF-VISIBLE: the victim's CtlValue is always zeroed, but its redraw (clear hilite state, CMsetrect, radio_draw off) is suppressed when its CtlFlag carries `CTL_INVIS` ($0080). [channel: side-effect]
- NULL-TERMINATED LIST WALK: the scan terminates when `next_Ctl` reaches a $00000000 `CtlNext` handle (equal flag TRUE) — the control chain rooted at the window's `owControls` is singly-linked and null-terminated. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
GSToolbox/ControlMgr/defprocs.asm:
- `radio_proc` (dispatcher): `task_list` maps the `ctlNewValue` task (index 9) to `radio_set-1`, and `ctlDraw`/after-drag to `radio_draw`.
- `radio_set` proc: `jsr radio_draw` (draw-first); `dereference`; `ldy #CtlValue / lda [Ctlptr],y / tax / beq exit` (turn-off short-circuit, value into X); save handle into `tempCtl`; `ldy #CtlFlag / and #$007F / sta familyNum` (family extract); `ldy #owControls / lda [windptr],y ... sta Ctlhand` (rewind to list head); `lop1 jsr next_radio / beq exit`; `cmp <tempCtl ... bne gotit` self-identity check with `jsr next_Ctl / bne lop1` skip; `gotit` clears CtlValue, `and #CTL_INVIS / bne exit` visibility gate, `ldy #state / lda #0 / sta [data],y`, `jsr CMsetrect`, `jsr radio_draw`.
- `next_radio` proc: `jsr dereference` then `lop1` (evaluates the CURRENT cursor node first, advancing only on a gate miss); `ldy #Ctlproc / lda [Ctlptr],y / bne next1` (low-word-nonzero => custom, skip); `iny iny / and #$7FFF / cmp #$0400 / bne next1` (radio-type gate, super bit masked — both `radioProc` and `radioControl` pass); `ldy #CtlFlag / and #$007F / cmp <work / bne next1` (family gate); `ldy #CtlValue / lda [Ctlptr],y / bne exit` (on gate); `next1 jsr next_Ctl / bne lop1`.
GSToolbox/ControlMgr/ControlMgr.asm:
- `next_Ctl` proc: reads `[Ctlptr]` (CtlNext at offset 0) low+high; if both zero, `exit860` with equal flag TRUE; else stores into Ctlhand, `dereference`, `lda ctlptr+1` sets not-equal flag.
- `dereference` proc: Ctlptr = *(Ctlhand).
GSToolbox/ControlMgr/CtlCustomEqus.asm + equates.asm: `family EQU $007F`, `ctlInVis`/`CTL_INVIS` = $0080, `radioControl` = $84000000, `radioProc` = $04000000, `owControls` = $CA, `CtlNext`/`CtlFlag`/`CtlValue`/`CtlProc` field offsets. (Source-line-verified against the CR-terminated originals by label; line numbers drift.)

## PROVENANCE
GS/OS 6.0.1 Control Manager, standard radio-button def-proc (defprocs.asm `radio_set` / `next_radio`, with `next_Ctl` / `dereference` from ControlMgr.asm). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured the read-only query `FindRadioButton` but not the CDEF-side write path that enforces the group). Cross-refs: `prim.hi.radio_family_select_scan` (FindRadioButton — the READ-ONLY "which member is on" query counterpart), `prim.hi.checkbox_radio_toggle` (the content-click auto-toggle that drives a radio to its new value), `prim.hi.zorder_hittest_list` / `prim.hi.point_hit_test_walk` (the same owControls list-walk idiom).
