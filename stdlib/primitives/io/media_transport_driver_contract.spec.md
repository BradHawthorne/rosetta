# prim.io.media_transport_driver_contract -- CANONICAL SPEC (the abstract media-transport driver vector contract)

**CANONICAL PRIMITIVE:** `prim.io.media_transport_driver_contract`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 Media Control drivers (AppleCDSC / Pioneer 4200 / Pioneer 2000). Owned-redrawn; no Apple code copied.
> A media-control DRIVER is a relocatable loadable file (filetype $BB, aux $04xx where the low byte names the wire transport: $20=SCSI, $10/$30=serial-port) that exports ONE FIXED 27-entry command vector indexed by call#. EVERY transport (a SCSI CD player, an RS-232 laserdisc player) realizes the SAME vocabulary; only the per-command bottom-half differs.

## ALGORITHM (language-neutral, owned-redrawn)

The file begins with a HEADER: `DC.W 0` (driver marker) ; `DC.W (EndVector-DriverVtrs)/4` (call count) ; `jmp EntryStuff` ; `DC.W version` ; counted-string name. Then a vector table `DriverVtrs` of N longs, one per command, in a FROZEN order:
```
 0 GetName       1 StartUp       2 ShutDown      3 GetFeatures
 4 Play          5 Pause          6 SendRawData    7 GetStatus
 8 Control        9 Scan          10 GetSpeeds      11 Speed
12 StopAt        13 JogN          14 SearchTo       15 SearchDone
16 SearchWait    17 GetPosition   18 SetAudio       19 GetTimes
20 GetDiscTOC    21 GetDiscID     22 GetNoTracks    23 Record
24 Stop          25 WaitRawData   26 SetVolume
```
The toolset/host invokes a command by loading X = call#*4 (the long-table stride) and JMPing through `EntryStuff`, which builds the frame and does `jmp (DriverVtrs,x)`. The handler is the transport-specific realization (a SCSI CDB for AppleCDSC; an ASCII command string for the Pioneers); a command the device cannot perform returns the shared `UnImp` ($2601) / `CallNotSupported` ($2613) error so the host can degrade gracefully.

Three axes make the contract uniform across transports: (a) a shared MC* ERROR-CODE band ($2601..$2613); (b) a shared POSITION-UNIT selector (InChapters/InFrames/InTimes) so StopAt/JogN/SearchTo/GetPosition take the same unit argument on any device; (c) a GetFeatures capability query so the host learns per-device which of the 27 commands actually do something.

## DATA MODEL
- header: {marker:W=0, callCount:W, jmp EntryStuff, version:W, name:counted-str}.
- DriverVtrs: long[27], call# -> handler address (the frozen command order above).
- aux-type low byte = the transport selector ($20 SCSI / $10,$30 serial).
- shared error band $2601..$2613 (UnImp/BadSpeed/BadUnitType/TimeOut/...).

## INVARIANTS
- The 27-entry order is FROZEN: a new transport adds NO new call#s, only fills handlers (a device that lacks a command points it at the shared UnImp stub). Additive-only.
- A command is dispatched by `jmp (DriverVtrs, X=call#*4)` after `EntryStuff` reserves the DP frame -- the table stride is 4 (long entries).
- GetName/StartUp/ShutDown (0/1/2) are present on every transport (lifecycle); GetFeatures (3) lets the host probe the rest.
- The position-unit selector (InChapters=1/InFrames=2/InTimes=3) is identical across all transports so host code is unit-portable.
- Errors are VALUES in the $26xx band, not just carry, so the host can map a specific failure.

## EVIDENCE
The three drivers' `DriverVtrs` tables are byte-identical in order and call# (compared AppleCDSC vs P4200 vs P2000). The aux-type comment in AppleCDSC ('$0420 ... the $20 part reflects SCSI device') + the makefiles' `-at $0410/$0420/$0430` confirm the transport-in-aux-byte convention. The release notes treat the 3 drivers + CDEV + NDA as one project sharing the contract.

## PROVENANCE
GS/OS 6.0.1 A.U.G/MediaCtl -- Dan Hitchens (DDH, all three drivers, 1989-1991), original DirectConnect-CDEV lineage (Tim Harrington, Scott Kuechle). (C) Apple 1989-1991. occ. 3 (AppleCDSC + P4200 + P2000 all realize it).

---
