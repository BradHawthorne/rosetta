# prim.system.user_trap_vector — CANONICAL SPEC (a client-installable, install-once output trap with a synthesized JSL trampoline)

**CANONICAL PRIMITIVE:** prim.system.user_trap_vector
**TAGS:** {level: kernel, form: spec-only}  DOMAIN: system/

> Source-input distillation of the GS/OS 6.0.1 Console Driver add_trap/remove_trap CONTROL calls. Owned-redrawn. A driver exposes a hook that lets a client install its OWN routine in the driver's entry path, guarded so only one trap is live at a time, called through a fabricated JSL instruction, and cleanly removable back to the driver's own RTL. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The driver's entry begins with `trap_vector  jsl our_rtl` (where our_rtl is a bare RTL) — i.e. the first thing the driver does is a JSL to a no-op, so there is an INSTALLED VECTOR in the hot path that does nothing by default.

ADD_TRAP (CONTROL): validate the request count is exactly 4 (a long address). Read the client's routine address from the message buffer into a fabricated JSL instruction template (users_vector: a $22 opcode byte + a 4-byte address field). GUARD: compare the live trap_vector target against our_vector (the default our_rtl); if it is NOT the default, a trap is already installed -> reject (add_trap_failed=$32). Else patch trap_vector's address bytes to the client's routine. Now every driver call runs `jsl <client>` first.

REMOVE_TRAP (CONTROL): restore trap_vector to our_vector (the default no-op RTL). ALSO reset the single-character COut/KeyIn i/o vectors (SMC low/high byte splice back to COut_1/KeyIn_1) in case the trapped client changed them (DAL 11-Mar-92).

## DATA MODEL

- trap_vector: the in-path `jsl <addr>` whose address field is patched (the installable slot).
- our_vector / our_rtl: the default target (a bare RTL); the GUARD reference.
- users_vector: a fabricated JSL instruction (opcode $22 + addr) holding the client routine.
- the install-once guard = (trap_vector target == our_vector ? free : occupied).

## INVARIANTS

- INSTALL-ONCE: a second add_trap while one is live is REJECTED (the guard compares the live target to the default) — traps don't stack here.
- the default state is a live `jsl our_rtl` no-op, so the hot path is uniform (no 'is a trap installed?' branch per call — always JSL, sometimes to a no-op).
- the request count MUST be exactly 4 (a long) for install, exactly 0 for remove -> else drvr_bad_parm.
- remove restores BOTH the trap target AND the single-char COut/KeyIn vectors (a client trap may have redirected those; remove is total).
- the trampoline is a real JSL (long call) so the client routine returns with RTL into the driver — the trap is transparent to the driver's own flow.

## EVIDENCE

the_console: `trap_vector jsl our_rtl / jmp text_driver`. add_trap: count==4 check, reads [msg_ptr] into users_vector+1/+3, compares trap_vector vs our_vector (the install-once guard), patches on free / add_trap_failed on occupied. our_vector is `jsl our_rtl` / our_rtl `rtl`. remove_trap: restores our_vector, then the DAL 11-Mar-92 COut/KeyIn SMC reset. users_vector is `dc.b $22` + 4 addr bytes (the fabricated JSL).

## PROVENANCE

GS/OS 6.0.1 Console Driver (Console.aii) — Andy Stadler; Dave Lyons (11-Mar-92 COut/KeyIn reset on remove); Apple 1985-92. Owned-redrawn; no code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: a user_trap_vector install(addr)/remove() pair with the install-once guard + the synthesized-JSL slot; the client-facing sibling of patch_vector_intercept. Any hook API (a client installing an output filter on a driver surface) reuses the install-once + transparent-trampoline shape.
