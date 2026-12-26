# prim.graphics.bitmap_hflip_derive - CANONICAL SPEC (kernel / horizontal mirror)

TAGS: {level: kernel, form: asm}  DOMAIN: graphics/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Horizontally MIRROR a small packed-pixel bitmap in place, used to DERIVE a left-facing sprite from a right-facing one (halving the art that must be stored/drawn). Mirroring a row of W packed words is two nested reversals: (1) reverse the ORDER of the words across the row (swap word column i with column W-1-i), and (2) within each word, reverse the order of the PIXELS (here 4-bit pixels: swap nibble pairs and the high/low nibble within each byte via masked shifts/xba). Applied per row over the bitmap's height. The same mirroring, applied to a palette-index array with an offset stride, builds a flipped palette so the mirrored sprite reads the correct colors.

## DATA MODEL
- INPUT: a pointer to the bitmap (here 16 rows x 6 words x 4-bit pixels), known geometry.
- pass 1 (column reverse): per row swap word[0]<->word[5], word[1]<->word[4], word[2]<->word[3] (a 6-word row).
- pass 2 (intra-word pixel reverse): per word, isolate nibbles ($000F/$00F0/$0F00/$F000), xba to swap bytes, mask+shift to swap nibbles within a byte, recombine -> the 4 pixels in reverse order.
- the palette-flip: index i -> a mirrored offset via a*196-style stride math, then the same DoFlip on the palette block.

## INVARIANTS
- IN PLACE: the mirror overwrites the source (the right sprite BECOMES usable as the left when paired with the right via two records, or a copy is mirrored) -- no scratch buffer.
- TWO-LEVEL REVERSAL IS EXACT: column-order reversal handles whole-pixel-group order; intra-word nibble reversal handles pixel order within a word -- together a true horizontal mirror at 4bpp.
- GEOMETRY IS FIXED/KNOWN: the routine is specialized to the sprite's word-width (6) and height (16); a general version parameterizes those.
- PALETTE MIRRORS WITH THE PIXELS: deriving a flipped sprite also derives a flipped palette block so color indices stay correct after the mirror.
- PACKED-PIXEL AWARE: the nibble masks/shifts assume 4-bit pixels packed 4/word (320 mode); a 640/2bpp variant changes the masks.

## EVIDENCE
DoFlip (IOLib.Aii): CpLine loops 16 rows doing the y=0<->$0A, $02<->$08, $04<->$06 word swaps; SwapEm loops the words doing `and #$000F / xba`, `and #$00F0 / ora / asl x4` (low byte nibble reverse), `and #$F000 / xba`, `and #$0F00 / ora / lsr x4` (high byte) `ora` recombine. LoadMapInfo builds InvPalHandle by HandToHand then DoFlip per palette index with the a*196 stride (asl chain + adds).

## PROVENANCE
GS/OS 6.0.1 Animation Toolset Tool#037 IOLib.Aii DoFlip -- Jim Mensch (Two Guys and a Cabbage), Apple 1990. (c) Apple 1988-1993. occ. 1. Behavior understanding; no Apple code copied.
