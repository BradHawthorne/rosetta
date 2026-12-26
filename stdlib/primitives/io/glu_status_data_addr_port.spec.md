# prim.io.glu_status_data_addr_port -- CANONICAL SPEC (the 3-register stat/data/addr random-access port to the DOC, with write-only-mask preserve + fake-read settle)

**CANONICAL PRIMITIVE:** prim.io.glu_status_data_addr_port
**TAGS:** {level: kernel, form: spec-only}  DOMAIN: io/
**FAMILY:** io/ hardware-register-port (root: prim.io.glu_register_port). This is the SIBLING access-discipline for random-access DOC register I/O.

> MODE-S source-input distillation of the GS/OS 6.0.1 MIDI Tool Set DOC access (midi.clock.aii UpdateTimer/WriteFreq/WriteDocGlue; SGctrl/SGdata/SGadrl = $E1C03C/3D/3E). Owned-redrawn, no byte-copy. The keystone HARDWARE-BUS contract for reading/writing a DOC oscillator register through the Sound GLU's 3-register window.

## ALGORITHM (language-neutral, owned-redrawn)

The DOC (Ensoniq 5503) is reached through THREE memory-mapped GLU registers, not one:
- SGadrl (address-low) -- selects which DOC register the data window points at.
- SGdata (data) -- the read/write window onto the selected DOC register.
- SGctrl (control/status) -- the GLU control register; its HIGH nybble is read-back state, its LOW nybble is write-only mode bits (device select / RAM-vs-register / auto-increment / hold).

A READ of a DOC register:
1. SAVE the current SGadrl (so we can restore the caller's address window).
2. READ-MODIFY-WRITE SGctrl: read it, mask off the write-only part (and #$F0), OR in the desired mode bits (here: from IRQ_Volume, masked #$0F -- select DOC device, hold mode), write the combined value back. This PRESERVES the read-back-only high nybble while setting the write-only low nybble (a register where read and write address DIFFERENT bit-fields).
3. WRITE the target DOC register index to SGadrl.
4. FAKE-READ SGdata once (discard) to let the GLU latch/settle the addressed value, THEN READ SGdata again for the real value. (Two reads; first discarded.)
5. RESTORE: reconstruct SGctrl by OR-combining the saved control bits with the volume bits and write back; restore the saved SGadrl.

A WRITE (WriteDocGlue/WriteFreq): set SGadrl = register index, write the byte to the data window via the WriteRegAddr routine (a Sound-Tools-provided register-write entry whose address is captured at clock setup) -- i.e. the WRITE side is delegated to the Sound Tool's own register-write routine, called through a captured RTL vector, preserving A and X.

## DATA MODEL

- SGctrl/SGdata/SGadrl: the 3 fixed GLU register addresses ($E1C03C/3D/3E).
- IRQ_Volume ($E100CA): the saved DOC volume the control-register reconstruction OR-folds.
- WriteRegAddr (long): the captured address-1 of the Sound Tools DOC-register-write routine (so the toolset writes DOC regs the same way the Sound Tools do, staying coherent).
- a DOC register index = oscillator# ored with a register-class nybble ($00 freq-lo, $20 freq-hi, $40 volume, $80 wavetable-ptr, $A0 control, $C0 wavetable-size, $60 data/sample).

## INVARIANTS

- SGctrl is a SPLIT register: bit-class 4..7 are read-back state, 0..3 are write-only mode. EVERY control write MUST read-back-mask-#$F0 / OR-desired / write -- a blind write would corrupt the mode the GLU is in. (The mask #$F0 + OR-IRQ_Volume-#$0F is the load-bearing detail.)
- the FAKE-READ is mandatory: the first SGdata read after setting SGadrl returns stale window contents; only the second read is the addressed value. (Two reads per addressed access.)
- SGadrl MUST be saved+restored around an access (the caller -- e.g. a Sound interrupt mid-flight -- owns the address window).
- the access runs in 8-bit accumulator mode (longa off) -- the GLU registers are byte-wide.
- the WRITE side is delegated to the Sound Tools' own WriteRegAddr routine (captured at AllocGen time) so the MIDI tool and the Sound Tool never race the GLU with divergent access code.

## EVIDENCE

UpdateTimer reads the timing oscillator's current waveform-sample register ($60|osc) via exactly this sequence: save SGadrl, RMW SGctrl (and #$F0 / pha IRQ_Volume and #$0F / sta SGctrl), sta TimerData->SGadrl, lda SGdata (fake), lda SGdata (real), then the halt-bit probe re-addresses ($40|osc) and repeats the fake-read. The reconstruction at `timerok` ORs the saved control byte with the volume byte and writes SGctrl back, then restores SGadrl from X. The two-DOC-register read (sample reg + halt reg) within one critical section is the proof the save/restore of SGadrl is required.

## PROVENANCE

GS/OS 6.0.1 MIDI Tool Set, midi.clock.aii -- Don Marsh (DM), Apple 1987. occ.1. MODE-S; no Apple code copied. The $E1C03C-3E Sound GLU port + the fake-read settle + the SGctrl write-only-mask preserve are hardware facts of the IIgs Sound GLU, not copyrightable expression.

## IMPL (LAYER 2) -- ON DEMAND

asm: a doc_reg_read(osc_reg_index)->byte and doc_reg_write(index,byte) macro pair that brackets the SGadrl save/restore, does the SGctrl RMW with a caller-supplied mode-bit set, and emits the mandatory fake-read on the read path. Any peripheral or emulation that serves or snoops $E1C03C-3E must reproduce this access timing.
