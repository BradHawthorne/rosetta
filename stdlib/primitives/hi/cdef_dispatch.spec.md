# prim.hi.cdef_dispatch — CANONICAL SPEC (the message-indexed CDEF trampoline + standard-control guts)

**CANONICAL PRIMITIVE:** `prim.hi.cdef_dispatch`
**TAGS:** `{level: hi-behavior, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation of the GS/OS 6.0.1 Control Manager (Tool016) defprocs.asm.
> The GS/OS realization of `prim.hi.defproc_dispatch`. Sibling of `prim.io.call_dispatch` (different bounds-policy + return).

## ALGORITHM (language-neutral, owned-redrawn)

A standard control definition procedure (CDEF) is one entry point realizing all behaviors of a class of control (button, checkbox, radio, scroll bar, grow box), selected by a small MESSAGE in the accumulator, with the control record reachable on the manager's direct page and a message-dependent param. The CDEF realizes the dispatch with a compact jump-table trampoline:
1. Range-guard: if message > MAX_MESSAGE fall through to the null/default routine (a CDEF answers only the messages it implements; an unknown message returns null, never errors).
2. Index: index = message * 2 (word table); load routine_addr_minus_1 = task_list[index].
3. Trampoline: push routine_addr_minus_1, then rts (the 65816 rts increments the pulled address).
4. The per-message routine runs using the control record + param; the result returns as a 32-bit pair (low in A, high in X).

The message vocabulary (owned names): draw(0), calcRect(1), test(2), init(3), dispose(4), pos(5), thumb(6), drag(7), autoTrack(8), newValue(9), setParams(10), move(11), recSize(12), then the later-extended event(13), changeTarget(14), changeBounds(15), windChangeSize(16), handleTab(17), notifyMultiPart(18), winStateChange(19). The range guard is `> winStateChange`, NOT `> recSize` — the message set GREW additively 13->20; guarding at the old maximum silently drops the target/keyboard-navigation messages.

## DATA MODEL

IN: A=message, control record via the manager DP (Ctlptr), param (DP long, message-dependent). OUT: A:X = 32-bit result (part code | byte count | null). task_list: word = routine_addr-1, indexed by message, one table per class; out-of-range + unimplemented both point at the null routine.

## INVARIANTS

- The manager is class-agnostic: it sends a message; the CDEF answers (new classes = new CDEFs, not manager edits).
- draw is presentation-only — must NOT mutate the control record's semantic fields (the look-only-skin basis; the drawCntl(0)-interception seam).
- The range guard MUST be the CURRENT max message (winStateChange=19), not a frozen older max.
- test returns a part code consistent with the last draw/calc; part codes = the standard vocabulary (BUTT_PART=2, CHECK_PART=3, RADIO_PART=4, arrows 5-8, GROW_PART=10, THUMB_PART=129).
- Every draw-reaching entry runs setupColor first and re-reads the color pointer before any memory-moving call (19-Dec-88 Steven Glass).

## EVIDENCE

defprocs.asm: simp_proc/check_proc/radio_proc/scroll_proc prologues are byte-for-byte the same shape (cmp #ctlWinStateChange+1 / bcs null_ret / asl a / tax / lda <tbl>,x / pha / rts) over their *_tasks DC.W routine-1 tables; equates.asm message/part-code/flag enums. Additive-message + setupColor-ordering invariants from the dated change-log (28-Sep-88, 19-Dec-88, 22-Feb-89).

## PROVENANCE

GS/OS 6.0.1 Control Manager (Tool016) defprocs.asm + equates.asm — Steven Glass (bulk def-procs/super-control), David A. Lyons (DAL, 1991 scroll-thumb/event/target-cycling), Harry Yee (dimming/thumb-color fixes BRC#44356/41247/41246), Eric Soldan. (c) Apple 1986-1992. occ. 1. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only first; a C defproc on demand.
