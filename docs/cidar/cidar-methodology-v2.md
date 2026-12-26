# CIDAR distillation methodology — v2 (the parameterized reconcile + the gates)

Methodology v2 retires the per-wave hand-authored `_waveN_build.py` + `_waveN_docedit.py` scripts (fragile,
cloned-and-tweaked each wave, bug-prone — they produced a yield-prose/number mismatch and a helper-ordering
bug in wave-9 alone) and replaces them with **one parameterized tool** + a set of standing gates. The
thinking loop is unchanged (distill → reconcile → hard-gate → completeness-critic → commit); v2 hardens the
*mechanical* link and the *measurement*.

## The tool: `tools/cidar_reconcile.py`

```
python tools/cidar_reconcile.py <manifest.json>                 # dry-run: census + classify + yield, no writes
python tools/cidar_reconcile.py <manifest.json> --apply         # write specs + INDEX/CURATION/macros/ledger
python tools/cidar_reconcile.py <manifest.json> --apply --docroot <scratch>   # safe test against a copy
python tools/cidar_reconcile.py --check-ledger                  # §3-vs-§7 consistency snapshot
python tools/cidar_reconcile.py --fix-ledger-staleness [--apply]# flip stale §3 rows the yield table shows done
```

Deterministic + **idempotent** (re-`--apply` of a landed wave = a git no-op; every doc edit is anchor-asserted
and guarded by a wave-specific marker) and **regression-proven**: `--apply` reproduces the committed wave-9
spec set **byte-identically** (the render path is the proven `render_overlay`/`body_from_specdict`), and a
fresh `--docroot` apply over the pre-wave-9 docs reproduces the §7 82→92 / +44-rows / wave-note / yield-row /
§3-flip / CURATION / macros edits.

## The wave manifest (`_staging/_waveN_manifest.json`)

```jsonc
{ "wave":"9", "tag":"W9", "title":"...", "date":"YYYY-MM-DD",
  "run_dir":"gsos-pass1-wave9",
  "source_root":"<gsos-source>/IIGS.601.SRC",         // for the census + provenance gate
  "source_note":"GS/OS 6.0.1 ...",              // the spec-header parenthetical
  "prev_new": 75,                               // previous wave's NEW-prim count (the ratio denominator)
  "folds": { "prim.x.y":"dom/target.spec.md" }, // legacy fold table (superseded by per-candidate disposition)
  "pieces":[ { "id":"...", "source":"A.U.G/.../X", "prov":"...",
               "candidates":"stdlib/primitives/_staging/<run_dir>/<id>/<id>.candidates.json",
               "ledger_key":"<§3 row key, default=id>" } ] }
```

## The six v2 changes

### #1 — one parameterized reconcile (the tool above)
Render + INDEX-rows + a STRUCTURED wave-note + CURATION entry + macros comment + ledger §3-flip + §7 bump + a
STRUCTURED yield-row, all from the manifest. Structured (not hand-prose) notes = consistent + un-gameable;
the rich prose now lives only in the critic gaps-log, where it belongs.

### #2 — explicit per-candidate `disposition` (the distiller decides, the reconcile obeys, the critic audits)
Each candidate SHOULD carry `disposition: "NEW" | "FOLD:<dom/target.spec.md>" | "OCCBUMP:<target>"`. The
reconcile honors it mechanically; absent it, the legacy inference applies (UNIQUE→NEW, MERGEABLE→NEW unless in
`manifest.folds`). **A reconcile dedup step MUST also fold cross-piece byte-identical/same-mechanism
candidates before minting.** Empirical case: the wave-9 critic found the modem≡printer twins
(`serial_port_config_schema`≡`serial_port_bram_settings`, `reactive_cdev_rebuild`≡`cdev_live_reconfigure_poll`)
minted twice *with a correctness drift* — exactly what a disposition-driven cross-piece dedup prevents. The
distiller-prompt should emit disposition + a cross-piece-twin flag; the reconcile should refuse to mint two
canonicals with byte-identical source bodies.

### #3 — split the yield metric; the stop-rule keys on NEW-PRIM RATIO only
The old single yield number conflated new-prims with invariant-count, so wave-9's occ-bump-heavy CDEV tail
"rose" to 1.46 purely on invariant density (~4.5/spec) — misleading. v2 reports them SEPARATELY:
- **Convergence/stop signal = `new_prim_ratio` = new(wave_n) / new(wave_{n-1})`** (wave-9 = 44/75 = **0.587**,
  honestly falling). PASS-1 continues while ratio > 0.15.
- **Quality (tracked, NOT summed into the stop number)** = invariants found, cross-edges resolved, occ-bumps,
  folds. High quality on a low-new-prim wave is *good*, but it does not mean "more new ground covered."

### #4 — deterministic census + provenance gate (never trust the self-report)
The tool measures each piece's source by CR/LF line count (the wave-8 critic caught 5/10 distiller
self-reports wrong) and cross-checks every spec's cited source file: in-piece = OK; **exists elsewhere in the
tree = cross-piece ref (INFO, review)**; **nowhere = a real provenance error (FAIL)**. Wave-9: 0 real errors,
3 correctly-classified cross-piece refs (`serialdrvr.aii`→GSFirmware/Serial, `rename.aii`→NamerCDEV).

### #5 — ledger consistency gate + the gap-debt loop
- `--check-ledger` snapshots §3-done-rows vs §7-done-count (a large mismatch = stale rows). It surfaced 22
  stale rows; `--fix-ledger-staleness` flipped 9 confirmed-done pieces (the yield table is the authoritative
  done-list; it correctly *declined* `tb.mediactltool`, which was only a cross-edge mention).
- **[gaps-debt.md](gaps-debt.md)** is the standing PASS-2 backlog the critics feed and a PASS-2 pass drains —
  the closed loop that stops critic findings from decaying into an append-only log.

### #7 — the corpus-wide COVERAGE GUARDRAIL (`tools/cidar_coverage_audit.py --gate`)
The per-wave critics check density *locally*; this is the standing *corpus-wide* gate that guarantees no
SILENT under-walk survives across waves. For every `**done**` piece it measures the piece's OWN source KLOC
(CR/LF, **excluding any child-piece subdir** — so a parent like `A.U.G/CtlPanel` does not double-count its
CDEVs) ÷ the prim count, and FAILS (exit 1) on any piece over **3.0 KLOC/prim** that is **not accounted for** —
i.e. neither listed in `coverage-exemptions.tsv` (legit dedup/replicated/data, with a reason) nor named in
`gaps-debt.md` (an acknowledged re-walk). The guardrail does **not** force immediate re-walking; it forces
explicit *accounting* — every thin spot is either justified or on the backlog, never silent.

**It immediately earned its keep.** A sanity audit asked "1,419 files → only 682 prims?" The gate measured the
real corpus at **1.25 KLOC/prim** (526 KLOC own-source / 419 resolved prims) — but caught **7 silent
under-walks** in the wave-1/2 big GS Toolbox managers (`tb.windmgr` 13.5, `tb.controlmgr` 8.1, `tb.qdaux`/
`tb.textedit`/`tb.menumgr`/`tb.patch`/`tb.tl`), walked *before* this gate existed. Their WDEF/CDEF/MDEF
defproc-fold into `defproc_dispatch` is legitimate dedup, but their non-defproc *management* logic is real debt
— now filed HIGH in `gaps-debt.md` (a re-walk expected to add +50–150 prims, concentrated in the
most-Orchard-critical HI managers). The "fewer prims than files" is mostly legitimate dedup **and** partly a
real early-wave coverage debt — the gate makes that distinction explicit and standing.

### #6 — the PARTITION guardrail (`tools/cidar_partition_audit.py --gate`)
The coverage gate catches thin walks of *enumerated* pieces; the partition gate catches the complementary
failure — **source files that were never assigned to ANY piece** (orphans). It asserts every source file in the
tree maps to exactly one piece (annotation-aware piece-path parse; `NONOS` excludes MakeFiles/Scripts/
InstallerScripts/ReadMeFiles/`__MACOSX`/GSInfo). It immediately **caught 2 never-distilled FSTs** —
`gsos.fst.prodos` (`ProDOS.FST`, the native FS, the biggest single file) + `gsos.fst.character` — re-added as
pending. Coverage (thin) + partition (missing) together close both silent-under-walk directions.

**Run order (the standing gate sequence):**
1. `cidar_validate.ps1` — overlay/fences/provenance + assemble-green + golden-neutral (per-spec correctness).
2. `cidar_reconcile.py --check-ledger` + `--fix-ledger-staleness` — §3↔§7 consistency.
3. `cidar_coverage_audit.py --gate` — **no silent under-walk** (the coverage guardrail, #7).
4. `cidar_partition_audit.py --gate` — **no ORPHAN source** (the partition guardrail, #6).
5. `cidar_housekeeping_audit.py --gate` — **no doc sprawl** (the anti-sprawl gate — see "Standing housekeeping" below; to build, the doc-creation guard + registry enforced manually until then).
A wave does not land green until the gates pass; the reconcile should refuse to mark a piece `done` over the
3.0 threshold without an exemption or a gaps-debt entry.

## Standing housekeeping (anti-sprawl) — a self-improving practice

The methodology's own *evolution* accreted divergent/overlapping tracking docs. A 2026-06-30 sweep (cluster →
redundancy-diff → reference-map → adversarial-completeness) found: three overlapping Rosetta plan docs; a
never-drained 4-wave gaps backlog (the closed loop silently broke for waves 3–6); a 2-day-stale generated
roadmap showing 18% when reality was ~78%; and a **source-of-truth inversion** where the current fix-status
lived only in a side doc while the "canonical" matrix stayed stale. Sprawl is a recurring failure mode → the
counter-measures are **standing rules + a registry + a gate + a cadence**, not a one-time cleanup.

### The canonical-map registry (one source of truth per topic)
The doc-creation guard and the housekeeping gate check against this registry. Each topic has exactly ONE
canonical owner; companions are tagged by *type*, not treated as competing supersets.

| Topic | Canonical owner | Companions (type) |
|---|---|---|
| Rosetta toolchain master plan | `m0/ROSETTA_MASTER_PLAN.md` | BETTER_PLAN (floor design-rationale), DEFINITIVE_DESIGN (ceiling design-rationale + implementer guide) |
| ORCA/M feature-parity matrix | `m0/ORCA_PARITY_AUDIT.md` | ORCA_AUDIT (sweep-outcomes — *pending merge into §8, R4*) |
| Competitor engineering methods | *(no superset)* | CALYPSI_METHODS / CC65_METHODS / DIALECT_THREEWAY (disjoint domains, keep-distinct) |
| cciigs C→toolbox backend | `m0/CCIIGS_BACKEND_PLAN.md` | CCIIGS_FINDINGS (IT-3 postmortem) |
| Hardening backlog | `m0/HARDENING_BACKLOG.md` | HARDENING_BACKLOG_R2 (round-2, disjoint IDs) |
| CIDAR action backlog | `docs/cidar/gaps-debt.md` | per-wave gaps-logs (evidence records) |
| CIDAR doctrine | `docs/cidar/cidar.md` | orchard-method.v1 (campaign record + changelog; §4/§5 mechanics SUPERSEDED by this doc) |
| CIDAR tooling / gates | `docs/cidar/cidar-methodology-v2.md` (this doc) | — |
| Coverage / distill status | `docs/cidar/orchard-coverage-ledger.md` | orchard-roadmap.generated.md (generated artifact) |
| Revivable-surface catalog | `m0/REVIVE_INVENTORY.md` | REZIIGS_TEMPLATES_PLAN (subsystem child) |
| Campaign north-star + LIVE status | `m0/THREE_GOALS_CAMPAIGN.md` | OWNED_GSOS_BUILD_ROADMAP (kernel last-mile detail-child) |
| Reference & IP inventory | `REFERENCE_AND_IP_INVENTORY.md` | — |

### The 6 anti-sprawl rules (each counters an observed failure mode)
- **R1 — Supersede-in-place.** A plan/spec revision EDITS the canonical (or adds a dated section). Forking a new `*_v2`/`*_BETTER`/`*_DEFINITIVE` file is prohibited unless it declares a genuinely *different* topic. *(Counters: BETTER→DEFINITIVE→MASTER left two stale supersets + a disproven byte-EQUAL target alive.)*
- **R2 — Drain-at-wave-close.** A wave is not "closed" until its critic's actionable items are ROWS in `gaps-debt.md`. The drain is part of wave-close, never deferred; archive the per-wave evidence log the same session once drained (or tag it `evidence-retained: PASS-2 needs file:line`). *(Counters: waves 3–6 were never drained.)*
- **R3 — Generated artifacts self-date.** Every generated doc carries, in its first lines, the regen command + the input snapshot/date + a staleness assertion; a stale generated doc FAILS the gate. *(Counters: the generated roadmap went 2 days stale, 18% vs ~78%.)*
- **R4 — Status lives with its matrix.** A capability/parity matrix carries its own remediation-status column; never fork a separate "sweep-outcomes" doc. If one exists, its statuses flip the matrix rows in the SAME pass. *(Counters: the ORCA_AUDIT↔ORCA_PARITY_AUDIT source-of-truth inversion.)*
- **R5 — One status owner; plans carry a thin pointer-index.** Live milestone/gate status has exactly ONE owner (`THREE_GOALS_CAMPAIGN.md`); every other doc links, never copies. *(Counters: MASTER §0 duplicated the campaign live-status.)*
- **R6 — Intermediates are namespaced + swept.** Generated intermediates use an underscore prefix (or one `_out/` tree); a `clean.ps1` keeps them from accreting; blessed gate inputs (baselines/goldens/manifests) live in a separate, NEVER-swept location. *(Counters: `_kern/*`, `strangle_map/*`, scratch `.txt` accreting at the repo root.)*

### Doc-creation guard (run before adding ANY new tracking `.md`)
1. **Topic check** — does a canonical owner already exist (registry above)? If yes → edit it / add a section; do NOT create a new file.
2. **Declare owner** — a genuinely-new doc's header MUST name its canonical topic + relation to siblings (`superset of X` / `evidence-record for Y` / `decision-record` / `generated by Z`).
3. **Type tag** — `doctrine | plan | matrix | ledger | evidence | postmortem | decision-record | generated | reference-output`. Mixing types in one file is the sprawl smell.
4. **Generated?** — if script-produced, add the R3 regen header; never hand-edit.
5. **Status?** — if it carries live status, confirm it is the single owner (R5) or downgrade to a pointer.
6. **Sunset clause** — evidence/per-wave/scratch docs declare their archive trigger up front.

### The housekeeping gate (`cidar_housekeeping_audit.py --gate`) — to build
Asserts: every tracked `.md` resolves to a canonical owner in the registry; no two docs claim the same
topic-as-superset; every `generated` doc passes its R3 staleness check; every per-wave evidence log has a
drained backlog entry (R2); no live doc has a dangling reference to an `_archive/` path. (Until built, the
doc-creation guard + registry are enforced manually each flywheel turn.)

### Adversarial-before-archive (the completeness guard — HARD gate)
NO file is archived or removed unless it survives an INDEPENDENT adversarial challenge whose default is KEEP: a
skeptic tries to prove the file holds unique content found nowhere else / is still referenced by a script/gate/
index / has provenance value, and the file is SPARED on any uncertainty or split vote. *(The 2026-06-30 sweep
proved its worth — every doc-archive candidate FAILED the redundancy test by holding unique content, so the
sweep archived only zero-ref scratch and ORGANIZED the rest into a hierarchy.)*

### Cadence
- **Per-wave / per-milestone:** R2 drain + R3 regen at close (cheap, local).
- **Per campaign-milestone batch (each THREE_GOALS flywheel turn):** run the housekeeping gate; resolve the registry; flush any `unknown-keep` files.
- **Periodic full sweep (every ~N landings):** a full cluster-redundancy + reference-map + adversarial-completeness sweep like 2026-06-30 — the standing gate makes it incremental, not from-scratch.

## Not in v2 (the open program): OWNERSHIP
All distilled primitives are SPEC-ONLY. The second half of the CIDAR thesis — build a conformant impl per
spec + gate it through the morphiigs differential oracle (ADR-0009) — is **0% started**. The falling
new-prim ratio is the natural trigger to pivot wave-budget from distillation *volume* to ownership *depth*;
the top depth-relevant target is the wave-8 `gsos.p8` on-disk FS-engine family (`diskiigs`-authoritative).
