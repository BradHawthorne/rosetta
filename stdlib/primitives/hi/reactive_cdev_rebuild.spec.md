# prim.hi.reactive_cdev_rebuild — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.reactive_cdev_rebuild`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Make a CDEV re-build itself when a watched external/persisted cell changes underneath it -- the panel polls the cell on the host's RunCDEV tick and, on a change, tears down and reconstructs its controls so it always reflects current state.

## ALGORITHM
The CDEV declares wantRun (+ updateSSfromBRAM) so the host calls it on a periodic RunCDEV message. Each tick: read the watched cell (the port's routing/personality BRAM cell -- slot-2 personality $22 for the modem port, slot-1 routing $21 for the printer port); compare to a cached 'last seen' value (old_dev, initialized to a sentinel $FFFF so the very first compares are gated until the panel has been inited). If unchanged, return immediately (a cheap compare-and-return poll). If CHANGED: (1) cache the new value; (2) KillControls(window) to dispose the current control set; (3) SizeWindow to the new height for the new personality; (4) re-dispatch the CDEV's OWN message handlers in order -- RectCDEV (recompute rect + button via a synthesized dummy rect), CreateCDEV (build the new control set -> personality_conditional_cdev), InitCDEV (load every control from BRAM) -- reusing the existing handler routines with synthesized window/rect params. The result is a live panel that follows an externally-mutated setting with no user action. NOTE: the EventsCDEV twin (handle_event, same logic but gated on a null event code) is present in source but assembly-SKIPPED via `goto .no_he`; only the RunCDEV path (handle_run) is built -- RunCDEV is the supported reactive hook.

## DATA MODEL
old_dev = cached last-seen watched value (sentinel $FFFF = not-yet-inited; `bmi` skips); the watched cell = BRAM $22; rebuild action = KillControls + SizeWindow ($1C0E) + self-call hrm(Rect)/ccc(Create)/icc(Init); hr_dummy_rect = a synthesized {0,0,125,200} rect feeding the self-RectCDEV call. rCDEVFlags: wantRun + updateSSfromBRAM enable the tick.

## INVARIANTS
- CHANGE-GATED, NOT EVERY-TICK: the expensive rebuild runs ONLY when the watched cell differs from the cache; an unchanged poll is a compare-and-return. [channel: side-effect (rebuild iff changed)]
- SENTINEL GUARDS FIRST RUN: old_dev starts $FFFF (negative); a `bmi @no_action` skips the compare until the panel has been inited, so a stale cache never triggers a spurious rebuild. [channel: errcode-value (sentinel branch)]
- REBUILD = KILL THEN RE-RUN OWN LIFECYCLE: the panel disposes its controls (KillControls) and RE-ENTERS its own Rect/Create/Init handlers -- the reactive path reuses the build path exactly, so the rebuilt panel is identical to a fresh open. [channel: side-effect (control-set replaced) + record-layout (rebuilt == fresh)]
- RUNCDEV IS THE LIVE HOOK; EVENTSCDEV IS DISABLED: only the RunCDEV poll is assembled (the EventsCDEV twin is `goto`-skipped) -- the supported reactive contract is RunCDEV + the wantRun/updateSSfromBRAM flags. [channel: side-effect (which hook fires)]

## IMPROVEMENT
none

## EVIDENCE
modem.aii handle_run: `lda old_dev bmi @no_action; ldx #slot2ID jsr rbp; cmp old_dev beq @no_action; sta old_dev; ... _KillControls; pea wind_w + height; ldx #$1C0E jsl $E10000 (SizeWindow); ... jsr hrm; jsr ccc; jsr icc`; hr_dummy_rect synthesized {0,0,125,200}; `old_dev dc.w $FFFF`. handle_event: byte-identical logic but the whole routine is bracketed `goto .no_he` / `.no_he` (assembly-skipped). Modem.r rCDEVFlags: wantRun + updateSSfromBRAM.

## PROVENANCE
Michael V. Stein (modem 04/04/90; printer 04/01/90). occ. 2 (the RunCDEV poll-watch-and-self-rebuild idiom -- a reactive CDEV that follows an externally-mutable cell). FOLDS `cdev_live_reconfigure_poll` (the printer-port witness, watches slot-1 routing $21): byte-identical control flow -- sentinel $FFFF/bmi guard, cmp-and-return poll, KillControls -> SizeWindow $1C0E -> self Rect/Create/Init -- differing only by the watched cell + window heights. The EventsCDEV twin is present-but-disabled in source.
