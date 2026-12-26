# prim.hi.preset_or_custom_coupling — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.preset_or_custom_coupling`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Couple a MASTER 'named preset' popup to a group of DETAIL controls in both directions, with an implicit 'Custom' sentinel that is selectable only when the detail settings match no preset -- plus a master enable/disable gate over the whole detail group.

## ALGORITHM
Two coupling directions plus a gate, all inside a menu-bar bracket. (A) DETAIL->MASTER (synchronize): bracket with GetMenuBar(save) / SetMenuBar(the master popup's control handle) / ...edit... / SetMenuBar(save). Reverse-map the current detail state to a preset by LINEAR SEARCH of masterValues[4..1] for (detailImage & $ffffff00); if a preset matches (index i in 1..4) DisableMItem(Custom) and select that preset item; if NO preset matches (i==0 = Custom) EnableMItem(Custom) so the implicit state becomes a selectable, grayed-when-inapplicable item, and select Custom. Thus 'Custom' is never something the user picks deliberately -- it lights up exactly when the detail combination is off-preset. (B) MASTER->DETAIL (the master Hit arm): selecting a named preset overwrites all detail bits from that preset's constant, sets the setAccessRights flag, and refreshes the detail controls. (C) MASTER GATE (setup_controls): a separate 'Use Server Defaults' checkbox is the enable master -- when checked (server defaults), HiliteControl(255) dims every detail control and the box is checked; when unchecked (user defaults), HiliteControl(0) enables them all and the popups are re-synced. The coupling keeps the master, the detail group, and the enable-state mutually consistent on every hit.

## DATA MODEL
a master popup control (masterPopup) whose menu's first item (masterItem1) is the Custom sentinel; a preset table masterValues[] (index 0 = Custom sentinel, 1..4 = named presets); the detail control group (foldersPopup/filesPopup/changesPopup + ownerCheckBox); a separate enable-master checkbox (serverDefsBox) bound to the setAccessRights flag. EnableMItem/DisableMItem toggle the Custom item; HiliteControl(0|255) gates the group.

## INVARIANTS
- CUSTOM IS IMPLICIT, NOT CHOSEN: the Custom item is enabled iff the detail state matches no preset; the user reaches Custom by editing details, never by selecting it from a fully-preset state. [channel: output (Custom enabled/disabled)]
- MENU EDITS ARE BRACKETED: GetMenuBar/SetMenuBar(masterPopup)/SetMenuBar(orig) restores the global menu bar exactly after retargeting it to the popup's private menu. [channel: side-effect (menu-bar revert==0)]
- MASTER-GATE DIMS THE GROUP: the enable master (server-defaults) HiliteControl(255)s the entire detail group when active and HiliteControl(0)s it when inactive -- a single switch owns the group's editability. [channel: output (hilite state of the group)]
- PRESET PICK IS DESTRUCTIVE-THEN-REFRESH: selecting a named preset overwrites ALL detail bits then re-runs setup_controls, so the detail popups always reflect the chosen preset. [channel: side-effect (detail bits) + output (refreshed controls)]
- REVERSE-MAP IS A LINEAR PRESET SEARCH masked to world/group/owner: the detail image is matched with the reserved byte stripped ($ffffff00). [channel: record-layout (the masked compare)]

## IMPROVEMENT
none

## EVIDENCE
FolderPriv.c synchronize(): `oldMenu=GetMenuBar(); SetMenuBar(GetCtlHandleFromID(window,masterPopup)); tempAccess=(*(long*)&access)&0xffffff00; for(i=4;i!=0;--i) if(masterValues[i]==tempAccess) break; if(!i) EnableMItem(masterItem1) else DisableMItem(masterItem1); SetCtlValue(masterItem1+i, ...); SetMenuBar(oldMenu)`. setup_controls(): the setAccessRights branch HiliteControl(0,...) on the 5 detail controls + synchronize(); the else branch SetCtlValue(1, serverDefsBox) + HiliteControl(255,...) on all 5. HitCDEV masterPopup arm: per item sets access.{world,group,owner}, then `flags |= setAccessRights; setup_controls(window)`. serverDefsBox arm: `flags ^= setAccessRights; setup_controls(window)`.

## PROVENANCE
Greg Branche (GAB). occ. 1. Cross-ref prim.hi.coupled_settings_panel (the persistent-settings panel COMPOSES this coupling variant).
