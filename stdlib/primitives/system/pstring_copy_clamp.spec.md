# prim.system.pstring_copy_clamp — CANONICAL SPEC (copy a pascal string into a fixed-capacity destination, truncating + rewriting the length on overflow)

**CANONICAL PRIMITIVE:** prim.system.pstring_copy_clamp
**TAGS:** {level: kernel, form: asm}  DOMAIN: system/

> MODE-S source-input distillation of the GS/OS 6.0.1 Namer CDEV's pascal-string copy (namer.aii cps/cpsE, MVS 1990). Owned-redrawn. Copy a source pascal string to a destination, clamped to a maximum character count: copy at most min(srcLen, maxLen) chars, and if the source was longer than maxLen, write the TRUNCATED length as the destination's length byte (so the destination is a valid pstring of the clamped length).

## ALGORITHM (language-neutral, owned-redrawn)

1. SET THE CLAMP: maxChars defaults to $ff (no clamp) via the cps entry; cpsE takes an explicit maxChars in X. [cps: ldx #$ff; cpsE: stx w1.]
2. READ THE SOURCE LENGTH: srcLen = source[0] (8-bit). [shortm lda [src].]
3. COPY LOOP (index y from 0): for each y, if y > maxChars -> truncate (go to step 4 with the truncated length); else if y > srcLen -> done (source exhausted); else copy source[y] -> dest[y]. (y=0 copies the length byte first, then chars.) [cps1..cps3.]
4. ON TRUNCATION: write the clamped length (y-1 chars) as dest[0]. [cps4: dey/tya/sta [dest].]
5. The copy is byte-wise in 8-bit mode (shortmx), restored on exit.

## DATA MODEL
- src, dest: long pointers to pascal strings (length byte then chars).
- maxChars: the clamp (default $ff = effectively unclamped).
- the running index y (= the byte position, 0 = length byte).

## INVARIANTS
1. CLAMP TO min(srcLen, maxChars): never copy more than maxChars chars NOR more than the source has — both bounds are checked each iteration. [the two cpy compares.]
2. REWRITE THE DEST LENGTH ON TRUNCATION: if the source exceeded maxChars, the destination's length byte is set to the truncated count (maxChars), so the destination is a well-formed pstring (not a long string with a clipped body). [cps4.]
3. LENGTH BYTE COPIED AT y=0: the copy includes index 0 (the length byte) so an UN-truncated copy carries the source length intact; truncation overwrites it. [the loop starts at y=0.]
4. 8-BIT BYTE COPY: the body runs in 8-bit accumulator/index mode; the caller's mode is saved and restored. [shortmx/longmx bracket.]

## EVIDENCE
- cps: `ldx #$ff` (default max); cpsE: `stx w1` (save max).
- the loop: `cps1 sty w3/cpy w1/bcc cps2/bne cps4 (past max)/cps2 cpy w2/bcc cps3/bne cps5 (past srclen)/cps3 lda [l2],y/sta [l1],y/iny/bne cps1`.
- cps4: `dey/tya/sta [l1]` (rewrite dest length on truncation).

## PROVENANCE
GS/OS 6.0.1 AppleTalk Namer CDEV — Michael V. Stein, 1990. (c) Apple 1990-1992. occ. 1. CROSS-REF prim.io.gsos_to_pstring (format-convert sibling), prim.system.blockmove (raw move). MODE-S; no Apple code copied.

## IMPL (LAYER 2)
asm house macro `_PStrCopyClamp &dest,&src,#max` expanding to the cpsE bracket. INPUT: dest/src DP long ptrs, max in X. CLOBBERS: A/Y, the mode (restored). OUTPUT: dest = a valid pstring of min(srcLen,max).
