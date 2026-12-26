# prim.io.supervisor_handshake — CANONICAL SPEC (two-step supervisor resource acquire + DIB patch)

**CANONICAL PRIMITIVE:** `prim.io.supervisor_handshake`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleTalk driver startup. Owned-redrawn.
> Sibling of `prim.io.device_probe` (which walks the Device Dispatcher); here the driver acquires
> its HW resource from a SUPERVISORY driver instead. Cross-referenced.

## ALGORITHM (language-neutral)

A GS/OS driver layered on shared hardware does not own the port directly; it negotiates with a SUPERVISORY driver. At startup it (1) issues a 'find supervisor' call (supervisor number 0 = find, the supervisor ID in Y) — failure (carry) means the supervisor (and thus the hardware) is absent, so the driver aborts startup without error noise; (2) on success it stores the returned supervisor number and issues a second call (get the slot/unit/channel resources) via the DP-resident supervisor parameter pointer; (3) it writes the acquired slot and unit numbers back into its own live DIB so subsequent calls resolve to the right hardware. The handshake centralizes 'which physical port am I' so multiple logical drivers (.APPLETALK, .AFPn, .RPM) share one SCC channel.

## DATA MODEL

supervisor call regs: A=supervisor#, X=call#, Y=supervisorID; sup_parm_ptr (DP long) -> {Slot:w, Channel:w, Unit:w}; the live DIB at [drvr_dib_ptr] with slot_num/unit_num. The fixed system vector is sup_drvr_disp=$01FCA4.

## INVARIANTS

- find-first: supervisor number 0 means 'find'; the returned number is cached for the resource call. Never assume a supervisor number.
- carry-set on the find = hardware absent = abort startup GRACEFULLY (no error to the caller).
- the DIB is patched IN PLACE with the acquired slot/unit; .AFP1 is special-cased (unit hard-coded to 1 to shadow a boot device).
- the handshake is idempotent across the logical drivers that share the channel — each re-acquires; the supervisor arbitrates.

## EVIDENCE

Identical 9-line prologue in AppleTalk.aii/Others.aii/rpm.aii startup: 'lda #0 / tax / ldy #$0001 / jsl sup_drvr_disp / bcs justleave / stx sup_num' then a second jsl with X=#2, then 'ldy #slot_num / lda Slot / sta [drvr_dib_ptr],y'. The carry-out path is labeled 'SCC Manager not found! AppleTalk is off!'.

## PROVENANCE

GS/OS 6.0.1 .APPLETALK/.AFPn/.RPM startup (sup_drvr_disp=$01FCA4, SCC-Manager ID $0001) — TGH (original), MSD/DAL (maintenance). occ. 3. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

c: a supervisor_acquire(supervisorID, dib*) returning {ok, slot, unit, channel} that performs find-then-get and patches the DIB.

---
