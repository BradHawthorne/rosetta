# prim.io.peripheral_code_download_execute — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.peripheral_code_download_execute`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.peripheral_code_download_execute — CANONICAL SPEC (inject + run 65xx code in an intelligent peripheral's RAM via the device-command ABI)

**CANONICAL PRIMITIVE:** `prim.io.peripheral_code_download_execute`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 UniDisk-3.5 driver (do_set_address / do_download /
> dnld_disk_sw / delete_patch + the SmartPort set-address/download/execute control templates). Owned-redrawn.
> The host stages executable machine code INTO an intelligent peripheral's RAM and then runs it, using the
> device's own command protocol — the peripheral is a coprocessor, not a dumb mechanism. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A UniDisk-3.5 is an intelligent SmartPort device: it has its own 65xx CPU + RAM, and its command protocol exposes
three control calls that together form a generic CODE-STAGING ABI:

1. **SET ADDRESS (control $06):** point the device's internal download cursor at a target RAM address. The host
   builds a control list `{count=2, target-address:word}` in the bank-$00 scratch buffer and issues a SmartPort
   control $06 to the unit. (do_set_address: A = target address.)
2. **DOWNLOAD (control $07):** stream a payload of N bytes into the device RAM starting at the cursor. The control
   list is `{count:word, payload-bytes...}`; the count word MUST be EVEN (a device-protocol constraint, asserted
   at assemble time). (do_download / do_other_dnld for a table of JMP-vector bytes.) A driver typically does
   SET-ADDRESS then DOWNLOAD as a pair (dnld_disk_sw: set $0700, download the 70-byte payload).
3. **EXECUTE (control $05):** transfer control to a downloaded routine. The control list is an EXECUTE register
   frame `{count=6, A,X,Y:bytes, P:byte, PC:word}` — the device loads those registers and JSRs the given PC in
   ITS address space, returning to the host when the routine RTSes. (executesw runs $0700 to install; execute_res
   runs a ROM address $E7D9 to RESET/de-install.)

The driver keeps PRE-BUILT control-list templates for each (set/download/execute) and copies the relevant one
into the bank-$00 buffer before dispatching through the device core (see bank0_dispatch_image_relocate). De-
install is symmetric: an EXECUTE of the device's own reset entry (or a download of a null/rts stub) tears the
injected code down at shutdown — a load-bearing lifecycle invariant (the peripheral must not run host-installed
code after the host releases it).

## DATA MODEL

The three control templates (set_addr=ctl $06, download=ctl $07, executesw/execute_res=ctl $05 with the 6-byte
{A,X,Y,P,PC} execute frame), the EVEN-count constraint, the target-address cursor, the payload byte-count word,
the device reset entry ($E7D9) used for de-install.

## INVARIANTS

- the peripheral is a CO-PROCESSOR: code is injected + run in ITS RAM/CPU, addressed in ITS address space, via
  the DEVICE command ABI (not the host's loader/patch path).
- set-address THEN download is the staging pair; the download count word is ALWAYS even (a protocol rule, assert
  at build time).
- EXECUTE carries a full register frame {A,X,Y,P,PC}; the device sets those and calls PC, returning on RTS.
- de-install is MANDATORY + symmetric (execute the device reset / download a null stub at shutdown) — the
  peripheral must not run host-staged code once the host releases the device.
- all three calls go through the device's normal command path (no special hardware access), so the same path a
  bus snoop sees for a read also carries the code injection.

## EVIDENCE

do_set_address / do_download / do_other_dnld / dnld_disk_sw / delete_patch in UniDisk3.5.src; the set_addr (ctl
$06) / download (ctl $07) / executesw + execute_res (ctl $05, {count 6, A,X,Y,P,PC}) templates; the
`if (((parms_end-parms_start)//2)<>0) aerror 'Uneven # of bytes'` even-count assert; execute_res PC $E7D9 (the
de-install). Dated: 7-Apr-89 RBM (ported startup/shutdown so startup DOWNLOADS+EXECUTES the disk-switch support
code and shutdown RESETS the internal hooks, removing the patch).

## PROVENANCE

GS/OS 6.0.1 UniDisk-3.5 driver — RBM (the download/execute disk-switch-support staging, 7-Apr-89), FAB (forced the
generated driver to REMOVE downloaded code on shutdown, 9-Aug-88). (C) Apple 1988-1991. occ. 1 in this piece;
FOUNDING primitive consumed by downloaded_access_sentinel + peer_dispatcher_splice_patch. MODE-S; no Apple code
copied.

## IMPL (LAYER 2) — ON DEMAND

spec/asm: a `peripheral_stage(target, payload, len)` = set-address + even-padded download, and a `peripheral_exec
(A,X,Y,P,PC)` register-frame execute, plus a mandatory `peripheral_unstage` (reset/null-stub). The reusable shape
is the THREE-call code-staging ABI + the de-install invariant. The DIRECT modern instance is a host staging +
running a routine on an intelligent peripheral's coprocessor over the device bus.
