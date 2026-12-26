# prim.hi.control_class_probe — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.control_class_probe`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Window Manager, NewCalls.asm). No Apple code copied.
> ROLE: A read-only control-CLASS probe. Read the control record's definition-procedure ADDRESS (the hi-word of the `ctlProc` field) and branch to type-specific behavior WITHOUT ever invoking the defproc. Because every built-in Control Manager class carries a defproc pseudo-address whose top 16 bits are a distinct tag ($8000..$8D00), one 16-bit read-and-compare names the control's kind. Contrast `prim.hi.polymorphic_defproc_ref_resolve`, which resolves the SAME field but in order to DISPATCH a message to the defproc; this probe only READS the tag to classify, so the manager can pick its own per-kind fast paths (i-beam vs arrow cursor, TextEdit vs LineEdit clipboard, radio/checkbox auto-toggle, static-text dim-invalidate) at zero cost to the control.

## ALGORITHM
`getCtlProc(ctlHndl) -> A = class tag`:
1. Dereference the control HANDLE to a record POINTER — read the master pointer low word (`[ctlHndl]`) and high word (`[ctlHndl]+2`) into the DP scratch `ctlPtr`. `ctlPtr` now points at the live (possibly just-relocated) control record.
2. Read the HIGH word of the `ctlProc` field at offset `octlProc+2` into A. `ctlProc` is a 32-bit long; only its top 16 bits are needed to name a built-in class.
3. `rts`, returning the class tag in A.

Each caller then `cmp`s A against the hi-word of a built-in defproc pseudo-address (`editTextControl>>16` = $8500, `editLineControl>>16` = $8300, `radioControl>>16` = $8400, `checkControl>>16` = $8200; static text is tested as the raw literal $8100) and `beq`/`bne`-branches into WindMgr's per-kind code — never calling the defproc. A real application CDEF's `ctlProc` is a genuine 24-bit code pointer whose hi-word is $00xx (bit 15 clear), so it cannot collide with the $8xxx built-in tags: custom controls simply fall through every compare to the default arm.

Observed consumers of the returned tag:
- Cursor policy (FindCursorCtl arm): `editText`/`editLine` -> i-beam cursor, otherwise arrow.
- Clipboard routing: `editText` vs `editLine` selects the TextEdit vs LineEdit cut/copy/paste path (and, for LineEdit, reads `octlData` to fetch the LineEdit handle).
- Activation-invalidate walk: static text ($8100) special-cased for `fTextCanDim`; a nak-list of kinds skips invalidation; `editLine` invalidated only when it is the window's target (`octlMoreFlags` sign bit).
- `fixLEflash`: `editLine` — collapse `selEnd` to `selStart` on an inactive line edit to suppress a spurious selection flash during TrackControl.
- Content-click value toggle (`setValues`): `radio` -> value 1; `check` -> logical NOT of the current value.

## DATA MODEL
- `ctlHndl`: handle to a control record. `ctlPtr`: the dereferenced record pointer held in DP scratch; refreshed as a documented SIDE EFFECT of every `getCtlProc` call.
- `ctlProc`: a 32-bit long at field offset `octlProc` in the control record (NewCtlRec). Its HIGH word (`octlProc+2`) is the class tag; its low word is $0000 for all built-in classes.
- Built-in class-tag map (hi-word of the defproc pseudo-address): simpleButton $8000, statText $8100, check $8200, editLine $8300, radio $8400, editText $8500, popUp $8700, scrollBar $8800, list $8900, grow $8A00, iconButton $8B00, picture $8D00. Every built-in tag sets bit 15 (the "reference, not pointer" family, `fCtlProcRefNotPtr` = $1000 marks it on the record); a real CDEF code pointer's hi-word is $00xx.

## INVARIANTS
- READ-ONLY, NON-INVASIVE CLASSIFICATION: the probe only READS `octlProc+2`; it never CMDispatch'es the defproc, so classifying a control mutates neither the control's state nor its pixels — the manager gets the kind "for free" before deciding any policy. [channel: internal]
- HI-WORD IS A UNIQUE CLASS TAG: each built-in class has a distinct pseudo-address whose top 16 bits ($8000..$8D00) name it, so a single 16-bit compare suffices and the always-zero low word is never consulted. [channel: input (defproc field) -> output (class code)]
- BUILT-IN vs CUSTOM DISJOINT BY BIT 15: built-in tags all set bit 15 ($8xxx); a real 24-bit CDEF pointer's hi-word is $00xx (bit 15 clear) and cannot collide, so the same compare cleanly routes application CDEFs to the default arm. [channel: internal]
- DEREFERENCE IS A DOCUMENTED SIDE EFFECT: `getCtlProc` leaves `ctlPtr` pointing at the freshly-dereferenced (post-relocation) record; callers reuse `ctlPtr` to read `octlData`/`octlMoreFlags`, and re-invoke `getCtlProc` purely to re-dereference after a heap-moving call (`_InvalRect`) — the source labels this "An easy way to redereference." [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
GSToolbox\WindMgr\NewCalls.asm (CR-terminated; cite by LABEL — line numbers drift). `getCtlProc` PROC is a private helper of the `DoModalWindow` proc (label `DoModalWindow proc export`): `ldy #2 / lda [ctlHndl],y / sta ctlPtr+2 / lda [ctlHndl] / sta ctlPtr` dereferences the handle, then `ldy #octlProc+2 / lda [ctlPtr],y / rts` returns the `ctlProc` hi-word in A. Consumer compares, each after `jsr getCtlProc`: the FindCursorCtl-cursor arm `cmp #editTextControl>>16` / `cmp #editLineControl>>16` -> i-beam vs arrow; the clipboard arm `cmp #editTextControl>>16` / `cmp #editLineControl>>16` (then `ldy #octlData` for the LineEdit handle); the activation-invalidate loop `cmp #$8100` (static-text special-case, tests `oCtlFlag & fTextCanDim`) plus `cmp #editLineControl>>16`; `fixLEflash` `cmp #editLineControl>>16`; `setValues` @a `cmp #radioControl>>16` / `cmp #checkControl>>16` -> value auto-toggle. Class-tag constants (A.U.G\CtlPanel\CtlPanelIntfs\NewControls.h): `simpleButtonControl` $80000000, `statTextControl` $81000000, `checkControl` $82000000, `editLineControl` $83000000, `radioControl` $84000000, `editTextControl` $85000000, `popUpControl` $87000000, `scrollBarControl` $88000000, `listControl` $89000000, `growControl` $8A000000, `iconButtonControl` $8B000000, `pictureControl` $8D000000 — hi-words $8000..$8D00; `fCtlProcRefNotPtr` $1000. The re-dereference side effect is documented by the `jsr getCtlProc ;An easy way to redereference.` immediately after `_InvalRect`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-line-verified against the labels above.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (WindMgr / NewCalls.asm; `getCtlProc`, a private helper of `DoModalWindow` in the TaskMaster new-calls family). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.hi.polymorphic_defproc_ref_resolve` (resolves the SAME `ctlProc`/CtlProc field but to DISPATCH a message via CMDispatch — this probe only READS the tag to classify), `prim.hi.checkbox_radio_toggle` (a sibling classify-by-defproc-tag probe in the Control Manager), `prim.hi.activation_dirty_filter` and `prim.hi.command_enable_reflect` (consumers that act on the returned class code).
