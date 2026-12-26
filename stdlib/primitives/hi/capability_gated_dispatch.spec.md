# prim.hi.capability_gated_dispatch - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A caller drives a callee through a fixed set of optional notifications. The callee DECLARES, once, a CAPABILITY BITMASK saying which notifications it cares about (one bit per message). Before EACH notification the caller tests the corresponding bit and SKIPS the call entirely if the bit is clear:
    lda capabilityMask
    and #wantThisMessage
    beq @skip
    <marshal (result, message, data1, data2); call>
  @skip
This is the inverse selectivity of a dispatch TABLE: a table picks WHICH handler to run for a message that always arrives; capability-gating picks WHETHER a message arrives at all, by the receiver's prior opt-in. The win is FORWARD COMPATIBILITY + COST: (a) a new message is added with a new bit; receivers built before it have the bit clear, so they silently never see it (additive, non-breaking); (b) a receiver that ignores a class of events pays nothing (no call, no entry/exit) - the gate is a 3-instruction test.
The bitmask is read LIVE (re-loaded for the currently-active receiver before the gate), never cached across receivers - because one caller may drive many receivers with different masks.

## DATA MODEL
- capabilityMask: a word, one bit per message (here the wantXXX bits; the bit value need not equal the message code - it is a separate, parallel bit assignment).
- the message marshalling is uniform across all gates (the same (result,message,data1,data2) frame); only the data1/data2 contents differ per message.
- a special variant: some bits gate a POST-action rather than a forward call (updateSSFromBRAM gates a ToBRAMSetup AFTER a hit; wantEdit gates translating an edit keystroke into a SystemEdit/EditCDEV) - same test, different consequent.

## INVARIANTS
1. DEFAULT-OFF: a clear bit means 'do not deliver' - a receiver that declares nothing receives nothing (so the protocol can grow without touching old receivers).
2. LIVE-MASK: the mask is re-read for the active receiver before each gate; a stale mask is a defect (the 20-Aug-91 'always use the CORRECT flags word' bug).
3. THE GATE IS SIDE-EFFECT-FREE on a miss: a skipped message leaves no trace (no partial marshalling) - the `beq @skip` precedes the push sequence.
4. BIT<->MESSAGE is a fixed parallel assignment, not an identity: wantInit($0008) gates InitCDEV(message 4); the binding is a table, frozen-additive.

## EVIDENCE
- CtlPanel.aii: `lda theFlags; and #wantEvents; beq @didEvent` (EventsCDEV), `and #wantHit; beq @didHit` (HitCDEV), `and #wantInit; beq @didInit` (InitCDEV), `and #wantMachine; beq @didMachine` (MachineCDEV), `and #wantEdit; beq @notMe` (SimulateEditEvents), `and #updateSSFromBRAM; beq @didBRAM` (the post-hit BRAM setup).
- cdev.h: the wantXXX bit assignment (parallel to but distinct from the message codes).

## PROVENANCE
- Source: GS/OS 6.0.1 - A.U.G/CtlPanel/CtlPanelNDA/CtlPanel.aii (the gates), cdev.h (the bitmask).
- Authors: David A. Lyons; bitmask by Michael V. Stein. (c) Apple 1990-1993.
- Leg / piece: GS/OS leg . aug.ctlpanel.core . occ.1 (6 gate sites)
- Owned-redrawn: re-authored; no Apple code copied.
