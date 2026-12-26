## CANDIDATE 5 — `prim.io.dual_residence_store`  (NEW · level: structural · form: spec-only)
### decision: **UNIQUE**  (the in-memory ⇄ on-disk residence model + placeholder-handle serialization)

**Why new**: distinct from the table SHAPE (Candidate 4). This is the **lazy materialization +
serialize-with-placeholders** contract: a store that lives EITHER as a memory structure OR as a disk file,
materialized on first access, with a verbatim serialization that round-trips through invalid handles.

### LAYER-1 CANONICAL SPEC
- **ALGORITHM**: a `ScrapState` flag (0 = on disk, 1 = in memory) gates a **lazy load**: any read/write
  first checks state; if on disk it calls `LoadTheScrap` (open `*/System/Clipboard`, read the count word,
  `_SetHandleSize` the table, read the table verbatim, then read each value blob into a fresh handle,
  close+delete the file, set state=in-memory). A **load failure is benign** — "loading a failed scrap is
  like loading an empty scrap which we already have" (carry-cleared to empty). The reverse `WriteOutScrap`:
  delete any old file, create+open, write the table **verbatim including the now-invalid handles** (they
  serve as placeholders/stride-keepers), then write each value blob, close, dispose the in-memory copies,
  set state=on-disk. `ZeroScrap` clears whichever residence (DisposeAllScraps OR DeleteClipboard).
- **DATA MODEL**: state ∈ {disk, memory}; a canonical file path (`*/System/Clipboard`, settable via
  Set/GetScrapPath in the WAP); a locked master handle (`FirstScrapHandle`) to the scrap table =
  `[count:word]` then fixed-stride records `{o_ScrapType +0 word, o_ScrapSize +2 long, o_ScrapHandle +6 long}`
  (`ScrapRecSize`=10); the serialized stream = `[count][table-with-placeholder-handles][blob…]`, clipboard
  file type `$F9`, all file I/O via stack-based ProDOS (`StackProDOS`). No per-blob length lives in the
  stream — each blob's size is recovered from its record's `o_ScrapSize`; the read-back table byte-size is
  recomputed as `count×ScrapRecSize+2` (via `_Multiply`) and the write length is `_GetHandleSize` of the
  master handle.
- **INVARIANTS**: exactly one residence at a time; serialization writes handle fields as opaque
  placeholders (deserialize re-allocates them in order — the on-disk handle values are never used as
  handles; on load each placeholder is replaced by a fresh `_NewHandle` sized from the record's own
  `o_ScrapSize` and swizzled back into `o_ScrapHandle`, so the count word + record order are the ONLY
  load-bearing linkage); the master handle is LOCKED (Mem-Mgr flags word +4, `ora #$8000`) across all
  file I/O so `ScrapTablePtr` survives memory-moving ProDOS calls, and UNLOCKED (`and #$7FFF`) on every
  success AND error path; on any error path the clipboard file is CLOSED (the 5/6/88 + 14-Jan-91 fixes — a left-open
  file poisons later ProDOS calls); >64K blobs chunked (Candidate 3). `ScrapCount` increments on every
  Zero and Put (a generation counter clients poll to detect change — see the viewer's `oldScrapCount`).
- **EVIDENCE**: scrap.asm `ScrapState` checks before every accessor; `LoadTheScrap` / `WriteOutScrap`
  (write table "as is ... includes the handles which won't be valid later but serve as place holders");
  the benign-load comments; the close-on-error fixes (HY 5/6/88, DAL 14-Jan-91); ScrapCount bump
  (1-Sep-92 DAL PutScrap); `WriteOutThisOne` / `ReadInThisOne` transfer each blob by `o_ScrapSize`
  (`_NewHandle`+re-swizzle on read); `DerefFirstHandle` (`ldy #4 / ora #$8000`) / `UnlockFirstHandle`
  (`and #$7FFF`) lock/unlock the master handle around every I/O + error exit; table sizing via `_Multiply`
  (`count×ScrapRecSize`)`+2` on read and `_GetHandleSize` on write; equates `o_ScrapType=0 / o_ScrapSize=2 /
  o_ScrapHandle=6 / ScrapRecSize=10`, `ClipFileType=$f9`, `ToolNum=22`. ROBUSTNESS NOTE: the
  `WriteOutThisOne` / `ReadInThisOne` header comments claim >64K payloads move in 64K pieces, but the BASE
  6.0.1 code does a SINGLE 32-bit `StackProDOS` transfer — the freeze is that single-transfer behavior
  (label-verified against scrap.asm).
- **PROVENANCE**: GS/OS 6.0.1 Scrap Mgr (Tool $16 / ToolNum 22; Glass/Yee/Lyons). occ. 2 (the
  dual-residence clipboard contract + the FOLDED-IN `handle_graph_serialize` flatten-a-handle-keyed-record-table-to-a-file
  engine). Merged routines (owned-redrawn — described, never lifted): Scrap Mgr `WriteOutScrap` /
  `WriteOutThisOne` / `LoadTheScrap` / `ReadInThisOne` / `DerefFirstHandle` / `UnlockFirstHandle` /
  `DisposeAllScraps` / `DeleteClipboard`.

### LAYER-2 impl: `form: spec-only` (impl on demand)
