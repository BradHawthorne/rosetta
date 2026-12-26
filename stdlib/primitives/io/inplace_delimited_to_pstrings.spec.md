# prim.io.inplace_delimited_to_pstrings — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.inplace_delimited_to_pstrings`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> PASS-2 Toolbox DEPTH owned-redrawn distillation (GS/OS 6.0.1 Menu Manager). No Apple code copied.
> ROLE: A zero-copy tokenizer that shreds a single-byte-delimited string into a CHAIN of length-prefixed (Pascal) substrings occupying the SAME storage — by overwriting each separator byte with the character count of the run that immediately follows it. Because a 1-byte separator sits exactly where a Pascal string's 1-byte length prefix must go, "…`:`Disk`:`Folder…" becomes, in place, adjacent p-strings "…[len]Disk[len]Folder…" with no allocation and no data movement; every consumer reference is a pointer INTO that same tokenized buffer (an alias), not a copy — and, in the Menu Manager, that buffer is the routine's own internal expanded-path copy, never the caller's original input string. The Menu Manager uses it to turn an expanded GS/OS pathname into a run of menu-item titles, but the mechanism is a generic delimited→pstring split. Preconditions: the input is a word-length string that BEGINS with the separator, the destructive rewrite runs on an internal copy (the caller's string is preserved), and each segment is ≤255 characters.

## ALGORITHM
Two passes over a word-length string whose characters begin at buffer offset 2 (offset 0-1 = the length word); the working pointer `thePath` addresses a fully-expanded GS/OS pathname that begins with the `:` separator.

1. COUNT PASS (pre-size): `Length` = string-length + 2 (index one past the last character). Walk offsets 2..`Length`-1 counting `:` bytes into `NumberOfSegments`, then allocate `NumberOfSegments * 10` bytes of item-struct records ONCE — so the destructive pass never reallocates. (The code's `inc a` — commented as reserving one spare item struct for a possible Desktop entry — bumps A, which is then pushed only into the `_Multiply` result-space placeholder; the multiplicand is X, the un-incremented `NumberOfSegments`, so the block is exactly `NumberOfSegments * 10`, no spare struct — a latent discrepancy between the source's intent and its effect.)
2. TOKENIZE PASS (in place, 8-bit accumulator): set `y = 2` (the first character, which in a full path is the leading separator).
   - `SearchLoop2`: reset run counter `x = 0`; guard `cpy Length` — if the scan index has reached the end, stop (`SearchDone`). Otherwise record `Index = y` (the separator slot to be rewritten), advance `y` past it, and bump the running item ID.
   - `SearchLoop1`: read `[thePath],y`; stop at the next `:` OR at end-of-string (`cpy Length`); otherwise `iny` / `inx` and continue — `x` accumulates the segment's character count.
   - `CreateLengthByte`: write `x` (the run length) into the buffer AT `Index`, overwriting the separator byte with a Pascal length prefix. The just-formed p-string is `buffer[Index .. Index+x]`. The consumer builds an ItemStruct whose title reference is `thePath + Index` (a pointer straight into the buffer — the alias), fetches a matching little-icon (disk icon for the first segment, folder icon otherwise), and inserts the menu item. Restore `y` to the separator that terminated this segment and loop; that separator becomes the NEXT segment's length slot.

The rewrite is monotonic left-to-right and never grows the buffer: each separator is consumed exactly once, as the length prefix of the segment following it.

## DATA MODEL
- `thePath`: a long direct-page pointer to a word-length string — offset 0-1 = 16-bit length, offset 2.. = characters — a fully-expanded GS/OS pathname beginning with `:`. It lives in a locked+fixed Memory Manager handle that is handed back to the caller (`ResultPtr+6`) so the aliased p-strings stay valid after the call.
- `Length` (word): string-length + 2, i.e. the buffer index one past the last character; the loop's end sentinel.
- `Index` (word): buffer offset of the separator slot currently being overwritten with a length byte.
- `x` (8-bit): run-length counter for the current segment (the byte written back into `Index`).
- OUTPUT: the SAME buffer re-read as a chain of adjacent Pascal strings; each ItemStruct's `ItemTitleRef` = `thePath + Index` points into it. No separate substring storage is produced.

## INVARIANTS
- ZERO-COPY ALIASING: each produced substring is not copied out — its length byte and characters remain in the source buffer, and every reference to it (`ItemTitleRef = thePath + Index`) points into that buffer; the buffer handle is deliberately returned to the caller (`ResultPtr+6`) so the aliases outlive the call. [channel: side-effect]
- SEPARATOR-BECOMES-LENGTH (in-place overwrite): the routine overwrites each 1-byte separator with the byte count of the run that immediately follows it, turning `[sep][chars]` into `[len][chars]`. Sound ONLY because a separator slot exactly precedes its run and a length prefix is the same 1 byte wide. [channel: side-effect]
- BYTE-BOUNDED RUN LENGTH: the scan and the length store run in 8-bit accumulator mode (`sep #$20` / `longa off`); the count is held in X and stored as a single byte, so a segment longer than 255 characters would overflow the Pascal length. [channel: internal]
- OPERATES ON AN INTERNAL COPY: the tokenizer never mutates the caller's string — `ExpandThePath` first `NewHandle`s a locked+fixed buffer and `ExpandPath`s the path into it; all separator→length overwrites land on that private copy (the input "is preserved, not munged"). [channel: side-effect]
- PRE-SIZED BY A COUNT PASS: a first pass counts separators to size the item-struct allocation before the destructive pass runs, so the tokenize pass performs no reallocation and cannot invalidate the buffer pointer mid-walk. [channel: internal]
- TERMINATION VIA LENGTH GUARD: a length byte is emitted only after `SearchLoop2`'s `cpy Length / bcs SearchDone` admits the separator position; once the scan index reaches the string end no further byte is written — the source's stated "replace each separator except the last trailing one". [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
Menu Manager `menumgr.asm`, `InsertPathMItems proc export` → `DoInsertItems` (≈L12240-12507; CR-terminated source, trust the LABELS not the drifting line numbers):
- `ExpandThePath` (≈L12583): `MyAllocate` (`_NewHandle`, locked+fixed `$c010`) + two `ExpandPath` calls build a PRIVATE expanded copy; `sta [<ResultPtr],y` at `#6+2` stashes the handle for the caller — proves the input is preserved and the aliases are retained.
- The `@count` loop (≈L12303-12315): `Length` = `[<thePath]`+2; walk `cmp #':'` counting into `NumberOfSegments`; then `phx` (X = `NumberOfSegments`) / `pea 10` / `_Multiply` sizes the block at `NumberOfSegments * 10` — the preceding `inc a` value is pushed only as the two-word result-space placeholder, NOT the multiplicand — then `MyAllocate` (the pre-size pass).
- `SearchLoop2` / `SearchLoop1` / `CreateLengthByte` (≈L12365-12396): `sep #$20 / longa off`; `sty Index`; `SearchLoop1` `lda [<thePath],y / cmp #':' / beq CreateLengthByte` and the `cpy Length / beq CreateLengthByte` end test with `iny / inx`; then `CreateLengthByte` does `txa / ldy Index / sta [<thePath],y` — THE in-place separator→length overwrite.
- ItemTitleRef aliasing (≈L12414-12423): `lda Index / adc <thePath / sta [<itemStructList],y` — the menu item's title pointer is `thePath + Index`, i.e. into the mutated buffer.
- The source comment (≈L12358-12359): "Replace each seperator character (except the last trailing one) with a length byte, forming a series of PStrings." Consumer: `_GetSysIcon` + `_InsertMItem2` per segment with a monotonically incremented `MenuItemID` (≈L12373-12377, 12448, 12477). All verified against the actual source; nothing fabricated. (Recovered by the PASS-2 Toolbox DEPTH re-walk.)

## PROVENANCE
GS/OS 6.0.1 Menu Manager (`GSToolbox/MenuMgr/menumgr.asm`, `InsertPathMItems` / `DoInsertItems`; the `$500F` call). Apple 1988-92; attributed in-source to Dave Lyons ("new call 10-Jan-91"). occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.io.gsos_to_pstring` (GS/OS class-1 string ↔ p-string conversion) and `prim.system.find_absent_byte` (the complementary "pick a collision-free separator" idiom) — this primitive is the in-place SPLIT counterpart.
