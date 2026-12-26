# prim.io.double_buffer_stream_voice - CANONICAL SPEC (manager / streaming double-buffered playback)

TAGS: {level: manager, form: spec-only}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Play an arbitrarily LONG waveform out of a SMALL on-device buffer by splitting the device buffer in HALF and ping-ponging: while the device plays one half, the host refills the other half from system RAM at interrupt time, so the host only ever holds a small window of the (possibly streaming, possibly chained) source. The classic double-buffered DMA-less audio streamer -- the IIgs 'free-form synthesizer'.

SETUP (the start call):
1. Verify the subsystem is started (the work-area DP is nonzero) else error.
2. PARSE the caller's param block into a per-voice control record (GCB): source wave pointer+count, a pointer to the NEXT param block (the chain), the device buffer start + a 3-bit size code expanded via a power-of-two LUT into a byte count, the volume, the frequency.
3. PRE-FILL BOTH HALVES: page the first chunk of source into device-buffer half A (for the primary oscillator) and the next chunk into half B (for the partner oscillator), zero-padding a short final tail. Mark 'new wave, both halves'.
4. PROGRAM the device registers for the oscillator PAIR: frequency, volume, table size+resolution, the wave-page pointer for each half (the partner's page = base + half-size), and the control register in SWAP mode (the two oscillators alternate, each playing one half) with IRQ-enable and halt-OFF -- OR, for a one-shot or a setup-without-start, leave halt-ON until a later 'go'.
5. Mark the logical voice ACTIVE (set its bit in the active mask) and return; audio is now running asynchronously (or armed).

REFILL (at each device interrupt, per draining oscillator):
1. The IRQ demux (irq_source_demux) routes the firing oscillator to its voice's GCB and calls the refill (serve_gen).
2. If this voice's mode is the free-form mode and the current wave is not yet exhausted, page the next source chunk into the just-drained device half (next_wave_chunk), advancing the source pointer; zero-pad if the source ran short within this chunk.
3. CHAIN FOLLOW: when the current source wave is exhausted, read the GCB's next-param-block pointer; if nonzero, re-parse it (set_pblock -> set_gcb on a fabricated frame) to continue with the next wave seamlessly; if zero, set the device control register to 'play-then-halt' / set the LAST-BLOCK bit so the device self-halts cleanly at the end of the final half (no looping garbage).
4. A user-defined synth mode instead tail-calls the app's pluggable handler (pluggable_isr_vector).

TEARDOWN: a stop request (mask-driven) halts the oscillator pair, zeroes freq/vol, and frees the GCB (clears the mode word) -- see hw_codec_reset's quiesce for the per-voice halt sequence.

## DATA MODEL
- GCB (Generator Control Block): {mode byte, gen/channel byte, source wave position (3 bytes), source wave count, next-param-block pointer (long), device-half start, device half-count, volume, new-wave/last-block marker}. Held in the per-app work area, reached via logical_channel_map's record-offset table.
- the param block (caller-supplied): {wave start (long), wave size, sample frequency, device buffer start, device buffer size code, next-param-block pointer (long), volume}.
- the device buffer: split into two halves (primary/partner oscillator), each = (sizeCode -> power-of-two bytes).
- control bits: SWAP mode (alternate the pair), one-shot vs loop, IRQ-enable, halt, and the host-side 'new wave / last block' marker that sequences the refill.

## INVARIANTS
- SWAP-PAIR IS THE ENGINE: one logical voice = two physical oscillators in swap mode; while one plays a half, the other's half is being refilled. The partner's device page = base + half-size (the odd-oscillator page offset). Breaking the pairing (e.g. leaving the odd oscillator in loop mode) trashes playback -- the Braz 1990 fixes are exactly this (one-shot/odd-osc handling).
- LAST-BLOCK BIT MUST BE SET ON THE FINAL CHUNK: the device must be told the final half is last (play-then-halt), or it loops the stale buffer. The Mark Cecys 7-Feb-90 fix is precisely 'LastBlock bit was not getting set when NextWave is used' -- a source-grounded correctness invariant: the chain-follow path MUST still set last-block when the chain ends.
- ZERO-PAD A SHORT TAIL: when the source runs short within a device half, the remainder is zero-padded (silence) not left stale, so the final fragment plays clean. (next_wave_chunk pads 64 zeros / fills the page.)
- REFILL RUNS AT IRQ, SETUP RUNS SYNCHRONOUSLY: the host fills only the DRAINED half from interrupt context; the foreground only does the initial pre-fill + arm. The two never touch the same half at once (the swap bit is the mutual exclusion).
- CHAIN IS SEAMLESS VIA A FABRICATED FRAME: continuing to the next param block re-enters the parse (set_gcb) by building a synthetic call frame on the stack (push the would-be args, adjust SP, jsr, restore SP) so the streaming continues without a gap -- the chain follow reuses the setup path rather than duplicating it.
- BUFFER SIZE IS A 3-BIT CODE -> POWER OF TWO: the device half-size is encoded 0..7 -> 256..32768 via a LUT (buff_siz_tbl), never a raw byte count, so the device's page-aligned size constraint is enforced by construction.
- ACTIVE MASK TRACKS LIVE VOICES: starting a voice sets its bit in the active-oscillator mask; the IRQ demux and stop-path consult it; a voice is never serviced/stopped unless marked active.

## EVIDENCE
StartSound/SetUpSound (StartSound.aii) check the DP, set SndFlags (StartGenFlg/OneOscFlg), jsr set_gcb then jsr setup_doc_ram, arm the EOCR with swap|irq|go (or halt for setup-only), and OR the active bit into active_oscs. set_gcb (SetGCB.aii) validates gen/wap/mode/busy/irq, parses the param block into the GCB, and expands the 3-bit doc-buffer-size via buff_siz_tbl ($0100..$8000). setup_doc_ram/next_wave_chunk page the wave into the DOC half-buffers, zero-pad ('need 64 zeroes'), and set_doc_regs programs freq/ctrl/size-res/page/vol. serve_gen (ServeGen.aii) is the IRQ refill: ffsynth-mode -> next_wave_chunk, chk_pblock/set_pblock follows gcbp_ptr (the fabricated-frame re-entry: tsc/sbc #9/tcs ... jsr set_gcb ... tsc/adc #$0F/tcs), no_more_waves -> sdoc_ctrl halt. The Mark Cecys '#43 LastBlock bit ... NextWave' fix and the Braz one-shot/odd-osc fixes are the source-grounded invariants.

## PROVENANCE
GS/OS 6.0.1 Sound Tool Set v3.0 (StartSound/SetGCB/ServeGen/StartPlaying/SetUpDOC) - Mike Askins, Steven Glass (Jun-1988), Matt Denman (the FF* calls 1988), Braz (one-shot/odd-osc 1990), Mark Cecys (LastBlock 1990); (c) Apple 1985-1991. occ. 1. Behavior understanding; no Apple code copied. Composes glu_register_port + autoincr_dma_window + logical_channel_map + irq_source_demux.
