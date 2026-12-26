# prim.hi.popup_embedded_menu_edit — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.popup_embedded_menu_edit`
**TAGS:** `{level: hi-behavior, form: asm}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.hi.popup_embedded_menu_edit — CANONICAL SPEC (mutate an item inside a pop-up control's menu via a SetMenuBar retarget bracket)

**CANONICAL PRIMITIVE:** prim.hi.popup_embedded_menu_edit
**TAGS:** {level: hi-behavior, form: asm}  DOMAIN: hi/

> MODE-S source-input distillation of the GS/OS 6.0.1 Monitor control panel's SetMenuToPopUp bracket (Monitor.aii, DAL 1992). Owned-redrawn. The MenuMgr's DisableMItem/EnableMItem/CheckMItem operate on the CURRENT menu bar; a pop-up control owns its OWN menu (reachable as a menu-bar handle). So to edit one of its items you temporarily make the pop-up's menu the current bar, perform the edit, then restore the real bar.

## ALGORITHM (language-neutral, owned-redrawn)

1. SAVE the current menu bar handle (GetMenuBar).
2. For the target pop-up control (by ID), get its control handle (GetCtlHandleFromID(window, ctlID)); a pop-up control's handle IS usable as a MenuBarHandle (the pop-up record embeds its menu as a one-menu bar). SetMenuBar(that handle) — the pop-up's menu is now 'current'.
3. Perform the per-ITEM MenuMgr edit (DisableMItem / EnableMItem / CheckMItem / SetMItem...) by item number.
4. RESTORE the saved real menu bar (SetMenuBar(saved)).

The save/edit/restore is a strict bracket: the real menu bar must be current again before any further toolbox call that reads the menu bar.

## DATA MODEL
- a pop-up control whose handle doubles as a single-menu MenuBarHandle (the control<->menu duality of the pop-up CDEF — see prim.hi.popup_cdef_bridge).
- the saved real menu-bar handle (a stack/local).
- the item number (1-based) to edit.

## INVARIANTS
1. STRICT SAVE/RESTORE BRACKET: GetMenuBar BEFORE, SetMenuBar(saved) AFTER, with NO menu-bar-reading toolbox call in between except the intended item edit — a missed restore leaves a pop-up's tiny menu as the system menu bar (a visible corruption).
2. CONTROL-HANDLE-AS-MENUBAR: the pop-up control handle from GetCtlHandleFromID is passed directly to SetMenuBar (the pop-up record's menu IS a bar) — this is the load-bearing duality.
3. ITEM NUMBERS ARE 1-BASED MENU ITEMS: the edit addresses the menu's item number, which (for these settings pop-ups) equals stored-value+1 (the +1/-1 convention — see prim.io.indexed_popup_setting_bind).
4. RE-ENTRANT-CLEAN: nesting (edit two pop-ups in one bracket) requires restoring to the REAL bar once at the end, not the previous pop-up — Monitor restores once after each Disable/Enable pair.

## EVIDENCE
- Monitor.aii SetMenuToPopUp: `pha/pha; pushlong wind; pea 0; phx(ctlID); _GetCtlHandleFromID; _SetMenuBar; rts` — the control handle flows straight into SetMenuBar.
- DisableItemA: `pha(item); _DisableMItem; rts`. EnableSomeColors/DisableSomeColors wrap GetMenuBar...SetMenuBar(saved) (restoreMenuBar) around the SetMenuToPopUp+Disable/Enable calls.
- Monitor.pii twin: Enable/DisablePopupItem = GetMenuBar; SetMenuBar(MenuBarHandle(GetCtlHandleFromID(wind,ctlID))); Enable/DisableMItem(item); SetMenuBar(saved).

## PROVENANCE
GS/OS 6.0.1 Monitor control panel — David A. Lyons, 1992; Michael V. Stein (the 6.0 Pascal twin). (c) Apple 1990-1992. occ. 1. CROSS-REF prim.hi.popup_cdef_bridge. MODE-S; no Apple code copied.

## IMPL (LAYER 2)
asm house bracket `_WithPopUpMenu &wind,&ctlID { ... item edits ... }` expanding to GetMenuBar/save, GetCtlHandleFromID+SetMenuBar, body, SetMenuBar(saved). INPUT: window ptr, ctlID, item ops. CLOBBERS: A + the menu-bar current state (restored).
