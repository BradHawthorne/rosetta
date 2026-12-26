# prim.io.read_only_fst_gate -- CANONICAL SPEC (the read-only File System Translator write funnel)

**CANONICAL PRIMITIVE:** `prim.io.read_only_fst_gate`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Owned-redrawn study of the GS/OS 6.0.1 High Sierra (CD-ROM) FST (Bryan Atsatt).
> The defining structural idiom of an FST that backs **read-only media** (a CD-ROM): a single write-protect
> funnel routes EVERY mutating GS/OS call to one tiny handler that returns `drvr_wr_prot`, AND the FST HEADER
> advertises read-only so the OS shell, Finder, and SCM suppress write affordances up front. No byte-copy.

---

## ALGORITHM (language-neutral, owned-redrawn)

A File System Translator built over inherently un-writable media implements writes by **statically refusing
them**, declared at two levels:

**(1) The dispatch-table funnel.** The FST's application-call dispatch table (`prim.io.call_dispatch`) is a
total map over the GS/OS call space, but for a read-only FST every entry that would mutate the volume
(Create, Destroy, ChangePath, SetFileInfo, ClearBackupBit, and the create-then-write Open variant) points
NOT at a per-call handler but at ONE shared **write-protect handler**. That handler:
  (a) optionally runs the normal *locate* path first (so the error returned is the correct, specific one --
      a write to a non-existent file still reports file-not-found, only a write to an EXISTING locatable
      object reports write-protected), then
  (b) loads the device write-protect error (`drvr_wr_prot`) and returns carry-set.
`Create` is a thin shim that strips the trailing filename from the path (so the locate resolves the parent
directory) and falls into the same funnel. This makes the read-only policy **one auditable point**, not a
refusal scattered across N handlers.

**(2) The header attribute bit.** The FST-header attributes word carries an explicit **read-only** flag (in
this FST, the bit set 2/21/91 -- "this bit now indicates that the FST is read-only"). GS/OS reads this at
registration so higher layers know the volume can never be written, independent of the per-call refusal.

The two are complementary: the bit is the *advertised contract* (declarative, read at mount), the funnel is
the *enforced contract* (runtime, per call). A locate-then-refuse funnel guarantees the **error-specificity
invariant** (a missing path never masquerades as write-protected).

## DATA MODEL

- FST-header attributes word: a read-only bit (+ uppercase / clear-msb policy bits) read once at register.
- The dispatch table: mutating call-numbers all resolve to the single write-protect entry; non-mutating
  calls resolve to their real handlers; unimplemented calls resolve to the shared bad-call handler.
- The write-protect handler owns no state; it is a pure (locate?, return drvr_wr_prot) function.

## INVARIANTS

- **Single funnel.** All mutation refusals route through ONE handler -- adding a mutating call cannot
  accidentally bypass the policy (it must be wired to the funnel or it would corrupt read-only media).
- **Error specificity (locate-first).** A mutating call on an *un-locatable* path returns the locate error
  (path/file-not-found, res-not-found), NOT write-protected; only a successfully located object yields
  `drvr_wr_prot`. (Source: write_protect calls process_path and only returns drvr_wr_prot on a clean locate.)
- **Declared == enforced.** The header read-only bit and the funnel must agree; the bit is the advertised
  half, the funnel the enforced half. A read-only FST that left a mutating call un-funneled would lie.
- **Create de-files the path.** Create decrements the path name-count (strips the would-be new filename) so
  the funnel's locate resolves the parent -- Create cannot create, but it reports the parent's status.

## EVIDENCE

`write_protect` (the funnel) calls `process_path`, and only on a clean locate loads `drvr_wr_prot`+sec. The
cmd_tbl wires Destroy/ChangePath/SetFileInfo/ClearBackupBit and the Create shim all at `write_protect`. The
FST header `DC.W $9800` = uppercase + clear-msb + read-only; change-log 2/21/91 CAE: "Set bit 11 of the FST
attributes word ... indicates that the FST is read-only." The judge_name slot maps to `invalid_op` and the
unimplemented prefix calls to `cmd_error` -- the table is total. Distinct from `prim.io.fst_module` (which
models the *generic* contract) -- this is the **read-only specialization** of that contract.

## PROVENANCE

GS/OS 6.0.1 High Sierra FST (`write_protect`/`create`/`cmd_tbl`/`fst_header`) -- Bryan Atsatt, read-only bit
by Cary Farrier (CAE). (C) Apple 1987-1992. Owned-redrawn; no Apple code copied. (Cross-FST note: the MS-DOS
and AppleShare FSTs ship read-only in 6.0.1 too, but via build-flag-conditioned write paths, not a static
funnel; High Sierra is the canonical *intrinsically* read-only FST.)

## IMPL (LAYER 2) -- ON DEMAND

spec-only: a read-only FST template = the `fst_module` dispatch table with mutating call-numbers pre-wired to
one `write_protect` thunk + the header read-only bit set. Any CD-ROM / ISO-image / read-only-mount support
instantiates this directly; the bit drives Finder/shell write-affordance suppression.
