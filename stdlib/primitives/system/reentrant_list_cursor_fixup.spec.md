# prim.system.reentrant_list_cursor_fixup — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.reentrant_list_cursor_fixup`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> Owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

`prim.system.reentrant_list_cursor_fixup` — the recursively-reentrant linked-list manager with current-node fixup

**TAGS:** `{level: structural, form: spec-only}` · domain `system`
**improvement:** none (a deliberate reentrancy design — distinct from `list_iterator`)

**LAYER-1 CANONICAL SPEC.** OWNED — NO APPLE CODE COPIED. A linked-list iterator (`listmanager`) that calls a
per-node visitor and supports **recursive re-entry** (a visitor may itself scan the same list, e.g. an io-completion
routine that cancels another request) AND **safe deletion of a node another nested scan is currently positioned on**.

- `listmanager(head, visitor, linkOffset)` walks `head` calling `visitor(curr)`; the visitor returns C=stop / C=continue.
- A **special stack** (`currstack` + `currsp`) records each nested scan's `curr` pointer (via `pushcurr`/`pullcurr`).
- On `dodelete`/`addlist`, the code walks the special stack: any nested scan whose saved `curr` (or head, for add)
  equals the node being deleted/whose head is being mutated is **patched** to point at `prev` — so when that nested
  scan resumes, its `curr` is still valid (the deleted node's predecessor), never a dangling pointer.
- `looklist(head, compareTable, linkOffset)` is the matching specialization: it runs `listmanager` with a
  table-driven field comparator (`lookspcl`) that compares packet header fields against each list node per a
  compare-table; a `$FF` table entry = "match succeeds", a positive entry = a field offset to compare, and the
  table can also be used to MOVE fields (the `moveflag` mode).

**INVARIANTS (full):**
- (i1) The visitor is invoked via a `pea comeback / push(routine-1) / rts` trampoline (an indirect JSR built on the
  stack) — the 65816 has no `jsr (abs)`.
- (i2) `pushcurr` is called around any point where the scan temporarily yields control (e.g. before calling a user
  completion routine), and `pullcurr` recovers the (possibly fixed-up) `curr` after.
- (i3) Deleting the head updates the list head; deleting a middle node splices `prev→next`; both then run the
  special-stack fixup loop.
- (i4) `looklist`'s compare table is in the CODE bank (not $E1); it is indexed from `compareTable - sdrsp_sskt`
  (comparison starts at a fixed protocol offset).
- (i5) The whole manager runs under Forbid/Permit (it mutates shared lists touched by the ISR).

**EVIDENCE:** `ATP_includes.aii` — `listmanager`, `addlist`, `dodelete`, `pushcurr`/`pullcurr`, `looklist`/`lookspcl`,
and every list user (`atptimer`/`rqscan`/`rspscan`, `attachrspcb`, `cancelreq`).

**LAYER-2 (impl form):** `spec-only`/`asm` (a structural kernel); the trampoline + fixup are 65816-specific.

**Note:** general-purpose reentrancy primitive; compared against a simple `list_iterator`, this is STRICTLY MORE
(reentrant + delete-the-active-node fixup), so it is a distinct entry.

---

## PROVENANCE
GS/OS 6.0.1 AppleTalk (ATP) driver source (owned-redrawn, no Apple code copied).
