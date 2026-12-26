# prim.io.supervisory_driver_sib -- CANONICAL SPEC (the GS/OS supervisory-driver header + dispatch + restartable lifecycle contract)

**CANONICAL PRIMITIVE:** `prim.io.supervisory_driver_sib`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn study of the GS/OS 6.0.1 SCSI Manager + SCC/AppleTalk supervisory drivers.
> A GS/OS *supervisory* driver is the layer that OWNS a physical transport (a SCSI bus, an SCC channel) and
> hides the hardware from loadable device drivers. It is published to the Supervisor Dispatcher via a fixed
> SIB (Supervisor Information Block) header and a fixed command table, and is restartable across OS-switch.

## ALGORITHM (language-neutral, owned-redrawn)

A supervisory driver is a relocatable code module beginning with a **SIB header** of exactly 6 fields:
`{entry:long, managerID:word, version:word, namePtr:long, characteristics:word, reserved:word}`. The name is
a Pascal string padded to 32 bytes. `characteristics` bit-15 = RESTARTABLE (the driver survives an
OS-switch as a warm sleep rather than a kill). Immediately after the header is a **command table** of
`dc.w handler` entries; `max_cmd = (table_end-table_start)/2`. The fixed low calls are STARTUP(0) and
SHUTDOWN(1); manager-specific calls follow (SCSI: ReqDevs/ClaimDevs/IO; SCC: DevStartup/GetStatus/SetStatus/GetSlotNumber). The **dispatcher** is the entry point:
1. enter with `A=our supervisor driver #`, `X=call #`, `Y=supervisor ID`, `D=GS/OS direct page`, full native (e=m=x=0), stack=GS/OS.
2. save B/D, set B to our code bank (phk/plb).
3. BUSY-GATE: test a manager busy flag; if already busy return a busy error (re-entrancy prevention -- specifically to stop a Desk Accessory entering mid-transaction). Else increment the busy count (a counted bracket, decremented on exit).
4. range-check `X < max_cmd`; out-of-range -> a command error.
5. on STARTUP only: WARM/COLD branch -- if restartable AND warm_cold_flag set, re-allocate the private zero page and RESTORE the saved zero-page image from the manager's internal buffer (a warm wake); else COLD allocate fresh work memory.
6. swap to the driver's private direct page (its 2nd zero page) so handlers run on private storage.
7. `asl call# ; jsr (cmd_table,x)` -- dispatch (prim.io.call_dispatch instance).
8. on return: clear transient status, decrement the busy bracket, load the error code, restore D/B, and set carry from (errcode==1-or-more). SHUTDOWN does NOT return through here -- it tears down and returns the driver number directly.

The SHUTDOWN handler mirrors STARTUP: unbind IRQ + delete heartbeat tasks; then if restartable AND warm, SAVE the zero-page image into the internal buffer and dispose only the zero-page handle (a warm sleep); else DisposeAll + DeleteID (a cold kill). A system-death is called if teardown itself fails (an un-recoverable resource leak must not be hidden).

## DATA MODEL

- SIB header: `entry:L, managerID:W, version:W ($1000=1.0), namePtr:L, characteristics:W (bit15=restartable), reserved:W`.
- command table: `dc.w handler[max_cmd]`; STARTUP=0, SHUTDOWN=1 fixed; `max_cmd` computed at assembly.
- `busy_flag:W` (bit15 = busy) + a busy COUNT (incbusyflag/decbusyflag bracket).
- `warm_cold_flag` (shared, 0=cold/1=warm) + the internal zero-page save buffer (sized maxzpg_space).
- the manager's private zero page (allocated in bank 0, page-aligned) at `direct_page + driverzpgsize` (a 2nd page reserved for the drivers it serves).

## INVARIANTS

- STARTUP is the FIRST call and occurs exactly ONCE per system-startup session (the dispatcher assumes it; the zero page is allocated there).
- the busy-gate is a re-entrancy fence: a 2nd entry while busy returns the busy error WITHOUT touching the transport -- this is what blocks a CDA from corrupting an in-flight transaction.
- the busy count is a balanced bracket: incremented before dispatch, decremented after, even on the error path -- so a failed call still re-opens the gate.
- RESTARTABLE (char bit15) is the contract that the manager's zero page is SAVED on warm shutdown and RESTORED on warm startup, so live state (the SDR table pointers, channel claims) survives an OS-switch.
- the dispatch is bounds-checked: an out-of-range call number is an error, never a wild jump (call_dispatch invariant). SCC routes out-of-range to an explicit `others` no-op handler returning bad-request.
- carry-out encodes success: C=0 + A=driver# on success, C=1 + A=errcode on failure. The Supervisor Dispatcher reads carry.

## EVIDENCE

SCSI `scsi_man_header`: `dc.l scsi_man_exec / dc.w SCSI_Manager_ID / dc.w $1000 / dc.l manager_name / dc.w $8000 (restartable) / dc.w $0000`. `cmd_table`: `dc.w scsim_startup/shutdown/reqdevs/claimdevs/io`, `max_cmd equ (*-cmd_table)/2`. `scsi_man_exec`: `bit |smbusy_flag / bpl @75 / lda #sm_busy_err`, `jsl incbusyflag`, `cpx #max_cmd / bcc rangok`, the warm/cold `bit |scsim_chars / bpl coldst / lda >warm_cold_flag / and #$0001 / beq coldst`, `lda |sm_call_no / asl A / tax / jsr (cmd_table,x)`, `jsl decbusyflag`, `cmp #$0001 / rtl`. SCC `Header`: identical 6-field layout, `dc.w $8000`. SCC `dispatch`: `phb / phk / plb / txa / cmp #max_command+1 / blt doit / ... / asl a / tax / jsr (disp_table,x) / plb / rtl`.

## PROVENANCE

GAA (SCSI Manager 1988); TGH/MSD/DAL (SCC/AppleTalk supervisory 1988-1993). (C) Apple 1988-93. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2)

spec-only first (a structural contract; the impl is the supervisory-driver shell macro filled on demand when you own a transport surface). When filled: a `c`/asm shell emitting the SIB header + a parameterized command-table dispatcher with the busy-gate bracket + the warm/cold zero-page save/restore, threaded to _SetHeartBeat for the timeout task. Tests: the dispatch range check (out-of-range -> error), the busy-gate (2nd entry -> busy error), the warm/cold branch (warm restores the saved zp image).
