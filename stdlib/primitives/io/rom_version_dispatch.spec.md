# prim.io.rom_version_dispatch -- CANONICAL SPEC (structural / asm)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED -- NO APPLE CODE COPIED. Behavior SPEC of the idiom; re-stated in our own words.

> prim.io.rom_version_dispatch -- runtime ROM-version probe gating per-version code paths + entry vectors

## ALGORITHM (language-neutral)
At startup, call IDROUTINE through the firmware bridge (_FWEntry with $FE1F; the ROM version returns on the stack), mask to a byte, cache it (ROMVersion). Thereafter, hot paths branch on it (cmp #1 / beq ROM1path) to select between materially different implementations -- here ROM1 (chunk-walk, $FF12C0 directory writer, $FF01E8 RTS pad, the min==max BRAM gate) vs ROM3 (contiguous transfer, $FC159D writer, $FCFE7F pad). The version is a STABLE fact (probed once, never re-probed). It is the firmware-bus contract made into a runtime switch: the same driver binary adapts to multiple ROM generations whose entry points + memory models differ.

## DATA MODEL
ROMVersion (cached byte); per-version constant tables (entry vector, RTS pad, the windowed-vs-contiguous engine selector, the resize-gate-applies flag).

## INVARIANTS
- the version is probed ONCE (Startup) and cached -- never re-probed in a hot path (it cannot change at runtime).
- every version-keyed constant (entry, pad, engine) is selected from the SAME cached version, so a path can't mix ROM1 + ROM3 vectors.
- an unrecognized version (not 1, not 3) is a hard give-up (the @cleanUp 'not ROM 1, not ROM 3' arm) -- never guess.
- the probe goes through the firmware native bridge (_FWEntry), honoring the native<->emulation crossing -- it is not a raw ROM poke.

## EVIDENCE
Startup: the IDROUTINE call (lda #0/pha x4/pea $FE1F/_FWEntry/pla -> and #$00FF -> sta ROMVersion). The dispatch sites: DoTheRead/DoTheWrite (lda ROMVersion/cmp #1/beq ROM1read|ROM1write), doFormatDevice (cmp #1/beq ROM1Format), FormatIfNeeded (lda ROMVersion/dec a/beq ROM1.../dec a/dec a/bne giveup). The constants: $FC159D vs $FF12C0, $FE7F vs $01E8.

## PROVENANCE
RAM5 driver -- Matt Deatherage (1990-92), Dave Lyons (DAL), Steve Stephenson (SS), J.C.Mourey (JCM); Apple 1990-93. Owned-redrawn; no Apple code copied. (occ. 1)
