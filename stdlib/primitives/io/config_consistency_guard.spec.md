# prim.io.config_consistency_guard -- CANONICAL SPEC (structural / asm)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

> prim.io.config_consistency_guard -- validate a foreign device's config coherence at startup, fail loud + unload if incoherent

## ALGORITHM (language-neutral)
A driver bound to firmware-owned config must not assume the config is valid -- a user can leave it half-applied. At startup the driver cross-checks independent config sources and, on a mismatch, displays a user error (report_error) and unloads itself (return no-device) rather than corrupting data. RAM5/ROM1 performs two such checks: (1) min RAM-disk size ($0036) MUST equal max ($0037) -- ROM1 has no dynamic resizing, so unequal => the user changed the size without recycling power => report_error 68 (size mismatch) + self-unload; (2) the LAST chunk handle in the allocation chain must be non-zero -- a zero means not all handles were allocated (size changed without a power cycle) => same. Only after both pass does the driver claim the device.

## DATA MODEL
the independent config sources (BRAM min/max via _ReadBParam, the handle-array chain), the user-error reporter (report_error $01FC94), the self-unload return (DrvrNoDevice).

## INVARIANTS
- config coherence is proven from INDEPENDENT sources (not one self-consistent read) -- min vs max, and the handle-chain completeness.
- an incoherent config FAILS LOUD (report_error to the user) AND self-unloads -- never silently proceeds on bad config (data-safety).
- the guard runs at startup before any I/O and before claiming the device (FixUnitNum kills the generated driver only after the guard passes).
- the user-visible error is a real GS/OS error message ($01FC94 report_error, code 68) -- chosen at boot time because the higher-level mount dialog isn't available yet (the 10-Feb-93 SS note).

## EVIDENCE
Startup ROM1 arm: ReadBParam $0036 + $0037, eor/compare, bne @err. The last-handle probe: chunkNum*20+first handle, deref mid-word, bne @ok else @err. @err: pea 68 / report_error / brl NoRAMDisk. The 10-Feb-93 SS note: use report_error not TLTextMountVolume (not around at boot).

## PROVENANCE
RAM5 driver -- Matt Deatherage (1990-92), Dave Lyons (DAL), Steve Stephenson (SS), J.C.Mourey (JCM); Apple 1990-93. Owned-redrawn; no Apple code copied. (occ. 1)
