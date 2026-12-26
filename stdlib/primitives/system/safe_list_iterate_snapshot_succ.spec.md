# prim.system.safe_list_iterate_snapshot_succ — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.safe_list_iterate_snapshot_succ`
**TAGS:** `{level: kernel, form: spec-only}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1 System Call Manager). No Apple code copied.
> ROLE: The GS/OS kernel's free-safe intrusive-list iterator — walk a singly-linked list of records (the open-File-Control-Record list) where the per-node callback may CLOSE, UNLINK, or FREE the very node being visited, by reading that node's successor pointer into registers (and onto the stack) BEFORE invoking the callback, then resuming from the saved successor. This is the 65816 realization of the C idiom `for (p = head; p; p = next) { next = p->succ; visit(p); }` — the `next = p->succ` load is hoisted ABOVE `visit(p)` precisely so that a free/unlink inside `visit` cannot strand the walk.

## ALGORITHM
The walk is driven from `do_all` (an entry inside `do_type_6`, taken when a close/flush is issued with refnum 0 and also used at OS_Shutdown). It first latches the gate level into `s_level` and clears an error accumulator, then primes the cursor by asking `getfcr` for the first record (acc=1), which returns the head record's virtual pointer (VP) in X/Y or carry-set on an empty list. Each `again` pass then: (1) mirrors the current VP into a scratch slot `m_temp`; (2) calls `peek_next_rec`, which dereferences the current node to a physical pointer via `gderef` and reads the `succ` field (offset $0002) — successor-low into X, successor-high into Y; (3) pushes that successor VP onto the 65816 stack with `phy`/`phx` — the snapshot; (4) reloads the current VP from `m_temp`; (5) calls the per-node callback `type_3_alt`, which performs the close/flush and MAY FREE the current record block; (6) pulls the saved successor back off the stack into X/Y with `plx`/`ply`, folding any returned error last-writer-wins into the `error` byte; (7) at `return`, continues while either half of the successor VP is non-zero — `bne again` on the high word, then `txa`/`bne again` on the low word. When the successor VP reaches $00000000 the walk ends at `all_done`, returning the accumulated error with carry set iff it is non-zero. The load of `succ` sitting strictly before the callback is the entire point: the resume address is already in a register/on the stack, so destroying the current node during the callback cannot cost the walk its cursor.

## DATA MODEL
- Intrusive singly-linked list of records. Each allocated record block carries an in-band `succ` field at offset $0002 (VP of the next record) and `pred` at $0006. The list head lives in a kernel head-table (`obj_list_tab`, with `fcr_list`/`vcr_list` slots) and is entered by `getfcr`/`getvcr`.
- VP (virtual pointer) = a two-word {segment-handle-relative} address; `gderef` looks the segment handle up in the segment table and adds the offset to yield a physical pointer. Carrying a VP (not a raw pointer) is what makes the cursor stable across heap movement.
- Cursor state: the current VP in X/Y, mirrored in `m_temp`; the snapshotted successor VP held on the stack across the callback.
- Terminator: VP == $00000000 (both words zero). No length count, no sentinel node.
- Error accumulator: a one-shot `error` byte (aliased onto the reused `found_count` slot), last-writer-wins; the exit carry signals any-error.

## INVARIANTS
- SNAPSHOT THE SUCCESSOR BEFORE THE CALLBACK: `peek_next_rec` reads the current node's `succ` into registers and the pair is pushed on the stack BEFORE `type_3_alt` runs, so the loop's continuation pointer is captured while the node is still live. [channel: internal (cursor) -> control (loop continuation)]
- THE CURSOR SURVIVES A NODE FREE/UNLINK: because the next-pointer was read (and stack-saved) before the callback, a callback that frees or unlinks the current node cannot corrupt the walk — the resume VP is already in hand, never re-fetched from the (possibly dead) node. [channel: internal]
- THE CURSOR IS A VP, NOT A RAW POINTER: current and successor are carried as virtual pointers and re-dereferenced (`gderef`) only at point of use, so a heap compaction that relocates the record during the callback still leaves the walk valid. [channel: internal]
- NULL-VP TERMINATION, NO COUNT: the walk stops exactly when the successor VP is all-zero (high word `bne` then low word `bne`); there is no length and no sentinel record. [channel: control]
- ERRORS ACCUMULATE, THE WALK NEVER ABORTS: a callback error is stored (last-writer-wins into the error byte) and iteration still runs to list end; the final carry reflects whether any node erred. [channel: output (error) + carry]

## IMPROVEMENT
none

## EVIDENCE
SCM.src `do_all` (entry within `do_type_6` proc @L7329-7330; reached from the refnum-0 close/flush at L7337-7339 and used at OS_Shutdown per the comment @L7349). Prime via `getfcr` with acc=1 @L7359-7361 (`bcs all_done` on empty). The `again` loop @L7363-7384: `stx/sty <m_temp` @L7365-7366; `jsr peek_next_rec` then `phy`/`phx` @L7368-7370 (the snapshot); reload current from `m_temp` @L7372-7373; `jsr type_3_alt` then `plx`/`ply` @L7375-7377; error store `bcc return`/`sta |error` @L7378-7379; the two-word null continuation test at `return` (`bne again`; `txa`; `bne again`) @L7381-7384; `all_done` carry/error return @L7386-7396. `peek_next_rec` @L7398-7411: `jsl gderef`; `ldy #succ`; `lda [<s_temp1],y`/`tax` (low → X); `iny`/`iny`; `lda [<s_temp1],y`/`tay` (high → Y). Record layout `succ equ $0002` / `pred equ $0006` @L1006-1007. `gderef` @L17981-18004 (VP → physical via the segment-table handle + offset). `type_3_alt` @L7171 (the close/flush executor invoked as the callback; it can free the FCR). `getfcr`/`getvcr` list-head walker @L16152-16178. (Recovered by the PASS-2 kernel DEPTH re-walk; source-line-verified.)

## PROVENANCE
GS/OS 6.0.1 System Call Manager (gsos.os / SCM.src, do_type_6 / do_all / peek_next_rec). Apple 1988-90. occ. 1 (NEW; the kernel's free-safe intrusive-list iterator — snapshot-the-successor-before-the-callback — recovered by the PASS-2 kernel DEPTH re-walk, 2026-07-06; the sparse first pass never captured this traversal idiom). Cross-refs: `getfcr`/`getvcr` (the record-list head walker that primes the cursor), `gderef`/`deref2` (VP → physical dereference), `type_3_alt` (the close/flush callback that may free the current FCR).
