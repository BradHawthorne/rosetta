## CANDIDATE 2 — `prim.system.handle_lock_deref`  (NEW · level: kernel · form: asm)
### decision: **UNIQUE** (a primitive several EXISTING entries describe but none own)

**Why new**: `popup_cdef_bridge` and `mdef_dispatch` both *describe* "lock+deref the handle, operate,
unlock on exit (a relocation guard)" as an invariant but neither extracts it. Scrap exhibits the
cleanest, most explicit FOUR instances (`DerefFirstHandle`/`UnlockFirstHandle`/`DerefDest`/`UnlockDest`).
This is the load-bearing Memory-Manager-relocation safety bracket — extract it once; the HI entries
become consumers.

### LAYER-1 CANONICAL SPEC
- **ALGORITHM**: a Memory-Manager handle is a double-indirect pointer to a *movable* master pointer;
  before reading/writing through it the block must be **locked** so compaction cannot slide it, and
  unlocked after. The idiom: index the handle's **flags word at offset +4** (the MM attributes word),
  set the **locked bit `$8000`** (`ora #$8000` / `sta`), then **dereference** (`lda [handle]` /
  `lda [handle]+2` → a flat pointer). The symmetric release clears the bit (`and #$7FFF`). A frequent
  ROM micro-optimization for "clear bit 15" is `asl a` / `lsr a` (cheaper than loading `#$7FFF`).
- **DATA MODEL**: in: a 4-byte handle (`[h]` → ptr lo, `[h]+2` → ptr hi; `[h]+4` → MM flags word, bit15
  = Locked). out: a 4-byte flat pointer; the block pinned until unlock. Often the deref'd pointer is
  written back over the handle var in place (self-shadowing scratch).
- **INVARIANTS**: every lock is balanced by exactly one unlock on EVERY exit path (incl. error) — an
  unbalanced lock is a permanent compaction-pin leak (a real GS/OS class of bug). The lock MUST bracket
  any sequence that can move memory (a nested toolbox/MM call) when the deref'd pointer is held. The
  flags-word offset (+4) and the locked bit ($8000) are the frozen MM handle-record contract (ties to
  `prim.system.mm_handle_model`, the 20B handle record).
- **EVIDENCE**: scrap.asm `DerefFirstHandle` (`ldy #4 / lda [<ScrapTablePtr],y / ora #$8000 / sta` then
  deref + write-back), `UnlockFirstHandle` (`and #$7FFF`), `DerefDest`/`UnlockDest`; `EndScrapCall`'s
  `asl a / lsr a` clear-bit-15 micro-op (17-Aug-92 DAL). Cross-cited by `popup_cdef_bridge.spec.md`
  ("LOCKED for the duration of a message and unlocked on exit") and `mdef_dispatch.spec.md` ("re-locks +
  re-dereferences after a custom defproc may have moved memory").
- **PROVENANCE**: GS/OS 6.0.1 Scrap Mgr (Steven Glass, Harry Yee, Dave Lyons); recurs in ControlMgr
  PopUp CDEF, MenuMgr MDEF, every manager that holds a deref'd pointer across an MM-moving call. occ. many.

### LAYER-2 impl (form: asm — the parameterized bracket macros)
```
; _HLock_Deref  &h, &ptr   — lock handle &h (set flags+4 bit15), deref into &ptr (lo,hi), pin held
; _HUnlock      &h         — clear handle &h flags+4 bit15 (asl/lsr clear-bit-15 micro-op)
; (variant: _HUnlock_Cheap uses and #$7FFF when A is otherwise free)
```
INPUT/OUTPUT/CLOBBERS authored from the SPEC; co-located SPEC header; add a `tests/` double-expansion.
