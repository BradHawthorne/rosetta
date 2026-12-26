# prim.io.async_poll_completion_retry — CANONICAL SPEC (caller-side: poll a busy sentinel, escalate a bounded retry budget, complete via a flag)

**CANONICAL PRIMITIVE:** prim.io.async_poll_completion_retry
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> Source-input distillation of the GS/OS 6.0.1 Namer CDEV's async-completion polling (MVS 1990). Owned-redrawn. The CALLER-SIDE counterpart of prim.io.async_call_completion_ladder (which is the handler/callee side): how an application drives an async command-block call to completion by polling the busy sentinel and, for retry-able operations, escalating a bounded retry budget.

## ALGORITHM (language-neutral, owned-redrawn)

An async command-block call returns immediately with its result field set to a BUSY SENTINEL (a value with the high bit set: $ff for the ASP/NBP class, $08ff for PAP). The caller drives it to completion two ways:

1. SYNCHRONOUS-STYLE BUSY SPIN (when the result is needed now): issue the call, then `loop: read result; if result == busySentinel goto loop`. The call's own completion (interrupt-driven) clears the sentinel. Used where the caller must block (GetMyZone, status, write). [gmz/stp/wtp `cmp #busy|#papbusy / beq self`.]
2. COMPLETION-FLAG POLL (when the caller does background work meanwhile): supply an io-completion routine that sets a done FLAG (`lda #$ffff / sta callcompF / rtl`); the caller's idle loop checks the flag, and only acts when set — never blocking. [acr + the cnd `lda callcompF/beq exit` gate.]
3. ESCALATING RETRY BUDGET (for discovery calls that may legitimately find nothing yet): the command block carries a retry-period and retry-count; on each completion that found less than expected, the caller INCREMENTS the retry period/count up to a cap (back off as the search matures), and re-issues. A separate one-shot retry counter gives 'try once more on empty before believing zero'. The budget is RESET to its aggressive initial values when the operation is killed/restarted for a new scope. [cnd cnd2 increment + cnda one-shot + knl reset.]

## DATA MODEL
- the command block: {result:word (busy = high-bit-set sentinel), iocomp:long (the completion vector)}.
- the completion flag (callcompF): set by the io-completion routine, polled by the idle loop, cleared before each new call.
- the retry budget: {retryPeriod, retryCount} in the command block (escalated, capped, reset), + a one-shot 'retry-on-empty' counter.
- the busy sentinels: per-protocol (ASP/NBP $ff, PAP $08ff) — all high-bit-set.

## INVARIANTS
1. BUSY IS THE HIGH-BIT SENTINEL: result with the high bit set = still in flight; a cleared-high-bit result = complete (mirrors the handler-side ladder). The spin/poll tests exactly that sentinel value. [cmp #busy / cmp #papbusy.]
2. CLEAR THE FLAG BEFORE EACH CALL: the completion flag is reset (stz callcompF) before issuing the call, so a stale set-from-last-time cannot be read as this call's completion. [cnd7 stz callcompF.]
3. ESCALATE THEN CAP THEN RESET: the retry period/count grow per completion up to a maximum (cnd `cmp #5/bcs cnd2`), and are RESET to the initial aggressive values on kill/rescope (knl) — so each fresh scope starts responsive and an idle scope backs off.
4. POLL, DON'T BLOCK, WHEN BACKGROUND WORK EXISTS: the flag-poll form lets the caller interleave UI/idle work between event ticks; the busy-spin form is only for results needed synchronously inline.
5. ONE-SHOT EMPTY RETRY: a discovery call that returns empty is retried ONCE (a dedicated counter) before its zero is believed — transient empties (network warming up) are absorbed. [cnda.]

## EVIDENCE
- acr: `lda #$ffff / sta >callcompF / rtl` (the io-completion flag-setter).
- gmz1/stp3/wtp1/rfp1/otp1: `lda pblk.result / cmp #busy|#papbusy / beq self` busy spins.
- cnd: `lda callcompF/beq cnd8` (poll), then cnd2 `lda retryper/cmp #5/bcs cnd2 (capped)/ina/sta retryper/sta retrycnt` (escalate), cnda `dec cnda/bpl cnd4` (one-shot empty retry).
- knl: `lda #1/sta gmyp_pblk.retryper/sta gmyp_pblk.retrycnt` (reset to aggressive on kill).

## PROVENANCE
GS/OS 6.0.1 AppleTalk Namer CDEV — Michael V. Stein, 1990; the busy-sentinel convention is shared with the ASP/PAP/ZIP transports (Lai/Seitz/Richert/TGH). (c) Apple 1990-1992. occ. 1. CROSS-REF prim.io.async_call_completion_ladder (the callee side). No Apple code copied.

## IMPL (LAYER 2) — ON DEMAND
spec-only. An asm bracket `_AwaitAsync &pblk,&flag { idle-body }` (poll form) + `_SpinBusy &pblk,#sentinel` (block form) on demand; the retry-escalate is a `_BumpRetry &pblk,#cap` helper. Any async-protocol client consumes this.
