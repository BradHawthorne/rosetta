# prim.io.driver_dispatch_seam - CANONICAL SPEC (Mac-leg / GS-toolbox manager behavior)

TAGS: {level: manager, form: spec-only}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

## ALGORITHM (language-neutral)
The CALLER-side seam that forwards a manager call to a separately-loaded, hot-swappable provider module (here: a printer or port driver), tolerating mixed provider VERSIONS and the provider being ABSENT, without ever crashing the caller.

The manager owns a thin trampoline PER public call: load a fixed CALL ORDINAL into an index register and jump to ONE shared dispatcher. The shared dispatcher (one body, parameterized only by {which provider-pointer, the old/new threshold ordinal}) does:
1. SAVE the live registers (the dispatcher must be transparent: A/X/Y/DBR/DP are preserved through to the provider) and switch to the manager's own bank+DP.
2. LAZY-LOAD GATE: if the provider's loaded-ID is zero, show the wait cursor (bracketed: save the app cursor, set wait, restore after), load the current provider (see lazy_resource_load_cache), and continue. (First call to any ordinal triggers the load; the call ordinal is preserved across the load.)
3. VERSION PROBE: read the provider's FIRST byte. Zero => a NEW-format provider whose jump table starts 4 bytes in and is preceded by a {0, call-count} header word; nonzero => an OLD-format provider whose first bytes ARE the jump table (the byte read was the first table entry's low byte). This single-byte sentinel is the additive-versioning hinge.
4. CAPABILITY BOUNDS: for an ordinal at/above the new-call threshold, an old provider cannot serve it -> unsupported. For a new provider, scale its self-declared call-count by the entry size and compare to the ordinal -> overflow => unsupported. (The provider self-describes its breadth; the manager never assumes.)
5. UNSUPPORTED FALLBACK: substitute the NULL-OBJECT STUB provider (prim.io.null_object_stub) as the target and set the manager's sticky error to 'call not supported'. The call still completes through the stub with a clean error return.
6. DISPATCH: compute the resolved entry address, push (entry-1) as a 3-byte fake RETURN frame, restore the saved registers + DBR + DP, and RTL. Control lands INSIDE the provider with the ordinal in X and the caller's exact stack frame; the provider's own RTS/RTL returns DIRECTLY to the original caller (the manager is not on the return path).

Absent at LOAD time (file not found / no driver): the load routine installs the stub as the provider pointer and a sticky 'missing driver' error, so step 2 leaves a valid (stub) target.

## DATA MODEL
- per-provider: a loaded-ID flag (0 = not loaded), a cached entry pointer (DispatchAdr/DPortAdr), a sticky error word (DriverError).
- the shared dispatcher is parameterized by {provider-ptr symbol, old/new threshold ordinal, the stub symbol}.
- provider layout: OLD = [jumptable...]; NEW = [0:byte][callCount:byte/word][jumptable... at +4]. Entry = 4-byte address per ordinal; ordinals are pre-scaled (*4) at the trampoline.
- the trampoline table = {ordinal -> jmp shared-dispatcher}, one entry per public call.

## INVARIANTS
- TRANSPARENCY: A/X/Y/DBR/DP reach the provider unchanged except the ordinal in X; the provider returns to the ORIGINAL caller (fake-RTL), so the manager adds zero frames to the provider's stack contract.
- ADDITIVE VERSIONING: an OLD provider keeps working unchanged; NEW calls past the threshold degrade to a clean 'unsupported' error on old providers, never a wild jump (the first-byte sentinel + self-declared count are the whole mechanism). This is the gsos-modification-posture additive invariant in microcosm.
- ABSENCE IS SAFE: a missing/failed provider is replaced by the stub, never a null pointer; every public call is total (always returns, possibly with an error).
- LAZY + STICKY: the provider is loaded on first use and stays cached until an explicit unload or a selection change; the loaded-ID flag is the single source of truth (a -1 sentinel from a failed load is normalized to 0 so a retry re-loads -- the 1-Jun-89 fix).
- ORDINAL PRESERVED ACROSS LOAD: loading the provider must not clobber the pending call ordinal (DPort saves/restores CallDispNum around LoadCurrentPort -- the dated bug).

## EVIDENCE
Pass (printmgr.asm) is the literal {ldx #oXxx / jmp Dispatch} trampoline table; Dispatch and DPort are near-identical bodies differing only in the provider pointer (DispatchAdr vs DPortAdr) and the threshold (oPrGetPrinterSpecs vs oNextNewPortCall). The first-byte sentinel (lda [Temp1]/and #$FF/sta IsOldDriver), the +4 new-table skip, the [Temp1],2 call-count*4 bound, the CallNotSupp -> Dummy{Printer,Port}+DriverError, and the GoDispatch fake-RTL (sta rtladr,s of entry-1 then rtl) are all explicit. The Dec-15-88 Suki Lee note ('new drivers contain a header two words long: first word is 0 followed by a call count word') is the source-grounded statement of the versioning contract.

## PROVENANCE
GS/OS 6.0.1 Print Manager v3.2 printmgr.asm (Dispatch/DPort/Pass) - Luc Barthelet/VersionSoft (orig), Steven Glass, Suki Lee (the version-tolerance, Dec-1988), Harry Yee, Dave Lyons; (c) Apple 1986-1993. occ. 1. Behavior understanding; no Apple code copied. The CALLER/manager side of prim.io.driver_module (named consumer edge to tb.printerdrivers).
