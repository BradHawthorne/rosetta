# prim.hi.menu_reserved_range_router — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.menu_reserved_range_router`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Window Manager / TaskMaster). No Apple code copied.
> ROLE: The TaskMaster menu-selection router. Once a pick arrives — from `_MenuSelect` on a menu-bar click, or from MenuKey via the `task_menu2` entry — it takes the returned {menuID, itemID} pair and routes the itemID through a FIXED partition of the item-ID number line into system-reserved bands, each owned by a built-in handler: **1–249** = desk-accessory items (`_OpenNDA`), **250–254** = the standard Edit commands (`_SystemEdit`: Undo/Cut/Copy/Paste/Clear), **255** = Close (`_CloseNDAbyWinPtr`), **≥256** = application-defined items (offered to the active control first, else returned to the app). A system-vs-application split (via `_GetSysWFlag` on the front window) decides whether the 250–255 "special" band is consumed by the Desk Manager (NDA front window) or offered to the app's controls. Every band is independently gated by a TaskMask feature bit, and any pick consumed inside the manager is finished by un-inverting the pulled-down title (`_HiliteMenu`).

## ALGORITHM
The bar-click entry `task_menu` first gates on `TheTaskMask & TM_MENUSLT`: if the MenuSelect feature is masked off it returns immediately (the app will call `_MenuSelect` itself). Otherwise it pushes the event record + a `0` "system bar" flag, calls `_MenuSelect`, and defaults the return code to `Null`. The keyboard path (MenuKey) enters directly at the `task_menu2` ENTRY with the result already in the record.

`task_menu2` reads `itemID = [TaskRec].TaskData`. If it is zero (no active pick): consult `TM_INACTIVE` — if inactive picks are wanted AND the menuID word (`TaskData+2`) is non-zero, return `wInactMenu`; otherwise `rts` with the default code.

For a real pick (`selection`, default `x = wInMenuBar`) two magnitude compares split the number line, tested high-first:
- `itemID >= 256` → `doCtrlMenu` (application band).
- `itemID < 250` → `desk_item` (desk-accessory band).
- else 250..255 → the special / Edit band (fall through).

**Special band (250–255):** gate on `TM_SPECIAL` — if off, return `wInSpecial` and let the app handle it. Else probe the front window with `_GetSysWFlag`:
- application front window (flag 0) → `doCtrlSpecial`: reuse the control-offer path but tagged with the `wInSpecial` event.
- system (NDA) front window (flag ≠ 0) → handle in-manager: if `itemID == 255` (Close) call `_CloseNDAbyWinPtr`, action `wClosedNDA`; otherwise map the item to a SystemEdit command via `itemID − 249` (250→1 Undo … 254→5 Clear) and call `_SystemEdit`, action `wCalledSysEdit`; if SystemEdit does not consume it, fall through to `wInSpecial`.

**Application band (`doCtrlMenu`, ≥256):** gate on the extended `tmControlMenu` bit (in the second word of the task mask, `TaskMask+2`). If off, return the pending `wInMenuBar` for the app. Else temporarily overwrite `event.what` with the menu hit code and `_SendEventToCtl` to the active control; if the control claims it (result ≠ 0), restore `event.what`, action `wInControlMenu`; else restore `event.what` and the pending hit code and return to the app. `doCtrlSpecial` funnels here after setting `x = wInSpecial`.

**Desk-accessory band (`desk_item`, 1–249):** default `wInDeskItem`; gate on `TM_OPENNDA`. If off, return `wInDeskItem` for the app. Else call `_OpenNDA` with the itemID (opens the accessory), action `wInDeskItem`.

**`unliteMenu`** (any internally-consumed pick): stash the action code in `ThisAction`, then `_HiliteMenu(menuID, 0)` to un-invert the pulled-down title, and return `x = Null` (handled). A pick reported back to the app never runs this — the app owns its own HiliteMenu.

## DATA MODEL
- The returned pick lives in the task record at `TaskData` (a long): low word = menu item ID, high word = menu ID (`TaskData equ modif+2`). `_MenuSelect` / MenuKey write it; the router only reads it (plus the transient `event.what` swap during the control offer).
- Reserved item-ID ranges — a system-wide CONVENTION, not a runtime structure: `[1..249]` desk accessory, `[250..255]` special Edit band (250 Undo, 251 Cut, 252 Copy, 253 Paste, 254 Clear, 255 Close), `[256..]` application. The router carries exactly two boundary literals: `250` and `256`.
- Return / action code vocabulary (WindMgrEquates): `Null $0000`, `wInMenuBar $0011`, `wInSpecial $0019`, `wInDeskItem $001A`, `wInactMenu $001C`, `wClosedNDA $001D`, `wCalledSysEdit $001E`, `wInControlMenu $0022`.
- Feature gates: low-word `TheTaskMask` bits `TM_MENUSLT $08`, `TM_OPENNDA $10`, `TM_SPECIAL $1000`, `TM_INACTIVE $4000`; extended (second-word) bit `tmControlMenu $0004`.
- `ThisAction`: WMgr global holding the action code when a pick was consumed in-manager — distinct from the x-reg hit code returned to the caller.

## INVARIANTS
- FIXED RESERVED-RANGE PARTITION: the itemID number line is split at exactly two boundaries (250 and 256) into three system-reserved bands — desk-accessory (1–249), special/Edit (250–255), application (≥256) — by magnitude compare in high-first order (`>=256`, then `<250`, else the middle). The equate comments self-document it (`wInSpecial` = "Item ID selected was 250-255", `wInDeskItem` = "Item ID selected was 1-249"). [channel: input (itemID) -> output (dispatch target)]
- EACH BAND IS INDEPENDENTLY FEATURE-GATED: a masked band is NOT handled in-manager but reported as its passive hit code for the app to handle — MenuSelect itself via `TM_MENUSLT`, the special band via `TM_SPECIAL`, NDA-open via `TM_OPENNDA`, the control-offer via `tmControlMenu`, inactive picks via `TM_INACTIVE`. [channel: internal (mask) -> control flow]
- SPECIAL BAND IS SYSTEM-VS-APPLICATION POLYMORPHIC: for 250–255, `_GetSysWFlag` on the front window selects the consumer — a system (NDA) front window routes to `_SystemEdit` / `_CloseNDAbyWinPtr` in-manager, while an application front window offers the item to the active control (as a `wInSpecial` event) instead. [channel: side-effect (front-window class) -> dispatch]
- EDIT ITEMS MAP BY SUBTRACTION, CLOSE IS SPECIAL-CASED: within the NDA path 255 short-circuits to `_CloseNDAbyWinPtr`; 250–254 become SystemEdit commands 1–5 by `itemID − 249` (Undo/Cut/Copy/Paste/Clear). [channel: input -> _SystemEdit command]
- INTERNALLY-CONSUMED PICKS ALWAYS UN-HIGHLIGHT: any band handled inside the router funnels through `unliteMenu`, which calls `_HiliteMenu(menuID, 0)` to un-invert the pulled-down title and returns the `Null` hit code (the action is recorded separately in `ThisAction`). A pick handed back to the app does NOT un-highlight — the app owns that HiliteMenu. [channel: side-effect (menu-title hilite)]
- CONTROL-OFFER IS NON-DESTRUCTIVE ON DECLINE: the application / special-band control offer transiently swaps `event.what` to the menu hit code for `_SendEventToCtl`, and if the control declines (result 0) it RESTORES `event.what` and the pending hit code before returning — so a declining control leaves the task record exactly as MenuSelect left it. [channel: side-effect (event.what) -> restored on decline]

## IMPROVEMENT
none

## EVIDENCE
`task.asm` `task_menu` PROC (system-bar entry) + `task_menu2` ENTRY point:
- `lda <TheTaskMask; and #TM_MENUSLT; bne ok1` gate; `ok1` pushes the record + `lda #0` bar flag + `_MenuSelect`; `ldx #Null` default.
- `task_menu2`: `ldy #TaskData; lda [<InputTaskRecPtr],y; bne selection`; the `and #TM_INACTIVE` + `iny iny` (TaskData+2) path → `ldx #wInactMenu`.
- `selection`: `ldx #wInMenuBar`; `cmp #256; bcs doCtrlMenu`; `cmp #250; bccl desk_item`; the 250–255 fall-through gated `and #TM_SPECIAL` (else `skip4 ldx #wInSpecial`); `_GetSysWFlag; beqL doCtrlSpecial`.
- NDA special path: `cmp #255; bne edit_item` → Close via `_CloseNDAbyWinPtr` + `lda #wClosedNDA`; `edit_item`: `sec; sbc #249; _SystemEdit; lda #wCalledSysEdit`.
- `doCtrlMenu`: `ldy #NewTaskRecord.TaskMask+2; and #tmControlMenu`; save/replace `event.what`, `_SendEventToCtl`, `lda #wInControlMenu`; declines restore `event.what` + `plx`. `doCtrlSpecial ldx #wInSpecial; bra doCtrlMenu`.
- `desk_item`: `ldx #wInDeskItem`; `and #TM_OPENNDA`; `_OpenNDA` with the itemID.
- `unliteMenu`: `sta <ThisAction`; `pea 0` + `ldy #TaskData+2` menuID + `_HiliteMenu`; `ldx #Null`.
Equates (`WindMgrEquates.asm`): `wInSpecial $0019` "Item ID selected was 250-255", `wInDeskItem $001A` "Item ID selected was 1-249", `wInMenuBar $0011`, `wInactMenu $001C`, `wClosedNDA $001D`, `wCalledSysEdit $001E`, `wInControlMenu $0022`; `TM_MENUSLT $08`, `TM_OPENNDA $10`, `TM_SPECIAL $1000`, `TM_INACTIVE $4000`; `tmControlMenu $0004`; `TaskData equ modif+2`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; label-and-source-verified against task.asm + WindMgrEquates.asm.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (TaskMaster / WindMgr, `task.asm` `task_menu` / `task_menu2`; codes + masks in `WindMgrEquates.asm`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured the pull-down tracker and the MenuKey accelerator scan but not the post-selection range router). Cross-refs: `prim.hi.menukey_accelerator_scan` (MenuKey feeds `task_menu2`), `prim.hi.menu_pulldown_tracker` (MenuSelect feeds `task_menu`), `prim.hi.command_enable_reflect` (Edit-menu enable state on the same 250–255 band), `prim.hi.control_event_route` (the `_SendEventToCtl` consumer the app band offers to).
