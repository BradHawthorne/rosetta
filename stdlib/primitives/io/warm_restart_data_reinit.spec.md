# prim.io.warm_restart_data_reinit -- CANONICAL SPEC (restartable module: shutdown reinits mutable data from a pristine template)

**CANONICAL PRIMITIVE:** `prim.io.warm_restart_data_reinit`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk5.25 driver (the shutdn call). Owned-redrawn. A
> loadable driver that is RESTARTABLE (the DIB characteristics bit) must, at shutdown, restore all of its
> mutated static data to first-load state so a later startup runs against virgin data without a reload. No
> byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A loadable module's static data drifts during operation (timers count, a name counter increments, a status
table changes, a task header gets linked). A RESTARTABLE module must un-drift it at shutdown:

1. **reference-counted shutdown gate:** a shared flag counts active devices; shutdown of any but the LAST
   device returns BUSY (drvr_busy) -- the shared resources (the VBL task, the global tables) are only torn down
   when the last device leaves. Only then does the reinit run.
2. **tear down shared services:** remove the VBL/heartbeat task (_delheartbeat).
3. **reinit scalar drift:** zero all per-device timers, reset the unique-name counter to its initial value,
   re-zero the task header link and reset its count word.
4. **reinit table drift from an EMBEDDED PRISTINE TEMPLATE:** the device-status table (which mutated during
   operation) is bulk-restored by a MVN block copy from an immutable copy of its first-load contents that is
   compiled into the module (xtra_dstat...). The template is the single source of the virgin state.
5. **exit clean:** return no-error; the module's static image now matches first-load, so a subsequent startup
   re-probes hardware and re-installs the task against fresh data.

## DATA MODEL

the active-device count flag (vbl_task_flag, dual-purposed), the mutable state {dsw_timers[14], unique_name
counter, task header link+count, dstat_tbl[14] status words}, the EMBEDDED pristine template (xtra_dstat block
of {status,count} records) copied via MVN.

## INVARIANTS

- shutdown is REFERENCE-COUNTED: only the last device tears down shared state; earlier shutdowns return BUSY
  (the shared VBL task / tables must survive while any device is live).
- a restartable module restores ALL mutated static data, not just some -- the goal is a static image
  byte-identical to first-load (so the restart path needs no special-casing).
- table drift is restored from an EMBEDDED PRISTINE TEMPLATE (compiled-in), not by recomputation -- the template
  is the authoritative virgin state and the MVN is the cheapest exact restore.
- the reinit pairs with the startup probe: startup re-detects hardware and re-installs the task, so the two
  together make load/unload/reload idempotent.
- the MVN clobbers the DBR; it is bracketed by phb/plb.

## EVIDENCE

shutdn at AppleDisk5.25.src ~2869-2960: the `inc vbl_task_flag / bpl / lda #drvr_busy` ref-count gate;
`_delheartbeat`; the `stz dsw_timers,x` zeroing loop; `lda #' A' / sta unique_name` counter reset; the task
header re-zero; the `mvn xtra_dstat1,dstat1` block restore from the embedded xtra_dstat1..E template. The
revision history: 9/12/90 GAB 'The driver is now restartable!' + 3/18/88 RBM 'Shutdown returns busy for all but
last device'.

## PROVENANCE

GS/OS 6.0.1 AppleDisk5.25 driver shutdown -- Ray Montagne (RBM, the ref-counted busy gate 3/88), G.A. Branche
(GAB, the restartable reinit 9/12/90). (C) Apple 1988-1990. occ. 1 in this piece. MODE-S; no Apple code copied.

## IMPL (LAYER 2) -- ON DEMAND

c/asm: a `_reinit_from_template(dst, template, len)` MVN restore + the ref-count gate; reusable for any
restartable loadable module. The embedded-pristine-template + ref-counted-teardown is the reusable model; the
specific tables are the DISK][ instance. Uses prim.system.blockmove.


---
