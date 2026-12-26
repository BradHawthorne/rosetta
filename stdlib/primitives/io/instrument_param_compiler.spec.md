# prim.io.instrument_param_compiler - CANONICAL SPEC (manager / declarative-record -> runtime-control-block compiler)

TAGS: {level: manager, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Translate a caller-supplied DECLARATIVE instrument record (editor-authored: envelope breakpoints, per-oscillator tuning, wave addresses, velocity sensitivity, pitch-bend depth) into an internal RUNTIME control block (OCB) the voice engine consumes with zero per-note arithmetic, by COMPILING the fields: scaling rate/level bytes into the engine's level format, RESOLVING small selector indices into actual TABLE ADDRESSES (velocity-gain divide routine, pitch-bend multiply routine, keyboard-decay table) so the hot path does an indirect call/load not a branch, and EXPANDING the per-key oscillator records into the engine's wave-list layout. The declarative record stays the public ABI; the OCB is private and may change.

COMPILE STEPS (DefineInst):
1. range-check instrument number; index the OCB by (number * stride) + base (mul320 LUT).
2. copy+transform ENVELOPE bytes into the segment list (level bytes in the high-significant position the engine reads).
3. RESOLVE selectors to addresses: vel-sens -> VGtbl routine addr; pitch-bend -> PBtbl routine addr; per-key decay -> ND_Tbl base. Stored in the OCB so note-on self-modifies a JMP/load with them.
4. EXPAND oscillator records into the A/B wave-list: {topkey, doc-address, size, control, pitch, volume, detune} so VoiceInit scans by key and streams the pair.

## DATA MODEL
- INPUT (public ABI): the Instrument Record (envelope sub-record + N oscillator sub-records), fixed offsets, documented ranges.
- OUTPUT (private): the OCB (segment list + resolved-address slots + A/B wave-lists).
- side tables: mul-by-stride LUT; the three selector->address tables.

## INVARIANTS
- the DECLARATIVE record is the FROZEN contract; the OCB is regenerable and must not leak into the public surface.
- selector->address resolution happens ONCE at define time -> the hot path pays no dispatch cost.
- a define that errors mid-copy leaves a partial OCB (documented) -> caller redefines; the started/awake+range guard prevents playing a half-compiled instrument.
- the instrument-index multiply is a TABLE (mul320), not runtime multiply -- bounded small N.

## EVIDENCE
DefineInst: range #16, asl/tax/lda mul320,x/clc/adc #OCB then jsr Copy_Inst. NoteOn consumes resolved slots: sta Vgvec+1 (self-modify vel-gain addr), sta NDA1+1 (decay table addr), PBaddr copy. OCB field map in ns.equ (_vs/_pbend/_pbflag/_decaykbd = resolved-address slots).

## PROVENANCE
MIDI Synth Tool Set (#$23 / Tool035), GS/OS 6.0.1 -- engine + tool calls by the MIDISynth team; dated fixes by Dave Lyons (DAL) 24-Oct-91 / 20-Oct-91 / 10-Oct-91 / 5-Feb-92. Apple Computer 1990-92. Files: MIDISynth.aii, NoteOn.aii, NoteOff.aii, Update.aii, Buffer.aii, Midi.Driver.aii, Midi.Control.aii, Tables.aii, ToolCalls.aii, ns.equ, Note.Macros. (occ. 1; kindred: prim.io.metadata_xlate)
