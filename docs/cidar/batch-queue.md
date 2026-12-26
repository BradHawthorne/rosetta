# CIDAR batch-queue — processing the primitive backlog across session limits

**Status:** Accepted · **Date:** 2026-07-07 · **Owner:** the CIDAR PASS-2 campaign.

## The problem
The CIDAR PASS-2 backlog is bigger than any single session's token budget. The DEPTH
re-walks alone are ~20 M+ tokens each and trip session limits mid-flight; the *authoring*
+ 4-stage quality loop (author → adversarial-rewalk → fix → confirm) over the finds is far
larger still — 241 Toolbox HI primitives + ~65 kernel-tail + future 7.1/Copland legs.
Getting the whole library to an ideal (authored + source-accurate) state will take **many
session limits**. So we do not run it as one job — we run a **queue**, sized to the session
limit, engineered so a mid-flight cap costs at most one small batch, resumable forever.

## Principles (loss minimization — the whole point)
1. **Disk is the source of truth.** An authored spec on disk (validator-green) = that item
   is DONE. Status is *derived by scanning disk*, never trusted from a fragile side-file.
2. **Durable worklist.** The list of work items (name, domain, source-ref, technique) lives
   in the repo at `stdlib/primitives/_queue/<leg>.worklist.json` — committable, survives
   sessions. It says WHAT to do; disk says what's DONE. The delta = the pending queue.
3. **Small batches, write-to-disk.** Each batch = ~10–15 items; every agent WRITES its
   output spec to disk (never "returns it for the driver to save"). A session-limit death
   mid-batch loses ≤ the in-flight batch — and partially-written specs are still on disk.
4. **Idempotent by disk-check.** The batch driver filters out items whose spec already
   exists → re-running is always safe (skips done). Within a run, `resumeFromRunId`
   recovers the completed agents cached; across runs, the disk-check recovers.
5. **Commit checkpoints.** After each batch (or every few), `cidar_validate` + git-commit
   the new specs. Git is the durable cross-session ledger; a lost queue file self-heals
   from disk + git.

## Stage 0 — worklist dedup (before authoring)
The DEPTH re-walk fans out ~25 BLIND distill agents; each is invisible to the others, and the
verify stage only checks a candidate against the EXISTING library (already-covered), never
against its siblings. So the raw worklist re-creates the over-mint problem *inside the new
set* (e.g. three ellipsize variants, five save/restore "bracket" variants). **Dedup the
worklist first** — one conservative clustering agent per domain folds genuine same-technique
siblings (fold only same-algorithm/same-source, never merely similar-named), producing the
deduped worklist that feeds authoring. This is cheap (~4 agents) and prevents authoring the
exact dups the review exists to eliminate. Driver: `cidar-dedup-worklist`.

## The unit pipeline (4 stages, mirroring the proven kernel leg)
Each primitive flows: **author → adversarial-rewalk → fix → confirm.** Each stage is its own
batch-processable queue keyed off disk state (spec exists → authored; a `rewalk_ok` marker
or a re-run KEEP verdict → hardened). Stages run as separate batch passes so any stage can
be resumed independently.

## Components
- **Worklist:** `_queue/<leg>.worklist.json` — `[{ name, domain, technique, source_ref }]`,
  seeded by the DEPTH re-walk's synthesis agent (which WRITES it to disk — not via the
  truncation-prone return value).
- **Batch-author driver** (`cidar-batch-author` workflow): reads the worklist, disk-checks
  (`Glob <domain>/<name>.spec.md`), takes the next N pending, each agent authors a
  validator-passing owned-redrawn spec to disk from the template + source. Returns only a
  compact `{name, wrote}` status.
- **Batch-rewalk / batch-fix drivers:** the same shape over authored specs (the #57 machine).
- **Reconcile:** `Get-ChildItem` scan of `stdlib/primitives` vs the worklist → done/pending
  counts; rebuilds status from disk if the queue drifts.
- **Checkpoint:** `cidar_validate` (PASS gate) + `git add stdlib/primitives docs/cidar &&
  git commit` per batch-group.

## The session loop (the operating discipline)
```
per session:
  1. read the worklist(s); disk-check -> the pending set
  2. while (pending && session-budget healthy):
       run ONE batch (~12 items) via the driver     # agents write specs to disk
       cidar_validate -> must PASS                    # gate
       git commit the batch                           # durable checkpoint
       reconcile pending from disk
  3. on budget-low OR a cap: STOP cleanly, report done/pending, leave the worklist.
next session: repeat from step 1 (skips everything already on disk).
```
A cap that kills a batch mid-flight loses ≤ that batch's un-written specs; the committed
prior batches and the worklist are intact, so the next session picks up exactly where it
stopped. **No global restart, ever** — only the incomplete/queued items iterate.

## Sizing (tune from observed cost)
- Author ≈ 50–150 K tokens/item (read source region + write a full spec). Batch of 12 ≈
  0.6–1.8 M tokens. A ~20 M-token session runs ~10–15 batches ≈ ~150 items authored.
- 241 Toolbox → ~2 sessions to author, + rewalk/fix/confirm passes → several more.
- Start batches SMALL (8–12); grow only if batches consistently complete well within budget.

## Priority ordering (author the high-leverage first)
Within a leg, order the worklist by architectural value so the crown jewels land first even
if later sessions slip: e.g. Toolbox Tier-1 = the window compositor + retained-mode update
core (occlusion clip/repaint, layer-blit, shared-port retarget, Inval/update/visRgn-swap) —
the ADR-0007 defproc→card-render bridge foundation — then the defproc/control/menu/TE
management logic, then the tail.

## Invariants
- Never mass-fire the whole backlog in one workflow (that is what trips the cap + loses work).
- Every batch is disk-idempotent + commit-checkpointed.
- The worklist is written to disk by the producing workflow, not carried only in a return.
- `cidar_validate` PASS gates every commit; the adversarial rewalk gates quality.
