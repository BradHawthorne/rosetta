# prim.hi.hilite_invert_hook — CANONICAL SPEC (optional record-stored client draw-override hook)

**TAGS:** {level: hi-behavior, form: spec-only}  DOMAIN: hi/

> Owned-redrawn distillation of GS/OS 6.0.1 LineEdit InvertHook/Kludge. The reusable 'overridable visual operation' pattern: a record field holds an OPTIONAL client procedure; if zero, a default toolbox call is used; if nonzero, the client proc is invoked via a correctly-constructed long return. This is exactly the SKIN SEAM at the record level.

## ALGORITHM (language-neutral, owned-redrawn)
A visual op (here: invert a rect for selection-hilite or caret) is parameterized by an optional hook stored as a long in the record (hiliteHook / caretHook). To perform the op: push the rect pointer; load the hook long from the record. If the hook is 0 (both words), call the DEFAULT (_InvertRect) and return. If nonzero, dispatch to the client hook so the client may RTL back: push (hookAddr-1) correctly — decrement ONLY the low word and never the bank byte (a 65816 RTL never carries into the bank), high byte pushed in 8-bit mode, low word in 16-bit mode — then RTL, faking a JSL so the client routine returns via RTL to the caller.

## INVARIANTS
- A zero hook => the default toolbox op; a nonzero hook => the client op. The seam is the record field; the engine never hard-codes the visual.
- The address fed to RTL is (addr-1) but the BANK BYTE is never decremented — RTL increments only the 16-bit PC and does not wrap into the bank (the 14-May-91 DAL correction; the prior code that decremented across the bank boundary was WRONG). This is the load-bearing 65816 detail.
- The rect pointer is on the stack before the hook is consulted, so default and hook share one calling convention.
- The same hook field is used for both show and erase (inversion is its own inverse) — the caller toggles, the hook just inverts.

## EVIDENCE
InvertHook's zero-test then UseHook, the Kludge RTL-via-(addr-1, bank-intact) construction, the 14-May-91 DAL comment block documenting the bank-byte rule, the leHiliteHook/leCaretHook fields.

## PROVENANCE
GS/OS 6.0.1 le.asm — Cheryl Ewy, David A. Lyons. (c) Apple 1986-1991. occ. 1. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only; an asm trampoline on demand (the correct addr-1/bank-intact RTL dispatch). The general 'optional client draw override' is the skin-seam pattern at the record level.
