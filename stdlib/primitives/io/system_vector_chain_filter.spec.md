# prim.io.system_vector_chain_filter — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.system_vector_chain_filter`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Filter a shared system vector as a chain of responsibility, so a new handler can claim SOME invocations and pass the rest down to whoever held the vector before. (1) INSTALL: capture the live vector target into a SAVED slot (a global, reachable from the handler), then point the vector at the new handler -- this is patch_vector_intercept, but with the explicit intent that the handler may DECLINE. (2) HANDLE-OR-CHAIN: the handler establishes the vector's documented register/bank/width contract, then attempts to handle; a CLEAR-carry (or equivalent verdict) means 'handled, return normally'; a SET-carry means 'not mine' and the handler JMPs (jml/brl) to the SAVED previous target so the prior owner gets the call -- the event is never dropped. (3) ANTI-SELF-TRIGGER GUARD: if the handler itself can cause the SAME event (here: it plays a beep, which routes back through the beep vector), a re-entry flag is RAISED while it emits, and the handler treats 'flag set' as 'not mine, chain down' -- so the handler does not recursively re-handle the event it is generating (e.g. does not remap the standard beep it plays to satisfy a remap). (4) The handler is precisely contract-faithful to the vector: it preserves the exact registers/flags the vector's callers rely on (here X preserved, Y=0, the carry = handled signal, 8-bit native re-entered correctly), because callers of a system vector assume the documented post-conditions regardless of who currently owns it.

## DATA MODEL
the system vector address (BELLVECTOR $E1006C); the SAVED old target (ChainBellVector, a `jml >old` global so the handler can fall through); the re-entry guard flag (StandardBeepKludge); the vector's register contract (here: 8-bit native, X preserved, Y=0, carry-clear=handled).

## INVARIANTS
- NOT-HANDLED CHAINS DOWN, never drops: a verdict of 'not mine' JMPs to the saved previous target so the event reaches the prior owner -- a filter that RTL'd on not-handled would silently swallow every beep it did not remap (the 30-Oct-91 'chain to the old routine rather than RTLing with carry set' fix)
- the saved old target is REACHABLE from the handler (a global, not a private local) so the chain actually works (the 30-Oct-91 'made ChainBellVector a global' fix) -- the corollary of the chain invariant
- ANTI-SELF-TRIGGER: while the handler emits the very event it filters (plays a beep), a guard flag forces it to chain-down instead of re-handling -- so producing a standard beep to satisfy a remap does not recursively remap that beep (StandardBeepKludge raised around _SysBeep in makeStdBeep / PlaySoundHandle's special-case)
- the handler honors the vector's FULL register/flag/width contract on every path (handled AND chained), because the system callers assume the documented post-conditions no matter who owns the vector (X preserved, Y=0, carry=handled, the 8-bit native entry)
- the guard is set IMMEDIATELY before and cleared IMMEDIATELY after the self-emit (a tight bracket), so an unrelated concurrent beep is not accidentally suppressed

## EVIDENCE
ReqProc.aii SoundCPStdBeep: `rep #$30 / phb / phk / plb / phx / jsr doStdBeep` (CLC=handled) `/ plx / plb / ldy #0 / sep #$30 / bcc @handled / brl ChainBellVector` (the handle-or-chain). ChainBellVector = `jml >$777777` in the GLOBALS block (the saved old target, back-patched at install). makeStdBeep: `lda #1 / sta StandardBeepKludge / _SysBeep / stz StandardBeepKludge` (the anti-self-trigger bracket); doStdBeep `lda StandardBeepKludge / bne @reject` (chain down while emitting). The header contract comment 'carry clear if we handled the beep; X preserved; Y=0'. The 30-Oct-91 dated fixes ('chain to the old routine', 'made ChainBellVector a global') are the invariant source.

## PROVENANCE
GS/OS 6.0.1 Sound CDEV ReqProc.aii (SoundCPStdBeep / ChainBellVector / StandardBeepKludge) -- David A. Lyons (DAL, 30-Oct-91). (C) Apple 1991-1992. occ.1. Cross-ref patch_vector_intercept (the install mechanism, occ-bump). Chain-or-pass relevance: any agent that filters the SAME system vectors -- claiming some invocations and passing the rest down -- has exactly this chain-or-pass + anti-self-trigger contract.
