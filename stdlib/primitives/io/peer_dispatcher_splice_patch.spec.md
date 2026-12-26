# prim.io.peer_dispatcher_splice_patch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.peer_dispatcher_splice_patch`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.peer_dispatcher_splice_patch — CANONICAL SPEC (a downloaded payload that re-vectors the PEER device's own command dispatcher)

**CANONICAL PRIMITIVE:** `prim.io.peer_dispatcher_splice_patch`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 UniDisk-3.5 driver (the disksw_data routine downloaded to
> $0700 in the drive's RAM). Owned-redrawn. The injected payload installs ITSELF inline with the peripheral's own
> firmware command dispatcher, intercepts selected commands, and injects a condition into the peer's command
> flow — the host-staged code modifies the PEER's behaviour, not the host's. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The disk-switch (media-change) support that UniDisk-3.5 firmware lacks is added by DOWNLOADING a ~64-byte routine
into the drive's RAM (at $0700) and executing it once to self-install. Running INSIDE the peripheral, the payload:

1. **save + re-vector the peer dispatcher:** copy the drive's existing main command vector (vector_hook $0087, 3
   bytes of a JMP) into the payload's own `execute` slot, then overwrite vector_hook to point at the payload's
   `swstat` filter — so every SmartPort command the drive receives now enters the patch first. (The host had
   downloaded a parallel JMP-vector table, do_other_dnld, of the firmware entry points the patch chains to.)
2. **arm a device-resident flag:** write a sentinel byte ($C0, bit 6 set = 'not ejected') into the eject-state
   zero-page location (mideject $006F); the drive's own EJECT code clears bit 6 when an eject occurs.
3. **filter commands (swstat):** on each command, branch on the command code (cmdcode $004C): a STATUS call ($00)
   checks the eject flag; an INIT call ($05) RESTORES the original hooks (init_hooks) and chains to the real
   vector (self-uninstall on re-init); read/write-block + read/write-bytes commands are gated.
4. **inject the condition:** for a gated media-access command, if the eject flag's bit 6 is clear (an eject
   happened), the patch writes a DISKSW error code (disksw+$80) into the firmware's status-return byte (statbyte
   $005E), zeroes the transfer byte-count ($003F/$0040), re-arms the flag, and returns the error THROUGH the
   peer's normal command-completion path — so the host sees a real SmartPort DISKSW error.
5. **chain otherwise:** an un-gated command JMPs to the saved real vector (`newhook`/`execute`) — the patch is
   transparent except for the injected condition.

The payload is constrained: it lives at a FIXED peripheral address and may NOT exceed 64 bytes or move (the rest
of the drive's free RAM is reserved for the developer community) — a hard size/placement contract on the injected
code.

## DATA MODEL

The peer zero-page contract the payload reaches into (vector_hook $0087 main entry, cmdcode $004C, statbyte
$005E, mideject $006F eject-state, bytecount $003F/$0040), the saved-vector slot, the chained firmware-entry JMP
table (do_other_dnld), the DISKSW error code, the 64-byte fixed-placement constraint.

## INVARIANTS

- the patch RUNS ON THE PEER and re-vectors the PEER's own dispatcher (host-staged, peer-resident behavior).
- it SAVES the original vector and CHAINS to it for un-gated commands (transparent except the injected condition).
- only specific commands (rd/wr-block, rd/wr-bytes) are gated; status/init are special-cased (init self-uninstalls).
- the injected condition is returned through the peer's NORMAL completion path (a genuine device error, not a
  host fabrication) — the host's error handling is unchanged.
- the payload obeys a HARD size/placement contract (fixed address, <= 64 bytes, must not move) — peripheral RAM
  outside it is reserved.

## EVIDENCE

The disksw_data block in UniDisk3.5.src (init/movehook/init_mid/swstat/not_init/cmd_chk/execute) downloaded to
$0700; the documented peer zero-page equates (mideject $006F, vector_hook $0087, cmdcode $004C, statbyte $005E,
bytecountl/h $003F/$0040); the comment 'cannot move and cannot grow beyond the length of 64 bytes ... reserved
for the developer community.' Dated: 7-Apr-89 RBM (startup downloads + executes disk-switch support; shutdown
resets the internal hooks, removing the patch), 3-May-89 RBM (fixed missing disk switch on status $00, both
insertion + ejection reported).

## PROVENANCE

GS/OS 6.0.1 UniDisk-3.5 driver downloaded disk-switch payload — RBM. (C) Apple 1988-1991. occ. 1 in this piece;
CONSUMER of peripheral_code_download_execute; remote counterpart of prim.io.firmware_hook_patch. MODE-S; no
Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec/asm: an injected `dispatcher_splice` = save-vector + re-vector + per-command filter + chain-or-inject,
subject to a fixed-address/bounded-size contract. The reusable shape is 'host-staged code that re-vectors the
PEER's dispatcher to add a behavior'. Modern instance: an injected card routine splicing the card's command loop
to add a snoop/serve hook on the device side.

---
