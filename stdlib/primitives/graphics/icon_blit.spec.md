## CANDIDATE 5 — `prim.graphics.icon_blit` (masked mode-aware icon blit)

- **{level, form}**: `kernel` / `asm` (`graphics/icon_blit.macros.asm`)
- **5-way**: UNIQUE (founding). HIGH chrome value (every Finder/menu/StdFile icon).

### LAYER-1 — CANONICAL SPEC

**ALGORITHM.** Blit an icon (image + mask, IconWidth pixels, 1+(IconWidth−1)/2 bytes/row each) into the
current port through its mask, applying display-mode effects. Per scanline (`IconSlice`): shift image+mask
into word alignment (fast path when `HowFarToShift==0`, else paired vShiftStay/vShiftOut), then the masked
write `eor (dst);and ThisMask;and [scanMask];eor (dst);sta (dst)`. Mode effects (tested in order open→
offline→selected): OPEN ⇒ substitute a LightGrey ($3333) pattern; OFFLINE ⇒ AND a per-row dither
($0FFF/$FF0F alternating) into the image; SELECTED ⇒ invert via `InvertTable` (per-nibble black↔white
invert). B&W icons (IconType bit15 clear, mode bits 8-15 nonzero) get colorized: FG color applied to black
pixels, BG to white (`(img and BG) or ((img eor $FFFF) and FG)`), FG/BG from a 0..15→nibble-replicated
`ColorTable`. 640 dest doubles the source horizontal size.

**DATA MODEL.** In: IconRecPtr (`{IconType:w, IconSize:w, IconHeight:w, IconWidth:w, image[], mask[]}`),
IconMode:word (bit0 selected/bit1 open/bit2 offline; bits8-11 FG, bits12-15 BG), DestX, DestY. Clipped to
clip+vis regions; src rect adjusted for any dest clip.

**INVARIANTS.**
1. DestPoint (== PortRect) must be SAVED and RESTORED — DrawIcon sets the fastPort "PortRect valid" flag, so
   trashing it corrupts subsequent draws (2-Oct-91 Lyons; was breaking menu-item icons).
2. Color is applied to B&W icons only when mode bits 8-15 ≠ 0; a selected/open icon is treated as color
   (IconType bit15 forced set) so it is NOT recolored. Recolor is DOUBLY gated — IconType bit15 clear AND
   ≥1 color nibble present; a zero color field forces bit15, making recolor a no-op.
3. The mode-effect test ORDER is open→offline→selected (documented + load-bearing for combined modes).
4. InvertTable is a DUOTONE two-class collapse, NOT a bitwise complement: each nibble $0(black)→$F(white),
   EVERY nonzero nibble $1..$F (incl. white $F)→$0(black) — so a multicolor icon selects to a black
   silhouette on white, never a per-channel inverse. The 256-byte LUT ($00→$FF, $01..$0F→$F0, each $x0→$0F,
   else $00) inverts the 16-bit word in two reads: split low/high byte via `xba` (low→Y, high xba'd back,
   `ora`-merged), then Y restored to DestIndex. ColorTable replicates index into all 4 nibbles of a word.
5. DECODE order ≠ APPLY order: mode bits decode selected→open→offline (DrawIcon `and #m_Selected/Open/Offline`),
   but effects APPLY open→offline→selected (IconSlice, = INV 3); both orders are fixed and independent.
6. State flags IconOpen/IconSelected/IconOffline are full-word negative-true ($FFFF/$0000) so the hot inner
   loop dispatches by sign (`bit`+`bpl`, no compare).
7. OFFLINE is a row-parity screen door: ThisDither = $0FFF (even scan) / $FF0F (odd, by CurrentY&1) AND'd into
   the image → a checkerboard stipple, not a uniform darken.
8. Only the SOURCE word is transformed; the composite `((src eor dst) and ThisMask and scanclip) eor dst`
   leaves mask+clip untouched, so no effect widens/narrows the footprint — the silhouette is always the mask.

**EVIDENCE.** icon.asm. Dated fixes: 18-May-88 (faster masked draw via Owen-Rubin Phred), 3-Mar-89 Othmer
(skip shift when shift==0), 15-May-89 (inline DeRefA/B), 2-Oct-91 Lyons (the DestPoint save/restore = INV 1).
InvertTable `DC.B` proves the duotone map ($FF@$00, $F0 across $01..$0F, $0F at each $x0, else $00); ColorTable
= 16 words, each an index replicated ×4 nibbles. Setup decodes `and #m_Selected/Open/Offline` (m_=1/2/4),
`ora #$8000→IconType` on selected|open, FG=`ColorTable[bits8-11]` (xba/and #$000F/asl) & BG=`ColorTable[bits12-15]`
(and #$00F0/lsr×3). The IconSlice header still documents a legacy 'overflow flag' invert gate — stale; the
shipped gate is `bit IconSelected`. v1.0 = 12-Feb-1987 (Glass).

## PROVENANCE

**PROVENANCE.** DrawIcon by Steven Glass (v1.0 12-Feb-1987; + Konstantin Othmer, Dave Lyons; masked-draw
speedup per Owen Rubin), Apple 1985-1991. occ. 3. FOLD-merged 2026-07-07: prim.graphics.icon_blit
(QDAux InvertTable/IconSlice selection-invert LUT) + prim.graphics.icon_blit (QDAux DrawIcon+IconSlice
state-effect pipeline) — both owned-redrawn from GSToolbox/QDAux/icon.asm, no bytes lifted.
