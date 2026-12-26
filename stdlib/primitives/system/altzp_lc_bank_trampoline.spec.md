# prim.system.altzp_lc_bank_trampoline — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.altzp_lc_bank_trampoline`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** On the IIgs, when an application runs out of auxiliary memory with the ALTZP
soft-switch set, the bank-$E1 language-card area is mapped on top of the bank-$E0 language-card area. Code
resident in the $E0 LC area is then UN-reachable: a call to it lands on whatever is at the same offset in
$E1. The fix is a small trampoline placed in LOW $E1 ($E1/12xx — below the overlap) that, on every entry that
may be reached under ALTZP (an interrupt-time packet dispatch or a printing call), FIRST saves the machine
state and switches the correct banks in, THEN reaches the real handler. The invariant: any code path that can
be entered while ALTZP is active and that must touch $E0-LC-resident code must funnel through a low-$E1
state-correcting trampoline; and a caller of the AppleTalk dispatcher must use the MAIN stack (never ALTZP).

**DATA MODEL.** the trampoline lives at a fixed low-$E1 address (below the LC overlap window). State saved =
the soft-switch/bank state (statereg, lcbank2 selection). The contract: "anyone calling the AppleTalk
dispatcher directly is calling with the main stack in use (CAN'T USE ALTZP WHEN CALLING ATALK DIRECTLY)".

**INVARIANTS.**
- The trampoline MUST be below the $E1 LC overlap window (low $E1/12xx) so it is reachable regardless of ALTZP.
- It saves machine state and selects the correct LC bank BEFORE calling the real ($E0-resident) routine, and
  restores on return.
- Direct AppleTalk-dispatcher callers must run on the MAIN stack — ALTZP-stack callers are a contract
  violation (the dispatcher dereferences main-stack-relative).
- This is a ROM-bug workaround (rev 0 & 1; no room to patch the ROM) — the trampoline is the RAM substitute.

**EVIDENCE.** RPM header NOTE (verbatim): the ALTZP $E1-on-$E0 overlap description + "we must have some code
in lower memory $e1/12xx that first saves the machine state and makes sure the proper bank stuff is switched
in ... whenever we dispatch a packet during interrupts and whenever someone makes a printing call through RPM"
+ "CAN'T USE ALTZP WHEN CALLING ATALK DIRECTLY".

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
