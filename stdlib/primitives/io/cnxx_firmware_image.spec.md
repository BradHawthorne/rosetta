# prim.io.cnxx_firmware_image — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.cnxx_firmware_image`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral, owned-redrawn).** The structural CONTRACT of a slot-card's host-visible firmware
ROM: a 256-byte `$CnXX` page + a `$C800`-space body + the bringup that installs them. The `$CnXX` page is a
fixed layout the Apple II firmware scan + ProDOS/SmartPort dispatch require:
1. **ID/entry head:** the first bytes are the magic ID marks (`LDX #$20`/`LDX #$00`/`LDY #$03`/`LDA #$00` — the
   `$Cn01=$20, $Cn03=$00, $Cn05=$03, $Cn07=$00` SmartPort/disk-device signature) followed by a multi-entry
   branch vector: a `BVS *`/`BVC *` whose target byte is PATCHED at bringup to reach the real entry (so the page
   self-modifies from a "lock-up loop" into a live dispatcher).
2. **entry points:** `Bootptch1`/`GOEntry` (PR#n boot), `PDIentry` (ProDOS, CLC), `PCIentry` (SmartPort, SEC),
   `UserTestEntry` (diagnostics) — all funnel through `GOEntry` which saves V/I/C, claims `$C800`, saves MSLOT.
3. **signature trailer:** at `$CnFB` the `SmartSig` byte (Extended+Additional SmartPort), the `$00,$00`
   "use status for block size", the `%10111111` ProDOS-block-device type byte, and at `$CnFF` the offset of
   PDIentry within the page (the ProDOS-interface entry the firmware-scan jumps to). The page MUST be exactly
   256 bytes (an assemble-time assertion).
4. **bringup (`CopyRom2Ram`):** the card copies its physical ROM images into the host-window pseudo-ROM banks
   (`$CnXX`-image, `$CA00`/`$CC00`-images), then PATCHES the lock-up `BVS`/`BVC` offsets to release the host
   into `GOEntry`, and RTS-stubs the per-unit notifier "user" routines. Cold-vs-warm reset is arbitrated by
   comparing a 4-byte power-up constant in RAM vs ROM.

**DATA MODEL.** the `$CnXX` 256-byte page (`Host_CnXX_Code`); the `$Cn01/03/05/07` ID bytes; `$CnFB` SmartSig +
type byte; `$CnFF` PDIentry offset; the `Bootptch1/2` self-modified branch slots; the `Host_*_pseudoROM` window
bank targets; `pwrcon` (the cold/warm power-up constant); the `N0_index` ($Cn→$N0 slot-to-devndx) table.

**INVARIANTS.**
- the `$CnXX` page is EXACTLY 256 bytes and the `$CnFB`/`$CnFF` signature+offset are at fixed positions (the
  firmware scan + ProDOS dispatch read them by absolute offset) — assemble-time `aerror` guards enforce it.
- `GOEntry` claims the `$C800` space (`LDA $CFFF` to reset all slots, then call own `iorts`) with interrupts
  OFF, and saves `$Cn` into MSLOT so an ISR can restore the right `$C8xx` bank.
- the lock-up-loop self-patch is the bringup gate: until the card patches the `BVS`/`BVC` offset, the host
  spins safely in the `$CnXX` page (the card isn't ready); patching it RELEASES the host — a one-way bringup
  handshake.
- the host-image is COPIED from card ROM into card RAM that appears as the window, so the host runs the card's
  firmware out of the window (the card can re-copy/re-init it on reboot).

**EVIDENCE.** Host.aii `Host_CnXX_Code` (the 256-byte page, the `CnXX_length <> 256` assert), the `$CnFB`
SmartSig trailer, `GOEntry`/`PDIentry`/`PCIentry`/`Bootptch1/2`; Reset.Init.Idle.aii `CopyRom2Ram` (the
window-image install + the BVS-offset release patch), `Begin`/`pwrChk` (cold/warm arbitration). NuMustang.aii
ORG map. Folds the `multi_entry_fw_vector` instance + the `prodos_fw_signature` instance into this structural
superset.

## PROVENANCE
John O. Arkley (JOA, card firmware 1991) + Todd Rudin (checksum.c + self-test 1991); disk-codec layer inherits SmartPort/AD3.5 lineage (M.Askins, R.Montagne, G.A.); (C) Apple 1991. MODE-S owned-redrawn, no Apple code copied. occ. 1.
