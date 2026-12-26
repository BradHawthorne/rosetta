# prim.hi.deadkey_xlate — CANONICAL SPEC (the dead-key keyboard-translation engine)

**CANONICAL PRIMITIVE:** `prim.hi.deadkey_xlate`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation of the GS/OS 6.0.1 Event Manager keyboard-translation engine
> (Mensch, 1989). The GS/OS instance of the Mac KCHR / dead-key behavior.

## ALGORITHM (language-neutral, owned-redrawn)

A two-stage, two-press keyboard remapper driven by a variable-size resource table (258..768 bytes) selected by a per-locale ID. STAGE 1 SIMPLE-SUBSTITUTE: index a 256-byte substitution array by the raw ASCII code (with +128 added first when the Option key is down) to get the output code; a layered-deadkey escape ($FF entry) re-indexes with the high bit set so several deadkey layers can coexist (the France fix). STAGE 2 DEAD-KEY STATE MACHINE: a one-slot latch (kTransFlag) holds a pending dead key.
- If no pending dead key AND the just-translated key is an Option key found in the deadkey table (a backward scan from offset 256, 2 bytes/entry, terminated by a NIL code word): LATCH it (store its code in kTransFlag) and SWALLOW the event (return carry-set so the producer posts nothing) — this is the accent key.
- If a dead key IS pending: find that dead key's entry, follow its byte-offset (offset/2 from end of sub-array, scaled, +256) to its ModTable, and scan the ModTable (paired {trigger-code, result-code}, NIL-terminated) for the current key. A MATCH -> replace the keydata with the combined-accent result code, clear the latch, post the single combined key. A MISS -> RESURRECT: post the original dead key (as its own KeyDown with the Option modifier) THEN return so the current live key posts normally (two events), clearing the latch.
- A non-Option, non-pending key passes through with the latch cleared (clc, good key).

The translation table is a NON-LOCKED resource handle (kTransRef) that MUST be dereferenced on EVERY use (re-deref guarded by pei/save around the access). The engine is invoked from inside the keyboard producer, mutating the keydata word on the stack in place.

## DATA MODEL

- kTransData: `Sub_Array: packed[0..255] of char` ; `DeadKeyArray: packed[] of {fromCode:byte, modTableOffset/2:byte}` NIL-word-terminated ; `ModTables: packed[][] of {fromCode:byte, comboCode:byte}` NIL-word-terminated.
- DP state: kTransRef:L (non-locked resource handle), kTransFlag:W (pending dead-key latch, 0=none), kTransTemp:W (saved cur-res-app), ktransRef re-deref scratch.
- selection: a per-locale ID in battery-RAM param $5A, OR'd with the EventMgr toolset id $0600 to form the resource id; resource type $8021; ROM resource id $0FFF.

## INVARIANTS

- the table handle is intentionally UNLOCKED -> deref on every use (Mensch's documented rule); a cached pointer across a memory move is a bug.
- a swallowed dead key posts NOTHING (carry-set return) — the accent is invisible until composed or resurrected.
- a deadkey MISS is non-lossy: it posts the accent THEN lets the live key post (no keystroke is dropped).
- the $FF sub-array sentinel means re-index with hi-bit set (layered deadkeys) — never a literal output of $FF.
- the table is selected at EMStartUp (DoLoadKTrans) and the prior table is released at EMShutDown (ReleaseRomResource) — additive resource lifecycle; the resource file context is swapped to the EventMgr's ProgID around Set, then restored.
- a ktrans ID of 0/none = pass-through (no translation); an invalid ID falls back to $FF (ROM/standard).

## EVIDENCE

em.asm DoKTrans is the literal engine: DoOptionKey/DoNormalKey sub-array index, the `cmp #$00FF` France-layer re-index, `@TestDead`/dnk0020 deadkey backward scan latching kTransFlag, DoDeadKey2/ddk0020/ddk0040 the ModTable walk, ddkNotValid the resurrect-and-post-both path. The author's narrative (the "play in 1 act") documents the exact table layout reproduced above. em.KBDStuff SetKeyTranslation is the resource select/release/load + battery-RAM write; GetKeyTranslation reads the current ID from BRAM $5A. DoLoadKTrans (called by EMStartUp) seeds it; EMShutDown ReleaseRomResource disposes it.

## PROVENANCE

GS/OS 6.0.1 Event Manager em.asm + em.KBDStuff — Mensch (engine, Jan-Feb 1989; France layered-deadkey Jan 1990). (C) Apple 1985-1992. occ. 1. Owned-redrawn; no Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the {sub-array, deadkey-table, modtable} format + the latch state machine. A skin may re-skin the LOOK of the keyboard, never its translation semantics — this engine is functional-own (kept verbatim-behavior).
