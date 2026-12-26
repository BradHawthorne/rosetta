# prim.system.dp_code_template_relocate -- CANONICAL SPEC (copy a static code-fragment image onto a fresh direct page, then patch its embedded addresses at install)

**CANONICAL PRIMITIVE:** prim.system.dp_code_template_relocate
**TAGS:** {level: structural, form: spec-only}  DOMAIN: system/

> MODE-S distillation of the GS/OS 6.0.1 MIDI Tool Set startup (midi.main.aii MidiStartUp + the dp_code image; equ.aii DP1 self-mod fragments). Owned-redrawn. The pattern by which a toolset instantiates small self-modified code routines onto a per-instance direct page. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

Some routines MUST live on the direct page: they are called at FIXED DP offsets by the //gs interrupt handler, by drivers (via the BufDispatcher JML at DP offset 1), and for speed. But the DP is allocated per-StartUp, so the routines' embedded addresses are not known until then. The pattern:
1. ASSEMBLE the routines as a DATA IMAGE (dp_code): the interrupt glue, the timer-IRQ glue (with a BRA that will be patched poll/no-poll), the MVP-with-modifiable-banks, the ProDOS-call-with-embedded-args, the BufDispatcher JML -- all with PLACEHOLDER operands ($FFFF/$FFFFFF). The equ.aii DSect names each patchable field by DP offset.
2. At StartUp, allocate the DP, then COPY the dp_code image word-by-word onto it (the codeloop).
3. PATCH the embedded operands with the now-known runtime values: write the actual DP address into MidiZP1/MidiZP1b/MidiZP2 (the `lda #DP` immediates inside the glue), the actual poll/no-poll BRA bytes into the timer glue, the PollInputAddr/PollInputAddr2, the OtherOscVec (the displaced DOC-IRQ vector), the MVPaddr (the absolute-1 of the MVP for read/write to call). Build the MidiInputPoll JML vector byte-by-byte ($A9/$5C with a pollingerr BRK sentinel when no driver).
4. The copied code is then live at fixed DP offsets and re-patched (e.g. poll vs no-poll BRA) as input is enabled/disabled.

## DATA MODEL

- dp_code: the static image (assembled as DC.B/instructions, with $FF placeholders).
- the DSect-named patch fields: MidiZP1/MidiZP2/PollInputAddr/OtherOscVec/MVPaddr/DriverHandler/etc. (each a DP offset).
- the reserved-byte-at-offset-0 + the MidiBufJml at offset 1 (a fragile fixed layout the driver depends on).

## INVARIANTS

- the image's embedded operands are PLACEHOLDERS until patched; the routine is NOT runnable as-assembled, only after copy+patch.
- the DP layout is FIXED + fragile: MidiBufJml MUST be at offset 1 (the driver's PEA $XX00/PHD/RTL lands there); a CheckSize assert keeps the toolset's fragments under $80 (offsets $80-$FF reserved for the driver).
- a code field that is later RE-patched (the poll/no-poll BRA in the timer glue) is a runtime mode switch, not a one-time install -- the same template supports both states by a single patched branch.
- the relocate is per-StartUp re-instantiable: each StartUp copies a fresh image + patches the new DP, so the toolset can be shut down + restarted cleanly.

## EVIDENCE

MidiStartUp codeloop copies dp_code onto the DP; then patches MidiZP1/MidiZP1b/MidiZP2, PollInputAddr/PollInputAddr2, OtherOscVec (from _SetUserSoundIRQV's displaced vector), MVPaddr, and builds MidiInputPoll byte-by-byte. The equ.aii DP1 DSect documents every patchable field with its placeholder comment (`lda #XXXX`, `jml XXXXXX`). The 'IMPORTANT NOTE' that MidiBufJml must be at offset 1 + the CheckSize asserts are the fragile-layout invariants. begininput/endinput/UnloadDriver re-patch the poll/no-poll BRA + the MidiInputPoll first byte ($A9 LDA vs $6B RTL) as a runtime mode switch.

## PROVENANCE

GS/OS 6.0.1 MIDI Tool Set midi.main.aii + midi.equ.aii -- Don Marsh (DM 1987). occ.1. MODE-S; no Apple code copied. Cross-ref prim.system.smc_jml_vector_table + prim.system.timing_critical_codegen (the self-mod siblings, occ-bumps). Folds the MVPinst modified-MVP used by read/write.

## IMPL (LAYER 2) -- ON DEMAND

c/asm: a dp_template_install(image, patch_list, dp_addr) that copies a code image to a DP and applies a list of (offset, value) patches -- the per-instance self-modified-DP-code installer. The runtime-re-patch of a single branch (poll/no-poll) is the mode-switch sub-pattern.
