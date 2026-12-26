# prim.hi.type_select_prefix - CANONICAL SPEC (Mac-leg HI behavior)

TAGS: {level: hi-behavior, form: spec-only}  DOMAIN: hi/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
TYPE-SELECT (type-ahead-to-find): accumulate a typed PREFIX string across rapid keystrokes and select the first list member whose string matches the prefix; reset the prefix when the user pauses (timeout) or switches lists. The classic Finder/list 'start typing a filename to jump to it' behavior. Arrow keys are a separate, immediate navigation path.

Key handling (ListKey, given a keyDown/autoKey event + the list control handle):
1. Filter: ignore non-key events; ignore control chars EXCEPT arrows ($08-$0B left/down/up + $15 right); Delete($7F)/Ctrl-X($18) ZAP the prefix (clear it); reject below $20.
2. Arrow keys (ListKeyArrows): up/down move the selection by +/-1 (via NextMember2 + select); Apple-arrow is passed through (home/end style). Arrows do NOT touch the prefix. Returns 'handled' (carry clear) for arrows.
3. SAME-LIST check: if the control handle != the last-typed-in list (LKWhichList), reset the prefix (a new list starts a fresh prefix).
4. TIMEOUT check: compare this event's tick-count (oWhen) to the last keypress's; if the gap >= LKMaxDelay (40 ticks ~ 2/3 sec) OR a different list, reset the prefix. Stamp LKLastKeyTime for next time.
5. CONCAT: if the prefix has room (< LKMaxPrefix=32), upcase the char (prim.system.intl_upcase_xlate) and append it to LKPrefixString. (A flags bit can request 'waste the first char' for a leading-key convention.)
6. SEARCH (ListKeySearch): scan the member strings (handling ptr/handle/resID + pstring/cstring polymorphism via the member deref) for the first whose upcased prefix matches LKPrefixString; SELECT it and scroll it into view. Avoid re-selecting an already-selected match (anti-flicker).

## DATA MODEL
- statics (persist across calls): LKWhichList(long, which control), LKLastKeyTime(long, last tick), LKPrefixLen(word), LKPrefixString(32+1 bytes).
- constants: LKMaxPrefix=32, LKMaxDelay=40 ticks.
- per-call DP frame (the ListKey local frame): theListKey/LKPtr/theList/StringPtr/MemberSize/counter/index.
- the event: what/message(char)/when(ticks)/modifiers, read via the pblock_field accessor.

## INVARIANTS
- The prefix RESETS on three triggers: a pause longer than LKMaxDelay, switching to a different list, or an explicit Delete/Ctrl-X - so stale prefixes never accumulate.
- Arrow keys are navigation, NOT prefix input - they move selection by one and never modify the prefix (and Apple-arrow passes through to the caller).
- The tick-count comparison is the SOLE timeout source (no separate timer) - it reuses the event's when field, making the behavior frame-rate-independent.
- Matching is CASE-INSENSITIVE and INTERNATIONAL via the shared upcase table (so accented chars fold correctly).
- The prefix is bounded (32 chars); typing past it is silently ignored (no overflow).
- An already-selected match is not re-selected (5-Aug-91-style anti-flicker for 2+-char prefixes already on the hit).
- ListKey returns an error (listRejectEvent) for events it does not consume, so the caller can route them onward (do-not-over-claim, mirroring the dialog pump).

## EVIDENCE
ListKey (listmgr.asm) compares oWhen against LKLastKeyTime with cpx #LKMaxDelay; resets LKPrefixLen on different LKWhichList or timeout or Delete/Ctrl-X; upcases via the imported upcase and concatenates to LKPrefixString[LKPrefixLen]; ListKeyArrows handles $08-$0B/$15 as +/-1 navigation; ListKeySearch walks members and matches. The dated fixes (24-Nov-90 DAL added ListKey, 9-Mar-93 Clear/Delete zap, 13-May-91 listRejectEvent) are the source-grounded invariants.

## PROVENANCE
GS/OS 6.0.1 List Manager Tool#28 listmgr.asm (ListKey/ListKeyArrows/ListKeySearch) - Dave Lyons (DAL, the whole type-select); (c) Apple 1986-93. occ. 1. Behavior understanding; no Apple code copied.
