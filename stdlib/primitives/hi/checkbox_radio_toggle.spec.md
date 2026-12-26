# prim.hi.checkbox_radio_toggle — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.checkbox_radio_toggle`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Window Manager / TaskMaster). No Apple code copied.
> ROLE: TaskMaster's automatic checkbox/radio-button value flip. When TaskMaster resolves an activation — a content mouse click that TrackControl claimed, OR a keyboard activation in TaskMasterKey — onto a STANDARD checkbox or radio-button control, it mutates the control's value for the application "for free": a checkbox is TOGGLED (0↔1), a radio button is SET to 1 (on). It first proves the control is a genuine BUILT-IN check/radio by inspecting the `ctlProc` pseudo-pointer constant WITHOUT ever invoking the defproc — custom CDEFs and all other standard control types are left untouched. Radio-group mutual exclusion is deliberately NOT done here: turning the radio on lets the radio CDEF deselect its family siblings when it redraws.

## ALGORITHM
The routine receives a control HANDLE (A = low word, X = high word) and stashes both the handle (`TempA`) and its dereferenced record pointer (`TempB = *handle`) in a direct-page frame built on the stack. Classification is done purely by READING fields — the control's defproc is never called:

1. Read the LOW word of the record's `ctlProc` field. A standard built-in control stores a "pseudo-pointer" constant here whose low 16 bits are `$0000`; a custom CDEF stores a real 24-bit code pointer whose low word is non-zero. A non-zero low word ⇒ not a standard check/radio ⇒ fall to `NotSpecial`, no change.
2. Read the HIGH word of `ctlProc` and `and #$7FFF` to discard bit15 (the super-control tag = bit31 of the long). Compare to the type code `$0200` — the bit31-cleared high word of `checkControl $82000000`, which is also the high word of the old-proc form `checkProc $02000000`, so BOTH encodings of a checkbox match. Match ⇒ CHECKBOX:
   - `_GetCtlValue`; if the current value is 0 set it to 1, otherwise set it to 0 (a TRUE toggle) via `_SetCtlValue`.
3. Else compare to the type code `$0400` — the bit31-cleared high word of `radioControl $84000000`, equally the high word of `radioProc $04000000`. Match ⇒ RADIO:
   - Unconditionally `_SetCtlValue := 1` (turn on). Sibling exclusion is left to the radio CDEF — this routine never clears other radios.
4. Anything else (any other standard type — simple/scroll/grow — or a custom CDEF) ⇒ `NotSpecial`, no value change and no draw.

It then tears the frame down (`pld` + drop the two stashed longs) and returns. `_SetCtlValue` is what actually repaints the control, so the value change is visible.

## DATA MODEL
- Input: control HANDLE in A (low word) / X (high word).
- Direct-page stack frame (`DefineStack`): `CallersD` (saved D), `TempA` (long = the handle, kept for `_GetCtlValue`/`_SetCtlValue`), `TempB` (long = `*handle` = the control record pointer, kept for the classify reads), `RTS`.
- `NewCtlRecord.ctlProc` (offset `$14` in the control record): a long "proc-ref". A standard built-in encodes its type in the high byte (bits 24–30) with the LOW word `$0000`; bit31 is a SUPER-CONTROL tag that ONLY the `$8x……` control-family constants set — the plain proc constants leave it clear. So each built-in type has TWO distinct encodings, an old-proc form (bit31 clear) and a super-control form (bit31 set): `simpleProc $00000000`; `checkProc $02000000` / `checkControl $82000000`; `radioProc $04000000` / `radioControl $84000000`; `scrollProc $06000000`; `growProc $08000000` / `growControl $88000000`. Masking bit31 off collapses each pair to a single type code (`$0200` check, `$0400` radio) — do NOT equate `checkProc` with `$82000000`. A custom CDEF stores a real 24-bit pointer (low word non-zero).
- `NewCtlRecord.ctlValue` (offset `$12`, word): the control's value; `0`/`1` for check and radio.

## INVARIANTS
- PSEUDO-POINTER GATE, NEVER CALL THE DEFPROC: subtype is decided solely by reading `ctlProc` (low-word-zero ⇒ built-in, then a high-word type match), never by dispatching a message to the CDEF. Classification is read-only and side-effect-free. [channel: internal]
- CHECKBOX IS A TRUE TOGGLE: a standard checkbox's value flips 0↔1 on each invocation (`_GetCtlValue` then `_SetCtlValue` to the complement). [channel: side-effect (control ctlValue + redraw)]
- RADIO SETS-ON-ONLY, EXCLUSION DELEGATED: a standard radio is set to 1 unconditionally; this routine never clears sibling radios — family mutual-exclusion is the radio CDEF's responsibility when it redraws the newly-on button. [channel: side-effect (control ctlValue + redraw)]
- TAG-BIT-INSENSITIVE TYPE MATCH (RECOGNIZES BOTH ENCODINGS): the stored `ctlProc` high word is masked `and #$7FFF` at runtime and the constant is masked at assembly time (`^checkControl**$7FFFFFFF` → `$0200`), so bit31 — the super-control tag set ONLY by the `$8x……` control family — is dropped before comparison. The match therefore accepts BOTH the old-proc encoding (`checkProc $02000000` / `radioProc $04000000`, bit31 clear) AND the super-control encoding (`checkControl $82000000` / `radioControl $84000000`, bit31 set) of a standard check/radio. That dual-form acceptance is exactly what distinguishes this from `control_class_probe`, which compares the full unmasked hi-word. [channel: internal]
- NON-TARGETS UNTOUCHED: custom CDEFs (low word non-zero) and every other standard control type (simple / scroll / grow / …) fall through to `NotSpecial` with no value change and no draw — a safe no-op on anything that is not a built-in check or radio. [channel: side-effect]
- DUAL TRIGGER, ONE RULE: the same subroutine is driven from both TaskMaster's content-click path (after TrackControl claims the control) and its keyboard path (TaskMasterKey), so mouse and keyboard activation toggle identically. [channel: input → side-effect]

## IMPROVEMENT
none

## EVIDENCE
`InvertIfNecessary PROC` (GSToolbox/WindMgr/task.asm) — header comment: "checks to see if the control is a checkbox or radio button control. If it is such a control, we change the control value." Verified sequence:
- Deref: `lda [TempA] / tax / ldy #2 / lda [TempA],y` builds `TempB = *handle` (the control record ptr); `TempA` retains the handle.
- Classify: `ldy #NewCtlRecord.ctlProc / lda [TempB],y / bne NotSpecial` (low-word-zero gate), then `iny / iny / lda [TempB],y / and #$7FFF / cmp #^checkControl**$7FFFFFFF / bne NotCheck`; `NotCheck cmp #^radioControl**$7FFFFFFF / bne NotSpecial`.
- Checkbox toggle: `_GetCtlValue / pla / beq SetValueTo1 / PushWord #0 / bra SetTheValue`.
- Radio set-on: `SetValueTo1 PushWord #1` → `SetTheValue … _SetCtlValue`.
- Constants (GSToolbox/ControlMgr/CtlCustomEqus.asm; the `$8x` super variants also in SuperEquates.asm): old-proc forms `checkProc equ $02000000`, `radioProc equ $04000000` (bit31 clear); super-control forms `checkControl equ $82000000`, `radioControl equ $84000000` (bit31 set) — DISTINCT values, not aliases. The compare literals are `^checkControl**$7FFFFFFF` (= `$0200`) and `^radioControl**$7FFFFFFF` (= `$0400`). The `NewCtlRecord RECORD` places `ctlProc` at offset `$14`, `ctlValue` at `$12`.
- Call sites: TaskMaster content path `jsr PushTaskData2 / pla / plx / jsr InvertIfNecessary`; TaskMasterKey path `ldy #NewTaskRecord.TaskData2+2 / lda [event],y / tax / dey / dey / lda [event],y / jsr InvertIfNecessary`.
- Change history (in-source): "This used to be in line code inside Taskmaster Content. It is now a subroutine so that it can be called from inside TaskMasterKey." — 19 Feb 89, Steven Glass. (Source is CR-terminated; cited by LABEL, not line number.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (TaskMaster; GSToolbox/WindMgr/task.asm, `InvertIfNecessary`). Control-record field offsets and the `checkControl`/`radioControl` pseudo-pointer constants come from the Control Manager (GSToolbox/ControlMgr/CtlCustomEqus.asm, SuperEquates.asm). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.hi.control_class_probe` (the read-`ctlProc`-to-classify-without-invoking idiom), `prim.system.pointer_highbit_flags` / `IsItSuper` (folds the former `pointer_msb_variant_tag`; the bit31 super-control tag this masks off), `prim.hi.radio_family_exclusion` / `radio_set` (the radio CDEF that performs the sibling deselection delegated here), `prim.hi.control_track_loop` / TrackControl (the click tracking that precedes the content-path invocation).
