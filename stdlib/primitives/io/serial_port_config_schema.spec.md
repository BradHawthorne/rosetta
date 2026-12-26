# prim.io.serial_port_config_schema — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.serial_port_config_schema`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 A.U.G Control Panel). No Apple code copied.
> ROLE: Define the serial/modem-port PERSISTENT parameter block -- the exact battery-RAM cells, their enumerated value semantics, and the defaults -- that the Control Panel EDITS and the serial firmware later MATERIALIZES into the SCC. The human-facing WRITER face of the serial-port hardware-config contract (config_to_register_remap is the firmware READER face).

## ALGORITHM
THE SERIAL-PORT CONFIG CONTRACT, editor side. The modem/printer-port CDEV does NOT touch the SCC ($C038/$C039) directly -- it reads and writes a fixed set of battery-RAM (BRAM) cells via Read/WriteBParam; the IIgs serial FIRMWARE later reads those same cells (GetSysDflt) and packs them into the SCC WR3/WR4/WR5 + the FLAGS/SERMODE2/PWDTH bytes (-> config_to_register_remap) when the port opens. The CDEV is thus the GLASS face of a HW-bus contract whose physical end is the SCC. CELL MAP (port-2 / 'Modem Port'): personality/DefPort @ $22 {0=Modem,1=Your Card,2=AppleTalk,3=Printer}; Parity @ $14 {0=Odd,1=Even,2=None}; Baud @ $12 {0..14 = 50,75,110,134.5,150,300,600,1200,1800,2400,3600,4800,7200,9600,19200}; Line-Length @ $0d {0=Unlimited,1=40,2=72,3=80,4=132}; Data/Stop @ $13 {0..7 = 5-1,5-2,6-1,6-2,7-1,7-2,8-1,8-2}; and seven boolean flags: DeleteLF-after-CR @ $0e, AddLF-after-CR @ $0f, Echo @ $11, Buffering @ $10, DCD-Handshake @ $15, DSR/DTR-Handshake @ $16, XON/XOFF-Handshake @ $17. ENCODING: each popup's stored cell is 0-based while the displayed menu item is 1-based (+1 on load, -1 on store); each flag cell is a 0/1 boolean. DEFAULTS (the 'Standard Settings' reset target): parity=None(2), baud=1200(7), line=Unlimited(0), data/stop=8-1(6), DCD-HS=1, DSR/DTR-HS=1, all other flags=0. The SAME $22 personality cell the firmware reads (Which: DefPort>=2 => AppleShare owns the port, defer the SCC) the CDEV reads to decide which settings even apply ($22==2 AppleTalk => only Line-Length + DeleteLF/AddLF/Echo are editable).

## DATA MODEL
BRAM cells (port 2): $22 personality, $12 baud, $13 data/stop, $14 parity, $0d line-length; flag cells $0e/$0f/$10/$11/$15/$16/$17. Enumerated value tables = the popup menu item lists (parity=3, baud=15, line-length=5, data/stop=8 items). A defaults table parallels the cell table. Read/WriteBParam (Misc Tool $0C03/$0B03). The firmware destinations these feed: SCC WR3/WR4/WR5, FLAGS, SERMODE2, PWDTH (-> config_to_register_remap).

## INVARIANTS
- THE CDEV WRITES BRAM, NOT THE SCC: every setting change is a WriteBParam to a port-2 cell; the SCC register write happens later, in the firmware, on port open. The contract surface is the BRAM cell-map, not a register poke. [channel: side-effect (BRAM write only; no $C03x touch)]
- STORED IS 0-BASED, DISPLAYED IS 1-BASED for popups (+1 on load / -1 on store); flags are 0/1. A drift of one in either direction corrupts the persisted setting. [channel: record-layout (cell value domain)]
- $22 IS THE SHARED PERSONALITY CELL: the CDEV's AppleTalk test ($22==2) and the firmware's AppleShare-owns test (DefPort>=2) read the SAME cell -- the editor hides exactly the controls the firmware would ignore. [channel: input constant ($22) + output (applicable settings)]
- DEFAULTS ARE A PARALLEL TABLE: 'Standard Settings' restores every cell from a fixed defaults table (parity=None, baud=1200, data/stop=8-1, DCD+DSR/DTR HS on); the reset is whole-block, not per-field. [channel: record-layout (defaults table)]
- THE ENUM SEMANTICS ARE THE CONTRACT: baud index 7==1200, data/stop index 6==8-1, line index 0==Unlimited -- the firmware's baud-generator + word-length packing assume these exact index meanings (-> config_to_register_remap). [channel: output (index->physical meaning)]

## IMPROVEMENT
none

## EVIDENCE
modem.aii bat table {parity $14, baud $12, lineLength $0d, dataStop $13 (batL1=4 popups); $0e,$0f,$11,$10,$15,$16,$17 (batL2=11 total)}; default table {2,7,0,6,0,0,0,0,1,1,0} with the inline comment 'dc.b 7 ; 1200 baud'; `Slot2ID equ $22`; ccc/hrm `ldx #slot2ID jsr rbp; cmp #2 beq <appletalk>`; scv `ina` (+1 popup load), scvE 0/1 clamp, hhm popup `dey` (-1 store). ModemData.aii menus: parity Odd/Even/None, baud 50..19200 (15 items), line-length Unlimited/40/72/80/132, data/stop 5-1..8-2 (8). Firmware partner: serialdrvr.aii Default/GetSysDflt (config_to_register_remap) reads DEFTYPE..DEFXONHS into WR3/WR4/WR5/FLAGS/SERMODE2/PWDTH; Which `DefPort1,x cmp #$02 bcc npnas` (port_personality_swap).

## PROVENANCE
Michael V. Stein 04/04/90 (modem.aii/ModemData.aii); rCDEVFlags author Darryl Lovato. (C) Apple 1990. occ. 1 (NEW; the editor-side serial-port BRAM config schema; the WRITER partner of the fw.serial config_to_register_remap reader + port_personality_swap arbiter).
