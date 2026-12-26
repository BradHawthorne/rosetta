# prim.io.hw_codec_reset - CANONICAL SPEC (structural / hardware bring-up + quiesce)

TAGS: {level: structural, form: spec-only}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Drive a multi-voice audio codec (or any peripheral with many parallel channels + a sample memory) to a known, SILENT, idle state -- both at cold power-up and at any 'stop everything' request -- by writing a fixed broadcast sequence to its control registers and clearing its sample memory to the DAC mid-value. The 'make it quiet and known' primitive for a stateful peripheral.

COLD BRING-UP (power-up):
1. With interrupts masked, install a SAFE DEFAULT for every overridable vector the codec can call (here: the per-voice IRQ JML slot -> a SysFail stub; see pluggable_isr_vector), so a spurious interrupt during bring-up cannot run uninitialized code.
2. Wipe the codec's SAMPLE MEMORY to the DAC MID-VALUE ($80 = silence for an unsigned 8-bit DAC), not to zero -- zero is full-negative deflection (a click/pop). (wipe_doc_ram fills all 64K to $80.)
3. Clear the host-side per-channel active counters / work RAM.
4. Snapshot the system volume into the per-codec sideband image.
5. If the codec is PRESENT (a presence flag), run the device-specific INIT (enable the oscillator bank, set the oscillator count, then the QUIESCE sequence below). If absent, skip cleanly (no error -- the codec is optional hardware).

QUIESCE (stop-all, reused by reset/shutdown):
- Broadcast-write each control register class across ALL channels via the fill helper: zero all frequency-hi then all frequency-lo (no pitch), zero all volumes, point all wave-page registers to page 0, zero all bank/size/resolution, then write the HALT control byte (halt + IRQ-off) to all oscillator control registers.
- Clear the global 'sound playing' flag.
- DRAIN the codec's IRQ-status register a FIXED, OVER-COUNTED number of times (here 34 reads), because the codec latches one pending-interrupt per read and you must flush the whole FIFO/ring so a stale pending IRQ does not immediately re-fire after enable. The count is the codec's max simultaneous pending (oscillators) plus margin.

The ENABLE step writes the oscillator-count register with (2*N - 2) for N active oscillators (the codec's '#oscillators = (reg/2)+1' encoding) -- a hardware-specific count encoding that is part of the contract.

## DATA MODEL
- the codec presence flag; the sideband (volume) image; the per-channel active count; the global playing flag.
- the broadcast-fill helper (write one byte to all N channels of one register class).
- the DAC mid-value constant ($80); the halt control byte (halt|irq-off); the oscillator-count encoding (2N-2); the IRQ-drain count (N+margin).

## INVARIANTS
- SAMPLE MEMORY -> MID, NOT ZERO: silence on an unsigned DAC is the mid-code, not zero; clearing to zero produces a startup pop. (wipe_doc_ram uses $80, explicitly 'the DAC Midval'.)
- SAFE VECTOR BEFORE ENABLE: the overridable IRQ vector is pointed at a safe stub BEFORE the codec is enabled, so the first interrupt cannot run garbage.
- DRAIN THE IRQ STATUS OVER-COUNTED: read the IRQ-status register more times than there can be pending sources (here 34 for 32 oscillators) so no latched pending interrupt survives the quiesce. Under-draining leaves a stale IRQ that re-fires on enable.
- MASKED THROUGHOUT: the whole bring-up/quiesce runs with IRQ disabled (php/sei ... plp); a half-configured codec must not take an interrupt.
- PRESENCE-OPTIONAL: an absent codec is not an error at bring-up; the lifecycle just skips the device init (DOCFlag gate). Only the data-transfer calls (ReadEblock/WriteEblock) error on absence.
- BROADCAST VIA AUTO-INCREMENT: the per-class register clears use the auto-increment fill (one address-latch, N data writes), not N separate latches.
- HALT IS THE TERMINAL CONTROL VALUE: the final control-register state is halt|irq-off for every voice; the playing flag is cleared last so no consumer thinks audio is live.

## EVIDENCE
SBoot (SOUND.AII) sei, installs MidiInputPoll RTL, jsr wipe_doc_ram, zeroes the work RAM ($80-fill via Fill loop), snapshots irq_volume<<4 into sysvolloc, gates on DOCFlag, jsr InitDoc. InitDOC writes EOEnb then `lda #62 / sta GDatReg` (32 oscillators = 2*32-2), jsr StopDOC, installs asnd_vect/user_irq_vect defaults, _SetVector illmode_error. StopDOC Fill32s EFreqhi/EFreqlo/EVol/EwavPage/EBTR=0, writes EOCRHlt to all EOCR, clears SoundOn, then drains EOIR `ldx #$22` (34) times. wipe_doc_ram fills 64K of DOC RAM with $80. The 'set doc ram to $80 (the DAC Midval)' comment is the source-grounded mid-value invariant.

## PROVENANCE
GS/OS 6.0.1 Sound Tool Set v3.0 SOUND.AII (SBoot/InitDOC/StopDOC/wipe_doc_ram) - Mike Askins, Steven Glass (Jun-1988), Matt Denman (the MidiInputPoll init); (c) Apple 1985-1991. occ. 1. Behavior understanding; no Apple code copied. Composes glu_register_port + pluggable_isr_vector.
