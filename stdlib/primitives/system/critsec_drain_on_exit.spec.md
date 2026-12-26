# prim.system.critsec_drain_on_exit - CANONICAL SPEC (kernel / deferred-work critical section)

TAGS: {level: kernel, form: asm}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
A cooperative mutual-exclusion bracket for a subsystem that is re-entered from BOTH a synchronous caller path AND an interrupt path, where the interrupt path must NOT do its real work while the synchronous path holds the resource -- but the deferred work must be PUMPED the moment the resource is released. Two halves:

ENTER (Forbid): increment a single busyFlag. While busyFlag > the idle level, the interrupt-side dispatcher sees 'busy' and only QUEUES arriving work (a received packet, a timer tick) instead of processing it. Enter also brackets the system scheduler's own busy count (incbusyflag) so the OS scheduler will not dispatch a task into the middle of this section, and forces the memory state to a known main-bank reading so the shared variables are addressable. Enter saves+restores the machine state register and is idempotent under nesting (the count just grows).

EXIT (Permit): decrement busyFlag. If it did NOT return to the idle level, just restore state and return (still nested). If it DID return to idle, then DRAIN: while work is queued, re-enter (bump busyFlag for the duration of the pump), process one unit of deferred work (dispatch one queued packet via the protocol dispatcher; or, if no packets, service one pending timer tick), decrement, and re-check. The drain runs with interrupts briefly enabled between units so newly-arrived work is also seen, and saves/restores the small ZP working set around each pump (because the pumped handler clobbers it). Exit unbrackets the scheduler busy count (decbusyflag) last, so the OS scheduler can run only once this subsystem is fully idle.

The POINT: arriving interrupt work during a held section is never lost and never runs re-entrantly -- it is queued by the ISR (which sees busy) and flushed by whoever releases the section back to idle. The releaser, not the ISR, does the heavy lifting, so the ISR stays short.

## DATA MODEL
- busyFlag (a small counter; an 'idle level' that is the not-held value -- here 1 is idle because the dispatcher's own loop holds 1).
- the deferred-work queues this drains: the received-packet ring (curRBuf->next nonzero = packet waiting) and the timer-tick accumulator (deltaT > 0 = ticks waiting).
- the bracketed OS-scheduler busy count (incbusyflag/decbusyflag).
- the saved machine-state register + the small ZP working set saved around each pump.

## INVARIANTS
- THE ISR DEFERS ON BUSY, THE RELEASER DRAINS: any ISR that wants to do subsystem work first tests busyFlag; if held it only ENQUEUES and exits. Only the Permit that returns the count to idle pumps the queue. An ISR that processed work directly would re-enter the held section.
- IDLE IS NOT NECESSARILY ZERO: the resting busyFlag value is whatever the steady-state holder maintains (here the dispatch loop rests at 1); Permit drains only when the count reaches THAT level, not literally 0. Hard-coding 0 mis-fires the drain.
- DRAIN RE-BRACKETS PER UNIT: each pumped work-unit re-increments busyFlag for its own duration (so a nested arrival during the pump is itself deferred) and decrements after; the loop re-checks the queue, so a burst is fully flushed.
- INTERRUPTS BRIEFLY ON DURING THE DRAIN: the pump enables interrupts between units so freshly-arrived work is observed, but disables them while inspecting/mutating busyFlag and the queue heads (the flag and head-pointer reads must be atomic w.r.t. the ISR).
- SCHEDULER BRACKET IS OUTERMOST: incbusyflag is taken on Enter before the subsystem flag and decbusyflag released on Exit after the drain, so the OS scheduler is excluded for the entire critical section + drain.
- SAVE THE ZP WORKING SET AROUND EACH PUMPED HANDLER: the dispatched handler clobbers the shared ZP; the drainer saves/restores it per unit so the releasing caller's own ZP survives.
- KNOWN MEMORY STATE INSIDE: Enter forces main-bank read/write (and the LC bank for the buffers) so the shared variables are reachable regardless of the caller's banking; Exit restores the caller's state byte-exact.

## EVIDENCE
Forbid (lap_includes.aii): saves statereg, masks to main bank, `jsl incbusyflag`, `inc busyFlag`, restores statereg. Permit: `dec busyFlag/bne Done`; if idle, `ldx curRBuf/lda |buf_next+1,x/beq NoPkts/inc busyFlag/.../jsl PDispatch+$E10000/.../dec busyFlag` (drain one packet); `NoPkts: lda deltaT/beq Done/stz deltaT/inc busyFlag/jsr QtrSched/dec busyFlag` (drain one tick); `Save16/Restore16` bracket the pump; `jsl decbusyflag` last. The ISR side (PacketIRQ TryDispatch): `lda busyFlag/bne ExitNoInit` -- defers when held. Dispatch's coredispatch loops `lda busyFlag/cmp #1/bne Exit` -- idle == 1.

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
