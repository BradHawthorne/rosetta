# prim.system.toolset_dispatch_bracket - CANONICAL SPEC (kernel / subsystem command dispatcher)

TAGS: {level: kernel, form: asm}  DOMAIN: system/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
The entry bracket for a subsystem reached by a register-passed COMMAND BLOCK (a pointer to a {async-flag, command#, result, ...params} record), which must run its per-command routine in a KNOWN MACHINE STATE regardless of the caller's, save exactly the zero-page each command needs, dispatch through a (relocatable) jump table, then unwind and post an (optionally asynchronous) result. The sequence:

ENTER:
1. Save the caller's direct page; force DP = 0 (the subsystem addresses its own globals at fixed ZP).
2. Save the caller's data bank; set DP-bank to the subsystem's data bank (here $E1).
3. Save the caller's STATE register (the memory-mapping softswitches) and force a known read/write-main-bank state so the subsystem variables are reachable.
4. Save the caller's SPEED register and force FAST so timing-sensitive code (the network engine) runs at full speed.
5. Save the dispatcher's own small ZP working set.
6. Stash the command-block pointer at a fixed ZP location.

DISPATCH:
7. Read the command# from the block, scale it, and index a dispatch table of {routine-address, zp-bytes-to-save} records. The table is RELOCATED from ROM to RAM at init so individual entries can be patched. An empty/zero entry => a 'no such command' error.
8. Save the NUMBER OF ZP BYTES THIS COMMAND wants (carried in the table record) -- so each command saves only the ZP it actually uses, no more. Bracket the system scheduler busy count (so the OS scheduler defers), save the stack if deep nesting is needed, then jml the routine via its (long) address.

EXIT:
9. Restore the per-command ZP, the dispatcher ZP, the stack, the scheduler count.
10. Read the result byte; if the call was SYNCHRONOUS, spin while the routine reports 'busy' (the async routines set the result late); set the carry/error flags from the result.
11. Restore the speed, state, data-bank, and direct-page registers byte-exact, and return.
12. If ASYNCHRONOUS and a completion routine is set and the call is done, jump to the completion routine (passing the result).

## DATA MODEL
- the command block: {async-flag, command#, result-word, ...command-specific params} addressed via a long pointer.
- the dispatch table: an array of {routine-long-address, zp-length-byte} records, relocated to RAM.
- the saved machine registers: DP, data bank, state register, speed register.
- the ZP save area (a stack-relative range; the length is per-command from the table).
- the async/completion fields in the block (the io-completion routine address).

## INVARIANTS
- KNOWN MACHINE STATE INSIDE, BYTE-EXACT RESTORE OUTSIDE: every entry forces DP=0, the subsystem data bank, main-bank read/write, and fast speed; every exit restores the caller's DP/bank/state/speed exactly. A command never sees or leaves the caller's banking.
- ZP SAVE LENGTH IS PER-COMMAND, FROM THE TABLE: each dispatch record carries how many ZP bytes its routine uses; the bracket saves exactly that (not a fixed max), so cheap commands are cheap. The length lives WITH the address in the table.
- THE TABLE IS RELOCATED TO RAM SO ENTRIES CAN BE PATCHED: the ROM table is copied to RAM at init; a patch (a fixed bug, an added command) rewrites a RAM entry. An empty entry is the 'unknown command' error.
- SYNCHRONOUS CALLS SPIN ON BUSY, ASYNC POST LATER: a routine sets the result 'busy' and may complete on a later interrupt; a synchronous caller spins on the result field until not-busy; an async caller returns immediately and the completion routine fires when the result is posted.
- THE SCHEDULER IS BRACKETED ACROSS THE CALL: the OS scheduler busy count is raised before the routine and lowered after, so the scheduler does not dispatch a task into the middle of a command.
- DEEP NESTING IS HANDLED BY A STACK RELOCATOR: before the routine, the dispatcher may relocate the 256-byte stack to a larger RAM region (see stack relocator) so nested dispatch does not overflow.
- THE RESULT BYTE DRIVES THE CARRY/ERROR ABI: the low byte of the result sets the return carry (error) per the toolbox convention; the dispatcher translates the result into the standard error flags on exit.

## EVIDENCE
adispatch/atpentry (atp_includes.aii): `phd/lda #0/tcd` (DP=0), `phb/pea databank/256/plb/plb`, `lda statereg/pha/and #$cf/sta statereg` (main bank), `lda cyareg/pha/ora #$80/sta cyareg` (fast), `ldx #cmdlist/lda #8/jsr savezp`. Dispatch: `ldy #atprq_command/lda [cmdlist],y/asl/asl/tax/lda rcmdaddrs,x/sta execaddr ... beq dispatcherr`; `txa/xba/and #$00ff/pha` (the per-command zp length from the table high byte), `jsr savezp`, `jsl incbusyflag/jsr stacksave/jsl goexec`. cmdaddrs is `DC.A routine / DC.B zplen` per command. Exit: `jsr stackrestore/jsl decbusyflag`, restore zp, `lda [cmdlist],y/bmi seterr ... bmi synchold` (spin on busy if sync), restore cyareg/statereg/DB/DP. chkiocmp does the async completion (`jmp GoComp`).

## PROVENANCE
Ed Lai + Greg Seitz (DDP/aptalk), Greg Seitz (ATP/dispatcher/list-mgr), Peter Richert + Greg Seitz (LAP), Tom Hauser (TGH RevD ROM); (c) Apple 1986-1991. AppleTalk Tool Set #16. MODE-S owned-redrawn. occ. 1.
