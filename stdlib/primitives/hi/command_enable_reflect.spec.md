# prim.hi.command_enable_reflect — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.command_enable_reflect`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> PASS-2 Toolbox DEPTH owned-redrawn distillation (GS/OS 6.0.1 Window Manager). No Apple code copied.
> ROLE: The Window Manager's `MWSetUpEditMenu` ($680E, the fakeModalDialog "fmdEditMenu" service) command-state reflector — it derives the Cut/Copy/Paste/Clear enable state of the standard Edit menu from the LIVE state of the front window's keyboard-target control (a LineEdit or TextEdit), packs those four decisions into a 4-bit availability mask, and applies that mask to four consecutive menu items in ONE shift-and-toggle sweep. It lets a modal dialog keep the Edit menu honest with no app wiring: enablement follows the focused editor's selection, its read-only flag, and the live scrap size.

## ALGORITHM
A fixed command set (Cut/Copy/Paste/Clear) is reduced to a 4-bit mask `X`, then swept onto four menu items.

1. **DA/system-window gate.** `_FrontWindow` → `_GetWKind`; if the front window is a system/DA window (wKind bit 15 set), the routine does NOT probe any control — it `_EnableMItem`s Undo (250) and Close (255) and forces the mask `X = %1111` (all four edit commands enabled), then branches straight to the apply sweep. The DA owns its own editing.
2. **Target lookup.** Otherwise `_FindTargetCtl` returns the window's current keyboard-target control handle; carry-set (no target) routes to the no-recognized-target path (mask 0).
3. **Class probe (read-only).** Dereference the target handle to `ctlPtr`; read the hi word of `octlProc` (the CDEF address) and compare it to `editTextControl>>16` (TextEdit) and `editLineControl>>16` (LineEdit). Any other class → mask 0. The CDEF is never invoked — the class is inferred from the stored defproc address alone.
4. **LineEdit branch.** Start mask `X=0`; `canWePaste` OR-s in bit 2 (Paste) from the scrap; then read `oleSelStart` and compare it to `oleSelEnd` — if they differ (a selection exists), OR in `%1011` (Cut+Copy+Clear). Net: cut/copy/clear iff there is a selection, paste iff the scrap is non-empty.
5. **TextEdit branch.** `_TEGetSelection`; assume mask `%1011` (Cut+Copy+Clear) if `selStart != selEnd` (32-bit compare), else 0; `canWePaste` OR-s in bit 2. Then the read-only test: read the control flags long at `ctlPtr+$28` and mask bit 26 (`$0400` of the hi word) — if the TE is read-only, AND the mask with `%0010` to keep ONLY Copy (cut/paste/clear are force-suppressed).
6. **Apply sweep.** `@setMenus` loads A = mask and calls `setOneMenu` four times over item IDs 251,252,253,254 (Cut,Copy,Paste,Clear). Each call `lsr a` shifts the mask's LSB into carry, `_EnableMItem`/`_DisableMItem`s the current item on that carry, then advances the item ID — so bit 0→Cut, bit 1→Copy, bit 2→Paste, bit 3→Clear, all in one pass. Returns A=0, carry clear (no error).

`canWePaste` is a recompute-only-the-paste-bit merge: it clears bit 2 of the running mask, calls `_GetScrapSize`, and (on no error and size ≠ 0) re-sets bit 2, preserving every other bit — so scrap liveness is orthogonal to the selection bits.

## DATA MODEL
- **Availability mask `X` (4 bits):** bit 0 = Cut, bit 1 = Copy, bit 2 = Paste, bit 3 = Clear. Bit positions correspond 1:1 to the consecutive menu item IDs 251..254.
- **Fixed Edit-menu item IDs:** 250 Undo, 251 Cut, 252 Copy, 253 Paste, 254 Clear, 255 Close (the fakeModalDialog reserved range).
- **Target control:** handle from `_FindTargetCtl` → `ctlPtr`; class discriminated by the hi word of `octlProc` (`editTextControl` vs `editLineControl`).
- **LineEdit selection:** `oleSelStart` vs `oleSelEnd` equal ⇒ no selection (LineEdit handle taken from `octlData`, dereferenced to `lePtr`).
- **TextEdit state:** `_TEGetSelection` (selStart/selEnd, 32-bit); read-only flag = bit 26 of the flags long at `ctlPtr+$28` (`$0400` in the hi word).
- **Scrap:** `_GetScrapSize(type 0)` > 0 ⇒ Paste available.

## INVARIANTS
- **MASK-FROM-LIVE-STATE, NEVER CACHED:** the enable state of the four commands is derived fresh each call from the target control's current selection, its read-only flag, and the live scrap size — nothing is stored between calls. [channel: input (control/scrap state) -> output (mask)]
- **BIT-POSITION ≡ MENU-ITEM ORDER:** mask bit *i* drives menu item 251+*i*; the sweep `lsr`-shifts exactly one bit per consecutive item, locking the 4-bit mask to the four sequential Edit items (Cut/Copy/Paste/Clear). [channel: internal]
- **SHIFT-AND-TOGGLE APPLY IS IDEMPOTENT + BOUNDED:** `setOneMenu` enables or disables exactly one item per mask bit and touches only items 251..254 — re-running with the same mask is a no-op, and no menu item outside the fixed set is affected. [channel: side-effect (menu enable state)]
- **PASTE IS AN OR-MERGE OF SCRAP LIVENESS:** `canWePaste` always clears bit 2, then re-sets it iff `_GetScrapSize>0` with no error, preserving the cut/copy/clear bits — scrap availability is computed orthogonally to selection state, and a scrap error yields no-paste. [channel: input (scrap) -> output]
- **READ-ONLY TEXTEDIT COLLAPSES TO COPY-ONLY:** when the TE control's flag bit 26 is set, the mask is AND-ed with `%0010`, leaving only Copy enabled — cut/paste/clear are force-disabled regardless of selection or scrap. [channel: input (control flag) -> output]
- **DA/SYSTEM WINDOW = ALL-ENABLED, NO PROBE:** if the front window is a DA/system window (wKind bit 15), Undo+Close are enabled and the mask is forced `%1111` with no target-control lookup — the DA owns its edit semantics. [channel: input (window kind) -> side-effect]
- **UNRECOGNIZED TARGET ⇒ MASK 0:** no target control, or a target whose CDEF is neither editText nor editLine, yields mask 0 so the sweep disables all four. (The header comment states the design intent is to "leave them alone," but the shipped $680E code path loads `X=0` and the sweep disables all four.) [channel: input -> output]

## IMPROVEMENT
none

## EVIDENCE
`MWSetUpEditMenu` proc ($680E, `NewCalls.asm`, LABEL at the `$680E MWSetUpEditMenu -- new call 19-Jan-91 DAL` header): DA-window gate `_FrontWindow` / `_GetWKind` / `pla` / `bpl @a`; `pea 250` + `pea 255` with `_EnableMItem`; `ldx #%1111` / `brl @setMenus`. Target lookup `_FindTargetCtl` with `bcc @aa` / `brl @noTool`. Class probe `ldy #octlProc+2` / `cmp #editTextControl>>16` / `cmp #editLineControl>>16` / `bne @noTool`. `@lineEdit`: `ldy #octlData` → `leHndl` → deref `lePtr`; `ldx #0` / `jsr canWePaste`; `ldy #oleSelStart` / `iny iny` / `cmp [lePtr],y` / `beq @setMenus`; `ora #%1011` / `tax`. `@textEdit`: `_TEGetSelection`; `ldx #%1011` vs `ldx #0` on the selStart/selEnd 32-bit compare; `@hasSelect jsr canWePaste`; read-only `ldy #$28+2` / `and #$0400` ("Bit 26") / `and #2` (copy-only) `tax`. `@setMenus`: `ldy #251` + four `jsr setOneMenu`. `setOneMenu` (LABEL): `lsr a` / `bcs @enable` / `_EnableMItem` vs `_DisableMItem` / `iny`. `canWePaste` (LABEL): `and #$FFFF-4` (clear paste bit) / `_GetScrapSize` / `bcs @exit` (error → no paste) / `bne @yes` (hi word) / `txy` / `beq @exit` (both words zero → no paste) / `ora #4`. All in `GSToolbox/WindMgr/NewCalls.asm`; the call is imported and table-dispatched at $680E in `windmgr.asm` (`import MWSetUpEditMenu` / `dc.l MWSetUpEditMenu-1`). Source-line-verified against a CR-normalized copy (labels trusted, not line numbers).

## PROVENANCE
GS/OS 6.0.1 Window Manager (`GSToolbox/WindMgr`, `NewCalls.asm`: `MWSetUpEditMenu` / `canWePaste` / `setOneMenu`; dispatched at tool call $680E via `windmgr.asm`). Apple 1988-92 (this call added 19-Jan-91, DAL). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the fakeModalDialog Edit-menu state reflector, recovered by re-walking the WindMgr new-calls family the sparse first pass skipped). Cross-refs: `control_class_probe` / `polymorphic_defproc_ref_resolve` (the `octlProc` hi-word classify reused here), `point_hit_test_walk` (sibling $690E `FindCursorCtl` in the same fakeModalDialog family).
