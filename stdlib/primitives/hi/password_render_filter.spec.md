# prim.hi.password_render_filter — CANONICAL SPEC (privacy mask-glyph render/measure substitution)

**TAGS:** {level: hi-behavior, form: spec-only}  DOMAIN: hi/

> MODE-S distillation of GS/OS 6.0.1 LineEdit DrawThisText/MeasureThisText. Owned-redrawn. The render/measure indirection that makes a field a PASSWORD field: every glyph is drawn AND measured as a repeated mask character, while the underlying buffer is untouched.

## ALGORITHM (language-neutral, owned-redrawn)
All text rendering and width measurement in LineEdit funnel through two routines (DrawThisText/MeasureThisText) instead of calling DrawText/TextWidth directly. Each consults the record's pwChar field:
- pwChar==0 (plaintext): tail-call the real DrawText / TextWidth (through the toolbox glue entry $E10004) on the actual buffer.
- pwChar!=0 (password): build a transient run of N copies of the mask glyph on the STACK (N = the requested length), DrawText/TextWidth THAT run, then pop it. The buffer is never exposed; the visible/measured text is N identical mask glyphs.
The stack run is built by PushCharOnStack (push the mask byte N times in 8-bit mode) and removed by PullCharOffStack (pop N bytes), with the RTL return address shuffled up over the consumed area on exit.

## INVARIANTS
- The underlying char buffer is NEVER modified by the password path — only the rendered/measured glyphs are substituted (so selection, cut/copy semantics still operate on real chars; copy of a password field copies the real text, by design of where the filter sits).
- N (the substituted run length) equals the real measured/drawn length, so caret/selection geometry over a password field is consistent with a plaintext field of the same length (FindPoint/GetSelRect still work).
- pwChar default is the symbolic defaultPWChar ($D7 hollow diamond, 6.0.1) when the template gives $0000 with the password flag; $FFFF in the template means explicitly-not-a-password.
- Because measure and draw use the SAME substitution, the field's width math (scroll, justification, FindPoint binary search) is self-consistent — a divergence between drawn and measured glyphs would break hit-testing.

## EVIDENCE
DrawThisText/MeasureThisText pwChar branch, the $E10004 glue tail-call for plaintext, PushCharOnStack/PullCharOffStack stack-run build/teardown, the defaultPWChar equate and the $FFFF not-password rule.

## PROVENANCE
GS/OS 6.0.1 le.asm — Cheryl Ewy, David A. Lyons. (c) Apple 1986-1991. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only; a draw/measure shim on demand (one glyph-substitution gate in front of DrawText/TextWidth).
