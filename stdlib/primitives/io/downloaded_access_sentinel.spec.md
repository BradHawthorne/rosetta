# prim.io.downloaded_access_sentinel — CANONICAL SPEC (download a sentinel routine into controller RAM + poll its flag)

**CANONICAL PRIMITIVE:** `prim.io.downloaded_access_sentinel`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleDisk-3.5 driver (set_extaccess / access_detect / the
> DownLoad calls + the per-DIB access flags). Owned-redrawn. To detect that SOMEONE ELSE (an app bypassing the
> driver) touched the device, the driver DOWNLOADS a tiny detector routine into the controller's writable "ROM"
> that sets a host-memory flag on any access; the driver polls the flag. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

GS/OS's cache assumes the driver is the only path to the media. A direct firmware access by an application would
silently invalidate the cache. The driver guards against this WITHOUT polling hardware, by INSTRUMENTING the
controller:

1. **download the sentinel:** via the firmware's SetAdrs + DownLoad control calls, write a ~7-byte routine into
   the controller card's writable code space ("ROM"). The routine, when the firmware dispatches an access for
   this unit, writes $FF into a HOST-MEMORY byte (the DIB's access flag) — the download patches the routine's
   store-address operand to point at THIS DIB's flag (dibXflag_adrs+1 patched with the DIB address + offset).
   For the internal SmartPort the equivalent is a firmware HOOK (access_detect on the main vector) that compares
   the firmware's internal unit id and sets dib1acc_flag/dib2acc_flag.
2. **poll the flag (check_access):** on every driver call except startup, read the DIB's access flag; if set, an
   external access occurred -> mark the VCRs disk-switched, flush the cache, reinstall the hooks, and return a
   pseudo disk-switched error. The flag is cleared on the way out (func_ret) so the next access is detectable.
3. **teardown:** on shutdown the downloaded sentinel is NULLIFIED (an `rts`-only stub is downloaded over it) so
   the card doesn't write a flag into memory the driver no longer owns — a critical lifecycle invariant.

## DATA MODEL

the per-DIB access flags (dib1acc_flag..dib8acc_flag), dib_acc_flag (the DIB offset), the SetAdrs/DownLoad
control templates (setAdrs_list/dnLoad_list/dnLoad_list2 — the last is the nullifying stub), the dwnldAdrs table
(per-unit card download address), access_detect (the internal-slot firmware hook).

## INVARIANTS

- detection is by INSTRUMENTATION pushed into the device, not by polling — the device tells on the intruder.
- the downloaded routine's store address is patched to the OWNING DIB's flag so each device's sentinel writes
  its own flag.
- the flag is checked on every call (except startup) and CLEARED on exit so the next external access is fresh.
- on a detected access: flush cache + mark VCRs switched + reinstall hooks + return pseudo-disk-switched (the
  cache-coherency response).
- the sentinel MUST be nullified on shutdown (download an rts stub) — leaving it would corrupt freed memory on a
  later reboot. (GAB 1/15/92.)

## EVIDENCE

set_extaccess/access_detect in AD3.5.main; the nullify in shutdn (AD3.5.cmds); setAdrs_list/dnLoad_list/
dnLoad_list2/dibXflag_adrs in AD3.5.data; check_access/func_ret flag clear in AD3.5.main. Dated: 23-Jun-88 RBM
(added the firmware-access detect patch), 15-Jan-92 GAB (nullify the downloaded code on shutdown).

## PROVENANCE

GS/OS 6.0.1 AppleDisk-3.5 driver external-access detector — RBM (23-Jun-88 original), GAB (the shutdown nullify
1/92). (C) Apple 1988-1992. occ. 1 in this piece. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

asm: a `_download_sentinel card_addr, flag_addr` (patch the store operand + DownLoad) + a `_poll_sentinel flag`
check/clear + a `_nullify_sentinel` shutdown stub; the instrument-the-device + per-owner-patch + nullify-on-
teardown is the reusable cache-coherency-vs-bypass discipline. Broadly relevant: any bus-observing (snooping)
agent IS a sentinel — this is the host-side coherency contract it must respect.
