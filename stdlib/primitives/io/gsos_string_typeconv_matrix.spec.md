# prim.io.gsos_string_typeconv_matrix — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.gsos_string_typeconv_matrix`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.gsos_string_typeconv_matrix - CANONICAL SPEC (the GS/OS 4-format string library: coerce/convert/copy + dynamic GStr + string ops)

**CANONICAL PRIMITIVE:** prim.io.gsos_string_typeconv_matrix
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> Distillation of the GS/OS String Package (GString.lib, Jay Schaffer/Ron Lichty after Jim Merritt's Pascal/Modula-2 defs). Owned-redrawn. A complete library that bridges the four GS/OS-era string representations and provides dynamic-allocation + primitive string operations over the GS/OS form. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Four string representations coexist in the GS/OS world; the library is the bridge + the operation set:

- GStr (a GS/OS dynamic string): a buffer {bufferSize:word, length:word, chars[]} - a 4-byte-overhead, length-counted, growable form (the library's native type).
- C1Input (a GS/OS class-1 input string): {length:word, chars[]} - the OS-call input form.
- PStr (a Pascal string): {length:byte, chars[]} (max 255) - the classic toolbox form.
- CStr (a C string): null-terminated chars[].

1. TYPE-CONVERSION MATRIX. A routine for (almost) every ordered pair {GStr,C1Input,PStr,CStr} x {GStr,C1Input,PStr,CStr}: PStrToGStr, PStrToC1Inp, PStrToCStr, CStrToGStr, ..., C1InpToGStr, GStrToGStr (copy), GStrToC1Inp, GStrToPStr, GStrToCStr, plus AS-coercions (GStrAsC1Inp, GStrAsCStr - reinterpret-in-place vs copy). Each handles length-prefix add/remove, null-terminate add/remove, and the >255 / buffer-overflow error ($0004/$0005).
2. DYNAMIC GStr SUPPORT. GStrNew (allocate a locked buffer of a given/default max via NewHandle, owner-ID'd), GStrDispose (FindHandle + DisposeHandle), GStrResize (SetHandleSize preserving the attrLocked bit).
3. PRIMITIVE OPS over GStr: GStrPos/GStrPosInx (substring search from an index, a min-bounded scan), GStrCompare/GStrCompareNoCase, GStrInsert/GStrDelete (length-correct splice), GStrCopy/GStrConcat, GStrLength/GStrMaxLength.
4. ADVANCED OPS: GStrReplace, GStrCapitalize, GStrRemoveBlanks/TrimBlanks, GStrRemovePunctuation.

Every routine reports through a single GStrErrorCode record; the library is a clean reusable unit (it ships its own copyright GStr).

## DATA MODEL

- GStr buffer: {bufferSize:word @0, length:word @2, chars[] @4}; GStrOverhead=4; GStrDefMaxInx=1023.
- C1Input {length:word, chars}; PStr {length:byte<=255, chars}; CStr {chars, NUL}.
- GStrErrorCode: NoError($0)/BufferError($4, overflow or PStr>255)/SrcBufError($5, src buffer < overhead).

## INVARIANTS

- a conversion to PStr fails ($0004) if the source exceeds 255 chars (the PStr length-byte limit).
- a conversion into a GStr fails ($0004) if the target buffer (bufferSize - overhead) cannot hold the source.
- GStrResize preserves the attrLocked attribute bit (a documented bug-fix: don't clear everything).
- GStrNew sizes the handle WITHOUT sign-extending a >32K length to a long (a documented bug-fix).
- AS-coercions (GStrAs*) reinterpret in place (no copy); To-conversions copy into a distinct target.
- substring search returns 'not found' correctly at the boundary (a documented GStrPosInx fix).

## EVIDENCE

GString.lib: the full Proc Export list (the 4x4-ish conversion matrix + the housekeeping + the primitive + advanced ops); the GStr buffer record (bufferSize/length/chars + GStrOverhead=4); the GStrErrorCode codes; the revision history's documented fixes (GStrResize attrLocked preserve 08-Feb-90, GStrNew >32K sign-extend 17-Jan-91, GStrPosInx no-match + GStrDelete off-by-one 13-Sep-89); GStrPosInx's local-DP min-bounded scan.

## PROVENANCE

GS/OS 6.0.1 Installer GString.lib (the GS/OS String Package) - Jay Schaffer, Ron Lichty, after Jim Merritt's Pascal/Modula-2 definitions. (C) Apple 1989-1990. No Apple code copied.

## IMPL (LAYER 2) - ON DEMAND

spec-only: the 4-format model + the conversion/op contracts are frozen. A host-code string layer instantiates the matrix (or a subset) with the same overflow/lock-preserve invariants.
