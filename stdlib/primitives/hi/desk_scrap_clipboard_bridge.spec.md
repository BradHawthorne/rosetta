# prim.hi.desk_scrap_clipboard_bridge — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.desk_scrap_clipboard_bridge`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 LineEdit tool set). No Apple code copied.
> ROLE: The two-way bridge between a manager's OWN private edit scrap and the system-wide desk scrap (Scrap Manager). A tool set keeps a fixed private scrap buffer that Cut/Copy/Paste act on directly (fast, no cross-manager traffic); the bridge exposes exactly two crossings — EXPORT (private -> desk scrap: ZeroScrap then PutScrap of type TEXT) and IMPORT (desk scrap -> private: GetScrapSize + GetScrapHandle, guarded and bounded to the private buffer's fixed capacity). Cut is composed as Copy-then-Delete so a copy failure never destroys the selection. This is the classic LineEdit/TextEdit clipboard-hand-off contract that lets an app sync the shared clipboard on activate/deactivate without every editing op touching the Scrap Manager.

## ALGORITHM
Two toolbox entries perform the crossings; the everyday edit verbs stay local.

EXPORT — `LEToScrap`: `_ZeroScrap` first (claim + clear the desk scrap so it holds only this hand-off), then `LockScrap` (deref the private scrap handle -> TextPtr) and `_PutScrap(count=ScrapLength, type=ScrapType, ptr=TextPtr)` to publish the private bytes as the sole TEXT entry. On any error, transfer the code to X, `UnLockScrap`, and return via the tool-set error exit; on success `UnLockScrap` and return clean. No record argument — it bridges the tool-set-wide private scrap.

IMPORT — `LEFromScrap`: `_GetScrapSize(type=text)` returns a 32-bit size. Guard triad before any copy: if the HIGH word is non-zero -> too big; if the LOW word is 0 -> desk scrap empty, return clean (nothing to copy); if the low word > `MaxChars` (256) -> too big. "Too big" returns `DSErr` ($1404). Otherwise store the low word as the new `ScrapLength`, `_GetScrapHandle(type=text)` for the desk-scrap handle (stashed into the scratch `LineHandle` field), `LockLine2` to deref it (-> LinePtr) and `LockScrap` to deref the private scrap (-> TextPtr), then a word-wise high-to-low copy of `ScrapLength` bytes from the desk scrap into the private buffer (odd length handled by a `ror`/`DecOne` start-index adjust), finally `UnLockLine` + `UnLockScrap`.

CUT COMPOSITION — `LECut`: `jsl xLECopy` (== `LECopy`, selection -> private scrap) and, only if it succeeds, `jsl xLEDelete` (== `LEDelete`, remove the selection). A copy error branches to the error exit BEFORE the delete, so the selection is preserved on failure.

The everyday verbs never touch the Scrap Manager: `LECopy` computes the selection length (`CalcSelLen`), guards length==0 (no move), and word-copies the selection into the private scrap; `LEPaste` locks the private scrap and inserts `ScrapLength` bytes at the selection; `LEDelete` removes the selection. The desk scrap is reached only through the two bridge calls.

## DATA MODEL
- Private scrap: a single fixed-capacity handle `ScrapHandle` (allocated at `LEStartUp` as `MaxChars`=256 bytes, page-aligned + unpurgeable; disposed at `LEShutDown`) plus its current byte length `ScrapLength`. Both live in the tool set's work-area direct page, so the private scrap is a per-tool-set singleton shared by all LE records — not per-record.
- Desk scrap: owned by the Scrap Manager, reached only through `_ZeroScrap` / `_PutScrap` / `_GetScrapSize` / `_GetScrapHandle`, keyed by scrap type. `ScrapType` = 0 = the TEXT scrap.
- `MaxChars` = 256: simultaneously the maximum line length AND the private buffer capacity AND the import ceiling (imports over it are rejected, not truncated).
- `LineHandle`: a scratch handle slot reused during IMPORT to hold the desk-scrap handle for `LockLine2`/`UnLockLine` (distinct from the private `ScrapHandle`).
- Handle attribute word (offset 4): bit $8000 = locked; set to pin a handle around raw-pointer copies, cleared after.

## INVARIANTS
- TWO-CROSSING SEPARATION: the private scrap (tool-set singleton, 256 bytes) and the system desk scrap are distinct stores; ONLY `LEToScrap` (export) and `LEFromScrap` (import) cross between them. `LECopy`/`LECut`/`LEPaste`/`LEDelete` act solely on the private scrap and never call the Scrap Manager. [channel: side-effect (system desk scrap)]
- EXPORT CLAIMS THE DESK SCRAP: `LEToScrap` always `_ZeroScrap` before `_PutScrap`, so prior desk-scrap contents are cleared and the private scrap is republished as the sole TEXT entry. [channel: side-effect (system desk scrap)]
- IMPORT GUARD TRIAD (reject, not truncate): `LEFromScrap` fails with `DSErr` ($1404) if the desk-scrap size has a non-zero high word OR a low word > `MaxChars` (256), and treats size==0 as a clean no-op (empty-scrap guard); so the fixed 256-byte private buffer is never overrun. [channel: input validation / error]
- CUT = COPY THEN DELETE (data-preserving): `LECut` runs `LECopy` and only deletes the selection if the copy returned no error; a copy failure leaves the selection intact. [channel: internal / control-flow]
- LOCK-BRACKETED RAW COPY: every raw-pointer scrap copy is bracketed by locking the source/dest handles (`LockScrap`/`UnLockScrap`, and `LockLine2`/`UnLockLine` for the desk handle) via the attribute-word $8000 bit, so the Memory Manager cannot relocate a buffer mid-copy. [channel: internal / memory-safety]
- ZERO-LENGTH NO-OP: `LECopy` guards a 0-length selection (`beq`) and moves no bytes, per the 16-Jun-88 fix, so an empty copy cannot trash the private scrap. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
LineEdit `le.asm` (LineEdit tool set), source-line-verified against the CR-terminated original:
- `LEToScrap` PROC: `_ZeroScrap`; `LockScrap`; `PushWord #0`/`PushZWord <ScrapLength`/`PushWord #ScrapType`/`PushZLong <TextPtr`/`_PutScrap`; error path `UnLockScrap` + `StdErr0`.
- `LEFromScrap` PROC: `_GetScrapSize` -> `bne TooBig` (hi word) / `cpx #0`/`beq Fini` (empty guard) / `cpx #MaxChars+1`/`bcc OK` (ceiling); `TooBig ldx #DSErr`; `_GetScrapHandle` -> `<LineHandle`; `LockLine2` (-> LinePtr) + `LockScrap` (-> TextPtr); high-to-low word copy `Loop lda [<LinePtr],y / sta [<TextPtr],y`; `UnLockLine`/`UnLockScrap`.
- `LECut` PROC: `jsl xLECopy` -> `bcs GotErr` -> `jsl xLEDelete`; `xLECopy tdc / jsl LECopy`, `xLEDelete tdc / jsl LEDelete`.
- `LECopy` PROC: `CalcSelLen` -> `<ScrapLength`, `tay`/`beq Done` zero-length guard (16-Jun-88 change note), `LockScrap`, word copy into private scrap.
- `LockScrap`/`UnLockScrap`/`LockLine2`/`UnLockLine`: `ora #$8000` / `and #$7FFF` on attribute word +4; deref to `TextPtr`/`LinePtr`.
- `LEStartUp`: `_NewHandle` of `MaxChars` bytes ($0004 = page-aligned/unpurgeable) -> `<ScrapHandle`; `LEShutDown`: `_DisposeHandle <ScrapHandle`.
- Equates (`LineEditEquates.asm`): `DSErr equ $1404`, `MaxChars equ 256`, `ScrapType equ 0`, `ScrapHandle`/`ScrapLength`/`LinePtr` DP field offsets.
(Recovered by the PASS-2 Toolbox DEPTH re-walk; label-cited, source-verified — labels trusted over line numbers since the source is CR-terminated.)

## PROVENANCE
GS/OS 6.0.1 LineEdit (le.asm: LEToScrap / LEFromScrap / LECut / LECopy / LEDelete). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). The private-scrap ↔ desk-scrap bridge that lets an app sync the shared clipboard on activate/deactivate while keeping Cut/Copy/Paste local. Cross-refs: `prim.hi.command_enable_reflect` (canWePaste consults `_GetScrapSize` to enable Paste — the same desk-scrap boundary), Scrap Manager (owner of the desk scrap), GSTextEdit (`CutGuts`/`CopyGuts`/`PasteGuts` in `scrap.aii` reach the system desk scrap via `_ZeroScrap`/`_PutScrap`/`_GetScrapHandle` — the same private-scrap ↔ desk-scrap contract at a larger scale; note `TEToScrap`/`TEFromScrap` are classic-Mac call names and are NOT present in the GS/OS TextEdit source).
