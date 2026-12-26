# prim.system.bank0_stack_dp_alloc - CANONICAL SPEC (GS/OS-leg)

TAGS: {level: structural, form: asm}  DOMAIN: system/
OWNED - NO APPLE CODE COPIED.

## ALGORITHM
A tool/standalone code module that needs its own stack + direct page (because the toolbox runs on bank 0 and many tools want a private DP for fast addressing) allocates ONE fixed, bank-0-confined memory handle of size = stackSize, then:
  1. save the caller's SP (tsc->save) and DP (phd) so they can be restored on exit.
  2. NewHandle(stackSize, userID, attrs, 0) with attrs = fixed + locked + bank-0-only + page-aligned (the $C015-ish flag word in the source: %1100000000010101) so the block never moves and stays in bank 0.
  3. deref the handle to a pointer (LOCK then [handle] -> bank-0 address); set DP = that address (tcd); set SP = address + stackSize - 1 (tcs) so the stack grows down inside the block and the DP is the block base.
  4. run with the private stack/DP; on exit restore the saved SP, DisposeHandle the block, restore DP (pld).
The START/Launcher pattern additionally allocates+immediately frees a large (32K) block right after StartUpTools to PROVE the toolbox has working memory (a fail-fast: if 32K can't be had, die before drawing).

## DATA MODEL
- the handle: fixed+locked+bankBound size=stackSize (2K here), userID-owned.
- DP = block base; SP = base+size-1; both restored from saved values on exit.
- attrs word bits: fixed (no move), locked (no purge), bank-0/no-cross-bank, page-aligned, fixed-bank.

## INVARIANTS
1. The block MUST be bank-0 and fixed - SP and DP are 16-bit within bank 0; a moved or cross-bank block would corrupt the stack instantly.
2. Save SP and DP BEFORE switching, restore AFTER, in LIFO order (tsc/save ... phd ... <run> ... restore SP ... pld) - the module must hand control back on the caller's stack.
3. Dispose the handle on EVERY exit path (including error 'die' paths jump through the same teardown) - else a leaked locked bank-0 block starves the scarce low memory.
4. The 32K probe-and-free is a fail-fast memory check, not a reservation - it must free immediately (it only proves capacity).
5. Page-aligned base lets DP addressing assume a clean page boundary.

## EVIDENCE
- Launcher.aii Launcher: `tsc; sta save_stack; _TLStartup; _MMStartup; ... NewHandle (attrs %1100000000010101, size stack_size); ... deref to pointer; tcd; sta MyDirect; clc; adc #stack_size-1; tcs`; on exit `lda save_stack; tcs; ... DisposeHandle; pld`.
- InitStuff: the 32K `NewHandle $8000 ... DisposeHandle` fail-fast right after StartUpTools (11-Feb-92 GAB comment).

## PROVENANCE
- Source: GS/OS 6.0.1 - `GSToolbox/Sys.Resources/Launcher.aii` (Launcher/InitStuff).
- Authors: Steven Glass (original), Greg Branche (GAB, 6.0 module port).
- Leg / piece: GS/OS leg . tb.sysresources . occ.1
- Owned-redrawn: re-authored macro form; no Apple bytes copied.

## IMPL NOTE (asm, on fold)
House macros `_AllocBank0StackDP &sizeEqu` (entry) / `_FreeBank0StackDP` (exit) bracketing the module body; co-located spec; INPUT: userID in a known slot. OUTPUT: DP/SP set. CLOBBERS: A,X,Y, DP, SP (by design).
