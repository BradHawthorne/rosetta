# prim.io.autoincr_dma_window - CANONICAL SPEC (kernel / software-driven bulk peripheral transfer)

TAGS: {level: kernel, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Move a caller-specified count of bytes between host memory and a peripheral's internal address space, using the peripheral's AUTO-INCREMENTING data window so the host walks only ONE pointer (the host side) while the peripheral's internal address advances itself. The software DMA the IIgs lacks real DMA hardware for: a tight `read-port / store-host` (or `load-host / write-port`) loop with the port's internal latch self-advancing.

DIRECTION IN (peripheral -> host): point the address latch at the start internal sub-address, select the internal space with auto-increment + sideband (glu_register_port ACCESS), prime with ONE dummy read (the pipeline stale-read), then loop: real-read the data window, store to [hostPtr],Y, bump Y, decrement count, until zero.
DIRECTION OUT (host -> peripheral): point the latch, select with auto-increment, then loop: load [hostPtr],Y, write the data window, bump Y, decrement count, until zero. (No dummy needed on the write path.)

Guarded by TWO pre-conditions:
1. DEVICE-PRESENT gate: if the peripheral is absent (a presence flag), return a 'no device' error before touching any port.
2. RANGE-WRAP check: (startAddr + count - 1) must not carry out of the internal address space; if it would wrap past the top of the internal space, return a 'range' error. The `-1` adjusts for the boundary case of a single-byte transfer ending exactly at the top location ($FFFF). This is checked BEFORE the loop, on the 16-bit start+count, so a partial corrupt transfer never starts.

The routine builds a temporary direct page over the stack frame (tsc/tcd) so the caller's on-stack {hostPtr, internalAddr, count} are addressed as zero-page locals during the loop.

## DATA MODEL
- inputs (here on the stack): host bank+addr (long), internal start sub-address (word), count (word).
- the host pointer is a long [dp],Y indirect; the peripheral side is the fixed auto-increment data window (no host-side address arithmetic -- the latch self-advances).
- a presence flag (DOCFlag) and the two error codes (no-device, range).

## INVARIANTS
- ONE WALKING POINTER: only the host side increments (Y / the indirect long ptr); the peripheral internal address advances in hardware via auto-increment. The loop body is symmetric except for the read-vs-write of the data window.
- DUMMY-READ ON THE IN PATH ONLY: a peripheral->host transfer primes with one discarded read (the glu pipeline); host->peripheral does not. (ReadEblock has `lda gdatreg` before readeloop; WriteEblock does not.)
- RANGE CHECKED BEFORE FIRST BYTE: the (start+count-1) wrap test runs before the loop; a wrapping request returns RangeErr and transfers NOTHING (no partial write into wrapped-around low addresses).
- PRESENCE CHECKED FIRST: the no-device gate precedes everything; the routine never pokes a port on an absent peripheral.
- COUNT IS EXACT, ZERO-TERMINATED: the loop is `dex/bne` on the count; a zero count would underflow -> the contract is count>=1 (the callers always pass >=1; the range check's -1 assumes it).
- STACK-FRAME DP: the transfer addresses its parameters via a stack-built direct page; the original DP is saved (phd) and restored (the error/exit paths pld through the strip exit) -- the DP swap is balanced on every path.

## EVIDENCE
ReadEblock/WriteEblock (SOUND.AII) gate on `DOCFlag and #$FF / beq`, then `lda count / dec A / clc / adc startAddr / bcc range_ok` else RangeErr ($0011). They `phd / tsc / tcd` to build the frame DP, point `gadrl` from the start addr, set GStatReg=Gptrinc|Gramsel|vol, dummy-read (ReadEblock only), and loop `lda gdatreg / sta [hostlong],y / iny / dex / bne`. wipe_doc_ram is the degenerate fill case (`lda #$80 / sta GDatReg / inx / bne` over the full 64K with the index wrap as the terminator). The stack diagrams in the SOUND.AII headers document the exact frame.

## PROVENANCE
GS/OS 6.0.1 Sound Tool Set v3.0 SOUND.AII (ReadEblock/WriteEblock/wipe_doc_ram) - Mike Askins, Steven Glass (Jun-1988); range-err code Braz (1990). (c) Apple 1985-1991. occ. 3 (read/write/wipe). Behavior understanding; no Apple code copied. Builds on prim.io.glu_register_port.

## IMPL (LAYER 2)

; ===== prim.io.autoincr_dma_window - software DMA over an auto-increment port =====
; OWNED, RE-AUTHORED. Re-drawing of the Sound ReadEblock/WriteEblock bulk transfer.
; ONE host pointer walks; the peripheral's internal address self-advances. The IN path
; primes with a single dummy read (the GLU pipeline). Range-wrap + presence pre-checked.
;
; INPUT (caller-supplied, here via a stack frame): hostLong = [dp]/Y target, &port = the
;   data window, &count = byte count (>=1), the internal latch already pointed+armed with
;   auto-increment via _GluAccess.
; Direction IN (peripheral -> host):
        MACRO
&lab    _PortReadBulk &port,&hostlong,&count
&lab    lda   &port             ; PRIME: discard the pipelined stale read
@rl     lda   &port             ; real read
        sta   [&hostlong],y
        iny
        dex                    ; X = count
        bne   @rl
        MEND
; Direction OUT (host -> peripheral): no prime read.
        MACRO
&lab    _PortWriteBulk &port,&hostlong,&count
@wl     lda   [&hostlong],y
        sta   &port
        iny
        dex
        bne   @wl
        MEND
; Pre-check (range wrap): A=count, then dec/clc/adc startAddr/bcc ok else RangeErr.
; The -1 (dec A) handles the single-byte-ends-at-top boundary. Inlined at the call
; site because the error path + DP-frame teardown is call-specific.
