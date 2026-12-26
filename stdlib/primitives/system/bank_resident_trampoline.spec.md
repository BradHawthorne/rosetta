# prim.system.bank_resident_trampoline -- CANONICAL SPEC (the LC $D000-bank-overlay code mover)

**CANONICAL PRIMITIVE:** `prim.system.bank_resident_trampoline`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S distillation of GS/OS 6.0.1 ProDOS-8 (MliSrc.aii, calldisp + the CAUTIONS rules). Owned-redrawn.
> The Apple II language card has TWO $D000-$DFFF banks but a SHARED $E000-$FFFF region. P8 exploits this:
> the QUIT dispatcher lives in bank 2 at $D100 and must be COPIED down to its execution address ($1000)
> by code that itself must reside in the shared $E000+ region (so it survives the bank switch). This is
> the trampoline that swaps the bank, moves the 3-page payload, restores the bank, arms the reset
> vector, and jumps.

## ALGORITHM (language-neutral, owned-redrawn)

1. The mover (calldisp) is ASSERTED to live above $E000 at assembly time (`if calldisp-procstart < $200
   then aerror`) because only $E000+ is bank-shared.
2. Touch RAMIN2 ($C083) twice to swap in the OTHER $D000 bank (bank 2, where the dispatcher is stored).
3. Move 3 pages from $D100 (bank-2) down to the dispatcher's execution address ($1000) via an indirect
   page-copy loop (the classic `(a1l),y` / `(a2l),y` 255-byte page mover, ptr-hi increment per page).
4. Touch RAMIN ($C08B) twice to swap the MLI's $D000 bank (bank 1) back in.
5. Clear the MLI-active flag; ARM the reset vector ($3F2) to the dispatcher entry + write the power-up
   validation byte ($3F4 = (entry-hi) EOR $A5) so a reset re-enters cleanly.
6. `JMP` the dispatcher at its execution address.

## INVARIANTS (the CAUTIONS rules, harvested verbatim from the source header)

- Rule 1: the two $D000 banks overlay; to tell which is in, bank 1 has `CLD ($D8)` at $D000 and bank 2
  must not -- so a `$EE` nonsense byte is written to $D000 to mark bank 2. channel: record-layout.
- Rule 2: $E000 values in the MLI and the ROM MUST differ (so ROM-vs-LC can be detected). channel:
  record-layout.
- Rule 3: CALLDISP, RAMDRVR, DOBUS each access the OTHER $D000 bank, so they MUST reside above $E000
  (asserted at assembly). channel: control-flow.
- Rule 4: to tell a Disk II (devid 0) from a RAM driver (devid 0), the Disk II routines start on a page
  boundary and the RAM caller must NOT -- a page-alignment-as-identity trick. channel: record-layout.
- Rule 5: the byte at $FF58 MUST be $60 (RTS) so the standard 'find my slot' (JSR $FF58) works even with
  the LC switched in. channel: record-layout.
- The reset power-up byte = entry-hi EOR $A5 (the Apple II warm/cold-start validation). channel: side-effect.

## EVIDENCE

- calldisp source (the double RAMIN2/RAMIN bank touch, the 3-page mover, the reset-vector + power-up-byte
  arm, the assembly-time below-$E000 assertion); the CAUTIONS comment block (rules 1-9); the GQuit/P8
  patch coordination notes (rev #9, #110: the dispatcher copied to $D100-$D3FF bank 2).

## PROVENANCE

- **Source**: GS/OS 6.0.1 -- `GS.OS/P8/MliSrc.aii` (calldisp + CAUTIONS) + `P8.Drivers/Sel.n` (the payload)
- **Mode**: CIDAR MODE-S source-input
- **Authors**: James R. Huston (JRH) -- original LC bank mechanics; David A. Lyons (DAL) -- the GQuit/launcher dispatcher coordination 1991-92
- **Leg / piece**: GS/OS forge leg · `gsos.p8`
- **occ.**: 1
- **Owned-redrawn**: re-authored macro form; no Apple bytes copied.
