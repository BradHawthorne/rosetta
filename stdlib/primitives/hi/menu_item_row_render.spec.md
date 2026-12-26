# prim.hi.menu_item_row_render — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.menu_item_row_render`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Menu Manager). No Apple code copied.
> ROLE: The Menu Manager's canonical menu-item ROW renderer — the single routine that lays out and paints one pull-down / pop-up item into its row rectangle. It is a fixed-column layout keyed on ONE metric W = width of the glyph 'W': a left check-mark gutter (label indent = 1.5·W), a check-mark glyph pinned near the left wall, an optional item icon (vertically centered, width-doubled in 640 mode), the item's text label on a descent-derived baseline (shifted right to clear an icon), a right-justified command-key equivalent at x2 − 2·W, per-item text-face styling, a divider special-case (item text "-" ⇒ a horizontal rule), a disable-by-stipple pass, and an optional underline. The measure pass and this draw pass share the same column budget so the row is never clipped nor over-wide.

## ALGORITHM
One item state word (0 = normal, 1 = selected) drives the paint of one row into `rect`:
1. **Color** — pick `norcolor` (normal) or, if the item is selected, `hiliteclr`; mask to a 4-bit color index and `_SetForeColor`.
2. **Text face** — `FixTextFace` merges the item flag's low-3 style bits (bold / italic / underline) plus its shadow/outline bits into the port `txFace` via `_SetTextFace`.
3. **Divider special-case** — `getistrg` fetches the item's Pascal-string pointer; read its first word. If it is `$2D01` (length-1 string containing '-'), draw a wall-to-wall horizontal rule (`hline`) centered vertically in the row (y = y1 + (y2−y1)/2, x from x1 to x2−1) and branch (`brl ck_dim`) straight to the shared post-passes, skipping label / icon / mark / cmd-key — but the disable AND underline post-passes still run (the branch lands on `ck_disable` and falls through to `ck_underl`).
4. **Label** — baseline y = `rect.y2 − descent`. x = `rect.x1 + (W>>1) + W` = x1 + 1.5·W. If `GetIconInfo` reports a nonzero icon width, add iconWidth + 2 to that x (push the label right to clear the icon). `printstrg` (`_DrawString`) the label at (x, baseline).
5. **Icon** — `DrawItemIcon`: only if the item's `I_NEWSTRUCTURE` flag is set and its extended record's `itemflag2` sign bit marks an icon present; `_DrawIcon` at x = x1 + 1.5·W, vertically centered (y = y1 + (rowHeight − iconHeight)/2). `GetIconInfo` doubles the icon width in 640 mode so aspect stays correct.
6. **Check mark** — `ClearTextFace` (marks always render in plain face). If the `ItemCheck` byte is nonzero, stash it into the manager's length-1 DP string `mark` (at `mark+1`) and `printstrg` it at x = x1 + 2 (just inside the left wall, inside the gutter), same baseline.
7. **Command-key equivalent** — if the `ItemChar` byte is nonzero, stash it into the length-2 DP string `com_key` (at `com_key+2`, after the modifier/apple glyph) and `printstrg` it right-justified at x = `rect.x2 − 2·W`, same baseline.
8. **Disable / dim** — `ck_disable`: the item is disabled if its own `I_ENABLED` bit is SET OR its owning menu's `M_ENABLED` bit is SET (both are inverted-polarity flags whose names lie — a SET bit means DISABLED, `equ $0080`, "0 = enabled, 1 = disabled"); if disabled, `_SetPenMask(dimmed)` (a 50% checkerboard) and `_FillRect` the whole row with the solid background color (dim-by-stipple over the already-drawn item), then restore the solid `nor_mask`.
9. **Underline** — if the item's `I_NOUNDER` flag is set, `hline` just above the row bottom (y = y2−1, x from x1 to x2−1).

## DATA MODEL
- **rect** (x1/y1/x2/y2): the item's row rectangle in menu-local coords (produced upstream by `calcitem` from accumulated per-item heights).
- **W = text_width**: `_CharWidth('W')` ($57) of the system font, captured ONCE at menu-init (`ok200` / MenuNewRes). The single metric the entire column model is keyed on.
- **descent**: system-font descent (`_GetFontInfo`); baseline = y2 − descent.
- **item record fields**: item-ID word; `ItemFlag` (`I_ENABLED`, `I_NOUNDER`, `I_NEWSTRUCTURE`, low-3 style bits, no-outline/no-shadow); `ItemCheck` (mark char byte); `ItemChar` (command-key char byte); optional extended structure (`I_NEWSTRUCTURE`) carrying `itemflag2` + an icon ref.
- **manager DP strings**: `mark` (length-1 Pascal string for the check glyph), `com_key` (length-2: modifier/apple glyph + the command char).
- **color slots**: `norcolor` (normal fg / background fill), `hiliteclr` (selected fg), `outLineClr` (rule color).
- **pen masks**: `dimmed` (50% checkerboard), `nor_mask` (solid).
- **column landmarks** (all multiples of W):
  - `x1 + 2`          check-mark glyph anchor (inside the gutter)
  - `x1 + 1.5·W`      label / icon left edge (label += iconWidth+2 when an icon is present)
  - `x2 − 2·W`        right-justified command-key equivalent

## INVARIANTS
- SINGLE-METRIC COLUMN MODEL: every horizontal landmark is a multiple of W = `_CharWidth('W')`, captured once at menu-init; the check-mark gutter / label indent is exactly 1.5·W and the command column starts at x2 − 2·W. [channel: internal]
- MEASURE == DRAW: the menu-sizing pass reserves a column budget that always covers what this routine draws — 3·W for a no-command item, or 5.5·W (a 1.5·W check-mark gutter + 2·W command + 2·W spacing, source comment "1 1/2 for check mark, 2 for cmd-key-equiv, 2 for space") for a command item — so the row is neither clipped nor over-wide. [channel: side-effect (menu geometry)]
- DIVIDER IS A SENTINEL STRING: an item whose text is the single char '-' (first word $2D01) is not rendered as text but as a centered wall-to-wall rule, and it short-circuits label/icon/mark/cmd-key (branching to the shared disable + underline post-passes, both of which still run). [channel: input -> output]
- ONE BASELINE FROM DESCENT: label, check mark, and command-key equivalent all share one baseline y = row.y2 − font descent, so the three columns align on the same text baseline. [channel: internal]
- MARKS DRAW IN PLAIN FACE: `ClearTextFace` forces txFace = 0 before the check mark and command key, so per-item bold/italic/outline styling colors only the label and never distorts the check/cmd glyphs. [channel: side-effect (port txFace)]
- ICON CENTERED AND 640-DOUBLED: the icon is centered vertically in the row (y1 + (rowHeight − iconHeight)/2) and its width is doubled in 640 mode; a present icon pushes the label right by iconWidth + 2. [channel: output (glyph placement)]
- DISABLE IS A POST-PASS STIPPLE: enabled ⇔ itemEnabled AND menuEnabled — but the `I_ENABLED` / `M_ENABLED` flags are inverted-polarity (both `$0080`; a SET bit means DISABLED), so in raw-flag terms the test is `disabled ⇔ I_ENABLED-set OR M_ENABLED-set`; a disabled item is drawn normally, THEN over-filled through the 50% checkerboard pen mask with the background color, and the solid pen mask is restored on exit (no persistent state leak). [channel: side-effect (port penMask)]

## IMPROVEMENT
none

## EVIDENCE
menumgr.asm `text_guts` PROC (~L7345): color pick `norcolor`/`hiliteclr` + `_SetForeColor` (L7347-7354); `FixTextFace` (L7356); divider `getistrg` + `cmp #$2D01` -> centered `hline` (L7361-7379); label baseline `rect+y2 − descent`, indent `ror a` (W/2) + `adc rect+x1` + `adc text_width` = x1 + 1.5·W (L7385-7397); `GetIconInfo` adds iconWidth+2 to the label x (L7398-7405); `printstrg` (L7407); `DrawItemIcon` (L7409). Mark: `ClearTextFace` + `ItemCheck` byte -> DP string `mark` (mark+1) -> `printstrg` at x1+2 (L7414-7439). Command key: `ItemChar` byte -> DP string `com_key` (com_key+2) -> `printstrg` at `rect+x2 − 2·text_width` (L7444-7469). Disable: `ck_disable` (L7474) -> `ck_disable` PROC (L7303): `I_ENABLED`/`M_ENABLED` gate, `_SetPenMask dimmed` + `_FillRect` + restore `nor_mask`. Underline: `I_NOUNDER` -> `hline` at y2−1 (L7479-7489). Supporting: `text_width` = `_CharWidth` of 'W' ($57) captured at menu-init (L1520-1524); `GetIconInfo` PROC returns width(A)/height(X), 640-doubles width (L7739-7785); `printstrg` = `_MoveTo` + `_DrawString` (L10903-10913); `hline` = `_MoveTo` + `setoutline` + `_LineTo` (L7887-7914). The MIRROR measure pass reserves a 3·W (no cmd) / 5.5·W (cmd) column budget (L6951-6969; the no-command case adds `text_width` three times at L6951-6954). Source is CR-terminated — labels verified against the routine bodies; line numbers are approximate and may drift.

## PROVENANCE
GS/OS 6.0.1 Menu Manager (menumgr.asm — `text_guts` / `DrawItemIcon` / `GetIconInfo` / `ck_disable` / `printstrg` / `hline`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the canonical menu-item ROW layout+renderer, recovered where the sparse first pass captured only the higher-level tracking loops around it). Cross-refs: `prim.hi.flow_layout_locate` (`calcitem` — supplies the per-item row rect this routine fills), `prim.graphics.dim_via_penmask` (the same 50% pen-mask dim idiom, folded across the Menu + Control Managers), `prim.hi.menu_pulldown_tracker` / `prim.hi.menukey_accelerator_scan` (consumers that hit-test and highlight the rows this renders).
