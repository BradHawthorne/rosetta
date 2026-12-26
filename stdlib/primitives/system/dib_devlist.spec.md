# prim.system.dib_devlist — CANONICAL SPEC (the Device Dispatcher's DIB list: maintain, index-by-device#, lifecycle-walk)

**CANONICAL PRIMITIVE:** `prim.system.dib_devlist`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/` (sibling of `prim.io.device_probe`)

> MODE-S source-input distillation of the GS/OS 6.0.1 Device Dispatcher. Owned-redrawn.
> The PRODUCER side (the dispatcher OWNS + walks the device list); `prim.io.device_probe`
> is the CONSUMER side (an FST scanning DIBs by device-ID). Cross-referenced, not merged.

## ALGORITHM (language-neutral)

The Device Dispatcher owns the authoritative list of installed devices. Each device is a Device Information Block (DIB): a fixed record holding device-ID, slot/unit, driver entry, and a removeable-media flag. The dispatcher maintains:
- a DIB COUNT + a contiguous device list indexed by a 1-based device number;
- SET-DIB-PTR: given a device number, point a direct-page DIB pointer at that record (the per-call selector every dispatch uses);
- a small COMMAND dispatch (startup, set-DIB, shutdown, full-shutdown) via a bounded jump table (= `prim.io.call_dispatch`);
- BOOT install: if a boot driver pre-exists install its DIB first; else generate drivers by probing firmware;
- SHUTDOWN walk: iterate the whole list shutting each driver down, SAVING/RESTORING the device-number index around any nested OS call (9/5/91 fix — the loader trashed the index); FULL-shutdown additionally EJECTS every removeable-media driver (3/11/91);
- boot-driver replacement: a later driver replacing BOOT.DRIVER sends it Shutdown but does NOT remove it from memory (7/12/91 dangling-pointer fix).

## DATA MODEL

- DIB record: {device-ID, slot/unit, driver-entry ptr, removeable-flag, status fields}.
- device list: count + contiguous DIB array, 1-based device number = the index.
- drvr_dib_ptr (direct page): the currently-selected DIB.

## INVARIANTS

- Device number is a stable 1-based index; device 0 = the dispatcher itself.
- set_dib_ptr is the SINGLE selector: every dispatch re-points drvr_dib_ptr before touching a device (9/5/91 fix).
- The shutdown walk preserves its loop index across any nested OS call.
- Identity is by DIB device-ID, not by slot guess (shared with `prim.io.device_probe`).

## EVIDENCE

Distilled from dev_dispatch / dev_d_table (the 4-command table), dib_count, set_dib_ptr, dd_boot/dd_shutdn/dd_full_shutdn, and the dated fixes (9/5/91 index-save, 7/12/91 boot-driver-replace, 3/11/91 full-shutdown eject, 9/26/91 hardware-independent slot bit).

## PROVENANCE

GS/OS 6.0.1 Device Dispatcher — Raymond B. Montagne (original), G. Branche (GAB, 1991 6.0d* fixes). (c) 1987-1992 Apple Computer, Inc. occ. many. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only first; cross-ref `prim.io.device_probe` (the scan consumer).

---
