# prim.io.recharge_refill_callback -- CANONICAL SPEC (a caller-registered producer vector invoked on output-queue underflow, via a stack-reorder RTL trampoline)

**CANONICAL PRIMITIVE:** prim.io.recharge_refill_callback
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Serial Firmware background-print recharge (serialdrvr.aii Recharge/FPlusR/ATDeQ). Owned-redrawn. The mechanism by which a long background transfer keeps feeding: when the output queue drains empty AND a 'background printing' mode is active, the firmware calls a vector the APPLICATION registered, which refills the queue from the app's source and returns a new data length; the call is staged through a stack-reorder so a stored 3-byte address can be RTL'd to. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The app starts a background print (the BGPRINT extended call): it sets the buffering + BRP (background-recharge-print) mode bits, stores a 3-byte RECHARGE ADDRESS (RchgAdr1 / RchgAdr2 per port) and an initial data length (as the queue tail), and enables interrupts.

When the Tx ISR (or a foreground dequeue) finds the output queue empty (DeQueue underflow) AND the BRP bit is set, it calls FPlusR:
1. Flush the output queue (reset head/tail).
2. Invoke Recharge: the stored RchgAdr is one greater than the desired RTL target (RTL adds 1), so Recharge pushes the bytes of (RchgAdr - 1) in the right order -- but because they land on the stack in the WRONG order for an RTL, it then does a PLX/PLY/PLA + PHX/PHY/PHA reorder so the RTL vectors to the app's recharge routine. MSlot is preserved across the call (the app may make a serial call that slams MSlot).
3. The app's recharge routine refills the source / returns a new length; that length is stored as the new queue tail. If the new length is 0, the BRP bit is cleared (background printing ends).
4. If a new length was supplied, a 'virtual transmit interrupt' re-loops the Tx path to start sending the refilled data.

ATDeQ is the AppleTalk variant: AppleTalk JSLs in to pull a background char; it dequeues, and on underflow does the same FPlusR recharge, looping until the recharge returns 0.

## DATA MODEL

- RchgAdr1 / RchgAdr2 (3 bytes each): the per-port caller recharge vector (stored as target+? for the RTL).
- the BRP bit (SERMODE2): background-recharge-print active.
- the output queue (the thing refilled) + its tail = the new length.
- MSlot (preserved across the callback).

## INVARIANTS

- the recharge vector is CALLER-supplied (registered via BGPRINT) -- the firmware does not know the source; it just calls back for more (the inversion of control that makes background printing work without the firmware holding the whole document).
- the call is via a stack-reorder RTL trampoline (the stored address is target-for-RTL; the PLX/PLY/PLA + PHX/PHY/PHA fixes the byte order) -- a long indirect call through a stored 3-byte vector.
- MSlot is SAVED and RESTORED across the callback because the app's recharge routine may itself make a serial firmware call that overwrites MSlot (a re-entrancy hazard the fix addresses).
- a recharge returning length 0 ENDS background printing (clears BRP) -- the termination contract.
- the refill happens on UNDERFLOW, not on a timer -- it is demand-driven (pull when empty), the back-pressure dual of the watermark.
- the queue is FLUSHED before the recharge (head/tail reset) so the new length defines a fresh buffer fill.

## EVIDENCE

BGPRINT: sets BfrngMask+BRPMask; stores the data length as QTail; stores RchgAdr1/2 from the param block; EnableInt. The Tx-underflow path: `bit #BRPMask / beq nihitch / jsr FPlusR`. FPlusR: Flush; PHY/MSlot-save; `jsl Recharge`; MSlot-restore; store the returned length as QTail; clear BRP if 0. Recharge: the `lda rchgadr1,x / sbc #0 / pha` then `plx/ply/pla / phx/phy/pha / rtl` reorder. ATDeQ: DeQueue / on underflow FPlusR / loop until 0.

## PROVENANCE

GS/OS 6.0.1 IIgs Serial Firmware (serialdrvr.aii Recharge/FPlusR/ATDeQ) -- Michael Askins (MSA); Apple 1986 (the MSlot-preserve-across-recharge fix). occ.1. MODE-S; no code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only first: a recharge_refill_callback that holds a caller vector + invokes it on buffer-underflow to get more data + a new length (0 = done), preserving any clobbered context across the call. The demand-driven producer-callback any streaming scanout/transport refill reuses (sibling of double_buffer_stream_voice).
