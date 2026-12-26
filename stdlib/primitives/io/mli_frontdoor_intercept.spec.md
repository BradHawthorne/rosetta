# prim.io.mli_frontdoor_intercept — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.mli_frontdoor_intercept`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** To make a network filing system appear as ordinary ProDOS-8 devices, the
driver interposes the ProDOS-8 MLI front door. At OS-switch time (into P8) it saves the existing `$BF01`
ProDOS-vector and replaces it with `(ourPreDispatch - 1)` (a JSL-style "return address" form). On every MLI
call the pre-dispatch (1) reads the call's return address off the stack, +1 to point at the command byte,
(2) reads the command #, masks it, and compares against the AppleTalk command marker ($42); a match jumps
straight into the AppleTalk RamDispatch (skipping local ProDOS). For non-$42 calls it (3) sets the MLIACTIVE
flag (re-entrancy guard, $00BF9B), gives PFI first refusal via `pfivec` (callpfi `jml >pfivec`; the V bit
means "PFI did not want it"), and on PFI-pass sets V to chain to local ProDOS. The Cn-firmware jump target
($C7AE/$C2AE/$C1AE) is selected by ROM version (0/1 vs 03) × AppleTalk slot.

**DATA MODEL.** `$BF01` ProDOS vector (3-byte, return-1 convention); `$BF31/$BF32` device count/table;
`MLIACTIVE`=$00BF9B re-entrancy flag; `pfivec` (a `jml >dispatch_pfi` filled at PFI install; zero = PFI not
installed); the AppleTalk command marker $42; `CnProDOS` = the slot/ROM-selected $Cn pre-dispatch entry.
V-flag = "not handled, fall through to local ProDOS".

**INVARIANTS.**
- The intercept points the ProDOS vector at `entry-1` (the ProDOS return-address convention) — off-by-one is
  the calling contract, not a bug.
- MLIACTIVE is set across the PFI/local dispatch and cleared on every exit path (re-entrancy guard); it is
  managed under `sei` (an interrupt mid-flag corrupts re-entry state).
- The $42 AppleTalk command short-circuits to RamDispatch BEFORE the MLIACTIVE/PFI path (AppleTalk owns $42).
- `pfivec` zero = PFI absent → let local ProDOS handle it (graceful additive: the intercept is inert until PFI
  installs). The V-bit protocol (`bvs notus`) lets PFI decline a call it doesn't own.
- The Cn pre-dispatch target is ROM×slot-dependent ($C7AE ROM0/1; $C2AE/$C1AE ROM03 slot 2/1) — the firmware
  entry must match the live machine.

**EVIDENCE.** ATStart `NewProdos`: `lda 6,s / inc a / tax / lda >0,x / and #$ff / cmp #$42 / beq Us`; the
MLIACTIVE set/clear bracket; `callpfi jml >pfivec` + `bvs notus`; `DoneROMCheck` selects $C7AE/$C2AE/$C1AE.
The `switchcode` reconfigures `$BF01`+naming on each P8/P16/GSOS switch.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
