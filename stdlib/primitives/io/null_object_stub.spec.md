# prim.io.null_object_stub - CANONICAL SPEC (structural)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A NULL-OBJECT implementation of a provider's call contract: a stand-in module, shaped EXACTLY like a real provider (same indexed jump table, same per-call stack arity), every one of whose entries does nothing but return a pre-set error code with the caller's stack correctly unwound. It lets a dispatch seam treat 'no provider' as 'a provider that fails every call cleanly', so the absence case needs zero special-casing in the hot path.

Structure:
1. The stub entry is a single `jmp (ProcList, X)` where X already holds the (pre-scaled) call ordinal -- the IDENTICAL dispatch shape a real provider uses, so the seam jumps into it the same way.
2. ProcList maps each ordinal to a tiny error returner chosen BY THAT CALL'S STACK ARITY: a call that takes N input bytes routes to ErrN, which loads the sticky error code and tails into the ExitN frame-collapse (slide the return address down over the N input bytes, callee-pops, set carry). So each stub leaf returns the error AND balances that specific call's pascal frame.
3. A small set of leaves are 'plus' variants that ALSO raise a user-visible alert before returning (the most-likely-misconfigured calls: the dialog-bearing ones), and one leaf is fatal (a control op with no recoverable contract -> a system-failure call). The mapping {ordinal -> ErrN / ErrN-plus / fatal} is the stub's only real content.

## DATA MODEL
- ProcList: an address table parallel to the real provider's call table; each slot = the address of the arity-matched error returner.
- the sticky error word (set by the seam to 'call not supported' / 'missing driver') read by every leaf.
- the ExitN ladder (N in {0,2,4,6,8,10,12,14,16,20}): copies the 3-byte return frame + result word down over N bytes, adds N to SP, sets carry from the error.

## INVARIANTS
- SHAPE-IDENTITY: the stub is dispatched and returns through the EXACT same mechanism as a real provider (same jmp(table,x), same callee-pops arity per ordinal) -- the seam cannot tell a stub from a real provider except by the error it returns.
- TOTALITY: every ordinal has a leaf; there is no 'fell off the table' path. An ordinal's leaf MUST match that call's input-byte count or the stack is corrupted -- the arity is part of the contract, not incidental.
- PRE-SET ERROR: the leaf does not invent an error; it returns whatever sticky code the seam armed (missing-driver vs call-not-supported), so the same stub serves both 'absent' and 'too-old' cases.
- ALERT IS A POLICY LEAF, not the mechanism: only the leaves whose calls would otherwise leave the user with no feedback raise an alert; the rest fail silently-but-cleanly.
- FATAL IS EXPLICIT: exactly one call (the catch-all control op) has no safe stub semantics and deliberately escalates to system-failure rather than returning a lie.

## EVIDENCE
DummyPrinter/DummyPort (printmgr.asm) are `jmp (ProcList,x) / rtl` with a ProcList of Err4/Err4Plus/Err8/Err0/... entries hand-matched to each oPr*/oDev* call's documented input size; Err4Plus/Err8Plus PushWord #2 / jsl PostAlert before the exit; Die does _SysFailMgr. The ErrN bodies are `lda >DriverError / brl ExitN`. The Exit0..Exit20 ladder is the literal frame-slide family. The header comment ('Dummy drivers to be installed after a driver is unloaded just in case something bad happens before an actual driver is loaded') states the null-object intent.

## PROVENANCE
GS/OS 6.0.1 Print Manager v3.2 printmgr.asm (DummyPrinter/DummyPort/Errs/Exits) - Luc Barthelet/VersionSoft, Steven Glass, Harry Yee, Ben Koning; (c) Apple 1986-1993. occ. 1. Behavior understanding; no Apple code copied.
