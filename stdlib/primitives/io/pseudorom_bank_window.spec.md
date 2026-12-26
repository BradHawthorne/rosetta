# prim.io.pseudorom_bank_window — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.pseudorom_bank_window`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## LAYER-1 CANONICAL SPEC

**ALGORITHM (language-neutral, owned-redrawn).** A peripheral card with its own RAM maps a SELECTABLE bank of
that RAM into the host's slot expansion space (`$C800-$CFFF`) so the host CPU can read/write card RAM as if it
were ROM. The card exposes a set of **bank-select soft-switches**: reading `$C080 + slot*16 + bank` (a *false
read* — the read's address, not its data, latches the bank) switches which 1K card-RAM page appears in the
host `$C800-$CBFF` window. Two parallel windows are addressable per bank: the low half maps at `$C800` and the
high half at `$CA00`, so a 512-byte buffer can be pointed to by computing `pagebase = $C8 or $CA` from the
buffer's parity bit. To address buffer number *b* (0..31): `bank = (b>>1) + slot_index`; false-read
`$C080,bank`; window page = `$C8 + ((b&1)<<1)` (i.e. $C8 for even, $CA for odd). The host then block-moves
through the window (a 6502 `(dp),Y` path and a IIgs 65816 `[dp],Y` fast path are selected by an `isIIgs`
flag, the 816 opcode emitted as raw `DC.B $97`/`$B7` so the 6502 assembler tolerates it). The card also
publishes **read-only bank-latch sense registers** (`RdBank0..2`, bit7 = host-side bank bit) and a clock-switch
softswitch (`ClkSwtch`, bit7 selects FCLK 14.318 vs 7.159 MHz) in its own local I/O page.

**DATA MODEL.** `$C080 + slot*16` (the bank-select base, indexed by `g_devndx = slot<<4`); the $C8/$CA dual
window pages; `RdBank0..2`/`SnapBank` (latch readback); `ClkSwtch` (FCLK select); `GetCdAdr` (buffer# →
windowed pointer in `g_PPtr`); `ReadXBP`/`WritXBP`/`WtRdData`/`LdWrBlk` (the dual-path window movers).

**INVARIANTS.**
- the bank switch is a **false read** of `$C080+slot+bank` — the ADDRESS latches the bank; the data read is
  discarded. Doing a real `LDA` with a meaningful destination would corrupt the selection ordering.
- a 512-byte buffer occupies ONE bank but spans BOTH window halves ($C800 page + $C900 page, or $CA00 + $CB00);
  the page base is derived from the buffer parity (`ROL`/`ASL` of the saved low bit → $C8 or $CA).
- the `$C8xx` space must be CLAIMED by the card's own `$C800` ROM before use (`LDA $CFFF` resets all other
  slots' I/O-select, then the card calls its own `iorts` to assert its `$C800` space) — and this claim MUST be
  done with interrupts OFF (an ISR could restore another card's `$C8xx` from MSLOT).
- the host-vs-card speed mismatch is handled by switching the host to fast mode (`cyareg ORA #$80`) around the
  816 window copy and restoring it after — the window-move loop is speed-sensitive.
- the 6502/816 dual path is selected at RUNTIME by an `isIIgs` flag the card sets via the mailbox; no
  recompilation — one image serves II/IIe/IIgs hosts.

**EVIDENCE.** `GetCdAdr` (the buffer#→window-pointer math), `ReadXBP`/`WritXBP` (the carry=page/byte dual-mode
movers with the `BIT isIIgs` 6502/816 fork), `WtRdData`/`LdWrBlk` (the boot/write 512-byte window copies with
the `cyareg` fast-switch + `rep #$20` 16-bit unrolled loop), the `RdBank0..2`/`ClkSwtch` equates, the
`$CFFF`+`iorts` self-claim in `GOEntry`. The `Host_CnXX_pseudoROM $7B00` / `Host_CA00_pseudoROM $0200` ORG map.

## PROVENANCE
John O. Arkley (JOA, card firmware 1991) + Todd Rudin (checksum.c + self-test 1991); disk-codec layer inherits SmartPort/AD3.5 lineage (M.Askins, R.Montagne, G.A.); (C) Apple 1991. MODE-S owned-redrawn, no Apple code copied. occ. 1.
