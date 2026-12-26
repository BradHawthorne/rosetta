## CANDIDATE 3 — `prim.io.inline_prodos_call`  (NEW · level: kernel · form: asm)
### decision: **UNIQUE**  (the class-0 / inline ProDOS-call convention; no existing entry)

**Why new**: existing FST/driver entries cover GS/OS *class-1* + the device dispatcher; nothing captures
the **inline/stack ProDOS-16 (class-0) call** convention the Scrap Mgr uses for its on-disk clipboard.

### LAYER-1 CANONICAL SPEC
- **ALGORITHM**: two co-existing invocation forms for ProDOS-16 from a tool:
  (a) **inline** — `jsl $E100A8` immediately followed by an in-stream `dc.w command` + `dc.l paramBlkPtr`
      (the OS reads the two words past the JSL and skips them on return; the `_GETFILEINFO` macro is one);
  (b) **stack-based** — push `paramBlkPtr` (LONG, low word first as bank:addr) then `pea command` then
      `jsl $E100B0` (`StackProDOS`) — the form used for Create/Open/Read/Write/Close/Destroy so the
      command is data-driven and the call site is non-self-modifying.
  The param block lives in the tool's OWN ram (carved from its WAP-backed scratch), built field-by-field
  (`prim.io.pblock_field`) before the call; the call returns errors via carry + A.
- **DATA MODEL**: a per-command param block { refNum, pathPtr/buffer ptrs, counts… } at a tool-owned
  offset (`OpenParams`/`ReadParams`/…); command numbers $01 Create $02 Destroy $06 GetFileInfo $10 Open
  $12 Read $13 Write $14 Close. >64K transfers are **chunked** by the caller (ProDOS reads/writes ≤64K).
  The scratch region is ONE relocatable handle allocated once at boot (`_NewHandle` of `TotalMem` bytes,
  user-ID `ScrapUserID $4201`, attrs `Attr_Locked+Attr_NoSpec`), stashed as the tool's WAP via `_SetWAP`
  and re-deref'd (never re-allocated) into zero-page long `MemPtr` (=`MemHandle+4`) per call; it carries
  BOTH the param-block templates AND persistent manager state.
- **INVARIANTS**: the param-block pointer is pushed bank-extended (lo `MemPtr+adc#offset`, hi
  `MemPtr+2+adc#0`); on error carry set + ProDOS errcode in A (e.g. `$46` FileNotFound). The OS-active
  sentinel MUST be checked before any class-0 call at boot (Candidate 6).
  The stack form is **non-self-modifying by design** — no param address is baked into the code stream, so
  the same code is reentrant + ROMmable (source header note: "code is being made non-self modifying";
  dispatcher aliased `OS_ENTRY2 equ $E100B0`). **One file op in flight**: Open/Read/Write/Close param
  blocks all share offset 0 (mutually exclusive in time); only Create/Destroy get distinct higher offsets
  so a Destroy→Create→Open→Write chain stages without clobber. **Defensive Close-on-error**: the shared
  `ERROR` handler closes the clipboard file before returning, guarded by a non-zero refNum check
  (`@NeverCloseZero`, 14-Jan-91 DAL) so it never closes refNum 0 nor leaks an open handle. Pointer fields
  alias back INTO the scratch region (read `ReadTo` set to `MemPtr+NumEntries` — the OS reads directly
  into scratch, not caller-owned memory).
- **EVIDENCE**: scrap.asm `StackProDOS equ $E100B0`; the Open/Read/Write/Close/Create/Destroy sequences
  (`...adc #ReadParams / tax / pha / phx / pea ReadCall / jsl StackProDOS`); Special.macros `_GETFILEINFO`
  (`jsl $E100A8 / dc.w $6 / dc.l &params`). The 18-Nov-90 DAL >64K chunking comment in ReadInThisOne.
  Stack-form LABELs in scrap.asm: `DeleteClipBoard` PROC (Destroy), `LoadTheScrap` PROC (Open→Read chain,
  `ReadTo`→scratch), `WriteOutScrap` PROC (Destroy→Create→Open→Write), `ScrapBootInit` PROC (one-time
  `_NewHandle`+`_SetWAP` + a GetFileInfo call in the identical shape); the shared `ERROR`/`ERROR2` handler
  for the guarded `@NeverCloseZero` close-on-error; `OS_ENTRY2 equ $E100B0` alias.
- **PROVENANCE**: GS/OS 6.0.1 Scrap Mgr (Glass/Yee/Lyons/Stephenson), inline + stack ProDOS-16 calls.
  occ. many+ (the inline form recurs across ROM tools; the stack form recurs 12+ `jsl StackProDOS` call
  sites across the Scrap Mgr routines DeleteClipBoard/LoadTheScrap/WriteOutScrap/ScrapBootInit).
  MERGED 2026-07-07: folded in `prim.io.inline_prodos_call` — owned-redrawn from the SAME scrap.asm
  stack-form convention (Scrap Manager clipboard file ops); described, no bytes lifted.

### LAYER-2 impl (form: asm)
```
; _ProDOS16Inline  &cmd, &params   — jsl $E100A8 / dc.w &cmd / dc.l &params
; _ProDOS16Stack   &cmd            — caller has pushed paramBlkPtr LONG; pea &cmd / jsl $E100B0
```
co-located SPEC header; carry/A error contract documented; `tests/` expansion.
