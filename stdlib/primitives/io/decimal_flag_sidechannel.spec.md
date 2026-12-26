# prim.io.decimal_flag_sidechannel — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.decimal_flag_sidechannel`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.decimal_flag_sidechannel — CANONICAL SPEC (a device-resident processor-status bit as an out-of-band intrusion/liveness flag)

**CANONICAL PRIMITIVE:** `prim.io.decimal_flag_sidechannel`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 UniDisk-3.5 driver (reset_access / check_access — the
> ERROR7 $005C decimal-mode-bit external-access detector). Owned-redrawn. The host plants a flag bit in the
> peripheral's own processor-status byte; because a normal device call clears that bit, reading it back later
> reveals whether ANYONE ELSE issued a call in between — an out-of-band intrusion/liveness side-channel that
> needs no extra downloaded routine. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

GS/OS's cache assumes the driver is the only path to the media; an app calling the firmware directly would
silently invalidate it. UniDisk detects such direct access via a SIDE-CHANNEL in the drive's own state:

1. **plant the flag (reset_access):** after each driver call, DOWNLOAD a value into the drive's ERROR7
   zero-page byte ($005C, the firmware's processor-status-return) with the DECIMAL bit (bit 3) SET. This says
   'the last access was the driver's'. (A small hook table is also re-downloaded to keep the firmware vectors
   pointed at the detector.)
2. **the clearing property:** ANY UniDisk command EXCEPT diagnostic-status ($05) clears bit 3 of ERROR7 as a
   side effect of normal execution. So if some agent OTHER than the driver issues a call, the bit goes clear
   without the driver knowing.
3. **read it back (check_access):** before trusting the cache, issue a diagnostic-status call ($05, the ONE call
   that does not clear the bit), read the returned processor-status (sp_p_reg) from the device, and test the
   decimal bit: `EOR #$0008` then mask `AND #$0008` — the INVERSE of the decimal bit is the 'switched/accessed'
   indication. If clear, an external access happened -> treat as disk-switched (flush cache, mark the VCRs).
4. **fail-safe:** if the diagnostic-status call itself errors, ASSUME the worst (disk switched) — a missing
   read defaults to the conservative side.

The elegance: no host-memory flag and no extra resident writer routine — the detection rides on a bit the
peripheral's normal command execution already perturbs, read through the one call that preserves it.

## DATA MODEL

The ERROR7 $005C device zero-page byte (bit 3 = decimal/processor-status), the diagnostic-status ($05) call as
the non-clearing reader, sp_p_reg (the returned P register), the EOR/AND #$0008 inverse-test, the per-call
re-plant in reset_access, dsw_current/access_flag where the verdict is OR'd in.

## INVARIANTS

- the flag is a bit in the PERIPHERAL's own state (its processor-status byte), planted by the host, not a
  host-memory flag and not an extra resident routine.
- the detection relies on the CLEARING property: every command except the diagnostic reader perturbs the bit, so
  a clear bit = someone-else-called-in-between.
- the diagnostic-status call is the ONLY non-perturbing reader; the bit is RE-PLANTED after every driver call.
- the test is the INVERSE of the bit (decimal set = our access; clear = external access).
- a failed read fails SAFE (assume switched/accessed).

## EVIDENCE

reset_access (download $005C / ERROR7 with the decimal bit, plus do_other_dnld the hook table) + check_access
(do_diag_status $05, read sp_p_reg, EOR #$0008 / AND #$0008, fail-safe on status error) in UniDisk3.5.src; the
error7 equ $005C + the doc 'bit 3 set to indicate that decimal mode is active. Any UniDisk call with the
exception of status call $05 (diagnostic status) will clear bit 3 of ERROR7. This bit will be examined prior to
dispatching to the device in order to detect a direct external access.' Dated: 28-Jun-88 RBM (initial),
20-Jul-88 RBM (external-access bit reset after detection), 13-Aug-88 RBM (detection updates switch history).

## PROVENANCE

GS/OS 6.0.1 UniDisk-3.5 driver external-access detector — RBM. (C) Apple 1988-1991. occ. 1 in this piece;
sibling of prim.io.downloaded_access_sentinel (the external-access-detector family, distinct mechanism). MODE-S;
no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec/asm: a `plant_flag` (set the device-resident status bit) + `read_flag` (via the one non-perturbing call) +
an inverse-test verdict, with fail-safe-on-read-error. The reusable shape is 'a peripheral-resident bit whose
clearing-by-any-other-access makes it an out-of-band intrusion/liveness signal'. Modern instance: a host-planted
liveness/tamper bit in card state read through a privileged status path.

---
