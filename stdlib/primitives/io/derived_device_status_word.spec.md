# prim.io.derived_device_status_word -- CANONICAL SPEC (maintain device status from access results, not sensors)

**CANONICAL PRIMITIVE:** `prim.io.derived_device_status_word`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk5.25 driver (set_dev_stat + the dstat table +
> the read/write/status status-maintenance). Owned-redrawn. The Disk][ has no queryable status register, so the
> driver DERIVES a per-device status word (online / write-protected / disk-switched) as a side effect of every
> media access, and the status call reports those derived assumptions. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

GS/OS expects a device status word with ONLINE / WRITE-PROTECT / DISK-SWITCHED / INTERRUPT / BLOCK bits. The
Disk][ controller cannot be asked for this, so the driver synthesizes it:

1. **per-device word:** `dstat_tbl[14]` points at a {status-word, block-count-long} record per device. The
   status word is the inferred state.
2. **set/clear helper (set_dev_stat):** a single routine takes A = a bit MASK and carry = direction (carry set
   => OR the mask in; carry clear => AND the inverted mask out), indexed by the device's internal unit. Every
   access result is expressed as one or more set/clear calls.
3. **maintenance on access:** read/write/status update the word from what the access learned --
   - success => set ONLINE ($0010), fold in the write-protect bit sensed by RWTS (my_ibwpbit), clear DISK-SW.
   - offline error => clear ONLINE and WP ($0014 cleared).
   - write-protect error (on write) => set WP ($0004).
   - stale disk-switch timer => clear WP, return a synthetic disk-switched (see media_removal_timeout_sentinel).
4. **status call:** dev_stat copies the maintained word + the DIB block count into the caller's status list
   (doubling the block count for 256-byte/DOS-3.3 access). It re-senses WP live (via the int/ext WP path), then
   if the derived state shows OFFLINE or DISK-SWITCHED it calls the GS/OS SET_DISKSW system service so the file
   system layer learns the condition. A block-count-validity bit ($8000) is set when the block size is neither
   256 nor 512 (the count cannot be trusted).

## DATA MODEL

`dstat_tbl[14]` -> per-device {status-word, block-count-long}; the bit masks (ONLINE $10, WP $04, DISK-SW $01,
INTERRUPT $02, BLK-FLAG $8000); my_ibwpbit (the RWTS-sensed WP), the SET_DISKSW system-service vector.

## INVARIANTS

- the status word is DERIVED from access results, never read from a hardware status register (the Disk][ has none).
- one set/clear helper (A=mask, carry=set/clear-direction) is the sole mutator -- every state change is one call,
  so the word stays coherent.
- a status CALL reports last-access assumptions + a live WP re-sense; it does NOT spin the disk to fully re-probe
  (except the WP sense), so reported online/disk-switched state can lag reality by one access.
- OFFLINE or DISK-SWITCHED derived at status time MUST be handed to the GS/OS SET_DISKSW service (a CONDITION,
  not an error in the status list).
- the block-count-invalid bit ($8000) is set whenever the access block size is not 256 or 512 (count untrustworthy).
- the maintained word is reset to a known default ($0010 online) on warm restart.

## EVIDENCE

set_dev_stat ~1910 (the carry-directed OR/AND-NOT mask mutator, indexed via dstat_tbl); the read/write status
maintenance (`lda #$0010 / ora my_ibwpbit / sec / jsr set_dev_stat`, the offline `$0014` clear, the write
`$0004` WP set); dev_stat ~2182 (copy word+count, double count for DOS-3.3, live WP re-sense, the
`eor #$0010 / and #$0011 / jsl set_disksw` offline/switched handoff, the `$8000` validity bit). The 2/23/89 RBM
note: readblock updates internal status so a later status call reports WP from the prior access.

## PROVENANCE

GS/OS 6.0.1 AppleDisk5.25 driver status maintenance -- Ray Montagne (RBM, original derived-status model + the
2/23/89 readblock-updates-status fix), J.O. Andersen (JOA, the WP-bit on every call 7/88), G.A. Branche (GAB,
the 3/22/91 'return write-protected status' fix). (C) Apple 1987-1991. occ. 1 in this piece. MODE-S; no Apple
code copied.

## IMPL (LAYER 2) -- ON DEMAND

c/asm: a `_set_status_bits(unit, mask, set?)` helper + a `_report_status` that copies the derived word and
hands offline/switched to SET_DISKSW. Reusable model = derive-status-from-access + single masked mutator +
service handoff; the bit assignments are the GS/OS block-device instance.


---
