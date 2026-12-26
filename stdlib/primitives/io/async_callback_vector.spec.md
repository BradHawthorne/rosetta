# prim.io.async_callback_vector — CANONICAL SPEC (register-callbacks-then-be-called async notification with context-save)

**CANONICAL PRIMITIVE:** `prim.io.async_callback_vector`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 .AFPn driver PFI vectors. Owned-redrawn.

## ALGORITHM (language-neutral)

An event-driven driver registers its interest with the protocol stack at startup by passing a vector table (one entry-point per event class) via a SetVectors command; it passes NIL vectors at shutdown to deregister. The stack invokes a registered callback asynchronously when the event occurs, calling via JSL with the event payload pointed to by X/Y and the stack's OWN direct page + data bank in effect. Because the callback runs in the stack's context, it must first establish its own program bank (phk/plb) and PRESERVE the stack's zero-page bytes it will use (push, use, pull) so the stack's state is untouched on return (rtl). The callbacks translate protocol events into driver state: MountVol claims a free DIB and marks it online; UnMountVol finds the matching DIB (by session ref + Pascal-length-correct name compare) and marks it offline; Attention posts a user message via the system signal path.

## DATA MODEL

SetVectors block = { db sync; db $37(FISetVectors); dw result; db $40(GS/OS active); dl mountVec; dl unMountVec; dl attentionVec; dl 0; dl 0 }. Event payload (Mount/UnMount): { b sessionRef; b unit; PString[28] volName; w volID; PString[32] server; PString[33] zone }. Callback entry contract: X=ptrLo, Y=ptrHi, D=stack DP, B=stack bank; exit via RTL with state preserved.

## INVARIANTS

- register at startup, DEREGISTER (NIL vectors) at the LAST shutdown — symmetric, gated by the same start_flag as DIB init.
- the callback runs in the STACK's context: it MUST save/restore the stack's direct page (the pei/pull dance) and set its own bank; a leak corrupts the stack.
- exit via RTL (long), not RTS — the stack called via JSL across banks.
- UnMount name match uses the PASCAL length byte, not a fixed-width buffer compare (6-Mar-93 JCM fix: a longer stale name caused false non-matches under EtherTalk).
- the event payload layout is the contract shared with the stack.

## EVIDENCE

Others.aii registers SetPFIVecs (00,$37,...,VMountVol,VUnMountVol,VAttention) at startup and a NIL SetPFIVecs at last shutdown; VMountVol/VUnMountVol/VAttention open with phb/php/phk/plb + pei <Work1.. and close with the matching pulls + plp/plb/rtl. The 6-Mar-93 JCM comment documents the Pascal-length compare. Attention posts via the signal system service ($01FC88).

## PROVENANCE

GS/OS 6.0.1 .AFPn driver PFI vectors (FISetVectors $37) — TGH (original PFI 08/04/88), MSD (27-Sep-91 message-buffer overrun fix), JCM (6-Mar-93 Pascal-length unmount compare). occ. 3. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

c: a register_event_vectors(stack, {onMount,onUnmount,onAttention}) + __saveds callback shims that establish context, marshal the payload, and dispatch. The context-save shim is the load-bearing part.

---
