# prim.math.step_index_ladder -- CANONICAL SPEC (adaptive quantization-step ladder + index-movement rule)

TAGS: {level: structural, form: spec-only}  DOMAIN: math/
OWNED -- NO APPLE CODE COPIED. Re-stated from the understood ACE step tables.
PROVENANCE: GS/OS 6.0.1 ACE Tool 029 -- ace.asm DefIQUNW/DefIPShift. Jim Merritt (JAM), Dave Lyons (DAL). (C) Apple 1988,1990. occ. 1.

## ALGORITHM (language-neutral)
The adaptive backbone of an ADPCM codec, two cooperating tables:
  (A) the STEP LADDER (IQUNW): a monotonically increasing array of quantization step sizes -- ACE uses 43 entries {0(implicit),3,4,5,6,7,8,9,10,11,12,13,15,16,18,20,22,24,26,29,32,35,39,43,47,52,57,63,69,76,84,92,102,112,123,135,149,164,180,198,218,240,264}. The ratio between consecutive entries is ~1.10 (a near-geometric / pseudo-logarithmic ladder), so the same NumBits-1 magnitude bits span a wide dynamic range with constant relative precision.
  (B) the INDEX-MOVEMENT rule (IPShift): a small table mapping the just-decoded magnitude code -> a signed step to add to IPoint. ACE: 3-bit codes move {-1,-1,2,5}, 4-bit codes move {-1,-1,-1,-1,2,4,6,8}. Small magnitudes (quiet) RETREAT down the ladder (finer steps); large magnitudes (transient) ADVANCE up (coarser steps, more headroom). The movement is applied every sample and clamped to [1, ladderMax].
The DefIPShift block is self-describing: {targetBits, start-item-3bit, count-3bit, start-item-4bit, count-4bit, then the two value runs} -- a parameterized header so a different bit-width plugs in without code change.

## DATA MODEL
- IQUNW: word array, [0]=count, [1..]=step sizes; ladderMax = count (=42 usable here).
- IPShift: header {4 control words} + a 3-bit run + a 4-bit run of signed movement values.
- IPoint: current ladder index, the persistent per-stream adaptation state.
- the table-gen macros derive IDelt=ladder[i], IDeltH=ladder/2, IDeltQ=ladder/4, IDeltX=ladder/8 (4-bit) or /16 (3-bit) -- the successive-approximation fractions of the current step.

## INVARIANTS
- the ladder MUST be shared bit-identically by encoder and decoder (it is baked into both as the same data) -- a mismatch desyncs the stream.
- IPoint clamp [1,ladderMax]: never index 0 (reserved) or past the top.
- movement is a function ONLY of the transmitted code (backward-adaptive) -- no side channel.
- the IPShift header's {start,count} fields select the active run by NumBits so one table serves 3- and 4-bit modes.
- the ladder is APPROXIMATELY geometric, not exactly -- it is hand-tuned for speech/sound fidelity (the release notes call the fidelity 'increased drastically'), so it is DATA to be reused as-is, not a formula to regenerate.

## EVIDENCE
- the same 43-value sequence appears in BOTH StDefIQU (the runtime default) AND inside every IDelt*/IDeltX* table-gen macro's &cc ladder -- redundant encoding proves it is the canonical fidelity table.
- the movement signs {neg for small, pos for large} are the textbook ADPCM step-adaptation rule, confirming the model.

## PROVENANCE
GS/OS 6.0.1 ACE Tool 029 -- Jim Merritt (JAM) + Dave Lyons (DAL); (C) Apple 1988,1990. MODE-S owned-redrawn. occ. 1.
