# prim.system.manager_lifecycle_fanout — CANONICAL SPEC (table-driven fixed-call fan-out: BootInit/Reset/Startup/Shutdown)

**CANONICAL PRIMITIVE:** `prim.system.manager_lifecycle_fanout`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Tool Locator BootInit/TLReset/Startup/Shutdown. Owned-redrawn.

## ALGORITHM (language-neutral)

Drive a uniform lifecycle phase (BootInit / Reset / Startup / Shutdown) across every tool set by walking the dispatch table and issuing the SAME function number to each, classifying the dispatcher's error to decide continue/skip/stop. Loop: start at a fixed call# = phase*256 + firstTS (e.g. $0103 = BootInit of TS 3, skipping TL=1 and MM=2 which are special-cased earlier); repeatedly dispatch via $E10000 and on the returned carry CLASSIFY: BadFuncNum => the tool exists but lacks this phase => SKIP to next TS; BadTSNum => walked off the table end => TERMINATE (success); any OTHER error => latch it (a latched Reset error later triggers SysFailMgr 'Cannot Reset'). Increment the TS byte and repeat. The tool-set count is read from the live TPT; the WAP-table size is pre-allocated from that count before the BootInit fan-out.

## DATA MODEL

a single 16-bit running call# on the stack (phase hi-byte fixed, TS lo-byte incremented). Reads [TPTPtr] for the active tool-set count. No per-tool knowledge — purely table-driven.

## INVARIANTS

- the fan-out is TABLE-DRIVEN — adding a tool set automatically enrolls it (additive).
- BadFuncNum is NON-fatal (a tool may not implement every phase).
- BadTSNum is the loop TERMINATOR (end-of-table sentinel), not an error.
- phase order matters: BootInit fans out 3..N AFTER MM (TS2) is hand-initialized and the WAP table is sized+zeroed; Shutdown reverses (SANE/QDAux forced off first — DAL 1991).
- a real (non-Bad*) error during Reset is latched and re-raised as SysFailMgr after the walk.

## EVIDENCE

tl.asm BootInit InitLoop + TLReset ResetLoop (identical structure, differing only by phase# and error policy); startstop.asm StartupTools/ShutdownTools (calls 24/25). The BadTSNum-terminator + BadFuncNum-skip classification is the load-bearing pattern.

## PROVENANCE

GS/OS 6.0.1 Tool Locator — Steven Glass (original BootInit/Reset/Startup/Shutdown fan-out; 05-Dec-86 result-space fix, 08-Nov-88 StartupTools/ShutdownTools); Dave Lyons (06-Jun-91 SANEShutDown-first, 14-Sep-91 QDAux ordering). occ. 3. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the fan-out driver an owned tool-set suite reuses to bring its tool sets up/down.
