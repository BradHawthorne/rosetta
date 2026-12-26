# prim.graphics.rgb_to_kcmy_separation — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.rgb_to_kcmy_separation`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Input $0RGB (4-bit-per-channel). (1) Complement: eor #$0FFF -> C=15-R, M=15-G, Y=15-B (subtractive). (2) Split the 3 nibbles into icmy_valueC/M/Y. (3) Under-color removal: K = min(C,M,Y); subtract K from each of C,M,Y (so the gray component prints as black ink, not muddy CMY overlap). (4) Magenta gray-fudge: M = M*(60-C)/60 (reduce M by 0..25% as C goes 0..100%, an ink-interaction correction; done as 60M=M(60-C) via _Multiply/_UDivide to stay integer). (5) Re-assemble into a $KCMY word (K and C in the high byte via xba+shift, M and Y in the low byte). Grayscale variant (bwPpix): luma = 255 - 5R - 8G - 3B (a fixed-point luminance complement), with a destructive-interference adjustment (if the result == %0011 in 320-mode, bump to %1010).

## DATA MODEL
icmy_valueK/C/M/Y: 4 word working registers (0..15). KCMY_lookup: 16 tables x 16 entries x 2 bytes ($KCMY words). KCMY_valid: 16 valid-flags (one per color table). The output $KCMY packs 4-bit K,C,M,Y nibbles.

## INVARIANTS
- Subtractive complement first (CMY = 15 - RGB per channel) - the printer ink model is subtractive.
- UCR: K = min(C,M,Y) is extracted and subtracted so neutral gray prints as a single black-ink pass, not three overlapping color passes (saves ink + avoids registration mud).
- The M fudge M*(60-C)/60 is an empirical ink-interaction correction (magenta reads lighter over cyan) - integer-exact via _Multiply then _UDivide by 60.
- Pure white ($0FFF) short-circuits (the bwPpix early-out) - the dominant case is fast-pathed.
- The grayscale luma weights (5R+8G+3B) sum to 16 (a /16 implicit) and are complemented (255-...) because ink density is the inverse of brightness.
- The KCMY tables are built LAZILY per color-table referenced by an SCB (FILLRGBTOKCMY only converts tables a scanline actually uses), valid-bit gated so each is computed at most once per job.

## EVIDENCE
LQ/imager.aii icmy_ConvertOne: the `eor #$0FFF` complement, the icmy_min1/2/3 K=min, the three `sbc icmy_valueK`, the `lda#60/sbc C / _Multiply / _UDivide #60` M-fudge, the $KCMY re-pack; FILLRGBTOKCMY: the KCMY_valid gate + the per-SCB-referenced 16-entry convert loop; bwPpix: the `255-5R-8G-3B` luma + the %0011->%1010 interference fix.

## PROVENANCE
GS/OS 6.0.1 PrinterDrivers LQ/imager.aii (Jason Harper + Ben Koning, (c)1989 Apple). The print color-separation root; siblings in NEW.IW/HP.DESKJET color paths. occ.3 (the color drivers).
