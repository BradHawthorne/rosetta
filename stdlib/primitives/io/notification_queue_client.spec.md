# prim.io.notification_queue_client — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.notification_queue_client`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM

To learn of asynchronous system events (here: disk insert/eject) without polling the hardware, register a notification-queue element with GS/OS. The element is a fixed header: {link:long (GS/OS fills), reserved:word, signature:word=$A55A, eventFlags:long (the mask of events wanted — $18 = inserts+ejects), eventCode:long (GS/OS writes the current event here before calling)}. GS/OS calls the element's code IN-LINE at notify time with A = the device# that switched and the eventCode field set. The callback runs in an UNKNOWN context, so: (1) phk/plb to fix the data bank to its own; (2) it must NOT do heavy work at notify time — instead it RE-ACQUIRES the owner's DP via GetWAP($0017), records the switch (which device, insert-vs-eject from eventCode & $10, special-cases an eject of the currently-displayed volume) by setting FLAGS in the owner's globals, and returns immediately. (3) The real work is DEFERRED: a separate routine (ServiceDiskSwitch) called from the modal loop reads those flags and does the expensive rescan/redraw. A throttled poller (PollDevices, gated by a GetTick delta) deliberately makes DStatus calls across devices to TRIGGER the notification if one is pending. This is the classic register-once / flag-in-callback / service-in-loop deferral, with a self-maintained static device table to skip non-removable/5.25 devices from polling.

## DATA MODEL

Queue element: link:long, reserved:word, signature:word ($A55A), eventFlags:long ($18), eventCode:long. Owner globals touched via [WAP],y at notify: DeviceSwitched:word, TypeOfSwitch:word, CurrentEjected:word, NumVolumes:word. StaticDeviceTable[256] (1 byte/device*2 index): $8000=non-removable, +n=5.25, 0=poll-this. The deferral flags (TypeOfSwitch nonzero => a switch is pending) drive ServiceDiskSwitch.

## INVARIANTS

- The element signature MUST be $A55A or GS/OS rejects it from the queue.
- The callback does MINIMAL work (set flags, return) — it runs at notify time in an arbitrary context; all real work is deferred to ServiceDiskSwitch in the event loop (set-flag-in-callback / service-in-loop).
- The callback re-acquires its DP via GetWAP (it cannot assume DP/B) — same reentrancy invariant as modal_filter_hook.
- eventCode & $10 distinguishes eject (set) from insert (clear); NumVolumes is incremented on insert / decremented on eject, and an eject of curDev sets CurrentEjected to force a list redraw IFF no later insert supersedes it.
- PollDevices must SKIP entries flagged in StaticDeviceTable (non-removable/5.25) — polling them is wasteful and, for some, harmful; the table is rebuilt each scan.
- The poll is throttled (GetTick delta >= 40) so the device bus isn't thrashed every event-loop pass.

## EVIDENCE

custompopup.aii NotificationPROC (the Reserved1/Reserved2/Signature dc.W $A55A/Event_flags dc.L $18/Event_code header; phk/plb; GetWAP DP; eventCode&$10 eject branch; NumVolumes inc/dec; CurrentEjected on curDev eject); ServiceDiskSwitch (reads TypeOfSwitch, defers the rescan/redraw); PollDevices (StaticDeviceTable skip + DStatus to trigger); InsertIntoList (table maintenance); the GetFilter tick-delta gate before PollDevices. Change-log 15-Feb-90: 'install myself in the GS/OS notification queue for disk switch events.'

## PROVENANCE

GS/OS 6.0.1 StdFile custompopup.aii (NotificationPROC/ServiceDiskSwitch/PollDevices) — Harry Yee (original popup 8/25/89), DAL (eject/format/tape fixes). occ. 1.

---
