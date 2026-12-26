# prim.io.char_display_map — CANONICAL SPEC (ASCII -> screen display code via inverse + mousetext flags)

**CANONICAL PRIMITIVE:** prim.io.char_display_map
**TAGS:** {level: kernel, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Console Driver character mapper (map_char). Owned-redrawn. The branchy ASCII-to-screen-code remap that the //e/IIgs text screen needs: it folds the inverse-video flag and the MouseText flag into the high two bits + a $40..$5F remap. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Given a printable byte (>=$20) and two policy flags (cons_video: $80=normal/0=inverse high-bit basis; cons_mouse: MouseText on/off):
1. If byte >= $80: it is a 'special inverse' code — pass through to the inverse step (no UC remap).
2. Else if byte in $40..$5F (the upper-case / MouseText overlap range): decide by the flags — if NOT displaying MouseText (cons_mouse off, OR inverse-mode where MouseText also doesn't apply), remap $40..$5F -> $00..$1F by `and #$BF` (clear bit 6). This is the //e trick where uppercase letters share screen codes with the $00..$1F band. If MouseText IS active, leave $40..$5F alone (those ARE the MouseText glyphs).
3. Else ($20..$3F, $60..$7F): pass through.
4. Inverse step: `eor cons_video` — cons_video=$80 leaves the char normal; cons_video=$00 flips the high bit to inverse.

Result is the screen display code written to the cell.

## DATA MODEL

- input byte (8-bit), `cons_video` ($80 normal / $00 inverse), `cons_mouse` (MouseText enable, high-bit test).
- output: the 8-bit screen code.

## INVARIANTS

- the $40..$5F UC remap (and #$BF) is SUPPRESSED when MouseText is active (those code points are the MouseText glyph set) — the two flags interact, they are not independent.
- high-bit ($80+) chars skip the UC remap but still get the inverse eor.
- the inverse fold is the LAST step (eor cons_video) and applies to all paths — a single uniform exit.
- pure function of (byte, cons_video, cons_mouse): no side effects, no state.

## EVIDENCE

map_char: `bmi sk_uc_map` (>=$80 skip), the `cmp #$40 / cmp #$60` range test, `ldx cons_mouse; bpl uc_map` (MouseText decides), `and #$BF` (the UC->ctrl-band remap), `eor cons_video` (the uniform inverse exit). The interaction (cons_mouse + cons_video both consulted before deciding to remap) is the load-bearing subtlety.

## PROVENANCE

GS/OS 6.0.1 Console Driver (Console.aii) — Andy Stadler; Apple 1985-88. occ.1. The $40-$5F/$00-$1F overlap + MouseText fold is the classic Apple // text-display-code mapping. MODE-S; no code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: a char_display_map kernel (byte in A, flags in DP) returning the screen code; a pure table OR the branchy form. Co-located spec.
