# prim.hi.menu_command_router — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.menu_command_router`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Two cooperating pieces. (A) COMMAND DISPATCH: on a wInMenuBar/wInSpecial return, the menu hit is encoded in WmTaskRec.taskData as (menuID:hiword, itemID:loword). The router splits it, switches on the ITEM ID (a flat namespace of small ints — the app's command vocabulary), and calls the matching action. A range FALLBACK handles the open-ended part (font names are item IDs >= FirstFontItem -> map item->family). DA-standard items (Undo/Cut/Copy/Paste/Clear) appear in the case as EMPTY arms — TaskMaster already routed them to the active DA/TE; the app lists them only to claim the IDs. After the action returns, HiliteMenu(false,menuID) un-highlights the still-lit menu title. (B) STATE POLICY: a per-front-window pass (run on window change) sets which items are enabled/checked by the front window's CLASS — nil (no window: disable nearly all), a DA window (GetSysWFlag true: enable the DA edit items, disable the app's doc items), or an app doc window (enable doc + style/size/font menus, sync the style checkmarks to the selection's TEStyle). The style/size/font CHECK state mirrors the current selection (FixStyleMenus diffs the selection's FontID against a cached LastID and toggles only the changed CheckMItem — minimal redraw).

## DATA MODEL
WmTaskData: long, (menuID<<16)|itemID. The item-ID equate block (uGlobals.p: AboutItem=301, NewItem=303, ... Size24Item=321, FirstFontItem=400) is the command vocabulary. LastID: FontID + LastCommon: the cached selection-style used to diff for minimal menu-check updates. Menu state ops: Enable/DisableMItem(itemID), CheckMItem(bool,itemID), SetMenuFlag(mask,menuID), HiliteMenu(bool,menuID).

## INVARIANTS
- taskData is split HiWord=menuID / LoWord=itemID — switching on the wrong half routes to the wrong command.
- HiliteMenu(false,menuID) MUST run AFTER the action returns (the title stays lit during the action as user feedback) — un-hiliting before leaves no feedback; never un-hiliting leaves a stuck-lit title.
- DA-standard items are EMPTY arms, not omitted — omitting them lets the otherwise/range fallback mis-handle a Cut as a font; the empty arm claims the ID so TaskMaster's prior routing stands.
- The range fallback (itemNum>=FirstFontItem) MUST be the otherwise branch, after all fixed IDs — a font item ID that collides with a fixed command would be shadowed.
- Menu enable/check state is keyed on the front-window CLASS (nil/DA/app) via GetSysWFlag, and is re-synced only on window CHANGE (LastWindow guard) — re-syncing every event flickers; not re-syncing leaves stale enable state when focus moves to a DA.
- Style-check sync diffs against a cached LastID and toggles ONLY changed checks — a full re-check every pass flickers the menu (the 8-Dec-91 HiliteDynamicMenus fix is the flicker-avoidance evidence).

## EVIDENCE
uMenu.inc.p DoMenu: menuNum := HiWord(Event.wmTaskData); itemNum := LoWord(Event.wmTaskData); case itemNum of AboutItem:DoAboutItem; ... UndoItem:{handled by taskmaster}; ... otherwise if ItemNum>=FirstFontItem then DoSetFont(ItemID2FamNum(ItemNum)) end; HiliteMenu(false,menuNum). uEvent.inc.p CheckFrontW: keyed on (theWindow=nil)/(GetSysWFlag)/app-doc -> Enable/Disable item sets + FixStyleMenus minimal-check diff vs LastID + HiliteDynamicMenus flicker fix. Recognized as APP-level routing distinct from the Menu Mgr's own mdef_dispatch (which DRAWS/tracks the menu); this is the consumer that turns a tracked hit into an action and owns the enable policy.

## PROVENANCE
GS/OS 6.0.1 Teach uMenu.inc.p (DoMenu) + uEvent.inc.p (CheckFrontW/FixStyleMenus) — Apple, DAL (HiliteDynamicMenus flicker 8-Dec-91). occ. 1.

## SIGNATURE
DoMenu: menuNum:=HiWord(taskData); itemNum:=LoWord(taskData); case itemNum of <app item IDs> -> action procs; otherwise font-range fallback (itemNum>=FirstFontItem -> DoSetFont); HiliteMenu(false,menuNum) to un-hilite the title after the action returns. Separately CheckFrontW: enable/disable item sets by front-window class (nil / DA-via-GetSysWFlag / app-doc).
