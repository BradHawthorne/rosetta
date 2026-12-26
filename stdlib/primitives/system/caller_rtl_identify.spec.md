# prim.system.caller_rtl_identify — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.caller_rtl_identify`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.system.caller_rtl_identify`  {level: kernel, form: spec-only}  DOMAIN: system/

### LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** When you intercept a SHARED low-level vector (a QuickDraw cursor/region
vector) that many toolbox routines route through, and you want to act ONLY for a SPECIFIC caller, identify the
caller by its SAVED RETURN ADDRESS on the stack rather than by any passed identity. On entry the patched
vector's stack holds the caller's RTL bank+offset; compare them against KNOWN per-ROM-version constants of the
target routine's call site (the address INSIDE that ROM routine that calls the vector). Because those addresses
move between ROM revisions, select the constant set by the ROM version (queried once via the firmware ID
routine). If the caller matches the target (e.g. `_SetCursor`), take the special action (here: ABORT the
in-progress call by unwinding the stack frame, clearing the busy flag, and returning success without doing the
work); otherwise chain to the original vector unchanged.

**DATA MODEL.** The patched vector's stack: {pushed A, caller RTL bank @5,s, caller RTL offset @3,s}. Per-ROM
constants: ROM01 `_SetCursor` RTL = $3D9E (bank $FE), ROM03 = $50A3. `ROMVersion` (from `_FWEntry IDROUTINE
$FE1F`). The abort path: adc #5 to TCS past A+RTL, plp/pld restore, `jsl DECBUSYFLAG` ($E10068), slide the
remaining RTL addrs past the input long, clc + a=0 return.

**INVARIANTS.**
- Match BOTH the caller bank (must be the ROM bank $FE) AND the per-ROM-version offset — an offset alone is
  ambiguous across banks.
- The ROM-version constant set is selected ONCE (the ROM version is queried at install, not per call).
- The abort path must restore the busy flag (DECBUSYFLAG) the aborted ROM routine had set, or the toolbox wedges.
- Non-matching callers chain to the saved original vector with NO observable change (additive).

**EVIDENCE.** `Mouse.a` `MyUnDrawCursor` (`lda 5,s; cmp #$00FE` caller bank; ROMVersion branch; `lda 3,s; cmp
#rtlAddrROM01/03` caller RTL; abort: SmartApp flag, `adc #5;tcs`, plp/pld, `jsl >DECBUSYFLAG`, slide RTLs, clc).
`GetROMVersion` (`_FWEntry IDROUTINE $FE1F`). `InstallPatch` saves ROMVersion. `Key.equ`/`Mouse.a` DECBUSYFLAG
=$E10068, IDROUTINE=$FE1F, the rtlAddrROM01/03 constants.

**PROVENANCE.** GS/OS 6.0.1 Video Keyboard `Mouse.a` `MyUnDrawCursor`/`GetROMVersion` — Don J. Brady, Apple
1989-92. occ. 1.

## PROVENANCE
GS/OS 6.0.1 aug.videokeyboard (owned-redrawn, no Apple code copied). occ. 1.
