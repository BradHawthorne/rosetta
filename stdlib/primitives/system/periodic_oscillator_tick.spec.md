# prim.system.periodic_oscillator_tick - CANONICAL SPEC (structural / a spare peripheral channel as a programmable periodic IRQ source)

TAGS: {level: structural, form: asm}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Manufacture a programmable periodic system TICK by COMMANDEERING one spare channel of a multi-channel peripheral (here: DOC oscillator #14, otherwise a sound voice) and running it FREE-RUNNING with interrupt-enable but ZERO output, so its only effect is to raise the peripheral's shared IRQ at a rate set by its frequency register. The interrupt rate IS the tick rate, tuned by writing the channel's frequency.

SETUP:
1. Reserve the spare channel (mark it owned so the normal allocator never hands it out -- here tag its control block with the subsystem's ID so the IRQ demux routes it home, AND it is the top channel which the firmware-reserved range protects).
2. Program the channel: frequency = the rate encoding (here 2x the desired update rate -- a device-specific doubling), zero volume (silent), zero size/resolution, and the control register = free-run + IRQ-enable + halt-off.
3. The channel now interrupts at the update rate; the handler (the service routine) runs every tick.

RE-RATE (change the tick rate live): read back the current frequency register (so the old rate can be returned), then write the new frequency (applying the same device encoding); a zero request restores a default rate. The hardware re-rates without a restart.

The tick source is paired with a service handler installed into the peripheral's IRQ chain (see the IRQ-chain handoff primitive).

## DATA MODEL
- the reserved channel index (the top/spare one).
- the rate<->frequency encoding (here freq = 2x rate; the device's own freq-to-Hz relation).
- the channel control bits: free-run, IRQ-enable, halt; volume/size set to silent/none.
- the default rate constant.

## INVARIANTS
- SILENT BUT INTERRUPTING: the tick channel is programmed to make NO observable output (zero volume/size) -- its sole purpose is the IRQ. A nonzero volume would leak a tone.
- RATE IS THE FREQUENCY REGISTER, DEVICE-ENCODED: the tick period is set by the channel's frequency with the device's encoding (here a 2x pre-double); re-rating is a single register write, no teardown.
- THE SPARE CHANNEL IS RESERVED FROM ALLOCATION: the commandeered channel must be excluded from the normal voice allocator (tagged owned / in the firmware-reserved range) or a note could steal the heartbeat. (Here osc #14 is reserved AND the June-86 ROM's osc 30/31 IRQ bug is why #14, not the very top, is used -- a documented hardware-rev workaround.)
- FREE-RUN + IRQ-ENABLE + HALT-OFF IS THE ARMED STATE: the control register must be exactly this; a one-shot or halted mode gives no periodic tick.
- RE-RATE READS-BACK FIRST: changing the rate returns the OLD rate (read the freq register, halving back out the device encoding) before writing the new -- so callers can save/restore.
- ZERO REQUEST = DEFAULT: a re-rate with rate 0 substitutes the default update rate (not a stopped clock).
- THE TICK PROGRAMMING IS IRQ-MASKED: programming the channel touches the shared peripheral port and runs php/sei-bracketed.

## EVIDENCE
NSStartup (Note.Exec) tags `timer_gen<<4` GCB with My_ID (reserve), then sets GStatReg=SysVol, writes `doc_freqlo+timer_osc / updateRate asl A (2x) -> GDataReg`, `doc_freqhi+timer_osc / rol A -> GDataReg`, zero `doc_vol`/`doc_size`, and `doc_ctrl+timer_osc / lda #doc_irq_bit -> GDataReg` (free-run+IRQ). The '#14 not 30/31 because the June-86 ROM osc 30/31 don't interrupt properly' comment is the source-grounded hardware-rev invariant. SetUpdateRate (Update.aii) reads back the freq (`ror A` to halve out the 2x), saves it as OldRate, then writes the new (`asl A` re-double); a zero UpdateRate uses #update_rate. update_rate=500 (=200 Hz, 5 ms).

## PROVENANCE
GS/OS 6.0.1 Note Synthesizer Tool #25 Note.Exec.aii (NSStartup timer) + Update.aii (SetUpdateRate) - Gus Andrade, J. William Mauchly (1986-87), Matt Denman (SetUpdateRate fully implemented 7-Jul-88); (c) Apple 1986-1991. occ. 1. Behavior understanding; no Apple code copied. The hardware PRODUCER of the tick that prim.system.periodic_tick_service (Desk Mgr) is the software CONSUMER of.
