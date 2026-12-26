# prim.graphics.color_nibble_smear - CANONICAL SPEC (GS/OS-leg kernel)

TAGS: {level: kernel, form: asm}  DOMAIN: graphics/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM
In the IIgs SHR color model a pixel is a 4-bit color index (640 mode packs 4 px/word, 320 mode 2 px/word). To paint a SOLID region of a single color the code must REPLICATE that 4-bit color across all four nibbles of a 16-bit word, both to build a 'solid' pen-pattern word and to form the packed fore/back color SetForeColor/SetBackColor expects. The smear:
  given the color in the low nibble of A ($000x):
    pha            ; save $000x
    xba            ; $0x00
    ora 1,s        ; $0x0x
    sta 1,s
    asl;asl;asl;asl ; $x0x0
    ora 1,s        ; $xxxx  (all four nibbles = the color)
Or, when the color starts in the SECOND nibble ($00x0) - as when it is read from a color-table word - the mirror sequence (xba to $x000, build $x0x0, lsr*4 to $0x0x, ora -> $xxxx). To build a 16-word solid PATTERN the smeared word is then pushed 16 times (or stored across the 32-byte pattern).

## DATA MODEL
- input: a 4-bit color in a known nibble position of A.
- output: a 16-bit word with that nibble replicated to all four positions (the 'solid color word').
- the pen pattern is 32 bytes = 16 of these words; SetPenPat takes a pointer to it.

## INVARIANTS
1. The result is position-independent of WHICH nibble the input started in (two mirror sequences, low-nibble vs second-nibble), but the chosen sequence MUST match the input position or the color is wrong.
2. The smear is a pure value transform - no memory, no side effects (the surrounding push-16-times builds the pattern; the smear itself is the kernel).
3. 320 vs 640 does not change the smear (a 4-bit color is 4-bit in both); only the consumer's pixels-per-word differs.

## EVIDENCE
- IconButton.aii drawCtl: the exact `and #$00F0; pha; xba; ora 1,s; ... lsr a x4; ora 1,s` (second-nibble form for the color-table byte) and the low-nibble form `and #$000F; pha; xba; ora 1,s; asl a x4; ora 1,s` for fg color; then `ldy #14 @loopOn pha dey bpl` to push the pattern 15 more times.
- thermodial.aii SetUp: `@loop lda [colorPtr],y; and #$000F; pha; asl*4; ora 1,s; xba; ora 1,s; sta Colors,y` (builds the 4 control colors).
- the 6/9/89 + 4/6/89 IconButton comments ('smearing the color nibble thru the whole word', 'use whole word of bg/fg color instead of low nibble') confirm WHY: SetFontFlags(4)/SetForeColor want a full-word color.

## PROVENANCE
- Source: GS/OS 6.0.1 - `GSToolbox/Sys.Resources/IconButton.aii` (drawCtl smears), `thermodial.aii` (SetUp Colors loop).
- Authors: Konstantin Othmer, Mensch, Harry Yee (IconButton); Don Brady, Monte Benaresh (Thermodial).
- Leg / piece: GS/OS leg . tb.sysresources . occ.2
- Owned-redrawn: re-authored macro form; no Apple bytes copied.

## IMPL NOTE (asm, on fold)
House macro `_SmearColorLow &dst` / `_SmearColorHi` - input color nibble in A, output solid word; co-located spec block. INPUT: A=color (low or 2nd nibble). OUTPUT: A=$xxxx. CLOBBERS: A, one stack word.
