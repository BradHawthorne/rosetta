# prim.io.gsos_to_pstring — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.gsos_to_pstring`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

GS/OS returns strings as {length:word, char[]}; the classic toolbox/ProDOS world wants pstrings {length:byte, char[]}. Convert: (1) read the source length word; if >= 256 clamp to 255 (pstring can't hold more). (2) store the (clamped) length as the dest's leading byte. (3) bump the source pointer by 1 so the same Y offset addresses char[i] in both the (now length-byte-past) source and the dest-after-its-length-byte — one index, two buffers. (4) copy `count` bytes high-to-low (ldy count; loop dey) in short-accumulator mode. (5) restore and return. Carries its locals by carving DP from the stack (phd/tsc/tcd) and strips its two long input params on exit by the RTL-shuffle.

## DATA MODEL

In: Dest:long (ptr to dest pstring buffer), Source:long (ptr to GS/OS output string). Locals (stack-DP): i (the clamped count). Out: dest = {len-byte, chars}.

## INVARIANTS

- Count MUST be clamped to $FF (>= $0100 -> $00FF) before use — a pstring length is one byte; an unclamped GS/OS length corrupts.
- The source ptr is incremented by exactly 1 after reading the length word so the copy index is shared — off-by-one here shifts every char.
- Copy is byte-wise in short-A (sep #$20) and Y counts DOWN to 0 inclusive (the loop + the final store handle the last byte) — matches the pstring's [1..len] body.
- The two input longs are stripped on exit (the plx*4 + RTL-restore) — caller-clean.

## EVIDENCE

custompopup.aii GSOStoPString PROC: `lda [source] / cmp #$0100 / blt / lda #$00FF` clamp; `sta [dest]` length byte; `inc source` ptr bump; the sep #$20 / ldy i / @CopyLoop dey copy; the param-strip exit. Called from BuildVolumeList to turn each _Volume/_DInfo GS/OS output name into a list-displayable pstring.

## PROVENANCE

GS/OS 6.0.1 StdFile custompopup.aii (GSOStoPString) — Harry Yee / DAL. occ. 1 (the GS/OS->pstring bridge recurs wherever GS/OS names meet classic toolbox).

---
