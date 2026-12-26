# prim.hi.standard_modal_filter_behaviors — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.standard_modal_filter_behaviors`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Dialog Manager). No Apple code copied.
> ROLE: The Dialog Manager's built-in DEFAULT key filter — the behavior set a modal (or modeless) dialog gets "for free" before/under the application's own filterProc. Two behaviors: (1) Command-X / Command-C / Command-V (Apple-key modifier + case-folded x/c/v) are intercepted and turned into DlgCut / DlgCopy / DlgPaste on the dialog's active edit line, and the keystroke is silently CONSUMED (never reaches the app); (2) Return/Enter is treated as a mouse-click on the dialog's DEFAULT button — guarded by is-a-Button / visible / active checks, given a momentary press-hilite flash, and (if the button item is enabled) reported to the app as that button's item ID. `DefaultFilter` is the thin trampoline ModalDialog installs when the app passes NIL as its filterProc; a filterProc pointer with bit 31 set chains StdFilterProc AFTER the app filter instead of replacing it.

## ALGORITHM
`StdFilterProc(theDialog, theEvent, itemHit) -> result:WORD` (TRUE = ModalDialog must return `itemHit` to the app immediately). `result` is pre-zeroed ("assume we won't bypass ModalDialog").

1. GATE: read `theEvent.what`; only `inKey` ($03) and `inAutoKey` ($05) are filtered — every other event `brl exit` with `result = FALSE` (ModalDialog dispatches it normally).
2. COMMAND-XCV (`FilterIt`): read `theEvent.modif`, test the Apple-key bit ($0100). If clear, fall through to the Return test. If set, read `theEvent.message` low byte, `ora #$20` (fold to lowercase), and branch: `'x'` → push the dialog, `_DlgCut`; `'c'` → `_DlgCopy`; `'v'` → `_DlgPaste`. Each edit op then `brl exit` leaving `result = FALSE` (handled internally, no itemHit). A non-x/c/v Apple-key char falls through to the Return test.
3. RETURN → DEFAULT BUTTON (`TestReturn`): if `message` low byte ≠ 13, `brl exit`. Otherwise `_GetControlDItem(theDialog, defbutID)` fetches the default control handle (`Check_Error notFound` on failure). Then three guards, each of which branches to `exit` (result FALSE) on failure:
   - **is-a-button**: `iitemtype & $7FFF == ButtonItem` (10);
   - **visible**: `CtrlFlag & CTRL_INVIS` ($0080) must be clear;
   - **active**: high byte of `CtrlFlag & C_HILITE` ($FF00) must not be 255 (255 = inactive).
4. FLASH + REPORT: `_HiliteControl(2)` then `_HiliteControl(0)` on the default control give a momentary "pressed" feedback (no mouse involved). Re-deref the control; if `iitemtype & ItemDisable` ($8000) is set the Return is SWALLOWED (result stays FALSE). Else `moveword` the dialog's `defbutID` field into `*itemHit` and set `result = 1` (return directly to the application).
5. `notFound`: `plx / plx` pulls two words (4 bytes = the single long reserved output slot GetControlDItem's one control-handle return value would have filled), then joins `exit`.

`DefaultFilter(theDialog, theEvent, itemHit)` is a trampoline: it re-pushes the three args, `jsl StdFilterProc`, copies the returned word into its own `result`, and returns with A = 0. ModalDialog wiring (`UserFilter`/`StdFilter`): with no app filter it calls StdFilterProc directly; with an app filter it calls that first and returns on TRUE, and only if the filterProc pointer has bit 31 (`filterProc+2 & $8000`) set does it CHAIN StdFilterProc afterward.

## DATA MODEL
- Filter ABI: `(theDialog:LONG, theEvent:LONG, itemHit:LONG) -> result:WORD`. `result` TRUE means "stop, return this itemHit to the app"; FALSE means "handled / keep processing".
- Event record fields read: `what` (event class), `modif` (modifier word; Apple-key = bit $0100), `message` (char in low byte).
- Dialog (== window) record field: `defbutID` (default-button item ID, stored at offset `defbutID-wport`; initialized to 1 at dialog creation).
- Control record fields: `iitemtype` (item type; `& $7FFF` drops the ItemDisable bit; `& $8000` = ItemDisable), `CtrlFlag` (`& CTRL_INVIS $0080` = invisible; `& C_HILITE $FF00`, high byte 255 = inactive).
- Constants: `inKey` $03, `inAutoKey` $05, `ButtonItem` 10, `ItemDisable`/`C_HILITE` in the item/hilite words, `CTRL_INVIS` $0080, CR = 13, case-fold mask $20.

## INVARIANTS
- KEY-EVENTS-ONLY GATE: only `what == inKey` ($03) or `inAutoKey` ($05) are examined; any other event class falls straight through with `result = FALSE`, so ModalDialog dispatches it unchanged. [channel: input (event.what) -> control-flow]
- COMMAND-XCV → EDIT-LINE CUT/COPY/PASTE, CONSUMED SILENTLY: Apple-key ($0100) + case-folded x/c/v invoke `_DlgCut`/`_DlgCopy`/`_DlgPaste` on the dialog and return `result = FALSE` with no itemHit, so the keystroke never surfaces to the application. [channel: side-effect (scrap + dialog edit line)]
- RETURN = DEFAULT-BUTTON CLICK, TRIPLE-GUARDED: CR (13) maps to the dialog's `defbutID` item ONLY if that item is a Button (type & $7FFF == 10), visible (CTRL_INVIS clear), AND active (C_HILITE high byte ≠ 255); each failed guard exits with `result = FALSE`. [channel: input (event.message) -> output (itemHit)]
- MOMENTARY HILITE FLASH: before reporting the default button the filter issues `_HiliteControl(2)` then `_HiliteControl(0)`, drawing the "pressed" feedback even though no mouse event occurred. [channel: side-effect (screen)]
- DISABLED DEFAULT SWALLOWS THE RETURN: if the default button's item carries `ItemDisable` ($8000) the flash still fires but `result` stays FALSE and no itemHit is written — Return is eaten rather than dispatched. [channel: internal -> output-suppression]
- NIL-FILTER TRAMPOLINE + BIT-31 CHAINING: `DefaultFilter` is the proc ModalDialog installs when the app passes NIL; and a caller filterProc whose pointer has bit 31 set causes StdFilterProc to run AFTER the app filter returns FALSE (chain, not replace) — so these behaviors are always reachable. [channel: internal (dispatch policy)]
- FAILED LOOKUP LEAVES A CLEAN STACK: the `notFound` path pulls (`plx/plx`) two words — the 4-byte / single-long output slot reserved for GetControlDItem's one control-handle return value — before exiting, so an error can't unbalance the caller. [channel: internal (stack discipline)]

## IMPROVEMENT
none

## EVIDENCE
Dialog Manager `dialog.asm`, source-line-verified (CR-terminated source; labels authoritative). `StdFilterProc PROC` (entry `ENTRY StdFilterProc`): `stz <result` default ("won't bypass modaldialog"); `what` gate `cmp #inKey` / `cmp #inAutoKey` → `FilterIt`, else `brl exit`. `FilterIt`: `modif and #$0100` ("Test AppleKey modifier bit"); `message and #$FF`; `ora #'a'-'A'` case-fold; `cmp #'x'` → `_DlgCut`; `isCopy cmp #'c'` → `_DlgCopy`; `isPaste cmp #'v'` → `_DlgPaste`; each `pushlongdp <theDialog` then `brl exit`. `TestReturn`: `message and #$FF cmp #13`; `_GetControlDItem` with `ldy #defbutID-wport` and `Check_Error notFound`; button guard `iitemtype and #$7FFF cmp #ButtonItem`; visible guard `CtrlFlag ... and #CTRL_INVIS`; active guard `and #C_HILITE / xba / cmp #255`; flash `_HiliteControl(#2)` then `_HiliteControl(#0)`; enabled guard `iitemtype and #ItemDisable`; report `moveword [<theDialog],defbutID-wport,[<itemHit]` + `lda #1 / sta <result`. `notFound`: `plx / plx / bra exit`. `DefaultFilter PROC` (`ENTRY DefaultFilter`): pushes theDialog/theEvent/itemHit, `jsl StdFilterProc`, `pullword <result`, `lda #0 / tunlink / rtl` (NIL-filter trampoline). ModalDialog wiring (`UserFilter`/`StdFilter`): `beq StdFilter` when no filter; `UserFilter` `jsl long_call` app filter, `bne exit` on TRUE; `filterProc+2 and #$8000` → `StdFilter` chain else `DispEvent`; `StdFilter: jsl StdFilterProc`. Also consumed by `DialogSelect PROC` (modeless dialogs): `jsl StdFilterProc`. Equates: `inKey equ $03` / `inAutoKey equ $05`; `C_HILITE equ $FF00` ("Hilited part, 255 = inactive"); `CTRL_INVIS equ $0080`; `ButtonItem equ 10`; `ItemDisable equ $8000`; `defbutID` (default-button field of the dialog record); `Modal_Type equ 1` / `Modeless_Type equ 2`. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-verified.)

## PROVENANCE
GS/OS 6.0.1 Dialog Manager (GSToolbox/DialogMgr `dialog.asm`, `StdFilterProc` + `DefaultFilter`). Apple 1988-92 (in-source DAL/DAN-H edit stamps 24-Sep-90, 17-Feb-91). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `_DlgCut`/`_DlgCopy`/`_DlgPaste` (edit-line ops driven here), `_GetControlDItem` + `_HiliteControl` (default-button lookup + flash); consumed by `ModalDialog` (installs it as the standard/chained filter) and `DialogSelect` (modeless-dialog path).
