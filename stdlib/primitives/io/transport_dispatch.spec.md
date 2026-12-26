# prim.io.transport_dispatch — CANONICAL SPEC (fixed-vector register-passed command-block transport dispatch)

**CANONICAL PRIMITIVE:** `prim.io.transport_dispatch`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleTalk drivers (.APPLETALK/.AFPn/.RPM). Owned-redrawn.
> The CARRIER partner of `prim.io.afp_marshal` (which builds the AFP payload); this hands the payload to the
> protocol stack and returns a reply. RESOLVES the pilot cross-leg edge (afp_marshal SendPacket/SPCommand IMPORT).

## ALGORITHM (language-neutral)

A RAM-resident protocol stack (the AppleTalk family: ASP/PAP/PFI/RPM-PMgr) exposes ONE entry vector. A client issues a protocol command by (1) laying out a fixed-layout command block whose first byte selects synchronous/async, second byte is the FI command number (ListSessions, SetVectors, MountVol, Logout, PMSetPrinter, PMCloseSession, PMFlushSession), a result word the stack writes back, then the command's typed operands; (2) loading X=low / Y=high of the block pointer; (3) JSL to the fixed dispatch vector. The stack runs the command, writes the result word + any out-operands back into the SAME block, and returns carry-clear on success / carry-set on a transport or protocol error. This is the GS/OS-native analogue of an ASP SPCommand/SPWrite: the command block IS the request, the in-place result word + out-operands ARE the reply.

## DATA MODEL

command block = { db syncFlag; db fiCommand; dw resultCode; <operands...> } caller-owned, any bank; X/Y carry the 2-word pointer (low,high). The fixed vector is a documented constant ($E11014 AppleTalk RAM dispatch; sup_drvr_disp=$01FCA4 the supervisor analogue with a DP-resident sup_parm_ptr). Result is dual-channel: the CPU carry + the in-block result word.

## INVARIANTS

- The vector is FIXED and external — only the protocol stack owns it. The block format per command is the contract (the FI command number selects which operand layout the stack reads).
- The result is written back IN PLACE; the carry mirrors success/failure so a caller can branch without re-reading the block.
- The synchronous flag chooses blocking vs deferred completion; an async completion is delivered out-of-band (see `prim.io.async_callback_vector`).
- Pointer passing is register (X/Y) for the RAM dispatch, DP (sup_parm_ptr) for the supervisor — the command-block discipline is identical.

## EVIDENCE

Every protocol call follows it verbatim: ListSessions (00,$39), SetVectors (00,$37), MountVol (00,$2E), Logout (00,$2D), PMSetPrinter (00,$28), PMCloseSession (00,$47), PMFlushSession (00,$48) — each 'ldx #blk / ldy #^blk / jsl >RamDispatch' with the result word read after.

## PROVENANCE

GS/OS 6.0.1 .APPLETALK/.AFPn/.RPM drivers (RamDispatch=$E11014; sup_drvr_disp=$01FCA4) — Tim G. H. (TGH, original transport), Mark Day (MSD, 6.0.x maint), David A. Lyons (DAL, 6.0.1d12), John C. M. (JCM, 6-Mar-93), SS (6.0.1 final). occ. many. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

c (cciigs): a carrier struct {byte sync; byte cmd; word result; ...} with a dispatch(blockPtr) that loads X/Y and JSLs the configured vector. asm: a 4-instruction leaf. Pairs with the afp_marshal payload builder.

---
