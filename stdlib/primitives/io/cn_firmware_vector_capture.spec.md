# prim.io.cn_firmware_vector_capture — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.cn_firmware_vector_capture`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral).** To route an application's serial/printer output through a software protocol
(here PAP-to-LaserWriter) without changing the application, the driver CAPTURES the IIgs Cn00 serial-port
firmware entry vectors and substitutes its own. It saves nothing of the old (it fully owns the port while
active) and writes its handlers into the firmware's `Pascal`, `SerWrite`, `SerRead`, `SerStatus`,
`SerBackgnd`, and `Basic` entry-vector slots (the $E10xxx ROM-area indirect vectors). The substituted
SerWrite buffers a char into a PAP write packet; SerRead pulls from a PAP read buffer; SerStatus synthesizes
the SCC status register from read-available + write-ready software flags. A "fast-write" flag bit chooses a
busy-wait char-at-a-time path vs the buffered path. The capture is the firmware-side dual of
`prim.system.patch_vector_intercept` but targets the slot-firmware ROM entry table, not a system soft-vector.

**DATA MODEL.** Captured slots: `Pascal`/`Basic`/`SerWrite`/`SerRead`/`SerStatus`/`SerBackgnd` (each a 3-byte
indirect vector in the $E1 ROM-area). Software state: `readavail`, `writeready` (the synthesized status bits),
`rpmflag` (mode bits incl. fast/PostScript-emulation). The Pascal entry decodes a command nibble
(init/read/write/status) and routes.

**INVARIANTS.**
- The capture targets the per-slot FIRMWARE entry vectors (not the system MLI/IRQ vectors) — slot-and-ROM
  specific (the addresses differ per ROM version × slot; see `rom_slot_entry_patch`).
- SerStatus is SYNTHESIZED from software flags ($28 base | readavail | writeready), not read from real SCC
  hardware — the app sees a virtual port.
- The Pascal entry must establish its own data bank (phb/phk/plb) — it is entered in the firmware's context.
- fast-write bit gates a busy-wait `writeready` poll vs the buffered ring; the mode is per-open.
- An init command distinguishes input vs output (KSWL/CSWL) and makes the port look like slot 1/2 to ProDOS.

**EVIDENCE.** RPM `rpmSInstall`: `lda jmypascal / sta Pascal` (+ SerWrite/SerRead/SerStat/SerBackgnd/Basic);
`MySerStat` = `lda #$28 / ora readavail / ora writeready`; `MyPascal` decodes nibble (init=4/write=2);
`MySerWrit`→`bufferchar`, `MySerRead`→`getchar`.

## PROVENANCE
Greg Seitz (gws, ATPatch/ASP/PAP/RPM/ZIP/PFI/ATStart 1986-87); Tim G.H. (TGH, GS/OS+ROM03 port); Mark S. Day (MSD, 6.0.x maint); par (LAP); JCM (PFI). PFI/FI filing layer = ParaMIS Corp, Thomas Eager 1986-87 (third-party-licensed, credited). (C) Apple/ParaMIS 1986-91. MODE-S owned-redrawn. occ. 1.
