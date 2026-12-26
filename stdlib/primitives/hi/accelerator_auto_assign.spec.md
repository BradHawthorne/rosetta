# prim.hi.accelerator_auto_assign — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.accelerator_auto_assign`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Window Manager — `AlertWindow`, NewCalls.asm). No Apple code copied.
> ROLE: The Window Manager's auto-accelerator engine for alert dialogs. `AlertWindow` parses up to three buttons from the alert string and, without the caller ever naming a key, derives each button's keyboard equivalent: reserved roles first (default button → Return, "Cancel" button → Escape), then the first non-blank letter of every other title — but ONLY if that letter is unique across the button set. Shared first letters collapse to no accelerator, so the shortcut set is always unambiguous. The letter is bound in BOTH cases at once, and the whole scheme is a zero-config side effect of laying out the alert.

## ALGORITHM
`AlertWindow` derives accelerators in two passes over the (up-to-three) parsed buttons.

PASS 1 — build the first-letter table (`lop201`). The 3-word table `buttonChars` is zeroed ("no first-characters yet"). Iterating from the last button down, each title handle is dereferenced and scanned for its first non-blank character: an inline scan clamps the index to the PString length and skips leading spaces (`$20`); the found byte is run through `upcase` and stored as `buttonChars[button*2]`. (The same loop also measures `StringWidth` to find the widest title, but that feeds button-row layout, not accelerators.)

PASS 2 — assign each button's key-equivalent field while creating it (`lop204`). For each button a 2-byte key-equivalent value is chosen and planted into the extended NewControl2 template (`extButtonTemplate` / `buttonKeyEquivs`) before `_NewControl2` mints the control:
- Reserved roles bypass the collision test entirely. The default-button flag is decoded from the title handle's high bit. `CheckForCancel` compares the title (leading blanks tolerated, case-insensitive, localizable length-prefixed "CANCEL") to detect the Cancel button. The four outcomes: default + Cancel → `$1b0d` (Escape and Return); default only → `$0d0d` (Return); Cancel only → `$1b1b` (Escape); neither → fall through to the letter rule.
- Letter rule (non-reserved buttons). The field is first zeroed to anticipate a duplicate. `GetFirstNonBlank` + `upcase` re-derive this title's first letter, then it is compared against all three `buttonChars` slots, counting matches. Because every button's own letter is in the table, a UNIQUE letter yields exactly one match; `dex` then falls through to `BuildKeyEquivs`, which packs the letter's lower-case form in the low byte and upper-case form in the high byte (`downcase` / `upcase` / `xba` / `ora`) so either shift state triggers it. Two or more matches (a shared first letter) leaves the field zero — no accelerator for any of the colliding buttons.

Finally, once all buttons are made, if no recorded first letter is high-ASCII (`buttonChars` OR-folded AND `$0080` == 0) the routine calls `SetKeyTranslation(0)` to suppress key translation for the alert's lifetime (restored at an outer level of `AlertWindow`).

## DATA MODEL
- `buttonChars`: a 3-word table (`dc.w 0,0,0`), one word per button (max three), holding each title's up-cased first non-blank character; `0` = empty/all-blank title or an unused slot.
- Per-button key-equivalent field: 2 bytes (`buttonKeyEquivs`) inside the extended button template, each byte a candidate ASCII key; the following two modifier words are `0` (no modifier required). Reserved values: `$0d` = Return, `$1b` = Escape; letter buttons hold `{upper<<8 | lower}`.
- Button role inputs: the default-button flag (title-handle high bit) and the `CheckForCancel` predicate against the localizable `theCancelString` ("CANCEL" + expansion padding).

## INVARIANTS
- TWO-PASS FIRST-LETTER TABLE: pass 1 records every title's up-cased first non-blank letter into the 3-slot `buttonChars`; pass 2 re-derives and validates each non-reserved button's letter against that same table. A button's own letter is therefore always present exactly once. [channel: internal]
- RESERVED ROLES OVERRIDE THE LETTER: the default button is bound to Return (`$0d0d`), a Cancel button to Escape (`$1b1b`), and a button that is BOTH to Escape+Return (`$1b0d`); these are chosen before and instead of any letter, bypassing the collision test. [channel: input (button role) -> output (key-equiv field)]
- COLLISION AVOIDANCE BY EXACT-ONE-MATCH: a non-reserved button earns its letter accelerator only when its first letter matches exactly one `buttonChars` slot (its own). Any first letter shared by two buttons yields >1 match and zeroes the accelerator for ALL colliding buttons, keeping the shortcut set unambiguous. [channel: internal]
- CASE-INSENSITIVE DUAL BINDING: an earned letter accelerator is stored as both its lower- and upper-case forms across the two key-equiv bytes, so the shortcut fires regardless of Shift/Caps. The collision comparison is likewise case-folded (both passes `upcase` before comparing). [channel: output (key-equiv field)]
- LEADING-BLANK / EMPTY TOLERANCE: the first-letter scan clamps the index to the PString length and skips `$20` spaces; an empty or all-blank title returns `0`, which matches the zeroed slots and therefore never earns an accelerator. [channel: internal]
- KEY-TRANSLATION SUPPRESSION SIDE EFFECT: when no recorded first letter is high-ASCII (`buttonChars` bit 7 clear across all slots), `AlertWindow` calls `SetKeyTranslation(0)` for the duration of the alert (restored outside this routine). [channel: side-effect (keyboard translation state)]

## IMPROVEMENT
none

## EVIDENCE
Window Manager NewCalls.asm, `AlertWindow PROC`. Storage `buttonChars dc.w 0,0,0` ("first character of each button title"). PASS 1: the `buttonChars` zeroing ("Flag that we don't have any button first-characters yet"), the `lop201` loop with its inline `@search`/`@gotKeyEq` blank-skip-and-clamp, `jsr upcase` then `sta ButtonChars,x` (x = button*2). PASS 2: the `lop204` create loop; `CheckForCancel` (leading-blank-tolerant, case-insensitive, length-prefixed `theCancelString`); the reserved-role constants at `@defaultCancel` (`$1b0d`), `@isDefault` (`$0d0d`), `@isCancel` (`$1b1b`); the exact-one-match test `stz buttonKeyEquivs` → `GetFirstNonBlank` → `upcase` → `ldx #0` → `@key1`/`@key2`/`@key3` counting `cmp ButtonChars{,+2,+4}` → `dex`/`bne @didKeys`; `BuildKeyEquivs` (`downcase`/`pha`/`upcase`/`xba`/`ora 1,s`) for the dual-case pack; the field planted at `buttonKeyEquivs` inside `extButtonTemplate` before `_NewControl2`. `GetFirstNonBlank` proc. The high-ASCII guard: `lda ButtonChars` / `ora ButtonChars+2` / `ora ButtonChars+4` / `and #$0080` / `bne @someHighAscii` else `mySetKeyTranslation(0)`. Design intent in the change log: 11-Mar-91 ("Default button gets Return, 'Cancel' button gets ESC ... all other buttons get the upper- and lower-case versions of their title's first letter"), 13/15/26-Mar-91 (collision rule "If any button has the same first letter as another button, it doesn't get a key equivalent", default-Cancel gets Return+Esc, leading blanks tolerated) — Dave Lyons. (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified against NewCalls.asm.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (windmgr / NewCalls.asm, `AlertWindow`; author Dave Lyons per the in-file change log). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured the alert's button-row layout but not the auto-accelerator engine that shares its two loops). Cross-refs: `button_row_distribute` (the sibling layout primitive built from the same `lop201`/`lop202`/`lop204` scaffolding), `find_absent_byte` (a related collision-free-symbol technique in a different manager).
