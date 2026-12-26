# prim.math.softfloat_engine - CANONICAL SPEC (the IEEE extended-precision software floating-point CORE)

**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `math/`

> THE SANE engine: a one-entry/one-exit software floating-point coprocessor on the 65816. A caller pushes an
> OPWORD + operand pointers; the engine UNPACKS each operand from its external format into a canonical wide
> internal form on a private zero-page 'register file' (A,B,C), performs the op, ROUNDS+PACKS the result back
> to the destination format, and returns. Owned-redrawn from the understood algorithm; no byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The engine is a **canonicalize -> operate -> round/pack** pipeline around a private register file:

1. **OPWORD** (16 bits, dddd-ssss-000o-oooo): bits 0..4 = opcode; bits 8..10 = source external format; bits
   12..14 = destination external format. Even opcodes are ARITHMETIC (add/sub/mul/div/cmp/cpx/rem/z2x/x2z/sqrt/
   rti/tti/scalb/logb/class/next); odd opcodes are NON-arithmetic env/sign ops (setEnv/getEnv/setHV/getHV/D2B/
   B2D/neg/abs/cpySgn/setXcp/procIn/procX/testX). A two-arm dispatch (table1 arith, table2 non-arith) is reached
   by pha;rts to (addr-1).
2. **REGISTER FILE** (zero page, oequs): three operand slots A,B,C each = {tag:word, sign:word, expn:long,
   lgth:word, Frct[26 bytes]}. tag classifies: 0=normal,1=denormal,-1=zero,-2=Inf,-3=quiet-NaN,-4=signaling-NaN.
   sign 0=+,1=-. expn = UNBIASED exponent (2's-complement long). lgth = significant fraction length in bytes.
   Frct is a big-endian-word significand with the binary point after the leading bit.
3. **TWO-ENGINE bond** (CallEl/CallFp in sane.macros, Clayton/PassClayton re-entry): the FP engine and the
   Elementary engine share ONE register file + ONE entry/exit. An elem op enters via Clayton (skips the bank/DP
   setup the FP front did), calls back into FP arithmetic via Call_Fp, and still exits through the single FP back
   end (XitFP/TrpHd1) so 'SANE looks like a one-entry, one-exit piece of code' (halt-mechanism invariant).
4. **EXIT** (XitFP): result/status staged in pendingX/pendingY; original DP/DBR/3-byte RTL restored from zp;
   busy-flag decremented (DecBusyFlg); rtl.

## DATA MODEL

External formats (lastW/StkBtWd/MaxShft tables, indexed by format*2): Ext(80b/10B), Dbl(64b/8B), Sgl(32b/4B),
Lng(32b int), Int(16b), Comp(64b BCD-ish), q/qq (scaled-integer intermediates). The format tables drive
unpack/pack width, the sticky-bit budget (StkBtWd), and the max shift count (MaxShft).

## INVARIANTS

- **Single entry / single exit.** Every call (FP or Elem) enters the canonical front (busy-flag++, DP/DBR saved)
  and leaves through XitFP (busy-flag--, DP/DBR restored). Re-entrancy via the busy flag.
- **Canonical form is total.** EVERY external value maps to exactly one {tag,sign,expn,lgth,Frct}; zeros,
  denormals, infinities and both NaN flavors have explicit tags; no operation sees an unclassified operand.
- **Opcode parity selects the dispatch arm.** Odd=non-arith(table2), even=arith(table1); decode masks #$1f.
- **Destination format is honored at PACK, not at compute.** Compute is at extended width; narrowing (rounding +
  overflow) happens once, in pck/ck4URO.
- **NaN-code corrections (12 Dec 88, Kenton Hanson)** are load-bearing: NaNComp ($4014)/NaNZero ($4015) were
  wrong before; large-comp->extended conversion and FP-NaN->Comp-NaN signaling were fixed.

## EVIDENCE

SaneCallTable exports the 10-entry toolset FPT (BootInit/Startup/Shutdown/Version/Reset/Status/.../FP816/DecStr/
Elems816). The oequs DP map is internally consistent (atag+30=FrctA, FrctB=FrctA+26, FrctC=FrctA+52, len=
FrctA+78). Dated header fixes = the regression corpus. Cross-checked vs the IEEE-754 extended model + the Apple
Numerics (SANE) manual. The Elementary engine calling back through Call_Fp/Call_El proves the shared-register
two-engine bond.

## IMPL (LAYER 2)

## IMPL (LAYER-2)

`form: spec-only`. A faithful re-impl is a large asm module (the FP816 engine). The canonical SPEC + the member
primitives are the deliverable; a callable asm artifact is filled on demand when a native
SANE replacement is needed.

## PROVENANCE
GS/OS 6.0.1 tb.sane (owned-redrawn, no Apple code copied). occ. 1.
