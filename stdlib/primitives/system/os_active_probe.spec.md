## CANDIDATE 6 — `prim.system.os_active_probe`  (NEW · level: kernel · form: asm)
### decision: **UNIQUE**  (the "is the OS resident yet?" opcode-sniff gate)

**Why new**: a ROMmable tool may run at BootInit *before the OS is loaded*; it must NOT make an OS call
then. The Scrap Mgr's `ScrapBootInit` sniffs the OS entry vectors to decide. No existing entry owns this
boot-ordering safety gate (distinct from `device_probe`, which probes devices, not OS-residency).

### LAYER-1 CANONICAL SPEC
- **ALGORITHM**: before making any OS/ProDOS call from boot-time code, verify the OS is actually resident
  by checking its fixed entry vectors carry the expected sentinel: `$E100A8` and `$E100B0` must hold a
  **`$5C` (JML) opcode** (a stub/uninitialized vector won't), `$E100BA` (OS_Zero) must be 0, `$E100BC`
  (OS_Kind) bit0 = 1, `$E100BD` (OS_Boot) bit0 = 1. All conditions ⇒ OS active → safe to call; else skip
  the OS call and assume the conservative default (here: scrap is in memory, not on disk).
- **DATA MODEL**: reads 5 fixed long-addressed bytes; produces a boolean (active / not).
- **INVARIANTS**: the probe is READ-ONLY and side-effect-free; on "not active" the caller takes the
  safe-default branch, never the OS-call branch. The sentinel addresses + values are the frozen
  OS-residency contract.
- **EVIDENCE**: scrap.asm ScrapBootInit (`lda >OS_ENTRY / and #$00FF / cmp #$005C / bne NotActive`
  repeated for the 5 sentinels; comment "for the os to be active, this must be 5C, for JML opcode").
  Header note 23-Mar-88: InitScrapInfo wrongly assumed the OS was available in ROM → this gate was added.
- **PROVENANCE**: GS/OS 6.0.1 Scrap Mgr ScrapBootInit (Steven Glass 23-Mar-88, Harry Yee). occ. 1
  (the boot-ordering pattern recurs in any ROMmable tool).

### LAYER-2 impl (form: asm)
```
; _OSActiveProbe  &notActiveLbl  — branch to &notActiveLbl unless all 5 OS-residency sentinels hold
```
co-located SPEC; clobbers A,P; `tests/` expansion.
