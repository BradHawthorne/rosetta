## CANDIDATE 3 — `prim.graphics.seedfill_flood` (pixelmap⇄bitmap flood-fill + mask)

- **{level, form}**: `kernel` / `asm` (`graphics/seedfill_flood.macros.asm`)
- **5-way**: UNIQUE (founding).
- **Signature**: pixelmap → 1bpp bitmap by leak-color match (`CompressMap`); 4-connected flood from a seed
  (`FillOneBitImage`, down-then-up scan, change-flag convergence); bitmap → pixelmap expand applying a
  pattern via `eor pat / and mask / eor pat` (ExpandMap320/640); SeedFill vs CalcMask differ only by seed.

### LAYER-1 — CANONICAL SPEC

**ALGORITHM.** Three stages: (1) **Compress** the pixelmap to a 1-bit "leak" bitmap — each pixel matching
any color in the leak-color table → bit 1, else 0. Done word-then-nibble-then-crumb (640-pure half-nibbles)
for speed; a `LeakColors` table is built so a whole word / nibble can be compared at once. (2) **Flood**
(`FillOneBitImage`) — a 4-connected scanline flood: process each line L→R and R→L, advancing down until the
bottom then up until the top, repeating until a full down+up pass makes NO change (the convergence test).
SeedFill starts the source/dest bitmap pointers at the seed scanline; CalcMask starts at the top (Edge flag
$FFFF vs $0000). (3) **Expand** the result bitmap back to a pixelmap, writing a FILL PATTERN where the bit
is set: `dst = (dst eor pat) and expMask eor pat` (the masked-pattern write), via a 1→2 (640) or 1→4 (320)
bit-expansion ROM table (`conTable320/640` from `_getAddress`). A 4-bit **destMode** preprocessor selects:
0=copy-source-to-dest, 1=leave-dest, 2=preclear-0, 3=preclear-1 (per-line `destTable` jump). Pattern ptr
special cases: `-1` ⇒ all-ones, `NIL` ⇒ all-zeros.

**DATA MODEL.** In: src/dst LocInfo + rects, seedH/seedV (SeedFill only), `resMode` (low 2 bits: 0=640-pure,
1=640-dithered, 2=320; high nibble bits 12-15 = destMode), patternPtr, leakTblPtr. Buffers allocated as one
handle: edge-line + src bitmap + dst bitmap, sized `(height+1)*bitmapBytes*2 + bitmapBytes`. bitmapWords =
`(words−1)/2+1` (640) etc.

**INVARIANTS.**
1. Src and dst rects must be the same height (and width if not Equal); both must lie within their bounds
   rects (`CheckInBounds`).
2. destMode must be 0..3 (`badModeError $1222`); resMode low bits 0..2.
3. The flood converges because each pass can only ADD set bits to the monotone bitmap; the change-flag makes
   "no change in a full down+up" the stop (finite ⇒ terminates).
4. Multiply-to-even rounding can overflow to the high word (22-Oct-90 fix) — the bitmap byte count must
   carry into `memory+2`.
5. `bitmapBytes` (not `bitmapWords`) governs the first row (22-Oct-90, Andy Stadler).

**EVIDENCE.** seedfill.asm. Dated fixes harvest INV 1-5: 28-Nov-88 (resMode redefinition), 8-Dec-88
(CheckInBounds), 17-May-89 Stadler (expand writes pattern-onto-dest = the masked-pattern write that makes
CalcMask actually generate a mask + the 4 destMode preprocessors), 22-Oct-90 (the even-overflow + bitmapBytes).

## PROVENANCE

**PROVENANCE.** SeedFill/CalcMask by Sue Dumont (+ Andy Stadler expand rewrite, Dave Lyons fixes), Apple
1988-1990. occ. 1.
