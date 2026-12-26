# prim.hi.dialog_item_template — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.dialog_item_template`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

A modal dialog's content is fully data-described by an item-list template: a fixed header (the dialog bounds rect + flags) then an array of pointers to item records, NULL-terminated. Each item record is a uniform fixed-shape struct carrying its 1-based item#, its rectangle, a type word (button / user-item / static-text / edit-line, OR'd with ItemDisable to start inert), a polymorphic descriptor long (interpreted by type: a pstring ptr for a button/text, a DRAW-PROC ptr for a UserItem, or 0), an initial value + bit-flags word, and an optional per-item color-table ptr. The manager walks the pointer array, instantiates each item by type, and for UserItems CALLS the descriptor as a draw proc (the seam: PathDraw, MyList-rect). A family of templates (Get-640, Get-320, Put-640, Put-320) is selected by a flat DialogTable[4] indexed by the {size, get/put} mode bits — a 2-bit -> dc.L lookup. The Put template additionally carries an EditLine item (the filename field) and a New-Folder button; the Get template a Files UserItem whose rect is harvested into the List-Manager record.

## DATA MODEL

Header: drect(4 words top/left/bottom/right), visible(-1=visible), reserved word, then dc.L item1..itemN, dc.L 0 terminator. Item record (Button/User): itemID:w, drect:4w, type:w, descriptor:L, value:w, flags:w, color:L. StatText/EditLine variant: …type:w, descriptor:L, textsize:w, flags:w, color:L. Type constants: ButtonItem, UserItem, StatText, EditLine, +ItemDisable mask. Selector: DialogTable = dc.L Get640,Get320,Put640,Put320 indexed by ((FGetPutFlag & $C000) >> bits).

## INVARIANTS

- The item-pointer array is NULL-(0-)terminated; the walk stops on the first dc.L 0 (and the relocate-walk cheats by testing the bank+page bytes never being 0 for a valid ptr).
- itemID is 1-based and must be dense per template (the body refers to items by literal # — e.g. #7 Files, #8/#10 list/edit, #6 path); reordering breaks the body.
- ItemDisable in the type word starts an item inert (StatText prompt, the Files user-item) — used so the manager won't auto-handle it.
- A UserItem's descriptor is a CODE pointer (draw proc) not a string — type-polymorphism on the descriptor field is load-bearing.
- The 320 vs 640 templates differ ONLY in coordinates (the items + IDs are identical), so mode-handling downstream can be coordinate-agnostic except where it halves explicitly (mDrawHalfIf320).

## EVIDENCE

Dialogs.aii: GetDialog640/320 + PutDialog640/320 fully spelled out with the header + item records above; DialogTable dc.l Get640,Get320,Put640,Put320; the item type words (ButtonItem/UserItem/StatText/EditLine/ItemDisable) imported from e16.dialog. sf.asm `common` selects via `and #$C000 / xba / lsr*4 / tax / lda DialogTable,x`. The body's literal item# references (cpy #0006/#0007/#0008 in MoveDialogToMemory; #8/#10 in GetFilter) confirm the dense-1-based invariant.

## PROVENANCE

GS/OS 6.0.1 StdFile Dialogs.aii (GetDialog*/PutDialog*/DialogTable) — author per banner (08-June/03-Oct-1988); maintained DAL/Harry/SS. occ. 1.

---
