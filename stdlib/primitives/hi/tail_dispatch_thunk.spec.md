# prim.hi.tail_dispatch_thunk — CANONICAL SPEC (the 'return-to-my-caller' record-stored-proc tail thunk)

**CANONICAL PRIMITIVE:** `prim.hi.tail_dispatch_thunk`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `hi/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Desk Manager Send* thunks. Owned-redrawn.
> Transfer control to a proc whose address lives in a record field, with the LIVE register+stack state
> preserved AND control returning to the dispatcher's CALLER (not to the dispatcher) — a tail call built
> from a fabricated RTL return frame. The TAIL sibling of defproc_handoff. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The host must invoke an accessory's Open/Close/Init/Action routine such that (a) the accessory sees the registers+stack the host received (it is given A/X/Y untouched), and (b) when the accessory RTLs, control flows back to whoever called the HOST routine — NOT back into the dispatcher. This is a TAIL CALL implemented without a jump table:

1. push three bytes (a placeholder long-1 return slot: phb + pha) ABOVE the saved A and Y — reserving the bytes an RTL will consume.
2. load the target address from the record field (o_Open/o_Close/o_Init/o_Action), SUBTRACT 1 (RTL adds 1), and write it into the reserved slot (low/high+bank).
3. restore A and Y, then RTL — which 'returns' to (target-1)+1 = target, with the host's original return address still beneath, so the accessory's eventual RTL returns to the host's caller.

The four Send* entries differ only by the field offset (o_Open/o_Close/o_Init/o_Action) and all fall through to one shared SendSomething tail. ExecuteRunItem is the same thunk targeting code EMBEDDED in the record (PtrToThisOne + o_RunEntry, no field deref). CDAMenu openda is the CDA-flavored variant: deref the handle, read the entry from the (length-prefixed) header, push bank+addr-1, and RTL into it with interrupts re-enabled.

**The 6.0.1 fork (26-Jun-92):** if bit 31 of the Action pointer is set, the accessory wants a STACK-BASED (Pascal `function(code:int; data:long):int`) call instead of the register convention. The thunk then strips its 3 reserved bytes, re-frames as {result-space, action-code, data-long}, JSLs the (bit-31-cleared) target, and pulls the result — a CALL (returns here) not a tail, so the dispatcher can hand the Pascal result back. One pointer's high bit selects the two ABIs.

## DATA MODEL

- the target address: a LONG in the accessory record (o_Open/Close/Init/Action) or embedded code (o_RunEntry); bit 31 = the stack-ABI flag (action only).
- the fabricated frame: a 3-byte (addr-1 long) slot pushed above the preserved A/Y, consumed by RTL.
- the stack-ABI frame (fork): {result:W, action-code:W, data:L} below a JSL.

## INVARIANTS

- the target stored in the record is called with addr-1 (RTL adds 1) — the universal IIgs return-address bias (shared with call_dispatch's `addr-1` slots).
- the register convention preserves A/X/Y exactly as the host received them — the accessory sees the real event registers.
- the TAIL form returns to the HOST's caller, not the dispatcher (the live stack params the host was called with are still in place beneath) — 'control returns to the calling routine, not here' is the literal contract comment.
- bit 31 of the action pointer selects stack-ABI (Pascal, a real CALL with a result) vs register-ABI (tail) — an additive 6.0.1 extension; legacy register-ABI accessories (bit 31 clear) are unaffected.
- ExecuteRunItem targets embedded code (no field deref) but uses the identical addr-1 + preserve-state discipline.

## EVIDENCE

NDACalls.asm SendOpen pushes phb+pha (3-byte slot) + saves A/Y, SendSomething loads [PtrToThisOne],o_field+1 -> slot+1, [PtrToThisOne],o_field dec a -> slot, ply/pla, rtl; SendClose/SendInit/SendAction bra to SendSomething with a different o_field. SendAction's @stack_dispatch tests o_Action+2 bmi, strips 3 bytes, re-frames {result,code,data}, jsls @jump_action, pulls result. ExecuteRunItem builds the slot from PtrToThisOne+o_RunEntry-1. CDAMenu.asm openda reads the entry past the name PString, pushes bank + addr-1, cli, rtl into the CDA.

## PROVENANCE

GS/OS 6.0.1 Desk Manager — Steven Glass (the Send* tail thunks), Konstantin Othmer (ExecuteRunItem), Dave Lyons (the 26-Jun-92 stack-ABI fork). (C) Apple 1985-1991. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2)

asm: a parameterized macro `_TailDispatch &recPtr,&fieldOff` that pushes the addr-1 RTL slot from a record field, preserves A/Y, and RTLs (tail); plus the bit-31 stack-ABI variant. Hand-authored from the spec; the addr-1 bias is shared with call_dispatch. Tests: a double-expansion + a behavioral case (tail returns to caller; bit-31 returns a result here).

---
