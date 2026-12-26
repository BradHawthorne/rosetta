# prim.hi.popup_menu_path_binding — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.popup_menu_path_binding`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
All menu edits run inside a context bracket: GetMenuBar (save current), SetMenuBar(the popup control's handle) (make the popup's menu current), do the edits, SetMenuBar(saved) (restore). EDITS: format the pathname into a menu-fit string (-> menu_path_ellipsize), InsertMItem it after a fixed leading item (item 1), then SetMItemMark to MOVE the checkmark -- remove it from 'Finder' (item 1) and place it on the selected filename item (item 18) -- so the checkmark always marks the current setting. CalcMenuSize to re-layout. To CLEAR back to Finder: DeleteMItem the filename item, SetMItemMark back onto Finder. The popup's value (1=Finder, 2=an app) is the persisted selection mirrored in the menu.

## DATA MODEL
popup control handle (from the CDEV's control). menu #1; fixed item IDs (1=Finder leading, 18=filename slot). GetMenuBar $0A0F / SetMenuBar $390F / InsertMItem $0F0F / DeleteMItem $100F / SetMItemMark $330F / CalcMenuSize $1C0F.

## INVARIANTS
- EDITS ARE BRACKETED BY GetMenuBar/SetMenuBar(popup)/SetMenuBar(orig): the global menu bar is restored exactly after editing the popup's private menu. [channel: side-effect (menu bar revert==0)]
- THE CHECKMARK FOLLOWS THE SELECTION: exactly one of {Finder, filename} is marked; selecting moves the mark, clearing returns it to Finder. [channel: output (which item marked)]
- INSERT-AFTER-FIXED-ITEM: the filename is inserted at a fixed position (after item 1) so the menu structure stays stable. [channel: record-layout (menu order)]

## EVIDENCE
initMenu / selectItem / finderItem .aii: GetMenuBar; SetMenuBar(controlH); InsertMItem(bootname, after 1, menu 1); SetMItemMark(0 from item1)+SetMItemMark(18 on item2); CalcMenuSize; SetMenuBar(orig). finderItem: DeleteMItem 2; SetMItemMark 18 on item1. rMenu(1){title 50 ' Start up with: ', items 1,3,4}; rControlTemplate(1) PopUpControl pop-down triangle ($80 moreFlag).

## PROVENANCE
Greg Branche / Darryl Lovato. occ. 1 (NEW; the popup-control-as-current-setting-display idiom).
