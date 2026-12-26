# prim.io.driver_jumptable_on_dp -- CANONICAL SPEC (a toolset's private pluggable-driver jump table, loaded on demand + copied onto the toolset direct page + called via per-routine glue)

**CANONICAL PRIMITIVE:** prim.io.driver_jumptable_on_dp
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/
**FAMILY:** io/ driver-contract (sibling of prim.io.driver_module).

> MODE-S distillation of the GS/OS 6.0.1 MIDI Tool Set device layer (midi.device.aii + midi.glue.aii Dev*Glue + the equ.aii dt_ table). Owned-redrawn. The pattern by which a TOOLSET (not the OS) defines and dispatches a hot-swappable hardware driver. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

1. CONTRACT: the toolset publishes a fixed driver-table layout = N consecutive long pointers (here 12: init/shutdown/reset/inthandler/pollrecv/recvinton/recvintoff/pollxmit/xmitinton/xmitintoff + 2 reserved). Each pointer is the address-1 of a routine (so the toolset can dispatch via RTL).
2. LOAD: a device-driver-record (slot#, internal/external flag, pathname) names a driver FILE. The toolset GET_FILE_INFOs it (ProDOS), checks file-type + aux-type against the published driver type, and InitialLoads it under a dedicated user-ID. The loaded segment's first bytes ARE the driver table.
3. PROMOTE: the toolset COPIES the driver table (word by word) from the loaded image onto its OWN direct page (dt_start..dt_end), so the driver routines execute with the toolset's DP in place (the driver shares the toolset's variable space, second half of DP1 reserved for driver use).
4. SLOT ARBITRATION: read the slot-ROM-select register, mask by the driver's slot, and verify the requested internal/external setting matches the live hardware (else miDevSlotBusy / slot-not-available). (see prim.io.slot_internal_external_select.)
5. INIT + GLUE-PATCH: call the driver's init routine (passing slot#, int/ext, user-ID, and the address of the toolset's interrupt-glue); capture the displaced interrupt vector. Patch the driver's interrupt-handler address + its input-poll address into the toolset's self-modified interrupt glue.
6. DISPATCH: every driver call goes through a GLUE TRAMPOLINE (Dev*Glue): push the table entry's high byte, push the data bank, load the table entry low word into the return slot, set A=DirPage1 (the driver's DP), RTL -- i.e. 'call the routine whose address-1 is in dt_X, with the driver's direct page'.
7. FAIL-SAFE: during load, the interrupt-handler slot is set to a `driverdeath BRK` so any premature driver interrupt traps loudly; on any load error the DP is restored and DriverID zeroed. ShutDriver/ResetDriver call the table's shutdown/reset then UnloadDriver (UserShutdown, purge for quick reload) and disable input/output + the poll vectors.

## DATA MODEL

- the dt_ table: 12 longs on the toolset DP2 (a COPY of the driver image head).
- DriverAddr/DriverID: where the driver loaded + its memory-manager ID (0 = none loaded).
- the device-driver-record: slot(word)/int-ext(word)/pathlen(byte)/pathname.
- DriverHandler/DevPollAddr/OldIntVector: the self-mod interrupt-glue slots patched at install.

## INVARIANTS

- driver routine entries are address-MINUS-1 (RTL dispatch bias); the copy-onto-DP and the glue both assume it.
- the driver runs on the TOOLSET's direct page (DirPage1), with the second half of DP1 ($80-$FF) RESERVED for driver use -- the toolset's own code fragments MUST fit under $80 (a CheckSize assert enforces it at assembly time).
- the load is type-GATED: wrong file-type/aux-type -> miDriverErr before any code runs.
- the interrupt slot holds a BRK trap from load-start until init succeeds -- a driver IRQ during load is a fatal-loud event, never silent.
- exactly one driver is loaded at a time; loading a new one ShutDrivers the previous first.
- slot arbitration MUST pass (the requested int/ext matches the live SltROMSel) before init.

## EVIDENCE

installdriver does the GET_FILE_INFO type/aux gate, InitialLoad, the dtloop word-copy onto DP (twice -- before and after init, because init may relocate), the slot arbitration via SltROMSel+slotmasks, and the DriverHandler/DevPollAddr glue patch. The 10 Dev*Glue thunks in midi.glue.aii are the per-routine dispatch trampolines, each identical but for which dt_ field. driverdeath is the BRK trap. The equ.aii dt_ table is the published contract. Mark Cecys' 5-25-89 fix (loaderr1jmp to loaderror2 because DP was already DP1) is a load-path invariant.

## PROVENANCE

GS/OS 6.0.1 MIDI Tool Set midi.device.aii + midi.glue.aii -- Don Marsh (DM 1987), Mark Cecys (MC 1989 load-fail DP fix). occ.1. MODE-S; no Apple code copied. Cross-ref prim.io.driver_module (occ-bump: the OS device-contract sibling).

## IMPL (LAYER 2) -- ON DEMAND

c: a pluggable_driver_table<N> host that publishes an N-entry addr-1 contract, loads+type-gates a driver file, promotes its table onto a host DP, and emits per-entry RTL glue thunks.
