# PASS-1 WAVE-2 — completeness-critic GAPS LOG (feeds the outer differential PASS-2)

**Author**: PHASE Critic (per-wave completeness, skeptical). **Date**: 2026-06-27. **Branch**: `cidar-methodology`.
**Scope**: re-examination of the 10 WAVE-2 pieces (`tb.qd` `tb.qdaux` `tb.textedit` `tb.fontmgr`
`tb.dialogmgr` `tb.lineedit` `tb.events` `tb.stdfile` `tb.intmath` `tb.scrap`) against the 84 entries the
reconcile folded. The EXHAUSTIVE bar (method §1) is the standard: "what reusable technique in this source did
I NOT yet capture?" Default = find gaps. Each gap below is SOURCE-GROUNDED (file:line evidence cited).

> These are NOT reconcile edits (the critic does not write the shared library). They are recorded here as
> PASS-2 differential-walk targets: a piece with an open gap row is re-walkable in PASS-2 even if its source
> bytes are unchanged (a completeness gap the last pass left open — method §1a differential-skip exception).

---

## A. MISSED PRIMITIVES (reusable techniques present in WAVE-2 source, NOT in the 84)

| # | gap (candidate prim) | source evidence | why distinct from what was captured | domain |
|---|---|---|---|---|
| A1 | **patched-code-blob / runtime code generation** — copy a code TEMPLATE into a handle, patch its absolute operands at runtime (`patch1..patch4` marked `*** this must be patched ***`), then run it via `CallMemoryCode`/`derefCodeHandle` | `TextEdit/fastdraw.aii:319-323` (patch1..4), `:113 SetupPPToPortCode`, `:263 fillTheHandle`, `:218 ResetPPToPortBank`, `:73 doFast jsr CallMemoryCode` | `bitmap_scale_blit` explicitly says FontMgr AVOIDS self-modifying code (table-dispatch); `text_draw_seam` is the ADR-0007 bridge, not the codegen mechanism. NO entry models copy-code-to-handle + operand-patch + execute. A genuine 65816 idiom (the fast-path draw kernel). | graphics/ or system/ |
| A2 | **boolean transfer-mode raster kernels** — the COPY/OR/XOR/BIC per-mode pixel-combine slab bodies + `SwapPat` pattern alignment (the heart of QuickDraw's transfer model) | `QD/slabs.asm:126 SlabCopy`, `:277 SlabOR`, `:422 SlabXOR`, `:571 SlabBIC`, `SwapPat` at each AllDone | `slab_path_select` captures only the SELECTOR (fast/slow vector dispatch by FillMode index); `span_blit_raster`/`unrolled_span_razor` are the span loops. The actual 4-way boolean COMBINE math (the srcCopy/srcOr/srcXor/srcBic semantics) is not its own entry — only referenced as a dispatch target. | graphics/ |
| A3 | **QD color-table / SCB palette model** — GetStandardSCB / Init·Set·GetColorTable / Set·GetColorEntry / GrafOn·GrafOff + the shared 640-dithered-colors table (`Get640Colors`/`Set640Color`, DA04/DB04) | `QD/env.asm:160 GrafOn`,`:216 GetStandardSCB`,`:235 InitColorTable`,`:294 SetColorTable`,`:404 SetColorEntry`,`:458 GetColorEntry`; `QD/CallTable.asm` DA04/DB04 header note | `shr_video_control` is the SHR hardware/snoop contract; no entry models the CLUT/SCB CRUD + the single-shared-palette consolidation. Directly Orchard-relevant (per-line CLUT lever, truecolor work, [[per-line-clut-palette-expansion]]). | graphics/ |
| A4 | **AutoKey repeat state machine** — AutoKeyLimit/threshold timing; PostEvent emits AutoKey events keyed off the limit; SetAutoKeyLimit tool call | `EVENTS/em.asm:240 AutoKeyLimit`,`:1553 CheckAutoKey`,`:1529/:340 SetAutoKeyLimit`, AutoKey equ 5 | `event_queue` models the queue; `deadkey_xlate` the key translation. AutoKey is ENTIRELY ABSENT from the corpus (grep: 0 hits). The keyboard-repeat timing is a reusable input-timing primitive. | hi/ |
| A5 | **block-list split/coalesce rebalance** — the text store is a list of fixed-cap blocks; `FixBlockList` splits over-full blocks and joins under-full ones (a self-balancing rope/block structure) | `TextEdit/block.aii:452 FixBlockList`,`:468/:473 checkForSplit`,`:37` change-log (the off-by-$10 join-header fix) | `piece_chain_text`/`editable_text_model` model the piece chain but NOT the split/coalesce normalizer (grep: 0 hits for split/join/coalesce in both). The rebalance pass + its header-size invariant are distinct. | hi/ |
| A6 | **depth-counted re-entrant resource bracket** — a nesting DEPTH counter (not a lock refcount): Setup increments + builds only at 0->1, Free decrements + releases only at 1->0, Change is a no-op while depth==0 | `TextEdit/width.aii:53 SetupWidthTable`,`:61 FreeWidthTable`,`:68 ChangeWidthTable` (`WidthTableDepth` bne/dec-bne) | `handle_lock_deref` is a LOCK/UNLOCK bracket; this is a NESTING-DEPTH guard (re-entrant setup/teardown of a derived cache). Distinct idiom; appears across managers. | system/ |
| A7 | **bidirectional cached-cursor list walk** — a sorted info-list (style/line/super/block) walked forward OR backward from a cached last-position index, choosing direction by comparing target to the cached index | `TextEdit/super.aii:197 FindSuperInfo`,`:219 checkForward`,`:250 doBackward`,`:251 doForward`,`:258 FindSuperBackward`; mirrored in `block.aii:169 FindBlockInfo doForward/doBackward` | `run_interval_map`/`text_metrics_map` model the interval data; the FORWARD/BACKWARD-from-cached-index seek heuristic (a locality cache over an ordered list) is a separate reusable lookup technique (cf. `lru_cache` but list-positional). | system/ |

## B. MISSED / UNDER-CAPTURED LOAD-BEARING INVARIANTS

| # | invariant | evidence | status |
|---|---|---|---|
| B1 | TextEdit fast-draw blit code is PATCHED per-call; the 4 patch sites + bank-fixup (`ResetPPToPortBank`) must be re-applied every draw or the blit reads the wrong bank | `fastdraw.aii:319-323`, `:218` | tied to A1; not in any entry |
| B2 | block-join was off by $10 (the block-header size) — the join must account for the header when merging adjacent blocks | `block.aii:37` change-log | tied to A5 (dated-fix invariant, the method's invariant-harvest target) — MISSED |
| B3 | the 640-dithered-colors table was DUPLICATED in WindMgr+MenuMgr+apps; consolidated to ONE copy in QD (Sep-90, v$8306) — a de-dup/single-source invariant | `QD/CallTable.asm` header | tied to A3; an additive-consolidation precedent (relevant to [[gsos-modification-posture]]) |
| B4 | AutoKey events look at AutoKeyLimit at POST time, not GNE time (the TickCount fix) | `em.asm:54-64` | tied to A4 |
| B5 | width-table is built lazily and only torn down at depth 0 (re-entrant) — a derived cache must survive nested users | `width.aii` | tied to A6 |

## C. CROSS-EDGES (still authored/pending — not yet resolved)

- **C1 (DEPTH, not a miss):** the QD **bottleneck/GrafProcs vector-override** (SetupTextVectors redirecting
  StdText/StdTxMeas/StdTxBnds/SetUpFontInfo/...) IS captured — but only as a sub-note folded into
  `textface_smear` (+ a `vector_intercept`/`tail_forward` merge). This is THE in-QuickDraw interception seam
  (the Kaleidoscope/ADR-0007 hook point at the QD layer, historically how Kaleidoscope patched the
  Appearance Mgr). It is arguably foundational enough to deserve its own canonical `qd_bottleneck_vectors`
  entry rather than living inside the face-styling spec. PASS-2: consider PROMOTE. (`QDAux/faces.asm:114`)
- **C2:** A2 (boolean transfer kernels) is the natural CONSUMER target of `slab_path_select` (the selector)
  and would CLOSE the slab dispatch->kernel edge inside graphics/.
- **C3:** A3 (color-table/SCB) is a cross-edge into `shr_video_control` (palette state the snoop contract
  reads) AND into the Orchard truecolor/per-line-CLUT levers ([[per-line-clut-palette-expansion]]).

## D. DEPTH GAPS (entries shallower than the deeper-than-manuals bar)

- **D1:** `slab_path_select` documents the dispatch but defers the per-mode kernel semantics to "a dispatch
  target" — the SPEC does not enumerate what COPY/OR/XOR/BIC actually compute (A2). Shallower than the
  source supports.
- **D2:** the WAVE-2 reconcile reports 84 entries are SPEC-PRIMARY (0 asm threaded; "impl on demand"). For
  the QD2 kernel family (the moat), the `{kernel, asm}` LAYER-2 impl is deferred — honest, but it means the
  graphics/ founding domain is contract+algorithm-complete, NOT yet buildable. Not a miss per se (the shape
  permits `form: spec-only` as a roadmap task) but the EXHAUSTIVE bar's "complete contract + all evidence"
  is met while "buildable conformant impl" (usable-shape §2) is uniformly unmet for graphics/. Flag for the
  roadmap completeness metric.
- **D3:** C1 — the bottleneck-vector seam is captured at sub-note depth inside `textface_smear`, below the
  altitude its ADR-0007 significance warrants.

---

## SUMMARY (PASS-2 feed)

- **7 candidate MISSED primitives** (A1 patched-code-blob, A2 boolean transfer kernels, A3 color-table/SCB,
  A4 AutoKey, A5 block split/coalesce, A6 depth-counted bracket, A7 bidirectional cached list walk).
- **5 load-bearing invariants** under-captured (B1-B5), 4 of them dated-fix invariants (the harvest target).
- **1 promote-candidate cross-edge** (C1 qd_bottleneck_vectors) + 2 resolvable internal edges (C2, C3).
- **3 depth gaps** (D1-D3).

**Critic verdict: GAPS-FOUND.** The WAVE-2 self-check did NOT exhaust the source — the deepest files
(`fastdraw.aii`, `super.aii`, `block.aii`, `width.aii`, `env.asm`, `slabs.asm`, `em.asm`) carry ~7 reusable
techniques + ~5 invariants the major-prim pass missed. This is EXPECTED forge-leg behavior (YIELD rising,
the GSToolbox interior is the working set) and does NOT invalidate the wave — it is the PASS-2 backlog.
Recommend: PASS-2 re-opens `tb.textedit` (A1/A5/A6/A7 + B1/B2/B5), `tb.qd` (A2/A3 + B3 + D1), `tb.events`
(A4 + B4), and PROMOTE C1 from `tb.qdaux`.
