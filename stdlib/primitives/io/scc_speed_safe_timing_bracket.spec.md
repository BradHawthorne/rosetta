# prim.io.scc_speed_safe_timing_bracket — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.scc_speed_safe_timing_bracket`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.io.scc_speed_safe_timing_bracket` — the accelerator-defeating $C036 SlowDown/SpeedUp timing bracket

**TAGS:** `{level: kernel, form: asm}` · domain `io`
**improvement:** bugfix-encoded (the whole 21..28-Aug-91 MSD accelerator-timing campaign)

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. A pair of one-instruction brackets that force the CPU to
**1 MHz immediately before a hardware-timing-critical loop and back to full speed immediately after**, so that
cycle-counted SCC timing loops work identically on a stock 2.8 MHz IIgs and on an accelerated machine.

- `SlowDown` = `STZ $C036` (clear the high "fast" bit → 1 MHz; also clears shadow-in-all-banks, which is fine here).
- `SpeedUp` = `LDA #$80 / STA $C036` (set the fast bit).
- Wrap ONLY the timing loop (not the whole routine) — JSR overhead at 1 MHz is too slow to stream consecutive SDLC
  bytes, so the un-timed code runs fast and only the delay loops slow down.
- All callers are inside an interrupt or the AppleTalk dispatcher, both of which preserve the FULL $C036 byte, so the
  bracket can hard-write $C036 without read-modify-write (the motor-detect / other bits are don't-care while we hold
  control).

**INVARIANTS (full):**
- (i1) The timing constants (TByte1=4, T2Flags1=10, TIFGap1=32, TAbort1=13, TWLFree1=1578, …) are **calibrated for
  1 MHz** (cycles-per-loop × loops = µs). They are WRONG at any other speed — hence the bracket must be active.
- (i2) Each SlowDown/SpeedUp is ≤ 5 cycles fast / 1 cycle slow; worst-case 4µs to sync with the FPI. This is short
  enough to still send a CTS within the 200µs inter-frame gap after an RTS (the original ToSetSysSpeed 40µs path was
  NOT — that is the bug this replaced).
- (i3) The inter-frame-gap budget: CTS-after-RTS and data-after-CTS were measured at worst-case 200-202µs at 1 MHz,
  marginally within the 200µs max IFG. The TIFGap1=32 (≈400µs) receive window deliberately tolerates broadcast
  RTS→data gaps up to ~400µs.
- (i4) The carrier-sense uses the **Mega-II mouse counter** wired to the SCC clock-detect (a count increments iff a
  clock — i.e. a packet sync pulse — is on the line); WLineBusy polls it. (Per the source's `%%%` note this is held
  to be more robust than the Mac LLAP "hunt-bit" method.)

**EVIDENCE:** `lap_includes.aii` — the SlowDown/SpeedUp macros, "A Word About Timing" header, every timing loop
(PacketIRQ, RecvBytes, RecvPacket, XmitBegin, XmitEnd, WLineBusy, XmitPacket WLFLoop), the 1 MHz timing constants.

**LAYER-2 (impl form):** `asm` macro pair (`io/scc_timing_bracket.macros.asm`); build-ready.

**Relevance — HIGH.** This is the **canonical example of a "cycle-align" technique applied to the IIgs bus** by
Apple themselves: defeat the accelerator by forcing a known clock around cycle-counted code. The $C036
speed-register bracket + the Mega-II mouse-counter-as-carrier-sense are the general bus-timing precedent for any
cycle-coupled snoop/serve path that faces the same "host speed is unknown / accelerated" problem.

---

## PROVENANCE
GS/OS 6.0.1 gsos.drv.atrom (owned-redrawn, no Apple code copied). occ. 1.
