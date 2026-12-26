# prim.io.journal_tap — CANONICAL SPEC (the input record/playback journaling tap)

**CANONICAL PRIMITIVE:** `prim.io.journal_tap`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `io/`

> Source-input distillation of the GS/OS 6.0.1 Event Manager journaling hook. Owned-redrawn.
> The deterministic record/playback seam over input (record once, replay byte-identically).

## ALGORITHM (language-neutral, owned-redrawn)

A single GLOBAL FLAG (JournalFlag) + a single indirect VECTOR (JournalPtr) interpose every non-deterministic input read so a recorder can capture, and a player can substitute, the result. Each input toolcall that returns externally-sourced data (TickCount, GetMouse, Button, the event fetch in GetNextEvent) wraps its result with a uniform tap: when JournalFlag is set, it (1) stores the ADDRESS of its just-produced result into a shared journal-result pointer (JResultPtr), (2) loads a per-call JOURNAL CODE into X (JcTickCount=0, JcGetMouse=1, JcButton=2, JcEvent=4), and (3) jumps to the common DoJournal trampoline, which pushes {flag, code, resultPtr} and JSLs through JournalPtr. The external journaling driver (record mode) copies the result out; (playback mode) overwrites the result through the pointer with the recorded value — so the SAME call site is both the capture point and the injection point. The tap is a no-op (single flag test) when journaling is off, so it costs one branch on the hot path.

The result pointer is constructed per call from wherever that call left its result (a stack slot via tsc+offset for TickCount/Button, a caller pointer for GetMouse, the user event pointer for the event tap) — i.e. the tap is RESULT-LOCATION-AGNOSTIC: the journal code tells the driver the shape, the pointer tells it where.

## DATA MODEL

- JournalFlag: global word (0=off); JournalPtr: global JSL target (the record/playback driver).
- JResultPtr: DP long, set per call to the result's address.
- journal codes: TickCount(0)/GetMouse(1)/Button(2)/Event(4) — the result-shape selector.
- DoJournal frame: { flag:W, code:W, resultPtr:L } pushed before the JSL.

## INVARIANTS

- the tap is BIDIRECTIONAL by the same code path: record copies FROM *JResultPtr, playback writes TO *JResultPtr — the call site does not know which.
- the flag gates BEFORE any pointer setup, so off-journaling is exactly one test+branch (no overhead).
- the journal CODE is the result-shape contract between the call site and the driver; adding a new tapped call = a new code (additive).
- the tap fires AFTER the result is materialized (it journals what the caller would see, not the raw hardware) — except the event tap, which journals the whole event fetch.
- a journaled GetMouse is read even when no real mouse exists (so the recording is complete) — the recorder must see every input call.

## EVIDENCE

em.asm DoJournal is the common trampoline (push flag/code/resultPtr, JSL JournalPtr, gated by JournalFlag). TickCount sets JResultPtr to its stack result + Jc=0; Button sets it + Jc=2; GetMouse copies the user result pointer in + Jc=1; CheckQueue (the GetNextEvent event fetch) sets JResultPtr to UserEvtPtr + Jc=4. GetNextEvent's null-event path force-reads GetMouse "so it will be journalled." The codes JcTickCount/JcGetMouse/JcButton/JcEvent are file equates (0/1/2/4).

## PROVENANCE

GS/OS 6.0.1 Event Manager em.asm — Apple Event Mgr team (journaling hook present from v2.0). Steven Glass (29-Jun-88: the journaling DP-register correctness fix). (C) Apple 1985-1992. No Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the {flag, vector, result-ptr, shape-code} tap. DIRECTLY reusable as a deterministic-input seam — a record/replay driver hung on JournalPtr gives byte-identical input replay.
