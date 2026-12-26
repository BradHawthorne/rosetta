# prim.io.irq_source_demux - CANONICAL SPEC (structural / multi-source interrupt demultiplexer)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Service a SHARED interrupt raised by a peripheral that multiplexes MANY internal sources (here 32 oscillators) onto ONE host IRQ line, by reading the peripheral's 'which source fired' status register, dispatching that source to its handler, and LOOPING until the peripheral reports no more pending sources -- so a single host interrupt drains every simultaneously-pending internal source in one entry.

1. ENTER: save the host DP and switch to the subsystem work area (so handlers see their state as zero-page).
2. READ the peripheral's pending-source register ONCE up front (it self-clears/advances as you read).
3. DECODE the raw value into a source index (here: rotate + mask to extract the oscillator number from the IRQ register's packed {active-bit, source<<1} layout).
4. CLASSIFY: if the source is in the RESERVED range (the top units owned by firmware), tail-call the reserved/foreign handler and continue; otherwise route source -> owning logical unit -> its state record (via logical_channel_map's reverse + record-offset tables) and call that unit's handler (the per-voice refill).
5. RE-READ the pending-source status register (the codec's IRQ-status, a DOUBLE read per the GLU protocol) and test the 'still pending' bit; if another source is pending, LOOP to step 3; else exit.
6. EXIT: restore the host DP, clear carry (the 'handled, but leave the chain alone' convention per the platform's IRQ dispatcher), RTL.

## DATA MODEL
- the peripheral's pending-source register (packed: an active/valid flag bit + the source index field).
- the reverse + record-offset tables (logical_channel_map) routing source -> handler-state.
- the reserved-source range (top N units) routed to a foreign/firmware handler.
- the per-source handler (here serve_gen) reached with the state record offset in X.

## INVARIANTS
- LOOP UNTIL DRAINED: one host interrupt services ALL currently-pending internal sources; you re-read the status and loop, because multiple oscillators can be pending at one IRQ. Servicing only the first source leaves the others stuck (the IRQ line stays asserted or a source starves).
- READ-CLEARS / READ-ADVANCES: the pending-source register is consumed by reading (the codec presents the next pending source on each read); the demux relies on this, and uses the mandatory double-read (glu_register_port) when re-reading the status.
- RESERVED SOURCES BYPASS THE MAP: the top units are firmware-owned; they are detected by range BEFORE the logical-map lookup and routed to the foreign handler (osc 30-31 -> apple_snd / asnd_vect), never indexed into the application's voice table.
- WORK-AREA DP FOR HANDLERS: the demux installs the subsystem work-area DP so each handler addresses its GCB as zero-page; the host DP is saved/restored exactly (phd/pld) on every path.
- CARRY-CLEAR EXIT, MODE PRESERVED: exits carry-clear (the platform's 'not-the-end-of-chain' convention) and restores the entry processor state; per the source's 'clc according to Peter' note this is a required handshake with the system IRQ dispatcher.
- HANDLER RECEIVES THE ROUTED STATE: the per-source handler is entered with its state-record index already resolved (X = gcb offset), so the handler is pure refill logic with no routing.

## EVIDENCE
Fsynth_irq (fsynth_irq.aii) phd + sets the work-area DP, `lda osc_no_irq`, nxt_osc_irq: `ror A / and #$1F` (decode oscillator), `cmp #$1E / bcc not_apple` (reserved 30-31 -> `jsl apple_snd` = jmp asnd_vect), else `lda gentable,x / ... / lda gcb_xlate,x / jsr serve_gen`; then chk_nxt_osc re-points the GLU to EOIR, double-reads `lda gdatreg / lda gdatreg`, `bpl nxt_osc_irq` (loops while the active-low IRQ bit says pending), exit_firq `pld / clc / rtl` ('according to Peter'). The packed IRQ-register layout (bit7=active-low, bits1-5=osc) is the EOIRIrq/EOIROsc equates.

## PROVENANCE
GS/OS 6.0.1 Sound Tool Set v3.0 fsynth_irq.aii (Fsynth_irq) - Mike Askins, Steven Glass (Jun-1988); (c) Apple 1985-1991. occ. 1. Behavior understanding; no Apple code copied. Sibling of interrupt_event_source; routes via logical_channel_map; dispatches double_buffer_stream_voice's serve_gen.

## IMPL (LAYER 2)

; ===== prim.io.irq_source_demux - multi-source IRQ drain-and-route =====
; OWNED, RE-AUTHORED. Re-drawing of the Sound Fsynth_irq demux loop.
; ONE host IRQ drains ALL pending internal sources: read the pending-source register,
; decode -> route (reserved range bypasses the logical map) -> handle, then re-read
; the status and LOOP while another source is pending. Carry-clear exit (not-end-of-chain).
;
; &statusport = the pending-source register; &revtbl/&offtbl = logical_channel_map;
; &reserved = first reserved source index; &foreign = the firmware handler; &handler = per-source.
        MACRO
&lab    _IrqDrainRoute &statusport,&revtbl,&offtbl,&reserved,&foreign,&handler
&lab    lda   &statusport       ; read which source fired (read-advances)
@dec    ; decode raw -> source index in A (caller-specific shift/mask) -> X
        cmp   #&reserved
        bcc   @app             ; below reserved -> application source
        jsl   &foreign         ; reserved/firmware source
        bra   @next
@app    tax
        lda   &revtbl,x        ; physical -> owning logical
        tax
        lda   &offtbl,x        ; logical  -> state-record offset
        tax
        jsr   &handler         ; per-source handler, X = state offset
@next   ; re-read status (DOUBLE read per glu_register_port); loop while pending
        ; lda &statusport / lda &statusport / bpl @dec   (active-low pending bit)
        MEND
; NOTE: the decode shift/mask + the status re-read are device-specific; the REUSABLE
; shape is {read-decode-classify-route-handle-reread-loop}. Exit clc/rtl.
