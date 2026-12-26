# prim.io.driver_module — CANONICAL SPEC (the GS/OS device-driver module contract: 9-call dispatch + lifecycle + std status/control)

**CANONICAL PRIMITIVE:** `prim.io.driver_module`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleTalk drivers. Owned-redrawn.
> The block/character-driver COUNTERPART of `prim.io.fst_module` (the FST module contract); EVERY
> `gsos.drv.*` piece instantiates it (a STRONG cross-subsystem MERGE target — later drv pieces FOLD here).

## ALGORITHM (language-neutral)

A GS/OS device driver is a loadable module the Device Dispatcher invokes by JSL. Call number in A selects one of nine functions through a bounds-checked jump table (>=9 => drvr_bad_req). STARTUP brings the driver up exactly once per cold boot (a start flag gates one-time DIB init / vector registration) and bumps a system-wide startup/shutdown refcount (SS_Count); SHUTDOWN decrements it and errors unless it is the last. OPEN/CLOSE maintain a per-device open count and reflect open state in the DIB status word. STATUS and CONTROL each dispatch a SUB-code through their own bounds-checked tables (the standard codes), validate the request count, copy bytes to/from the caller's status/control list, and set the transfer count equal to the validated request count. Unsupported calls return no_error via a shared null handler; bad sub-codes return drvr_bad_code; bad request counts return drvr_bad_parm. The contract is uniform across block drivers (.AFPn) and character drivers (.RPM/.APPLETALK).

## DATA MODEL

the GS/OS driver direct page (drvr_dev_num, drvr_call_num, drvr_buf_ptr/slist/clist, drvr_req_cnt, drvr_tran_cnt, drvr_blk_num/size, drvr_stat_code/ctrl_code, drvr_dib_ptr); the DIB (link/entry ptr, characteristics, block count, name, slot/unit, version, ID, status word); SS_Count (system refcount, IMPORT/EXPORT shared across the module's drivers); per-driver OpenFlag/OpenCount + start_flag; the status_table/control_table jump tables.

## INVARIANTS

- call number bounds-checked (>=9 => drvr_bad_req) before the indexed jump (== `prim.io.call_dispatch`).
- STARTUP is init-once: a start flag gates the one-time DIB init + async-vector registration; only the LAST shutdown tears those down.
- SS_Count is the module-wide life refcount: every logical driver inc's on startup, dec's on shutdown; shutdown errors unless SS_Count reaches 0.
- open state is reflected in the DIB status word so the Device Dispatcher and clients agree.
- STATUS/CONTROL sub-codes are bounds-checked into their own tables; out-of-range = drvr_bad_code (distinct from an out-of-range CALL = drvr_bad_req).
- request-count validation precedes any data move; on success drvr_tran_cnt = drvr_req_cnt.
- B register saved/restored (phb/phk/plb) around the dispatch.

## EVIDENCE

All three logical drivers share the identical entry/dispatch/lifecycle skeleton; SS_Count IMPORTed + inc/dec symmetrically; the status_table/control_table match the documented GS/OS standard codes; rpm.aii's status/control handle vendor sub-codes then 'jsl gen_dispatch' to the standard handler. Dated invariants: 04-Aug-88 MSD reset-rebuilds-DIBs, 15-Dec-88 unmount-used-invalid-P8-dev#, 06-Mar-93 JCM Pascal-length string-compare.

## PROVENANCE

GS/OS 6.0.1 .APPLETALK/.AFPn/.RPM drivers — TGH (original 03/27/88), MSD (reset/shutdown/flush fixes), DAL (6.0.1d12), JCM (6-Mar-93 unmount fix), SS (6.0.1 final). occ. 3 in this piece; cross-subsystem occ. = every gsos.drv.*. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

c: a driver_module<Ops> harness providing the dispatch table, SS_Count/OpenCount lifecycle, and the standard status/control sub-dispatch (the GS/OS-native counterpart of fst_module).

---
