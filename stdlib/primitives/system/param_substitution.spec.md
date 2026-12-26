# prim.system.param_substitution - CANONICAL SPEC (structural / string-transform)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/ (string transform; consider a text/ subfolder)

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A two-call template-string mechanism: a small SET of substitution REGISTERS is filled out-of-band (ParamText), then any draw-time string is EXPANDED by copying it to a fresh buffer with each escape token replaced by the current register value (InsertParamString). It is the runtime string-interpolation primitive for UI text.

Set (ParamText): 4 long pointers param0..param3 map to 4 DP registers ParamString0..3. A NIL (zero) pointer means 'leave this register unchanged' (selective update); a non-nil pointer replaces the register. (Walk the 4 params high-to-low; copy only the non-nil ones.)

Expand (InsertParamString): scan the source pascal-string; on the escape lead-byte '^' followed by a digit 0..3, splice in the corresponding register's pascal string (skipping a zero-LENGTH register cleanly = no garbage); any other byte (including a '^' not followed by 0..3, or '^' as the final byte) copies through verbatim. The destination is a GROWABLE buffer: start at 520 bytes, and whenever the running length crosses a 256-byte tile boundary, HUnlock / SetHandleSize(+256) / HLock / re-deref and continue - so arbitrarily long expansions never overflow. On allocation failure, fall back to returning the ORIGINAL string unchanged (additive, never fatal).

## DATA MODEL
- 4 substitution registers (long ptrs to pascal strings), stored in tool DP at ParamString0 (+4 each).
- escape grammar: '^' + ASCII '0'..'3'; high bit of source chars is masked for the test (7-bit compare) but the ORIGINAL byte is copied (preserves Mouse-text/high-ASCII).
- destination = a Memory Manager handle, locked+dereferenced, grown in 256-byte steps; the caller disposes it after drawing.

## INVARIANTS
- Selective set: a nil param pointer leaves that register's prior value intact (callers commonly set one of four).
- A zero-length register expands to NOTHING - no length byte, no spurious chars (the 7-26-88 + 5-9-88 HY garbage-byte fixes: do not emit two garbage bytes for an empty register, and do not over-increment DestLen when ^n is the final source char).
- Non-token text is byte-exact (a lone '^' or '^x' with x not 0..3 is literal).
- The destination length is the true expanded length (length = maxoffset+1); the buffer grows before it is overrun, never after.
- Graceful degradation: if the buffer can't be allocated, return the source verbatim (the drawn text is un-substituted but never crashes).

## EVIDENCE
InsertParamString (DText.asm) tests '^' (cmp #'^' after and #$7F), then '0'..'3' (sbc #'0', bmi/cmp #4), splices ParamString[n] from DP, and grows the handle in 256-byte tiles (DestLenBase + 256 reanchoring). ParamText copies only non-nil of the 4 params into ParamString0..3. The dated fixes (7-26-88 zero-length, 5-9-88 trailing-^n, 5-16-88 d4) are the source-grounded edge-case invariants.

## PROVENANCE
GS/OS 6.0.1 Dialog Manager v3.3 DText.asm - Jean-Charles Mourey, Harry Yee, Steven Glass; (c) Apple 1986-1993. occ. 1. Behavior understanding; no Apple code copied.
