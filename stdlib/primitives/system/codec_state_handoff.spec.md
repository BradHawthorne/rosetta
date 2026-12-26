# prim.system.codec_state_handoff -- CANONICAL SPEC (resumable streaming-codec state, the 'saxel' handoff)

TAGS: {level: structural, form: spec-only}  DOMAIN: system/
OWNED -- NO APPLE CODE COPIED. Re-stated from the understood ACE saxel + Get/SetACEExpState.
PROVENANCE: GS/OS 6.0.1 ACE Tool 029 -- ace.asm (saxel reservation: Jim Merritt JAM 90.05.23; Get/SetACEExpState: Dave Lyons DAL 25-Sep-90; the zero-fill bcc fix: JAM 91.07.21 BRC #1008113). (C) Apple 1988,1990. occ. 1.

## ALGORITHM (language-neutral)
A streaming codec processes a long signal in successive bounded calls. To make the boundary between calls SEAMLESS (no click, no resync), the codec's minimal between-call state must be carried across. This idiom:
  - RESERVES a fixed-size opaque state region (the 'saxel', 16 bytes at the base of the codec's direct page) -- placed FIRST so its address is stable.
  - after each streaming call, leaves the next call's inherited state ({IPoint, MAEDA} = the predictor + the adaptation index, 4 live bytes) sitting in that region, so the immediately-following call resumes transparently with NO client action.
  - exposes GET and SET accessors (GetState/SetState) so a client can SNAPSHOT the state (to seek, fork, or save a stream position) and RESTORE it later -- enabling random access / checkpoint into an otherwise sequential adaptive stream.
  - the blob is sized for FORWARD COMPATIBILITY: only the live bytes matter today; GET zero-fills the reserved remainder and SET copies the whole blob, so a future codec version with more state stays binary-compatible with old clients (additive-never-subtractive at the state-ABI level).

## DATA MODEL
- saxel: 16-byte region at DP offset 0; live = {IPoint:word@0, MAEDA:word@2}; bytes 4..15 reserved (GET writes $0000).
- GetState(bufPtr): copy 4 live bytes then zero-fill to 16.
- SetState(bufPtr): copy all 16 bytes onto the DP base.
- the reset calls (CompBegin/ExpBegin) re-seed the live state (IPoint init, MAEDA = ZeroCrossing $80).

## INVARIANTS
- the saxel sits at a FIXED, stable address (DP base) so successive calls inherit it implicitly -- moving it (the 1.2d2 rework DID move all variables below $80) breaks any client that reverse-engineered the layout (the release note's explicit warning: rely on the ACCESSORS, not the layout).
- GET must zero-fill the unused remainder (the 91.07.21 fix: a missing bcc left the zero-fill un-run -> garbage in the reserved bytes -> BRC #1008113). The forward-compat guarantee DEPENDS on the zero-fill.
- SET copies the WHOLE blob (live+reserved) so a future-grown state round-trips through an old client unchanged.
- the state is TINY by construction (the whole adaptive history compresses to {predictor, step-index}) -- this is the property that makes streaming/checkpoint cheap.
- the accessors are the SUPPORTED interface; the in-DP layout is private.

## EVIDENCE
- GetACEExpState copies 4 bytes (cpy #4) then zero-fills to SaxelSize; SetACEExpState copies SaxelSize bytes -- the literal asymmetric live-vs-reserved handling.
- the dated 91.07.21 JAM fix ('Dave missed a bcc ... where he zeroes the unused portion of the saxel') IS the load-bearing zero-fill invariant, harvested from the change log.
- Release Notes.ACE 1.2d2: the saxel was carved precisely to hold 'between-call state information for expansion'.

## PROVENANCE
GS/OS 6.0.1 ACE Tool 029 -- Jim Merritt (JAM) + Dave Lyons (DAL); (C) Apple 1988,1990. MODE-S owned-redrawn. occ. 1.
