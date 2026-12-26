# prim.io.bus_enumerate_assign — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.bus_enumerate_assign`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 SmartPort firmware). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM.** Enumerate the devices on a daisy-chained bus and assign them ascending logical unit
numbers. Starting at unit #1, install the FIXED logical devices first in priority order (RAM Disk → ROM
Disk → AppleDisk 3.5), each by an INIT call that returns carry to say "present/absent" and consumes the
next unit number on success. Then for the chained physical devices: reset the chain (hard /RESET pulse +
phase clear), send a DefID/INIT command packet to "the next device" and wait for a status reply; a
non-zero/answering device takes the current unit and the count increments; the first NO-ANSWER ends the
walk. The total count is stored (`NumDevices`); a powerup-flag pair (`Power1`/`Power2` = value, ~value)
is set so the (expensive) enumeration is done ONCE per cold reset and skipped thereafter. Finally a
control-panel-selected boot device rebuilds the unit **remap table** so the chosen device maps to the
boot position.

**DATA MODEL.** `Unit` (running assignment); fixed-device unit slots `RamUnit/RomUnit/DumbUnit/SmartUnit`;
the `ReMap` table (ProDOS-unit → logical-unit); `NumDevices`; init-mode codes PwrUpReset($00)/ColdReset
($40)/CommReset($80); the powerup signature `PBBValue=$A5` stored as (Power1, Power2=~Power1); boot-device
byte from battery-RAM `BramBuffer+$28`.

**INVARIANTS.**
- enumeration runs once per cold boot, gated by the Power1/Power2 = (v, ~v) complement check (a corrupted
  pair forces re-enumeration — the complement is the integrity guard).
- fixed logical devices are assigned BEFORE chained devices, lowest unit first, each only if its INIT
  succeeds (carry-clear); a CommReset ($80) init only re-IDs the chained (SmartBus) devices, not the
  logical ones (`assignflg` BMI skips the remap).
- the walk terminates at the first non-answering device (statbyte ≠ 0 from the reply ends MorDevices).
- the remap table defaults to identity (01 02 03 04) then is patched so the control-panel boot device
  (disk/RAM/ROM) occupies the boot slot.

**EVIDENCE.** AssignID saves/restores the trampled ProDOS params on the stack; MorDevices sends INIT and
counts on a good statbyte; the Power1/Power2 complement gate appears at both Reset and the mainline
forced-INIT check. Dated: 06-Mar-85 MSA "Init code (all reset vs. comm reset)"; 18-Dec-86 RBM
"Fixed parameter organization so Read & Write work for more than block 0".

**PROVENANCE.** GS/OS 6.0.1 SmartPort `smartdrvr.aii` AssignID/MorDevices/ResetChain/InitMap/MapTime
(Michael Askins 1985, Ray Montagne). occ. 1. MODE-S, owned-redrawn.

## PROVENANCE
GS/OS 6.0.1 (owned-redrawn distillation; no Apple code copied). occ. 1.
