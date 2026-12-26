# prim.system.dst_clock_autoadjust — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.dst_clock_autoadjust`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Keep the hardware real-time clock synchronized with daylight-saving transitions WITHOUT user action -- a self-synchronizing one-shot +/-1-hour clock step driven by a 'what state do I believe I am in' battery-RAM bit.

## ALGORITHM
Gated by an opt-out bit (aug_param BRAM $5E bit2 set = 'no auto DST'). Read the machine's BELIEF (the same $5E byte, bit1: set=standard, clear=daylight). Compute the REAL status from the calendar rule (the DST rule engine: in-DST between the first Sunday of April 02:00 and the last Sunday of October 02:00, via ReadTimeHex month/day/day-of-week/hour). If belief != reality: step the RTC by +/-3600 seconds (spring forward / fall back) AND flip the belief bit to match -- so the adjustment fires exactly ONCE per transition (idempotent; re-invoking before the next transition is a no-op). The clock step (ats) = ConvertSeconds(mode 6 read-from-clock) -> add +/-3600 -> ConvertSeconds(mode 7 write-to-clock), with a documented Misc-Tools-bug bank kludge (force DBR $E1 around the write). Invoked on each control-panel-window close (and at boot / desk shutdown) so it self-heals soon after any transition.

## DATA MODEL
aug_param BRAM $5E packed byte: bit0 no-closed-caption, bit1 standard(1)/daylight(0) belief, bit2 no-auto-DST, bits3-4 menu-blink. DST rule = US 1987-2006 (first-Sun-Apr / last-Sun-Oct at 02:00). ConvertSeconds = raw $3703 mode 6 (read) / mode 7 (write); ReadTimeHex; ReadBParam/WriteBParam ($5E).

## INVARIANTS
- ONE-SHOT PER TRANSITION: the belief bit is updated in the SAME pass as the clock step, so the +/-1h adjustment cannot repeat until the next real transition (idempotent). [channel: side-effect]
- OPT-OUT HONORED: if the no-auto-DST bit is set, neither the clock nor the belief bit is touched. [channel: side-effect (no-op path)]
- SYMMETRIC STEP: standard->daylight = +3600s, daylight->standard = -3600s; the sign is chosen by which way belief and reality disagree. [channel: output (delta sign)]
- DRIVEN BY THE REAL CLOCK, NOT A TIMER: reality is recomputed from ReadTimeHex each pass (the calendar rule), not tracked by an elapsed-time counter. [channel: input]

## IMPROVEMENT
none

## EVIDENCE
cbp.aii cbp->cad (ldx #aug_param; rbp; bit2 no-auto skip cad3; gds reality vs bit1 belief; +/-3600 via ats; wbp the belief bit), gds (ReadTimeHex; first-Sunday-April / last-Sunday-October 02:00 rule; SEC standard / CLC daylight), ats (ConvertSeconds raw $3703 mode6 get / mode7 set; the $E1E1 DBR kludge around the set), rbp/wbp (ReadBParam/WriteBParam). CtlPanel.aii CDevCloseProc 'jsl cbp' (28-Oct-92 DAL 'update daylight savings now, do not wait for DeskShutDown').

## PROVENANCE
Michael V. Stein (cbp.aii, 05/01/90). occ. 2 (CONSUMES bram_param_accessor; the DST transition-day RULE is the `gds` sub-routine cited inline, NOT a separate primitive). FOLDS `dst_rule_engine` — which over-minted the WHOLE `cad` reconcile (not just the `gds` predicate), i.e. the same routine minted twice (PASS-2 dedup-sweep, 2026-07-06).
