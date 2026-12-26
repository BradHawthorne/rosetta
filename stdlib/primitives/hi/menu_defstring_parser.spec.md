# prim.hi.menu_defstring_parser — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.menu_defstring_parser`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Menu Manager, NewMenu). No Apple code copied.
> ROLE: The Menu Manager's single-scan interpreter for the classic menu/item DEFINITION STRING — a flat text blob written in a backslash-escape mini-language that fully describes a menu title and its items (visible text, ID number, keyboard equivalents, check mark, and text-style/enable flags). One iterative walker (`parse`) drives a per-string scanner (`parse_strg`) and an item-record builder (`parse_item`) — it is a flat loop over the strings (it never calls itself and neither callee re-enters it); the same walker runs TWICE — once to size the record (count mode) and once to fill it (build mode). The first character of each string is a MARKER/delimiter: the first string's marker is the menu-title marker, and from the next string on a matching leading marker means "this is another item of the menu." A superset of a plain length-prefixed string list, because the escape run after each string's text carries structured metadata inline.

## ALGORITHM
`parse` reads the menu-list pointer, records the FIRST character of the whole list as the title marker (`menu_char`), zeroes the size accumulator (`mem_needed`) and the item marker (`item_char`), then calls `parse_strg` on the title string and (in build mode) stores the title pointer, menu flags, and menu ID into the menu record. It then loops: for each following string it calls `parse_item`, adds the record size (`MENUSIZE+2` for the menu, `ITEMSIZE` per item) to `mem_needed`, advances `strg_ptr` by `real_len` to the next string, and stops when the next string's first byte is NUL or CR (empty menu / end) or when its leading marker no longer equals `item_char`. The first item string SETS `item_char` (its leading byte becomes the item marker from then on).

`parse_strg` is the per-string core. It first finds the visible-text extent: scan forward from the string body until a NUL, a CR (13), or a `\` (the escape introducer) is hit — that boundary is the text length. In build mode it writes that length back INTO the string at byte offset 1 (preserving the high byte), so the definition string is MUTATED in place to become self-describing. It then sets defaults (`check_mark=0`, `command=0`, `flag=I_NO_XOR`) and walks the escape run: each `\`-introduced code is dispatched through a linear compare-chain (`next51`…`next61`):
- `\*` — keyboard equivalent: consume TWO chars (primary + alternate) into `command`; if the alternate byte is a space ($20), zero it so only the primary remains.
- `\C` — check-mark: next char → `check_mark`.
- `\N` — decimal ID: scan the run of ASCII digits '0'..'9', call `_Dec2Int` to convert → `count` (the menu/item ID).
- `\H` — hex ID: take the next raw byte(s) directly → `count`.
- `\S`,`\O`,`\B` — set the shadow / outline / bold text-style bits (`I_NOShadow` / `I_NOOutLine` / `I_NOBOLD`; the shadow/outline item-flag bits were added 02 Oct 88 by Steven Glass).
- `\I`,`\U`,`\V` — set italic / underscore / underline bits (`I_NOITALIC` / `I_NOSCORE` / `I_NOUNDER`).
- `\D` — mark the item disabled (`I_ENABLED` bit).
- `\X` — toggle the XOR-highlight bit (`eor #I_NO_XOR`).
Style/state codes OR (or EOR) their bit into `flag` and continue. A NUL or CR encountered where an escape code is expected terminates the run (`endofline`): it records the total consumed length in `real_len` and advances `strg_ptr` past the leading marker byte.

`parse_item` calls `parse_strg`, then (in build mode) writes the parsed fields into a fresh item record: the ID (`count`), the item-text pointer (`ItemName`), the primary+alternate keys (`command` → `ItemChar`), the `check_mark`, and the `flag` byte, advances to the next item slot, and bumps the menu's `NumOfItems`. `NewMenu` special-cases the Apple-logo title: a title consisting of a single '@' (the packed word `$4001` after length-rewrite) is replaced with the logo value `$FF01` and given a fixed `TitleWidth` of 24.

## DATA MODEL
- Definition string (per menu/item): `[marker byte][length byte][text …][escape run …]`, escape run = zero or more `\<code>[operand]` tokens; the marker byte doubles as the menu-title / item delimiter and the length byte is filled in by the parser.
- Direct-page scratch (from the `NewMenu` frame): `menu_char` (title marker), `item_char` (item marker, latched from the first item), `check_mark`, `command` (primary|alternate key word), `flag` (style/enable bits, default `I_NO_XOR`), `length` (visible text length), `real_len` (total consumed incl. escapes), `count` (menu/item ID), `mem_needed` (two-pass size accumulator), `strg_ptr` / `list` (walk cursor).
- Output records: menu record (`TitleName` ptr, `MenuFlag`, ID, `TitleWidth`) and per-item records (`ItemName` ptr, `ItemChar` = keys, `check_mark`, `flag`, ID), each `ITEMSIZE` bytes; `NumOfItems` counts them.

## INVARIANTS
- ONE PARSER, TWO PASSES (MEASURE THEN BUILD): `parse` is invoked first with the count flag clear to accumulate `mem_needed`, the block is allocated to exactly that size, then `parse` is invoked again with the flag set to populate it — the identical scan drives both, so the sizing and the layout can never disagree. [channel: internal]
- LEADING-MARKER DELIMITING: the first byte of the list is the title marker; the first item string latches `item_char`; a following string is an item of this menu ONLY while its leading byte equals `item_char`, and a NUL/CR first byte ends the menu. [channel: input -> parse structure]
- IN-PLACE LENGTH WRITE: in build mode the computed visible-text length is stored back into the definition string at byte offset 1 (high byte preserved), mutating the caller's string into a self-describing length-prefixed form. [channel: side-effect (source-string mutation)]
- BACKSLASH ESCAPE RUN AFTER TEXT: visible text ends at the first NUL, CR, or `\`; everything after is a run of `\<code>` tokens dispatched by a linear compare-chain into a fixed vocabulary (`* C N H S O B I U V D X`); unknown codes fall through and the run ends only at NUL or CR. [channel: input -> {command, check_mark, flag, count}]
- ATTRIBUTE DEFAULTS PER STRING: every string resets `check_mark=0`, `command=0`, and `flag=I_NO_XOR` before its escape run, so attributes never leak from one item to the next; `\*` with a space alternate collapses to a single key. [channel: internal]
- IDS FROM TWO NUMERIC FORMS: `\N` parses a decimal ASCII run via `_Dec2Int`, `\H` takes a raw hex byte; both land in the same `count` field consumed as the record's ID. [channel: input -> output ID]

## IMPROVEMENT
none

## EVIDENCE
menumgr.asm (Menu Manager, NewMenu PROC). `parse` (label `parse`): latches the title marker `lda [<strg_ptr]; and #$00FF; sta <menu_char`, zeroes `mem_needed`/`item_char`, calls `parse_strg`/`parse_item`, and gates the item loop `ldy <item_char … sta <item_char … ck_it cmp <item_char; beq lop2` with NUL/CR-first `beq allDone`; the two-pass drive is in `NewMenu` (`ldx #0; jsr parse` sizing, `make_block`, then `ldx #1; jsr parse` building). `parse_strg` (label `parse_strg`): text scan `lop51 … cmp #13 beq eol; cmp #'\' bne lop51`; in-place length write `ldy #1; lda [<strg_ptr],y; and #$FF00; ora <length; sta [<strg_ptr],y`; defaults `stz <check_mark; stz <command; lda #I_NO_XOR; sta <flag`; the escape chain `cmp #'*'` (primary/alt key, space-alt collapse), `next51 cmp #'C'` (check mark), `next52 cmp #'N'` (`_Dec2Int` decimal ID), `next60 cmp #'H'` (hex ID), `next61`/`@NotS`/`@NotO` (`S`/`O`/`B` shadow/outline/bold), `next53..next57` (`I`/`U`/`V`/`D`/`X` = italic/underscore/underline/disable/xor-toggle), terminator `next58 … beq endofline; cpx #13`. `parse_item` (label `parse_item`): `jsr parse_strg` then stores `count` (ID), `ItemName` ptr, `command` → `ItemChar`, `check_mark`, `flag`, and bumps `NumOfItems`. Apple-logo special case in `parse` (`cmp #$4001 … lda #$FF01 … apple_len … TitleWidth = 24`). (Recovered by the PASS-2 Toolbox DEPTH re-walk; source-label-verified — CR-terminated source, labels trusted over line numbers.)

## PROVENANCE
GS/OS 6.0.1 Menu Manager (MenuMgr / menumgr.asm, NewMenu: `parse` / `parse_strg` / `parse_item`). Apple 1988-92 (the `\S`/`\O`/`\B` shadow/outline/bold text-style escapes trace to the shadow/outline item-flag bits added 02 Oct 88 by Steven Glass). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured the menu record shape but not the definition-string mini-language interpreter). Cross-refs: `prim.io.inplace_delimited_to_pstrings` (sibling in-place tokenizer in the same manager), `prim.system.record_extension_promote` (the item-record evolution the parsed fields feed).
