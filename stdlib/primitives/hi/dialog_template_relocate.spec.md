# prim.hi.dialog_template_relocate — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.dialog_template_relocate`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

A dialog must be presented from a mutable copy (the source template may be ROM/const, shared, or a caller-supplied 'patched' custom template the manager must not permanently alter). Procedure: (1) move the List-Manager record into RAM (_PtrToHand) so it too is mutable; if multi-select, clear the single-selection flag in the now-RAM list record. (2) Pre-scan the source item-pointer array to count entries (walk dc.L until a 0/invalid ptr, using the bank-page-never-zero cheat) and allocate a destination handle sized count*4 + header (+slack, deliberately over-allocated for safety). (3) Copy the fixed 14-byte header verbatim. (4) Item-copy loop with per-item policy keyed on the (Get-vs-Put-adjusted) item#: SKIP the mode-specific dummy items (Put skips #6 scroll & #8 files-as-laid; Get skips #5 & #7) UNLESS multi-mode keeps #5 (the Accept button); HARVEST item Files (#7/#8) — instead of copying it, move its bounding rect into the List-Manager record; PATCH item Path (#7) — if the (custom) template's draw-proc field is empty, inject &PathDraw and set PathDrawPatched in FGetPutFlag so the exit code restores the caller's template; FORCE item Prompt (#9) type to StatText+Disable. (5) The body thereafter works only on the RAM copy; on exit, any patched fields in the caller's ORIGINAL template are reverted (OrigDialogTempPtr saved at entry).

## DATA MODEL

Inputs: source template ptr (A/X), FGetPutFlag (Get/Put + Multi + Patched bits). Allocs: dest handle (deref+locked -> DialogTemplatePtr), List-Manager record in RAM (ListRecHandle->ListRecPtr). Saves OrigDialogTempPtr for exit-revert. The item# policy table is encoded in the cpy#/branch ladder, Get-adjusted by an `iny` so one ladder serves both.

## INVARIANTS

- The source template is treated READ-ONLY except for the temporary PathDraw patch, which MUST be reverted on exit (PathDrawPatched flag) — additive/look-only on the caller's data (a compat invariant: a custom dialog passed in comes back unmodified).
- Over-allocate rather than under-allocate the dest (the comment: 'be safe rather than sorry, another 28 bytes won't matter') — the count*4 may be off-by-a-couple due to skip/keep asymmetry; correctness > tightness.
- The Files item's rect is the SINGLE source of truth for the list viewport — harvested once into the List record, never duplicated.
- Get-vs-Put item-# divergence is handled by ONE ladder + a conditional iny, not two code paths (the dense-1-based template invariant makes this safe).
- The walk-terminator test relies on a valid item ptr never having a zero bank+page byte (the dialog_item_template NULL-terminator invariant).

## EVIDENCE

sf.asm MoveDialogToMemory PROC (lines ~7161+): _PtrToHand of ListManagerRec; the prescan `@1 iny*4 / lda [srcptr],y / bne @1`; GetSmallHandle(dest); moveit of 14-byte header; the moveloop with `cpy #0006 brl skipthis`, `cpy #0008 beql moverect`, the #7 PathDraw inject + `ora #PathDrawPatched`, `cpy #0009` -> StatText. OrigDialogTempPtr saved at entry (15-Sep-91 DAL). `common` calls it after DialogTable selection.

## PROVENANCE

GS/OS 6.0.1 StdFile sf.asm (MoveDialogToMemory) — DAL (custom-dialog handling 8/25/89 Harry; PathDraw-patch + OrigDialogTempPtr 15-Sep-91 DAL). occ. 1.

---
