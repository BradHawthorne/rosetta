# prim.io.scc_register_port -- CANONICAL SPEC (the Zilog-8530-style two-register command/data port: pointer-write-then-access, interrupt-synchronized)

**CANONICAL PRIMITIVE:** prim.io.scc_register_port
**TAGS:** {level: kernel, form: asm}  DOMAIN: io/

> MODE-S source-input distillation of the GS/OS 6.0.1 Serial Firmware SCC access kernel (serialdrvr.aii WriteSCC/ReadSCC; equates SCCCMD=$BFFD / SCCDATA=$BFFF / FFDEVLBL=$3C,$3B). Owned-redrawn. The keystone hardware-bus contract of a serial UART whose many internal registers (WR0..WR15 / RR0..RR15) are reached through ONE command address by FIRST writing the register number, THEN writing/reading the value -- and where the two halves MUST be atomic against interrupts. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The SCC exposes per channel exactly two byte addresses: a COMMAND/STATUS address (cmd) and a DATA address (data). The 16 write registers and 16 read registers are NOT separately addressed; they are reached through cmd by a two-cycle pointer protocol. The two physical channels are selected by an INDEX added to a base (here $3C for channel A / $3B for channel B -- `FFDEVLBL[port-$C1]`), so the SAME code drives either channel by loading Y with the channel index and addressing `cmd,y` / `data,y`.

WRITE register R := value:
1. PHP / SEI -- disable interrupts (the pointer and the value MUST NOT be split by an ISR that itself touches the SCC, or the pointer is left pointing at the wrong register).
2. store R into cmd (sets the internal register pointer to R; for R=0 this also doubles as the immediate WR0 command).
3. store value into cmd (writes the pointed register; the pointer auto-resets to 0 after).
4. PLP -- restore interrupt state.

READ register R -> value:
1. PHP / SEI.
2. store R into cmd (set the pointer).
3. load cmd -> A (reads the pointed read register; pointer auto-resets to 0).
4. XBA/XBA to set N,Z per the value on exit; PLP.

RR0 (the status register at pointer 0) and the DATA register are reachable WITHOUT a pointer write (read cmd with pointer 0 = RR0; read/write data = the Tx/Rx FIFO) -- the fast-path the output/input loops use directly (`lda SCCCmd,y` for RR0, `sta SCCData,y` to transmit).

## DATA MODEL

- `cmd` (byte address, base $BFFD): write = (register-pointer | WR0-command); read = the pointed read register / RR0.
- `data` (byte address, base $BFFF): write = Tx FIFO; read = Rx FIFO.
- the per-channel INDEX (here $3C / $3B in Y) selects channel A vs B at the SAME base.
- the register pointer is a HARDWARE state that auto-resets to 0 after each access -- it is write-once-per-access, never assumed sticky.

## INVARIANTS

- the pointer-write and the value-access are an ATOMIC pair under SEI -- an interrupt between them corrupts which register is touched. WriteSCC/ReadSCC each bracket the whole access in PHP/SEI..PLP. This is the load-bearing correctness property (the header history's repeated 'maintain SCC synch' notes).
- the register pointer is NEVER assumed to persist across calls (it auto-resets to 0); every multi-register sequence re-writes the pointer each time.
- RR0 and the data FIFO are pointer-0 / data-address accesses and may be touched on the fast path without the SEI bracket ONLY because they do not move the pointer (a status poll / a single Tx store) -- but any access that WRITES the pointer takes the bracket.
- the channel index lives in Y for the whole sequence; A carries the register-number (in) / the value (out); X carries the register-number on the WRITE entry. Carry is preserved across WriteSCC.
- on a READ, the firmware re-derives N,Z from the read value (XBA twice) so the caller may branch on the status bits immediately.

## EVIDENCE

WriteSCC: php/sei; pha(save value); txa; sta SCCCmd,y (pointer); pla; sta SCCCmd,y (value); plp. ReadSCC: php/sei; sta SCCCmd,y (pointer); lda SCCCmd,y (value); xba; plp; xba. The fast paths: `lda SCCCmd,y` (RR0 poll in HardCheck/SerPint), `sta SCCData,y` (transmit in REGLER), `lda |SCCData,y` (Rx drain in IntKill). FFDEVLBL DC.B $3C,$3B is the channel index table; every caller does `lda FFDEVLBL-$C1,x / tay` to convert a $Cn port id to the SCC index. The whole mod history's 'maintain synch' / interrupt-window notes confirm the atomic-pair invariant.

## PROVENANCE

GS/OS 6.0.1 IIgs Serial Firmware (serialdrvr.aii WriteSCC/ReadSCC) -- Michael Askins (MSA), modified from the Apple //c serial code; Apple 1986. occ.1. The SCC is the Zilog 8530; the two-address pointer protocol is that part's documented register model. MODE-S; no Apple code copied.

## IMPL (LAYER 2)

asm: a scc_register_port macro pair WriteSCC(reg,val,chanIdx) / ReadSCC(reg,chanIdx)->val that emits the SEI-bracketed pointer-then-access; parameterized by the channel index and the cmd/data base. The model any served-UART implementation or snoop decoder reproduces.
