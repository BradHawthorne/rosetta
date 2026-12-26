# prim.io.cnxx_expansion_rom_select — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.cnxx_expansion_rom_select`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.io.cnxx_expansion_rom_select` — the $Cn00/$C800/$CFFF expansion-ROM enable + slot-relative $C7xx self-patch

**TAGS:** `{level: kernel, form: asm}` · domain `io`
**improvement:** bugfix-encoded (the 2-Jul-91/8-Jul-91/10-Jul-91 MSD slot-relocation + data-bank fixes)

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. The Apple II expansion-slot ROM addressing contract two
parts:

- **The $C800 shared-space dance** (`Dispatch` exit): after a dispatched packet handler may have run code in the
  shared $C800-$CFFF expansion-ROM window (possibly belonging to another card's $Cn00 ROM), restore the card's
  $C800 page by: read `$CFFF` (the universal "deselect all $C800 ROMs" address), then read `$Cn00` (the card's slot
  ROM trigger) to re-enable the card's $C800. Guarded on a valid mslot ($C1-$C7).
- **The slot-relative $C7xx self-patch** (`ATROMInit`): the ROM is assembled with hard-coded $C7xx references (slot
  7), but the actual slot is supplied at init by SCC.Manager. At bringup, take the slot number, form `$Cn`, and
  STORE it into the operand bytes of every $C7xx reference in the code (the JSL/JML/LDA-immediate operands at
  `vectortab+10`, `toC7xxgo+2`, `toC7xx+2`, `toSlotScan+1`, `GetInfo1+2`) — relocating the card's entry vectors to
  its real slot.

**INVARIANTS (full):**
- (i1) `$CFFF` is the architectural "turn off ALL $C800 ROMs" soft-address; reading `$Cn00` turns slot n's $C800
  back on. The pair must bracket any use of the shared window. [the IIgs/Apple-II expansion-ROM protocol.]
- (i2) mslot ($0007F8) is saved/restored across the dispatch and validated `>= $C1` before the re-select (an invalid
  mslot ⇒ skip).
- (i3) The slot-patch writes the `$Cn` byte to the OPERAND, not the opcode — the 8-Jul-91 fix corrected a missing
  `+2` that was clobbering the JSL opcode instead of its high address byte. [load-bearing dated fix.]
- (i4) The data bank must be forced to the code bank before the self-patch stores (10-Jul-91 fix), else the stores
  land in the wrong bank.
- (i5) The card's emulation/native entry points (`C7xx`/`C7xxGo`/`Cnxx`/`CnxxGo`) and the bank-0 ProDOS entry are
  all slot-relative and patched together.

**EVIDENCE:** `ATP_includes.aii` — `ATROMInit` (the slot-relative patch loop), `Dispatch` (the $CFFF/$Cn00
re-select); `lap_includes.aii` — the `Dispatch` $C800 dance; the C7xx/Cnxx equates.

**LAYER-2 (impl form):** `asm` kernel; build-ready (`io/cnxx_rom_select.macros.asm`).

**Slot-card ROM contract — relevance HIGH.** This is the **slot-card ROM contract** any peripheral card lives
inside: the $Cn00 slot-ROM trigger, the $C800-$CFFF shared expansion window, the $CFFF universal deselect, and the
slot-relative self-relocation of entry vectors. Directly complements `cnxx_firmware_image` /
`pseudorom_bank_window` (those are the device/memory side; THIS is the host-CPU expansion-ROM-select side).

---

## PROVENANCE
GS/OS 6.0.1 gsos.drv.atrom (owned-redrawn, no Apple code copied). occ. 1.
