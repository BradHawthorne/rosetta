# prim.io.rom_version_keyed_resource_resolve — CANONICAL SPEC (the ROM-version-keyed multi-source resource-resolution ladder)

**CANONICAL PRIMITIVE:** prim.io.rom_version_keyed_resource_resolve
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/  (HARDWARE-BUS CONTRACT)

> MODE-S distillation of the GS/OS 6.0.1 Fizzy slot/channel resolution (IDRom + from_cp/got_channel ladder). Owned-redrawn. How boot code resolves a hardware resource (which slot + which port/channel AppleTalk is on) from DIFFERENT sources depending on the ROM version — newer ROMs publish it in Control-Panel BRAM, older ROMs require deriving it from raw slot settings. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The needed resource (slot + channel/port) can come from up to three sources, tried in priority by the machine's ROM version + the active hardware:

1. read the ROM version (IDRom $FE1F -> Y, strip the prototype bit #$7F).
2. IF the active hardware is the newer transport (EtherTalk, BootHardware>=2): the slot/port were already published by an earlier stage into the agreed cells ($E101C0 port / $E101C1 slot) -> use them directly (from_cp).
3. ELSE IF ROM version >= 2 (ROM 03+): the CONTROL PANEL published slot+port into the SAME $E101C0/C1 cells -> read+mask them to a byte (from_cp).
4. ELSE (ROM 01): there is no Control-Panel publication. DERIVE the channel from the raw BRAM slot-1/slot-2 settings: assume slot 7; read the slot-1 setting via ReadBParam($0021); if it is 'Your Card' channel stays 1, if 'Printer Port' channel becomes 2; then WRITE the derived slot/channel BACK into the $E101C0/C1/C2 cells so the later-loaded driver can depend on them (the 22-Aug-92 MSD fix: 'store the slot and port at $E1/01C0..2 so the ATBoot driver can depend on them').
5. the resolved {slot, channel} flow to the manifest loader's call pass (passed to each protocol module).

The keystone: the DESTINATION cells ($E101C0..C2) are a UNIFORM contract — every source writes them, every consumer reads them — but WHICH source fills them is ROM-version-keyed, and the oldest ROM must SYNTHESIZE the value the newer ROMs' firmware/Control-Panel provides.

## DATA MODEL

- the resolved cells: $E101C0 ATPortNumber/channel, $E101C1 ATSlotNumber, $E101C2 RPMSlotNumber (1 byte each, the uniform contract).
- the sources: (a) earlier-stage publication (EtherTalk), (b) Control-Panel BRAM (ROM03+), (c) raw slot-1/2 BRAM settings (ROM01, derived).
- the version key: IDRom result (0-prototype-stripped); BootHardware (1/2).

## INVARIANTS

- the $E101C0..C2 cells are the SINGLE source of truth for downstream consumers regardless of how they were filled.
- the resolution is a PRIORITY LADDER keyed on {hardware, romVersion}: EtherTalk-published > ControlPanel(ROM03+) > derived(ROM01).
- the oldest path SYNTHESIZES + WRITES BACK the cells (a ROM-01 machine ends up with the same cell contract a ROM-03 machine gets for free).
- BRAM-derived values are read through the standard BParam accessor (bram_param_accessor), so a malformed setting falls back to a documented default (slot 7, channel 1).

## EVIDENCE

Fizzy.aii: IDRom 'and #$7F' romvers; the BootHardware 'cmp #2 / bge from_cp' EtherTalk arm; the romvers 'cmp #2 / bge from_cp' ROM03 arm; the ROM01 from-scratch derivation (ReadBParam $0021 slot-1 setting -> channel 1 or 2) + 'sta ATPortNumber / sta ATSlotNumber' write-back; the 22-Aug-92 MSD header note. The same $E101C0/C1 cells are read in Boot.aii (EtherTalk publication) + the Control Panel (ROM03). NetPrefs/control-panel are the BRAM-source siblings.

## PROVENANCE
Mark Day (MSD), Richard B. Hoiberg (RBH), Greg Seitz, David A. Lyons (DAL), David Su (DES); Apple 1983-1993. Owned-redrawn; DES against public FIPS-46; no Apple bytes copied. occ. 1.
