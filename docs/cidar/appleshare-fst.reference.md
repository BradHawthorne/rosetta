# GS/OS AppleShare FST — Subsystem Internals Reference

**Source:** GS/OS 6.0.1 system source, `GS.OS/FSTs/AppleShare/Src/*.aii` (65816 MPW/APW assembly).
**Mode:** CIDAR **MODE-S (source-input)** distillation — read directly as source; NO binary recovery, NO
round-trip gate (see `docs/cidar/cidar.md` → FEEDSTOCK MODES). **Owned-redrawn; no Apple code copied.**
**Authors (from the source banners):** **Mark Day (MSD)** — primary; **Rob Turner** — GS/OS FST guidance +
source examples (credited in `Header.aii`); **David A. Lyons (DAL)** — 6.0.1 maintenance; **(SS)** — final
version bump. (Per the provenance-attribution-policy.)

> **Why this subsystem is the pilot.** A File System Translator is exactly the GS/OS *guts* layer the
> Orchard back-end (the Strangler Membrane, ADR-0009) must delegate-then-own per file system. The
> AppleShare FST is self-contained (one directory, a clean import/export boundary), idiom-dense (uniform
> param-block access, a request/reply marshaller, name handling, device discovery, metadata translation),
> and high-value (understanding an FST = understanding where Orchard plugs in). This reference is **deeper
> than the published FST interface docs**: those document the call *interface*; this documents the
> *internals* and the *why* — including the dated bug-fixes that reveal the load-bearing invariants.

---

## 1. What an FST is

GS/OS routes every file call to the FST that owns the target volume's file system. The FST's whole job is
**semantic translation**: turn a GS/OS call (Create/Open/Read/GetFileInfo/JudgeName/…) into the operations
its file system understands, and turn the results back into GS/OS (ProDOS-shaped) form. The AppleShare FST
fronts a *network* file service — AFP, the AppleTalk Filing Protocol — so its "operations" are wire
commands, not block I/O. That makes its marshalling layer unusually explicit and therefore a clean teacher.

## 2. Subsystem map (modules → role → distilled primitive)

| Module(s) | Role | Distilled primitive | Status |
|-----------|------|---------------------|--------|
| `Header.aii` | FST registration header + app/sys dispatch tables + startup/shutdown lifecycle + completion thunk | `prim.io.fst_module` (+ `prim.io.call_dispatch`, `prim.io.device_probe`) | **DISTILLED** |
| (entry convention, all calls) | class-1 parameter-block field access + supplied-count seam | `prim.io.pblock_field` | **DISTILLED** |
| (Data.aii + shared helpers) | AFP request/reply byte-cursor marshalling | `prim.io.afp_marshal` | **DISTILLED** |
| `JudgeName.aii` | filename syntax validation + correction | `prim.io.filename_judge` | **DISTILLED** |
| `FindPath.aii` (`FindVol`/`id_vol`/`process_path`) | pathname → (volume, DirID, partial) + device discovery | `prim.io.pathname_parse`, `prim.io.device_probe` | **DISTILLED** |
| `GetInfo.aii` / `Create.aii` (`convert_access`, `time_pro_afp`) | foreign ⇄ ProDOS metadata translation | `prim.io.metadata_xlate` | **DISTILLED** |
| `ChangePath.aii`, `Close.aii`, `EOF.aii`, `Mark.aii`, `Flush.aii`, `Destroy.aii`, `ClearBackup.aii`, `GetDir.aii`, `GetDevnum.aii` | the per-call handlers (each = parse path → marshal request → send → unmarshal → write back) | (compose the 8 primitives above) | **ORIGINAL** (named; not separately distilled — they are the primitives applied) |
| `Equates.aii` | AFP command codes, error map, record offsets, bitmaps | (the data dictionary the primitives reference) | **ORIGINAL** |
| `PutPath`/`Put*`/`Get*` leaf helpers (imported `:code`, defined in the shared AppleTalk/transport layer, outside this dir) | the marshalling leaves the FST imports | `prim.io.afp_marshal` (the discipline) | **DISTILLED as discipline; leaves = AUTHORED/pending** |

**DISTILLED 8 / 8 planned primitives.** The per-call handlers are marked ORIGINAL because they are the
primitives *composed*, not new techniques — distilling each would be redundant (the curation REDUNDANT
rule). The marshalling leaf helpers live in a shared transport file outside this directory: the discipline
is captured; the concrete leaves are a cross-leg edge (see §4).

## 3. The canonical call shape (the spine every handler shares)

Every GS/OS-call handler in this FST is the SAME pipeline — this is the single most useful internals fact:

```
PreProcess                      ; validate the parameter block (prim.io.pblock_field: pcount checks)
proc_path1 / proc_path2         ; parse the pathname(s)         (prim.io.pathname_parse)
  -> FindVol -> id_vol          ;   resolve volume->device+session (prim.io.device_probe)
StartPacket(afpXxx)             ; begin the AFP request          (prim.io.afp_marshal write-cursor)
  PutIDs / PutLong(bitmaps) /   ;   append operands in wire order
  PutPath / PutPString
SendPacket                      ; transport + wait
CheckParent                     ; refine path-not-found vs file-not-found (error priority)
StartReply                      ; begin parsing the reply        (prim.io.afp_marshal read-cursor)
  GetLong(skip) / GetWord /     ;   extract fields in bitmap order
  GetLong / GetPString
(translate metadata)            ; foreign -> ProDOS              (prim.io.metadata_xlate)
write results back              ; into the caller's param block  (prim.io.pblock_field)
main_exit                       ; return (carry = error)
```

Once you know this spine, each handler file (`ChangePath`, `Create`, `GetInfo`, …) reads as a
specialization of it — which AFP command, which bitmap, which fields. That is the leverage of distilling
the subsystem rather than each routine.

## 4. Dependency-ordered roadmap (SCC-aware; call-graph derived)

Ordered so a dependency is built before its dependents. The call graph is **NOT assumed to be a clean
DAG** — cycles are SCC-condensed; edges leaving the analysed source are **AUTHORED/pending** (the
intra-source call graph cannot see cross-leg edges, so they are marked by hand, not asserted as resolved).

**Roadmap nodes (build order, leaves first):**

1. **`prim.io.pblock_field`** — DISTILLED (asm). No intra-subsystem deps. *Foundation: every handler reads
   its param block through this.*
2. **`prim.io.call_dispatch`** — DISTILLED (asm). No deps. *The entry-point gate.*
3. **`prim.io.device_probe`** — DISTILLED (spec). Dep → **[AUTHORED/pending: GS/OS Device Dispatcher]**
   (a cross-leg edge — the dispatcher lives in the GS/OS kernel, a future leg).
4. **`prim.io.afp_marshal`** — DISTILLED (spec). Dep → **[AUTHORED/pending: ASP/AppleTalk transport
   leaves]** (`PutPath`/`Put*`/`Get*` + `SPCommand`/`SPWrite`, defined in the shared AppleTalk layer
   outside this dir — a cross-leg edge).
5. **`prim.io.metadata_xlate`** — DISTILLED (spec). No intra-subsystem code deps (a pure mapping); used by
   the read/write handlers.
6. **SCC{`prim.io.pathname_parse`, `prim.io.device_probe`}** — **SCC-CONDENSED**: `process_path` →
   `FindVol`/`id_vol` (device discovery) and the parse cooperates with volume resolution; they are mutually
   entangled enough to condense into one roadmap node rather than force a false order. (DISTILLED both.)
7. **`prim.io.fst_module`** — DISTILLED (spec). Deps → nodes 1,2,3 (it IS the header that wires the dispatch
   tables, runs the startup device probe, and frames every handler). *Top of the order: it composes the
   foundation.* Also → **[AUTHORED/pending: GS/OS FST registration + VCR/SCM services]** (cross-leg).
8. **The per-call handlers** (ORIGINAL — `ChangePath`/`Create`/`GetInfo`/`Close`/…) — they sit ABOVE node 7
   and compose nodes 1–6 via the §3 spine. Not separate roadmap nodes (no new technique); listed as the
   consumers that prove the primitives.

**Cross-leg edges (AUTHORED/pending, gathered):** the GS/OS Device Dispatcher, the ASP/AppleTalk transport
leaf helpers, GS/OS FST-registration + VCR/SCM (volume-control-record / system-call-manager) services.
These are NOT in the AppleShare-FST source directory; the intra-source call graph cannot resolve them, so
they are honestly marked pending for a future GS/OS-kernel leg — Orchard's strangler membrane will own them
in dependency order then.

## 5. Load-bearing invariants (the "why", harvested from dated fixes)

The source's own change-log is a map of the invariants that bite (each was a real defect once):
- **Buffer-checked length math** (JudgeName, 06-Feb-91: "fixed check for buffer too small" < 4 bytes).
- **Most-specific path error wins** (FindPath, 18-Dec-91 + the 21-Jan-92 off-by-one on a 27-char volume).
- **Unset ≠ epoch date** (Create, 30-Jan-92: zero can no longer mean "no date" once post-2000 dates exist).
- **Sanitize foreign metadata** (GetInfo, 12-Apr-91: clear bogus filetype high byte / `$FFFFFFFF` auxtype
  so the Finder can copy).
- **Cold-init / warm-preserve** (startup: defaults only on cold start; warm preserves).
- **Network-boot driver exception** (startup: at net boot the transport drivers are not installed yet, so
  assume-present instead of declining).

These are the rules the distilled SPEC INVARIANTS sections encode — the reference's deepest value.

## 6. Independent verification

- **Grounding:** every DISTILLED claim above is traced to a named module + idiom in §2/§3/§5; the two asm
  kernels (`prim.io.pblock_field`, `prim.io.call_dispatch`) **assemble green** and the listing confirms the
  record offsets / dispatch jump resolve to real operands (`p.p_dirid` → +$02/+$04, `jmp (disp_tbl-2,x)` →
  `7C F8 20`).
- **SCC condensation:** node 6 condenses the parse↔device-resolution entanglement rather than asserting a
  false linear order — verified by re-reading `process_path` calling both `FindVol` and the parse.
- **Cross-leg honesty:** every edge leaving this directory (Device Dispatcher, transport leaves,
  registration/VCR/SCM) is marked AUTHORED/pending, NOT claimed resolved.
- **Distilled-vs-original:** 8 primitives DISTILLED; per-call handlers + Equates marked ORIGINAL (composed,
  not new techniques) — the reference does not overclaim its own coverage.
- **Owned-redrawn:** no Apple source bytes are reproduced here or in the library entries; the techniques
  are re-stated in our own words and re-authored in our macro/spec form.

---

*First MODE-S (source-input) CIDAR leg. The pipeline (recon → strategize → distil → curate → aggregate →
verify) is proven on a real GS/OS subsystem; the full 683-file tree parallelizes from here, one
self-contained subsystem per leg, each appending real entries + a reference like this one.*
