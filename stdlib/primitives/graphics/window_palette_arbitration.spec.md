# prim.graphics.window_palette_arbitration — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.window_palette_arbitration`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Install a fixed STANDARD color table while a window-GROUP is frontmost and restore the host application's palette only when focus truly LEAVES the group -- group-aware palette arbitration with a one-shot ignore for self-opened sub-windows.

## ALGORITHM
HandleActivate(modifiers): bit0=active -> UseStandardPalette, else RestorePalette. UseStandardPalette: if not already active, set MyPaletteActive and UseColorTable(tableNum $0F, ptr NIL, mode $8000 = force-640-colors-EVEN-in-320-mode) (raw tool $1612), saving the returned prior-table info handle (ColorInfoHandle). RestorePalette: if active AND not in an ignore-one-deactivate, clear the flag and RestoreColorTable(ColorInfoHandle) (raw $1712). TWO guards: (1) DeactivateIfNotMyWindowNext -- on a deactivate, FrontWindow; if the next front window is MINE (== MainWindPtr, OR any window whose AuxWindInfo[+24] equals my TheNDAStructure tag) do NOT restore -- keep the standard table so switching between my own windows doesn't flicker the colors out-and-back; restore ONLY when focus leaves the group. (2) IgnoreOneDeactivate -- bump a counter so the NEXT deactivate-driven restore is skipped (called right before opening a self-owned modal sub-window, e.g. the about card, so it inherits the group palette). MyPaletteActive makes install/restore idempotent.

## DATA MODEL
UseColorTable raw $1612 (tableNum $0F, ptr NIL, mode $8000); RestoreColorTable raw $1712; MyPaletteActive(word), ColorInfoHandle(saved table info, long), IgnoreTheDeactivate(counter word). Group membership = (window == MainWindPtr) OR (GetAuxWindInfo[+24] == TheNDAStructure tag).

## INVARIANTS
- IDEMPOTENT INSTALL/RESTORE: MyPaletteActive gates so the table is installed at most once and restored at most once (no nested-save corruption). [channel: side-effect]
- GROUP-AWARE RESTORE: the app palette is restored only when the next front window is NOT in my group; intra-group focus changes keep the standard table (no flicker). [channel: output (palette unchanged within group)]
- IGNORE-ONE: a self-opened sub-window suppresses exactly one deactivate-driven restore so it inherits the group palette. [channel: side-effect (counter)]
- FORCE-640-IN-320: the standard table is installed with the 640-colors flag so the group's colors are consistent regardless of the host app's screen mode. [channel: output]

## IMPROVEMENT
none

## EVIDENCE
CtlPanel.aii HandleActivate (lsr a; bcc RestorePalette), UseStandardPalette (MyPaletteActive guard; UseColorTable raw $1612 tbl $0F mode $8000; save ColorInfoHandle), RestorePalette (IgnoreTheDeactivate skip; RestoreColorTable raw $1712), DeactivateIfNotMyWindowNext (FrontWindow vs MainWindPtr; GetAuxWindInfo[+24]==TheNDAStructure -> keep), IgnoreOneDeactivate (inc counter; called from DoAboutBox). Banner 'Crude Palette Manager'.

## PROVENANCE
David A. Lyons (14-Mar-91 'take a whack at the palette manager'; 22-Mar-91 skip-if-already-standard + 320-uses-640-colors; 17-Mar-93 DeactivateIfNotMyWindowNext + IgnoreOneDeactivate). occ. 1 (NEW).
