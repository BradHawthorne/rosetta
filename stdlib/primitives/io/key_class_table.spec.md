# prim.io.key_class_table — CANONICAL SPEC (range-table character classifier with OR-mask accumulation)

**TAGS:** {level: structural, form: asm}  DOMAIN: io/

> MODE-S distillation of GS/OS 6.0.1 LineEdit LEClassifyKey (added 6.1, DAL). Owned-redrawn. A reusable byte classifier: a table of (lowByte, highByte+1, flagMask) rows is scanned; for every row whose [low,high] range contains the input byte, the row's flag mask is OR'd into an accumulating result word. One byte can match SEVERAL overlapping ranges (e.g. 'A' is a hex digit AND a letter AND a non-control key), so the result is a multi-flag classification, not a single category.

## ALGORITHM (language-neutral, owned-redrawn)
Input: a key byte (or an event-record message). Result word starts 0; if the event is a key-down/auto-key, set bit0 ('any key') and classify the message byte. Walk the range table from the last 4-byte row backward: for each row (lo:byte, hiPlus1:byte, mask:word), if lo<=byte AND byte<hiPlus1, OR mask into result. Continue (do NOT stop at first match) so all applicable flags accumulate. Return the result word.
The LineEdit instance's flag bits: 15=special editing key (control-F/X/Y, arrows, backspace), 14=digit 0-9, 13=hex a-f/A-F, 12=letter A-Z/a-z, 11=non-control printable ($20..$FE), 0=any key.

## INVARIANTS
- A byte may match MULTIPLE rows; the result is the OR of all matching masks (non-exclusive classification). This is the defining property vs a lookup table (which returns one value).
- The high bound is stored as high+1 so the in-range test is lo<=b<hiPlus1 (half-open) — a single-value range is (v, v+1).
- The byte comparison is unsigned 8-bit (sep/rep around each compare) — the table covers $00..$FE.
- Order-independent: because flags accumulate by OR, row order does not affect the result (a property a coded re-impl must preserve; the source happens to scan backward).
- The 'any key' bit (0) is set whenever a key event is classified at all, independent of the ranges.

## EVIDENCE
The keyRange macro (dc.b low, 1+high; dc.w mask), the @search backward loop with sep/rep 8-bit compares and tsb (test-and-set OR), the flag-bit documentation block, the LineEdit keyMask consumer (TakeEvent AND's this against the record keyMask).

## PROVENANCE
GS/OS 6.0.1 le.asm LEClassifyKey — David A. Lyons. (c) Apple 1992. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) — ASM MACRO (on assemble; here spec+macro authored, reconcile threads it)
The owned macro form: a `_ClassifyByRanges` macro taking a table label; emits the backward half-open-range scan with OR-mask accumulation. Co-located spec header. (Authored at reconcile into io/key_class_table.macros.asm + a tests/ case; here the SPEC is the staged deliverable and the impl body is sketched below.)
