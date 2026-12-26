# prim.io.interrupt_exrom_reactivate — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.interrupt_exrom_reactivate`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## algorithm
When a driver patches the raw IRQ.OTHER vector directly (the net-boot case, where it installs itself BEFORE GS/OS and the normal BindInt machinery is not yet up), its interrupt handler runs in a context where the host ROM has NOT restored the slot's expansion-ROM selection for it. Before the handler can call the card's $Cn-space firmware it must, by hand: (1) copy the saved AppleTalk slot number from the firmware's irq_MSLOT cell ($E1011B) into the live MSLOT ($07F8); (2) form the card's $Cn00 in X (high byte = $Cn, low = 0); (3) read $CFFF (CLRROM) to turn OFF all slots' expansion ROMs; (4) read $Cn00 (any address in the slot's $Cn page) to turn ON exactly that one slot's expansion ROM. Only then does the handler's firmware call see the correct $C800-space body. The whole sequence is bracketed so the index/accumulator widths are restored. This is required ONLY for the direct-IRQ-patch (net-boot) path; in the local-boot (BindInt) path GS/OS's BindInt machinery does the reactivation for the handler (as of 6.0.1d12).

## data model
irq_MSLOT = $E1011B (the firmware's saved MSLOT at IRQ entry). MSLOT = $07F8 (live). CLRROM = $CFFF (read to disable all expansion ROMs). $Cn00 = read to enable slot n's expansion ROM. The handler runs 8-bit native; widths saved/restored around the dance.

## invariants
- CLRROM ($CFFF) is read FIRST (disable all expansion ROMs), THEN $Cn00 is read (enable exactly one) — reading them out of order leaves more than one expansion ROM contending, or the wrong one active.
- MSLOT ($07F8) must be reloaded from the firmware's saved irq_MSLOT ($E1011B) before the reactivate — the IRQ may have preempted code that left MSLOT pointing at a different slot.
- this reactivation is the DIRECT-IRQ-PATCH path's responsibility ONLY; in the BindInt (local-boot) path GS/OS does it for the handler, so a BindInt handler must NOT also do it (double-reactivate / wrong order).
- the dance is width-bracketed (php / 8-bit / ... / restore) so it is transparent to the rest of the interrupt service.
- all of $CFFF/$Cn00/MSLOT touches are in 8-bit/emulation-style firmware context (the card-ROM environment).

## evidence
Handler (ETalk.aii, NetBoot path, dated 15-Dec-92 DAL): after `jsl IntHandler`, `php / longa off / longi off / lda >$e1011b (irq_MSLOT) / sta >$07f8 (MSLOT) / rep #$10 / xba / lda #0 / tax / lda >$cfff (CLRROM -- turn off all expansion ROMs) / lda >0,x (turn on just the one expansion ROM) / sep #$10 / plp`. Header note (14-Dec-92 DAL): 'For net booting only (Handler), restores MSLOT from irq_MSLOT and re-activates the correct expansion ROM, because the ROM does not do this for us, and ... BindInt handling code can't do it for us either (as of 6.0.1d12, BindInt takes care of it for the local-boot case, though).'

## provenance
David A. Lyons (DAL), Mark S. Day (MSD); Apple 1992. EtherTalk driver ETalk.aii (Handler / DoPatchIRQ, the 14-Dec-92 + 15-Dec-92 fixes). MODE-S owned-redrawn. occ. 1.

## improvement note
bugfix-encoded: the 14/15-Dec-92 DAL fixes ADDED this reactivate because the ROM (net-boot path) and pre-6.0.1d12 BindInt did NOT restore the expansion ROM for the handler. The invariant 'BindInt does it for local-boot as of 6.0.1d12' is a version-gated behavior the dated fix records — exactly the kind of HW-bus contract the lens demands.
