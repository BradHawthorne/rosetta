# prim.system.circular_typed_successor — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.circular_typed_successor`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 Dialog Manager). No Apple code copied.
> ROLE: The "next node of type T, cyclically" walk over an intrusive handle-linked list. Given a node and the list owner, advance ONE past the node, then scan its successors returning the FIRST whose type field matches a target key; nodes of other types are skipped; on hitting the null-handle end the walk WRAPS back to the list head and keeps going, so the list reads as a ring. In the source it is `FindNextEditLine`: from a "previous EditLine" control handle it returns the item ID of the next EditLine dialog item — the engine behind Tab-cycling among a dialog's text-entry fields. The type match masks off the item-disable bit first, so the predicate is on TYPE alone (a disabled edit-line still matches). A superset of a plain "next matching node" scan: the wraparound makes it a circular successor, and termination rests on the caller's guarantee that at least one node of the target type exists.

## ALGORITHM
The walk keeps a single cursor, `PrevLEControl`, that starts as the caller's node HANDLE and is overwritten in place as it advances. Each iteration:
1. ADVANCE. Dereference the cursor handle to its master pointer (`ControlPtr = *PrevLEControl`), read the intrusive link `CtrlNext` (offset 0 of the record) into the cursor — the cursor now holds the SUCCESSOR's handle. The link stores a handle, not a pointer, so every step is a double indirection (handle -> master ptr -> next handle).
2. END TEST. If the successor handle is the 32-bit null ($00000000 — low word zero AND high word zero) the list is exhausted; go to WRAP. Otherwise fall through to the type test. (The test is `bne` on the low word first, then `beq` on the high word, so a nonzero low word short-circuits as "not end.")
3. TYPE TEST. Dereference the candidate handle, read `iitemtype` (a word overlaying the control's refcon high word), mask off the high item-disable bit (`and #$7FFF`), and compare to the target key `EditLine` (= 17). On a mismatch loop back to ADVANCE (skip this node). On a match, read `iitemid` (the refcon low word) into the `NextLEID` output, load A = 0 (no error), unlink the frame, and return.
4. WRAP. Reload the list head into the cursor — `theDialog` is a pointer to the dialog's window port, and the head handle lives at field `wcontrol`, reached as offset `wcontrol - wport` from the port base — then branch to the TYPE TEST (NOT to ADVANCE). Because it re-enters at the type test, the head node itself is treated as a candidate on wrap; the scan resumes from the top of the list.

Termination is guaranteed ONLY because the caller supplies a node that is itself of the target type and lives in the list, so a wrap-around scan from the head must eventually re-reach a matching node (at worst the passed node, returning its own ID when it is the sole match). With zero nodes of the target type the wrap -> scan -> end -> wrap cycle never returns — this is a precondition, not a defended case.

## DATA MODEL
- Intrusive singly-linked list: each node is a Control Manager control record; the forward link is `CtrlNext` at record offset 0, holding the SUCCESSOR's HANDLE. Traversal is handle -> (deref) -> master ptr -> CtrlNext -> next handle.
- Item-as-control overlay: `ItemStructure = Control record with RefCon = (ID, Type)`. The type/id live in the control's refcon slot: `iitemid = CtrlRefCon` (low word), `iitemtype = CtrlRefCon + 2` (high word). The high bit of `iitemtype` is the item-disable flag.
- List head / owner: `theDialog` is a pointer to the dialog's window PORT. The head handle is field `wcontrol` of the window record, addressed as offset `(wcontrol - wport)` from the port base.
- End sentinel: `CtrlNext == $00000000` (null handle).
- Type key: `EditLine == 17`; disable-mask `$7FFF` applied to `iitemtype` before the compare.
- Cursor: the input slot `PrevLEControl` is the walk cursor and is mutated across iterations (not preserved).

## INVARIANTS
- TYPED SUCCESSOR STARTS AFTER THE NODE: the search advances the cursor BEFORE the first type test (nextItem does CtrlNext first), so the passed node is never returned as its own successor on the first pass — calling repeatedly with each returned node visits distinct nodes until it must wrap. [channel: input -> output]
- HANDLE-INDIRECT INTRUSIVE LINK: nodes are chained by `CtrlNext` (offset 0) which stores a HANDLE, so every field access double-dereferences (handle -> master pointer -> field); the walk never caches a raw pointer across a step. [channel: internal]
- DISABLE-AGNOSTIC TYPE MATCH: `iitemtype` is masked with `$7FFF` before comparing to `EditLine`, so the item-disable bit is stripped and a DISABLED node of the target type still matches — the predicate is on type alone. [channel: internal]
- WRAP RE-EXAMINES THE HEAD: end-of-list reloads the head handle and branches to the type test (CheckEditLine), NOT to the advance step, so the head node is itself a candidate on wrap — the list is treated as a ring, and a sole matching head is reachable. [channel: internal]
- TERMINATION RESTS ON A ≥1-MATCH PRECONDITION: the wrap loop returns only because the caller guarantees at least one node of the target type (the "previous" one) is in the list; with zero matches it spins forever. No internal guard bounds the walk. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
`FindNextEditLine PROC` (GSToolbox/DialogMgr/dialog.asm). `nextItem` advances the cursor with `movelong [PrevLEControl],0,<ControlPtr` then `movelong [<ControlPtr],CtrlNext,<PrevLEControl`. The null-handle end test: `lda <PrevLEControl / bne CheckEditLine / lda <PrevLEControl+2 / beq RestartFromBeginning`. `CheckEditLine` re-derefs and applies the predicate: `ldy #iitemtype / lda [<ControlPtr],y / and #$7FFF ; get rid of item disable bit / cmp #EditLine / bne NextItem`. The found path: `ldy #iitemid / lda [<ControlPtr],y / sta <NextLEID / lda #0 / unlink / rtl`. `RestartFromBeginning` reloads the head: `movelong [<theDialog],wcontrol-wport,<PrevLEControl / bra CheckEditLine` (branch to the test, not to nextItem — head re-examined on wrap). Field equates in the same file: `CtrlNext equ 0`; `CtrlRefCon equ CtrlData+4`; `iitemid equ CtrlRefCon`; `iitemtype equ iitemid+2`; `EditLine equ 17`; `wcontrol equ wupdateRgn+4`; `wport equ wnext+4`; and the overlay comment `ItemStructure = Control Structure with RefCon = (ID, Type)`. Called internally via `jsl FindNextEditLine` from three sites. Verified against the CR-terminated dialog.asm by LABEL (line numbers drift); routine body and every cited equate read directly from source.

## PROVENANCE
GS/OS 6.0.1 Dialog Manager (GSToolbox/DialogMgr/dialog.asm, `FindNextEditLine`). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07; the sparse first pass did not lift the dialog EditLine ring walk). Cross-refs: the Control Manager control-list link (`CtrlNext`, the intrusive handle chain shared by all controls) and the Dialog Manager item-as-control overlay (`iitemid`/`iitemtype` aliasing the control refcon).
