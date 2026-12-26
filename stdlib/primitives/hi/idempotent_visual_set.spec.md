# prim.hi.idempotent_visual_set — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.idempotent_visual_set`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Window Manager). No Apple code copied.
> ROLE: The flicker-suppression idiom for a shared SINGLETON visual resource (the one on-screen cursor). Cache the IDENTITY of the currently-displayed visual state, compare the live state against that cache before every set, and issue the toolbox mutation ONLY on an actual transition — so a redundant _IBeamCursor / InitCursor / _SetCursor (each of which repaints the cursor, causing a visible flash) is never emitted. Identity is the 32-bit cursor-record ADDRESS from _GetCursorAdr used as a cheap identity token (pointer-as-identity), never a pixel compare. Two source instances: (1) `ibeamTest` / `theIBeamAdr` guards DoModalWindow's automatic-I-beam-over-editable-controls behavior; (2) `PreserveCursor` / `RestoreCursor` bracket HandleDiskInsert so a cursor left unchanged is not re-set on exit.

## ALGORITHM
The engine is a non-destructive equality PROBE plus a set that is gated on the probe:
- **Probe (`ibeamTest`).** If the front window is a desk accessory (`wkind` sign bit set) return "not ours" (carry clear) — do not manage a cursor we do not own. Otherwise push 4 bytes of scratch and `_GetCursorAdr`, which overwrites the scratch with the LIVE cursor-record address. Load the cached `theIBeamAdr` low word and `eor 1,s` (the live low word); if nonzero return carry clear. Load the cached high word and `eor 3,s` (the live high word); if nonzero return carry clear. Both halves zero (bit-identical) → carry SET ("the displayed cursor IS the cached i-beam"). Pop the scratch and return. No screen state is touched.
- **Want-i-beam site (`@ibeamCursor`).** `jsr ibeamTest`; if carry set (already i-beam) SKIP. Else `_IBeamCursor` to install it, then `_GetCursorAdr` and store the just-installed address into `theIBeamAdr` — the cache is written from what the toolbox ACTUALLY installed, never assumed.
- **Want-arrow site (`@arrowCursor`, `doMenuTask`).** `jsr ibeamTest`; if carry clear (already not-i-beam) SKIP. Else `jsr doInitCursor` to reset to the arrow — the reset fires only when an i-beam is currently up. These two are the only compare-before-set arrow sites; the segment's other `doInitCursor` calls (e.g. HandleDiskInsert's `@RenameIsPossible` at ~L6332) are UNCONDITIONAL — they carry no `ibeamTest` gate and are not part of this idempotent guard.
- **Save/restore variant (`PreserveCursor` / `RestoreCursor`).** PreserveCursor: `_GetCursorAdr` → `@theCursor` snapshot. RestoreCursor: `_GetCursorAdr`, compare both halves (`cmp @theCursor+2` / `cpx @theCursor`) against the snapshot; if EQUAL return doing nothing; else `_SetCursor(@theCursor)` to put the original back. Same idempotent skip, wrapped as a preserve/restore bracket.

The desired-state selection that FEEDS the probe (which cursor we want) is separate: DoModalWindow gates the whole block on `flags & mwIBeam`, skips when `wkind` is a DA, then `_GetMouse` + `_FindCursorCtl` + `getCtlProc` classify the control under the pointer (editText/editLine → want i-beam, else → want arrow).

## DATA MODEL
- `theIBeamAdr` : `dc.l 0` — a 4-byte cache holding the address of the i-beam cursor record most recently installed by `_IBeamCursor`; entry/export across the DoModalWindow segment; the single-slot identity of the "we are currently showing the i-beam" state.
- `@theCursor` : `dc.l 0` — a HandleDiskInsert-local 4-byte cursor-address snapshot for the save/restore bracket.
- identity token = the 32-bit cursor-record address returned by `_GetCursorAdr` (a pointer used as an identity value; equal address ⇒ same displayed cursor).
- result = the carry flag (set ⇒ live == cached).
- ownership gate = `wkind` (sign bit ⇒ a desk accessory owns the front window).

## INVARIANTS
- IDENTITY-BY-ADDRESS, CAPTURED-NOT-ASSUMED: the visual state is keyed on the cursor-record ADDRESS from `_GetCursorAdr`, not on pixel content; `theIBeamAdr` is (re)captured by reading `_GetCursorAdr` immediately AFTER `_IBeamCursor` installs the cursor (NewCalls ~L3885-3889), so the cache always equals the address the toolbox actually produced and is never a hard-coded constant (robust if the i-beam record varies, e.g. by screen mode). [channel: internal]
- COMPARE-BEFORE-SET, SET-ONLY-ON-CHANGE: the probe EORs both halves of live-vs-cached and returns equality in carry; each mutation site gates its toolbox call on that carry (`@ibeamCursor` `bcs`→skip; `@arrowCursor` `bcc`→skip), so `_IBeamCursor` / `InitCursor` is issued only on an actual transition. The in-source motive (comment at `ibeamTest`, ~L4826-4827): otherwise "we will be setting the cursor a lot, and it will flash." [channel: side-effect]
- OWNERSHIP GATE: when the frontmost window is a desk accessory (`wkind` sign bit set) the probe returns carry clear and the manager asserts NO cursor ownership — it neither claims the i-beam nor restores the arrow while a DA owns the front. [channel: internal]
- SAVE/RESTORE IS ALSO COMPARE-GUARDED: `RestoreCursor` re-reads the live cursor and `_SetCursor`s the snapshot back ONLY if it differs (NewCalls ~L5586-5590, comment "If it hasn't changed, avoid bogus flicker by not doing anything") — the identical idempotent skip applied to a preserve/restore bracket, not just to the incremental in-loop set. [channel: side-effect]
- NON-DESTRUCTIVE PROBE: the probe reads live state via `_GetCursorAdr` on scratch stack space and leaves the cursor untouched (`pla`/`pla` cleanup); having no side effect, it is safe to call on every idle/event pass. [channel: internal]

## IMPROVEMENT
none

## EVIDENCE
All labels in `GSToolbox\WindMgr\NewCalls.asm` (CR-terminated source — labels authoritative, line numbers approximate):
- `ibeamTest` (proc, ~L4822): `lda wkind / clc / bmi @rts` DA ownership gate; `_GetCursorAdr`; `lda >theIBeamAdr+2 / tay / lda >theIBeamAdr / eor 1,s / bne @no / tya / eor 3,s / bne @no / sec`; `@no pla / pla`; returns carry set ⇒ i-beam currently displayed. Storage `theIBeamAdr dc.l 0` (~L4851; `export`/`entry` at ~L4850, ~L3682).
- DoModalWindow cursor block: gate `lda flags / and #mwIBeam / beq` and `lda wkind / bmi` (~L3837-3842); `@arrowCursor jsr ibeamTest / bcc @b / jsr doInitCursor` (~L3875-3877); `@ibeamCursor jsr ibeamTest / bcs @b / _IBeamCursor / _GetCursorAdr / sta >theIBeamAdr / sta >theIBeamAdr+2` re-cache from the actual install (~L3880-3889); desired-state pick via `_FindCursorCtl` + `getCtlProc` editText/editLine test (~L3862-3873).
- `doMenuTask` consumer (~L4706): `jsr ibeamTest / bcc @a / jsr doInitCursor` before `_MenuSelect` — comment "This only gets done if it is currently an ibeam" (~L4708).
- `HandleDiskInsert` (proc, ~L5484): `PreserveCursor` (~L5565) `_GetCursorAdr → @theCursor`; `RestoreCursor` (~L5581) `_GetCursorAdr / cmp @theCursor+2 / bne @setIt / cpx @theCursor / bne @setIt / rts` else `pushlong @theCursor / _SetCursor` — header comment "if the cursor has changed, put it back … avoid bogus flicker by not doing anything" (~L5576-5593); `@theCursor dc.l 0` (~L5595).
(Recovered by the PASS-2 Toolbox DEPTH re-walk; source-verified against NewCalls.asm.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (WindMgr / NewCalls.asm — DoModalWindow.`ibeamTest`/`theIBeamAdr` + HandleDiskInsert.`PreserveCursor`/`RestoreCursor`; David A. Lyons). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.graphics.saveunder_cursor` (the cursor save-under mechanism), `prim.system.anchored_rate_limit` (the sibling HiliteControl same-target flicker debounce), `prim.hi.caret_blink` (XOR-reversible visual toggle keyed on a cached carOn state), `prim.hi.hover_cursor_shape` (the DialogMgr near-twin — the same edge-triggered auto-I-beam-over-editable-control idiom, there in ModalDialog's null-event hook; kept a separate primitive because THIS one keys idempotency on pointer-as-identity — the live `_GetCursorAdr` address compared against the captured `theIBeamAdr` cache — whereas hover_cursor_shape keys on a one-word `IBeamFlag` boolean latch).
