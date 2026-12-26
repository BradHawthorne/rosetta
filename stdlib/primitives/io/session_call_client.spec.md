# prim.io.session_call_client — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.session_call_client`
**TAGS:** `{level: io, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
To issue an AppleTalk/AFP/ASP request from a client: declare a STATIC param-block struct pre-initialized with the command code + fixed fields, patch the few call-specific fields (refnum, buffer ptrs/lens, net/node/socket) at call time, then `ldx #pblk; ldy #^pblk; jsl $E11014` (the PFI/.AFPn entry vector). The block's first result field is a busy sentinel (0xFF / 0x07FF / 'busy'); for an ASYNC call the client busy-polls `while (result==busy);` or polls a completion flag set by a registered MyCompRoutine. Two saturating retry shapes wrap the raw call: (a) the ASP 'TooManyASPCalls' (0x0702) loop - `do { jsl } while (result==TooManyASPCalls)`; (b) the NBP 'TooManyProcesses' (0x0408) bounded retry with a FIInstallTimer 2-second delay between tries (<=6 tries). Result is the high word of a 32-bit CmdResult (low always 0xFFFF) or the block's ResultCode word.

## DATA MODEL
param block (caller-owned static): {async/sync byte, command byte, ResultCode word (busy sentinel), CompRoutinePtr long, then call-specific {SRefNum, net/node/socket, CmdBlkLen/Addr, ReplyBufLen/Addr, ...}}. The vector $E11014 (== $01FCA4) takes X=lo(pblk), Y=hi(pblk). For ASP the result is a long CmdResult whose HIGH word is the meaningful error.

## INVARIANTS
- The param block is STATIC (persists across the async call's lifetime) - never a stack temp for an async request.
- The busy sentinel is the call's own (0xFF for SP_Stat/GMyZone, 0x07FF for cSPGetStatus, 'busy' for GInfo) - poll against THAT, not zero.
- The ASP TooManyASPCalls retry is unbounded (do/while) - the call WILL eventually take; the NBP TooManyProcesses retry is BOUNDED (<=6) + delayed (FIInstallTimer 2s) to avoid a livelock.
- Async completion is signalled either by the result-word leaving busy OR by a client MyCompRoutine setting a flag - the polling site must pick the matching one.
- 32-bit CmdResult: low word is always 0xFFFF; the meaningful error is the HIGH word (errbuf+1).

## EVIDENCE
ASPCalls.c cSPCommand do/while(CmdResult==TooManyASPCalls) + errbuf=high-word; cSPGetStatus while(ResultCode==0x07ff); cGetMyZone while((char)result==busy); AutoLogon.c FindTheServer bounded NBP retry with cFIInstallTimer; the repeated `ldx#parms / ldy#^parms / jsl 0xe11014` in 15 call sites. The 10-Jun-91 MSD fix shortening the retry interval to 2s is the dated-invariant.

## PROVENANCE
Scott Kuechle (CDEV+AFP/ASP client), Michael V. Stein/MSD, David A. Lyons (DAL), G. Branche (GAB), David Su/tde/Rick Hoiberg/srk (DES kernel, Paramis Corp + Apple 1986-91). MODE-S owned-redrawn. occ. 1.
