# prim.io.priority_token_mutex - CANONICAL SPEC (structural / cooperating-priority lock between an allocator and a service IRQ)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Three routines mutate a shared pool of per-resource state and can interrupt each other: an ALLOCATOR (may run from any context, including an IRQ), a SERVICE routine (the periodic IRQ that updates every live resource), and a TRIGGER (which activates a resource, possibly itself from an IRQ). Rather than disable interrupts across the (long) service of every resource, they cooperate through the SAME priority byte the allocator already reads -- a single shared field doing double duty as the steal-rank AND the lock:

- The ALLOCATOR refuses to take ANY resource whose priority is at or above a SACRED threshold (here 128). So a resource 'parked' in the sacred band is invisible to allocation.
- The SERVICE routine, for each resource it is about to mutate, SAVES the resource's real priority and writes the sacred max (255) into the slot, does its (interruptible) work, then RESTORES the saved priority. While it holds the slot at 255, neither the allocator nor a re-entrant trigger can steal or re-activate that exact resource.
- The TRIGGER does the same raise-to-255 around its activation, AND refuses to act on a resource already at 255 (returning a 'try again' error) -- so if the service is mid-update on the very resource being triggered, the trigger backs off rather than corrupting half-updated state.
- A separate single BUSY flag guards the SERVICE routine against re-entering ITSELF (a second timer tick arriving before the first finished): set on entry, checked on entry (bail if set), cleared on exit -- a classic test-and-set re-entry guard, IRQ-bracketed.

The net effect: the only IRQ-disabled critical sections are the tiny save-priority/write-255 and restore-priority pokes; the long per-resource work runs with interrupts ENABLED but is still safe, because the 255 token excludes the two routines that could conflict on that resource.

## DATA MODEL
- the shared per-resource priority byte (0=free, 1..127=busy/stealable, >=128=locked/sacred) -- reused from priority_voice_steal.
- the SACRED threshold (128) and the LOCK value (255).
- a single BUSY flag for the service routine's self-re-entry guard.
- the saved-priority temporary (on the stack during each resource's service).

## INVARIANTS
- ONE FIELD, TWO ROLES: the priority byte is both the steal-rank and the lock token; there is no separate lock word. 255 = held, < 128 = available to steal/age, 128..254 = reserved sacred band.
- RAISE-BEFORE-TOUCH, RESTORE-AFTER: every routine that mutates a resource raises it to 255 FIRST (IRQ-masked for the poke) and restores the real priority LAST; a path that mutates without raising can be stolen mid-update.
- THE TRIGGER BACKS OFF ON A LOCKED SLOT: activating a resource already at 255 returns a retryable error rather than proceeding -- the documented 'NoteOn a gen already being updated: returns an error, try again' contract. Never block-spin (an IRQ context cannot wait).
- SELF-RE-ENTRY GUARD IS SEPARATE: the service routine's BUSY flag protects it from a second tick re-entering the WHOLE walk; the 255 token protects an individual resource. Both are needed (one is per-engine, one is per-resource).
- ALLOC NEVER AGES OR STEALS THE SACRED BAND: the allocator's scan skips >=128 for BOTH stealing and aging, so a locked resource's saved priority is not corrupted by an interleaved allocation.
- TINY MASKED SECTIONS ONLY: the only sei/cli brackets are around the priority poke + restore; the expensive per-resource work (envelope, pitch, hardware program) runs with IRQ enabled.

## EVIDENCE
Update.aii's header comments specify the protocol verbatim ('AllocGen runs with interrupts disabled... it will never take a gen with a priority over 127. When NoteOn or Update are munging with a gen, they raise its priority to 255'). The loop saves old priority (`sta 2,s`), writes 255 (`lda #255 / sta |0,y`), services with IRQ restored (`plp`), restores (`pla / sta |0,y`). NoteOn raises 255 before touching the GCB and restores at exit; it (and the doc) note the already-on retryable error. The busy_bit (`ora #busy_bit / sta myflags` on entry, `and #255-busy_bit` on exit, `beq not_runnin / rtl` re-entry bail) is the self-guard. alloc.aii's `bmi sacred` skip is the cooperating half.

## PROVENANCE
GS/OS 6.0.1 Note Synthesizer Tool #25 Update.aii + NoteOn.aii + alloc.aii (the priority-token + busy-flag mutual exclusion) - Gus Andrade, J. William Mauchly (1986-87); (c) Apple 1986-1991. occ. 1. Behavior understanding; no Apple code copied. Pairs with prim.io.priority_voice_steal; sibling of prim.system.reentrant_dp_save (a different re-entrancy mechanism).
