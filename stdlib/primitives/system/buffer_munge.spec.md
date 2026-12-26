# prim.system.buffer_munge — CANONICAL SPEC (in-place find/replace-in-buffer with pad/truncate accounting)

**CANONICAL PRIMITIVE:** `prim.system.buffer_munge`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Misc Toolset Munger (Eagle I. Berns, 1986).
> Owned-redrawn. The general buffer surgery primitive: search a destination buffer for a target byte
> string and replace it with a replacement string IN PLACE, computing and returning the net size
> change (truncation or pad). The four degenerate parameterizations (target=0, targLen=0, repl=0,
> replLen=0) make ONE routine do search / insert / skip / delete. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Munger(destPtr VAR, destLen VAR, targPtr, targLen, replPtr, replLen, pad VAR): scan the destination
buffer [destPtr, destLen) for the first occurrence of the target string [targPtr, targLen). On a match
(or the special prefix case), replace the matched span with the replacement string [replPtr, replLen),
shifting the buffer tail to accommodate the size delta, and PAD the freed/needed space with the pad
character. Returns: the routine's result is NEGATIVE if the target was not found; `pad` (VAR) returns
the NET effect (negative if data was truncated, positive if blanks were padded in); destPtr is advanced
to one past the replacement; destLen is reduced by the data passed over.

Four degenerate modes from one routine (the parameterization is the technique):
- targPtr == 0 : DON'T search — replace the substring of length targLen at the cursor directly.
- targLen == 0 : INSERT replPtr's string at destPtr (nothing matched, just splice in).
- replPtr == 0 : SKIP — advance destPtr past the target's string without replacing.
- replLen == 0 (replPtr != 0) : DELETE the target's string (replace with empty).

A special partial-match rule: if the destination's ENTIRE remaining string is a PREFIX of the target,
the whole destination is replaced with the replacement (so a streamed/clipped buffer still replaces).
Lengths are pre-clamped (replLen/targLen clamped to destLen) so the operation never runs off the buffer.

## DATA MODEL

- dest: a mutable byte buffer (destPtr VAR + destLen VAR, both updated on return).
- target/replacement: ptr+len pairs (any of which may be 0 to select a mode).
- pad: VAR — in = the fill character; out = the signed net size change (truncate<0 / pad>0).
- result: signed — <0 means target not found.

## INVARIANTS

- ONE routine realizes search/insert/skip/delete by the 0-valued parameter combinations — the modes are
  parameters, not separate code paths (the canonical 'overloaded by null args' toolbox idiom).
- lengths are pre-clamped to destLen so no operation overruns the buffer (replLen/targLen capped).
- the result sign carries found/not-found; the pad VAR carries the signed net delta — two distinct
  out-of-band signals from one call.
- the whole-dest-is-a-target-prefix special case still replaces (so partial/streamed buffers compose).
- on exit the carry is cleared and A is zeroed (the 5-Mar-87 SEG fix — a clean success convention).
- destPtr/destLen are VARs advanced past the replacement so repeated calls walk the buffer.

## EVIDENCE

misc.tools.asm MUNGER: the `CMP REPLLEN / BGE MLBZ / STA REPLLEN` + `CMP TARGLEN` length pre-clamp; the
`LDA TARGPTR / TAX / ... IF ZERO - SPECIAL CASE - INSERT` mode dispatch; the documented header block
enumerating the four (targPtr=0 / targLen=0 / replPtr=0 / replLen=0) modes + the prefix special case;
the pad-VAR net-effect return; the `LDA #0 / CLC / RTL` clean exit (5-Mar-87 SEG). EIB 1-Jan-86; the
1-Aug-86 targptr=0 and 2-Aug-86 delete (replLen=0) fixes attach.

## PROVENANCE

GS/OS 6.0.1 Misc Toolset misc.tools.asm Munger — Eagle I. Berns (EIB, 1-Jan-86), Steven Glass (SEG,
clean-exit 5-Mar-87). (C) Apple 1986-1987. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the overloaded-by-null-args buffer surgery {search/insert/skip/delete} with signed net-delta
accounting. Reusable for general text/resource munging; folds with the Mac toolbox Munger of the same name.
