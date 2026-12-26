# prim.io.device_probe — CANONICAL SPEC (device-dispatcher DIB scan / status probe)

**CANONICAL PRIMITIVE:** `prim.io.device_probe`
**TAGS:** `{level: structural, form: spec-only}`  (GS/OS device-dispatcher scan; impl on demand)
**DOMAIN:** `io/`

> **Source-input distillation** of the AppleShare FST `startup` + `id_vol` (GS/OS 6.0.1). The value
> is the *device-discovery idiom*: how a system component finds (and interrogates) a driver by walking the
> GS/OS Device Dispatcher's DIBs. Re-authored, never byte-copied.

---

## ALGORITHM (language-neutral)

A GS/OS system component (an FST, a tool) that needs a specific class of driver — or needs to know what a
device currently holds — talks to the **Device Dispatcher** with three building blocks:

**(A) Find a driver by device-ID (the presence scan):**
1. Start at device number 1; issue a *Get-DIB* dispatcher call against it (device 0 = the dispatcher
   itself; setting the call's device field selects the target).
2. The dispatcher returns a pointer to that device's **Device Information Block (DIB)**. Read the DIB's
   **device-ID** field and compare it to the wanted class ID (e.g. AppleTalk, or an .AFPn protocol device).
3. On match, you have found the driver — keep its device number. On no match, increment the device number
   and repeat. A dispatcher error (no such device) ends the scan: the driver is absent.

**(B) Interrogate a found device (the status probe):**
1. With the device number set, issue a *Status* dispatcher call (a status code selects which information —
   e.g. "configuration") into a system general buffer.
2. Read the returned status record at its documented offsets: an **online bit** says whether media/a volume
   is present; further fields give the session/volume identity the FST will thread through later calls
   (see `prim.io.afp_marshal` `PutIDs`).

**(C) Act on the result:**
- Driver absent ⇒ the component declines to install (an FST returns an error so GS/OS unloads it), OR a
  context-specific shortcut applies (e.g. "booting over the network ⇒ assume the transport driver will
  arrive later" — a documented exception that avoids a chicken-and-egg at boot).
- Device offline ⇒ an offline error; online ⇒ proceed with the harvested identity.

## DATA MODEL

- **device number** — the dispatcher's 1-based index; 0 = the dispatcher itself.
- **DIB pointer** — returned by Get-DIB; its **device-ID** field identifies the driver class.
- **status record** — returned by Status into a buffer; carries an **online bit** + configuration fields
  (session ref, volume ID, name) at documented offsets.
- **call block** — the dispatcher parameter set: {device#, call#, buffer, request-count, status-code}.

## INVARIANTS

- **The scan terminates** — it advances on every miss and stops on the first dispatcher "no such device"
  error; it never loops past the device list.
- **Identity by DIB field, not by slot guess** — a driver is recognized by its DIB device-ID, so the same
  logical driver is found regardless of which device number it landed on.
- **Boot-order exception is explicit** — the "assume the driver arrives later when network-booting" branch
  is a named, documented shortcut, not silent failure; it exists because at network boot the dispatcher has
  not yet installed the transport drivers.
- **Status before use** — never assume a volume/session is present; the online bit gates it.

## EVIDENCE

Distilled from `startup` (scan for the AppleTalk device-ID `$001D`: `drvr_get_dib` loop incrementing
`dev_dev_id`, compare `dib_dev_id` against `atalk_id`, with the `priority_vec = $6B6B` network-boot
shortcut) and `id_vol` (find the `.AFPn` device-ID `$001E`, then `drvr_status` with `stat_config` into the
GBUF, test the `on_line_bit` at offset `device_status`, harvest session/volume identity). Correctness is
argued from the scan-terminates + identity-by-DIB invariants.

## PROVENANCE

GS/OS 6.0.1 AppleShare FST `startup` / `id_vol` — **Mark Day (MSD)**, with the network-boot and SCC-slot
shortcuts **David A. Lyons (DAL)**. occ. 2 (startup probe + per-volume id_vol). Source-input
distillation; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

- **`asm` (asmiigs):** `_FindDeviceByID(wantedID) -> devnum,carry` and `_DeviceStatus(devnum,code,buf)` —
  small dispatcher-call wrappers; the GS/OS-native form, filled when the device layer needs it.
- **`c` (cciigs):** a `find_device(id)` / `device_status(dev, code)` pair, authored from
  this SPEC.
