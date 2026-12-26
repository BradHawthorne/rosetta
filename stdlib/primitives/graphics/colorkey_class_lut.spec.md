# prim.graphics.colorkey_class_lut — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.colorkey_class_lut`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `graphics/`

> Owned-redrawn distillation (GS/OS 6.0.1 QuickDraw Auxiliary — PixelMap2Rgn). No Apple code copied.
> ROLE: Precompute a 256-entry, byte-indexed pixel CLASSIFICATION table (`convTbl`) from a `whichColors` selection bitmask, so that a raw packed-pixel byte can be turned into a "selected-pixel mask" by a single indexed load. Each table entry is a per-pixel-field keep-mask: within the byte, every pixel whose color index is in `whichColors` has ALL its bits set (a 2-bit field in 2-bit-pixel packing, a 4-bit nibble in 4-bit-pixel packing) and every unselected pixel is left 0. The table lifts all "is this color in the set?" logic out of the inner scanline loop and pays for it exactly once per conversion; the consumer (`processRow`, which drives the row-diff region builder) then does nothing but `lda convTbl,x` per source byte. It is a colorkey/chroma-select LUT: arbitrary color OR color-set inclusion, computed in O(256) once instead of O(colors) per pixel.

## ALGORITHM
`calcConvTbl` first ZEROES the whole table: a 128-iteration word loop (`ldy #254 / lda #0 / sta convTbl,y / dey dey / bpl`) clears all 256 bytes, so any color NOT explicitly selected defaults to 0 (excluded). It then dispatches on `pmMode` (`cmp #2 / beq m640`): `pmMode = 2` (2-bit pixels, 4 colors per byte) takes the **m640** path; `pmMode = 4` (4-bit pixels, 2 pixels per byte) takes the **m320** path. (The `m320`/`m640` labels are named for the conventional screen-resolution modes per the source comments — 320 mode = 4-bit/16-color packing, 640 mode = 2-bit/4-color packing — but the dispatch is actually on `pmMode` (pixel depth), which the source passes independently of the real screen resolution (SCB-determined) so dithered and non-dithered palettes are both handled.)

**m320 (4-bit pixels — 2 nibbles per byte).** A color counter walks 0..15; `lsr whichColors` tests each color's bit and skips unselected colors (`bcs` = process, `bne` = more remain, else `rts`). For a selected color N there are two passes because a byte is `[hi-nibble pixel | lo-nibble pixel]`:
- HI-nibble pass: all bytes whose HIGH pixel is N are the 16 CONTIGUOUS indices `[N*16 .. N*16+15]`. The loop OR-s `#$F0F0` into 8 consecutive words (`ldx #8`), setting the high nibble ($F0) of all 16 bytes to "keep" in one word-at-a-time sweep.
- LO-nibble pass: all bytes whose LOW pixel is N are the 16 indices `N, N+16, N+32, … N+240` (stride 16, so not word-batchable). The loop OR-s `#$000F` a byte at a time, 16 times (`ldx #16`, `adc #16` to step).

**m640 (2-bit pixels — 4 fields per byte).** `whichColors and #$0F` keeps only the 4 legal color bits. `colorNum` walks 0..3, `lsr whichColors` skipping unselected colors as above. For a selected color, FOUR passes cover the four 2-bit pixel fields, driven off four parallel geometry tables indexed by the shift amount `x ∈ {6,4,2,0}` (decremented `dex dex`, `bpl`):

| x | field (bits) | `@mask` | start index | `@numRows` | `@numInRow` | `@numToSkip` |
|---|---|---|---|---|---|---|
| 6 | p3 (6–7) | `$C0` | `colorNum<<6` | 1  | 64 | 192 |
| 4 | p2 (4–5) | `$30` | `colorNum<<4` | 4  | 16 | 48  |
| 2 | p1 (2–3) | `$0C` | `colorNum<<2` | 16 | 4  | 12  |
| 0 | p0 (0–1) | `$03` | `colorNum<<0` | 64 | 1  | 3   |

The start index is formed by shifting the color left `x` times (`txy` then `dey / bmi / asl a` loop). Each pass then OR-s `@mask` into `numInRow` contiguous bytes, advances by `numInRow + numToSkip` (the field's period: 256, 64, 16, 4 respectively — for `x=6`, `64 + 192 = 256`) and repeats for `numRows` — exactly enumerating every byte index in which that 2-bit field equals the color. Result: for every selected color, all of its occurrences in any pixel position are stamped all-ones.

The **consumer** (`processRow`) uses the table as a pure classifier: with a short accumulator it loads a raw source byte, `tax` (high byte 0), and `lda convTbl,x` to obtain the selected-pixel mask. That mask is then XOR-differenced against the previous row and the running state to find region edges (the row-diff step is a separate primitive; here the LUT supplies only the classification).

## DATA MODEL
- `convTbl`: 256 bytes, indexed by the full pixmap byte value 0..255. Entry = per-pixel-field keep-mask (selected pixel → all field bits 1; unselected → 0). Module-static (its assembled initial contents are a baked example, overwritten at table-build — i.e. when `calcConvTbl` runs, not at assembly time).
- `whichColors`: 16-bit selection bitmask; bit N set = include color N. In 2-bit packing only bits 0..3 are meaningful (`and #$0F`); in 4-bit packing bits 0..15 are used. Consumed destructively by right-shifts during the build.
- `pmMode`: pixel depth selector — `2` = 2-bit pixels (4 colors, m640 path), `4` = 4-bit pixels (16 colors, m320 path).
- m640 geometry tables: `@numRows {64,16,4,1}`, `@numInRow {1,4,16,64}`, `@mask {$03,$0C,$30,$C0}`, `@numToSkip {3,12,48,192}` — the four 2-bit fields' index arithmetic, addressed by shift `x`.

## INVARIANTS
- FULL 256-ENTRY DOMAIN, ZERO-DEFAULT: every possible byte value has an entry; the table is zeroed first so any color absent from `whichColors` classifies to 0 (excluded) with no per-color work at consume time. [channel: internal]
- PER-FIELD ALL-ONES KEEP-MASK: a pixel is marked selected by setting ALL bits of its field — a full 2-bit field ($03/$0C/$30/$C0) in 2-bit packing, a full nibble ($0F/$F0) in 4-bit packing; the field width equals the pixel depth so downstream masking sees a solid run, never a partial pixel. [channel: input->output]
- PACKING SELECTS THE BUILD: `pmMode=2` builds the 4-field 2-bit table via the four table-driven geometry passes (m640); `pmMode=4` builds the 2-nibble table via the hi-nibble word sweep + lo-nibble stride-16 sweep (m320). A wrong mode maps pixels to the wrong fields. [channel: internal]
- SELECTION SEMANTICS: bit N of `whichColors` includes color N; the 2-bit path first masks to bits 0..3, and only selected colors are written (the `lsr / bcs / bne` skip loop leaves unselected colors at their zeroed default). [channel: input->output]
- COMPLETE OCCURRENCE COVERAGE: the stride/row tables enumerate EVERY byte index in which a selected color appears in ANY pixel position (period = numInRow + numToSkip per field); a missed occurrence would silently drop pixels from the mask. [channel: internal]
- O(1) CLASSIFY AT CONSUME: the table is consumed only as `lda convTbl,x` with the raw byte in X (high byte 0), one 8-bit-indexed load per source byte — all color-set logic is amortized into the one-time build. [channel: output]

## IMPROVEMENT
none

## EVIDENCE
`PixelMap2Rgn.aii` (QDAux). `calcConvTbl`: the `ldy #254 / lda #0 / sta convTbl,y / dey dey / bpl` zeroing loop and the `lda pmMode / cmp #2 / beq m640` dispatch. **m320** label: the `inx / lsr whichColors / bcs / bne / rts` color-skip walk, `asl a ×4` (`N*16`) hi-nibble start, `ldx #8 / ora #$F0F0` word sweep, and the `ldx #16 / ora #$000F / adc #16` stride-16 lo-nibble sweep. **m640** label: `and #$0F` on whichColors, the `ldx #6 … dex dex / bpl` four-pass loop, the `txy / dey / bmi / asl a` shift-to-start-index, `ora @mask,x`, and the `@numRows dc.w 64,16,4,1` / `@numInRow dc.w 1,4,16,64` / `@mask dc.w $03,$0C,$30,$C0` / `@numToSkip dc.w 3,12,48,192` geometry tables. Consumer: `processRow`'s `tax / lda convTbl,x` classification loads (repeated for the left byte, middle bytes, and right byte). Static `convTbl dc.b …` block at end of file = a baked example (color 3 selected, 2-bit packing: every `11` field → `$03/$0C/$30/$C0`, e.g. index 3 → $03, index 15 → $0F, index 192 → $C0), documenting the entry layout. Source-verified against the labels above (CR-terminated file; labels trusted over line numbers). Owned-redrawn.

## PROVENANCE
GS/OS 6.0.1 QuickDraw Auxiliary (QDAux — `PixelMap2Rgn.aii`, `calcConvTbl`/`m320`/`m640`, written by Eric Soldan). Apple 1988–92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07 — the sparse first pass captured the enclosing PixelMap2Rgn region build but not this reusable colorkey classification-LUT technique). Cross-refs: `prim.graphics.region_runcode` (the row-diff region builder that consumes this table), `prim.graphics.byte_expand_lut` (the sibling per-mode byte→pixel-run LUT-build technique).
