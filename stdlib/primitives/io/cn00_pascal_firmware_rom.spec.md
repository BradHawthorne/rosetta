# prim.io.cn00_pascal_firmware_rom -- CANONICAL SPEC (the Apple II $Cn00 slot-firmware ROM: Pascal-1.1 signature + offset table + magic-offset call space + $C8 expansion-ROM/MSlot ownership)

**CANONICAL PRIMITIVE:** prim.io.cn00_pascal_firmware_rom
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Serial Firmware slot-ROM images (port1.aii @ $C100, port2.aii @ $C200). Owned-redrawn. The published address-CONTRACT of an Apple II peripheral-slot firmware ROM: a fixed signature + an offset table the Pascal/BASIC OS reads to find the device's I/O entry points, plus the magic absolute offsets ($Cn05/$Cn07/$CnFB/etc.) the firmware protocol mandates, plus the $C800 expansion-ROM bank-in/out + MSlot ownership a multi-byte ROM needs. The HARDWARE-BUS contract a card must reproduce to be seen as a serial device. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A slot N occupies $CN00..$CNFF (256 bytes) of firmware ROM. The first bytes are an OS-readable descriptor:
- The BASIC-init entry at $CN00 (`SEP #$40 / BVS entr / NOP`): the V flag distinguishes the initial PR#/IN# entry (V set) from a subsequent I/O entry (V clear). $CN05 and $CN07 are the BASIC input/output entry points (a `SEC`/`CLC CLV` + a `BCC`/`BVC` to the common processor) -- their FIXED offsets are the Apple // firmware-hook contract (CSWL/KSWL point here).
- At a fixed offset: the Pascal-1.1 signature bytes ($01 = Pascal-protocol signature, $31 = a generic-device signature) followed by an OFFSET TABLE: INIT, READ, WRITE, STATUS (each a 1-byte offset within $CN00), then an OPTIONAL offsets marker, the EXTENDED-interface offset, and the interrupt-handler offset (0 = none). The OS reads $CN05/$CN07 (BASIC) or the signature+offset table (Pascal) to call the device.
- The Pascal entry points (INIT/READ/WRITE/STATUS) require the caller to set Y = $N0 (slot in high nibble); each entry does `INY` a fixed number of times so a single shared body can recover which call it is from Y's low nibble.
- MAGIC OFFSETS: the firmware reserves fixed addresses the system contract reads -- here $CN96 (ramforbid/rampermit ProDOS glue), $CND8 (the QSETUP/QPASCAL AppleTalk-protocol vectors), $CNE0 (BOOTSPACE -- the RAMDISPATCH boot trampoline), $CNFB-area, and $CNF9-$CNFF (the ID byte / former 'ATLK' tag). These offsets are FROZEN -- the ROM is padded (DCB.B to the next magic offset) so each lands exactly.
- $C800 EXPANSION ROM: a device needing more than 256 bytes claims the shared $C800..$CFFF space; it stores its slot number in MSlot ($07F8, the $C8 owner) and banks the $CX00 ROM in/out around any call into other firmware (the RDCXROM read; SETINTCXROM / SETSLOTCXROM to switch) so it can call COUT/SETHOOKS/etc. without losing its own ROM, restoring on exit.

## DATA MODEL

- the $CN00 image: {basic-init, basic-in@$05, basic-out@$07, Pascal-sig $01, dev-sig $31, offset-table[INIT,READ,WRITE,STATUS,opt,EXTEND,intr], body, magic-offset vectors, ID@$CNFF}.
- MSlot ($07F8): the slot id of the current $C8 expansion-ROM owner.
- the soft switches: RDCXROM ($C015 read = is internal ROM banked), SETINTCXROM ($C007), SETSLOTCXROM ($C006).
- Y = $N0 entry convention (slot in the high nibble).

## INVARIANTS

- the signature ($01,$31) + offset-table layout is the EXACT Pascal-1.1 firmware protocol -- an OS scans for it to recognize a device; changing it makes the device invisible. (port1 and port2 carry byte-identical structure, differing only in the device-specific body.)
- the magic offsets ($Cn05/$Cn07 BASIC hooks, $CnF5/$CnFB Pascal protocol, the device ID at $CnFF) are FROZEN absolute positions; the ROM is explicitly padded (DCB.B HERECn_xx..target) so the code lands at the contract address.
- the Y=$N0 + INY-cascade is how one shared body recovers the call type without a separate entry per call -- a space optimization that is part of the protocol (the caller MUST set Y).
- $C8 ownership is exclusive and stateful: a firmware that calls OTHER firmware MUST save the current ROM-bank state (RDCXROM), claim its own ($CX00) via SETINTCXROM, do the call, and restore (SETSLOTCXROM) -- else it returns to find its own ROM banked out. MSlot records the owner so an interrupt or a re-entry can restore correctly.
- the BASIC-init V-flag test distinguishes first-entry (do defaults) from I/O-entry (don't re-default) -- the C1Flag/defaults interplay depends on it.
- the two ports are a PARAMETERIZED TEMPLATE: only the slot constant ($C1/$C2) and the hardware index ($3C/$3B) differ; the ROM image is otherwise generated identically (the proof a served ROM is data-driven).

## EVIDENCE

Begin_C1: `SEP #%01000000 / BVS entr1 / NOP` then `SEC` (in@$05) and `CLC/CLV/BVC entr1` (out@$07); the DC.B $01,$31 signature; DC.B P1INIT/P1READ/P1WRITE/P1STATUS, DC.B 0 (opt marker), DC.B EXTEND, DC.B 0 (no intr). P1INIT..P1STATUS are `INY` cascades into a shared body that reads Y. The padding: `HEREC1_01 EQU *-Begin_C1+$C100 / DCB.B $C196-HEREC1_01,0` (and $C1D8/$C1E0/$C1F9 the same) lands each magic vector. C1XX/C1XXGO/C1XXRET (XCE / JML [execaddr] / CLC XCE RTL) + C1PRODOS are the $C8-space ProDOS/boot trampolines. The MSlot store (`lda #$C1 / sta mslot`) in EXTEND. CmdR's `lda RDCXROM / pha / sta SETINTCXROM ... sta SETSLOTCXROM` is the $C8 bank save/restore around COUT/SETHOOKS. GETSTAT reads the acia status (`lda SCCCmd,y`) -- the firmware's STATUS primitive.

## PROVENANCE

GS/OS 6.0.1 IIgs Serial Firmware slot ROMs (port1.aii/port2.aii) -- Michael Askins (MSA); Apple 1986. occ.1 (template instantiated x2). The $Cn00 Pascal-1.1 firmware protocol + the $C8 expansion-ROM model are the published Apple II peripheral-card firmware contract. MODE-S; no code copied.

## IMPL (LAYER 2) -- ON DEMAND

spec-only: a cn00_pascal_firmware_rom<dev> template that lays out the signature + offset table + magic-offset padding + the $C8/MSlot bracket; the model a served-$Cn00 ROM (or a firmware decoder that must recognize the protocol) instantiates per slot.
