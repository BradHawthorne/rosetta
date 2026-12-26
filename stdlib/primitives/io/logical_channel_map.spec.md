# prim.io.logical_channel_map - CANONICAL SPEC (structural / logical<->physical resource indirection)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Bind a small set of LOGICAL resources (here: 16 sound 'generators') to a larger set of PHYSICAL hardware units (here: 32 DOC oscillators, paired) through a triad of static translation tables, so application code names only logical units and the hardware layout can change without touching callers:

- FORWARD (logical -> physical): a byte table indexed by logical number giving the FIRST physical unit of that logical's group. The physical assignment is deliberately INTERLEAVED/STRIDED (not 0,1,2,... but a bit-permuted order) so adjacent logical units map to physically-separated hardware -- here so paired oscillators that form one voice are the right stereo/swap partners and so the firmware-reserved physical units land at the top. (Osctable: gen 0->osc0, gen1->osc$10, gen2->osc8, ...)
- REVERSE (physical -> logical): a byte table indexed by physical unit giving its owning logical number, used at interrupt time when the HARDWARE reports which physical unit fired and the handler must find the logical owner. (Gentable: osc0/1->gen0, osc2/3->gen8, ...) The forward and reverse tables are CONSISTENT inverses over the group structure.
- RECORD-OFFSET (logical -> state): a byte table indexed by logical number giving the BYTE OFFSET of that logical's control record (GCB) within the per-application work area, so the per-voice state block is reached by one indexed load rather than a multiply. (gcb_xlate: gen N -> genN_gcb offset, each stride = sizeof(GCB).)

PHYSICAL UNITS ARE GROUPED: each logical unit owns a CONTIGUOUS group of physical units (here a PAIR: even=primary, odd=partner/swap), so the forward table gives the group base and `+1` reaches the partner; the reverse table maps both members of a group to the same logical owner.

## DATA MODEL
- forward table: logicalCount entries, each = base physical index of the group (byte).
- reverse table: physicalCount entries, each = owning logical index (byte); both members of a group share a value.
- record-offset table: logicalCount entries, each = byte offset of the logical's state record (stride = record size).
- the group size (here 2) is implicit in the table construction; the top of the physical space is reserved (here osc 30-31 = firmware/Apple-reserved, handled specially at IRQ demux).

## INVARIANTS
- TABLES ARE CONSISTENT INVERSES: reverse[forward[L]] == L and reverse[forward[L]+k] == L for every k in the group; a typo in either table silently routes a voice to the wrong state.
- LOGICAL NUMBER IS THE PUBLIC NAME: callers pass logical numbers only; the physical layout (the interleave) is private and changeable -- the whole point of the indirection. (The source even notes 'If the generator numbering ever changes this call will have to change' at the ONE place StartPlaying assumes order -- flagging the invariant.)
- RECORD OFFSET IS A TABLE, NOT A MULTIPLY: the per-logical state is reached via the offset table (a load) not `L * sizeof`, so the record stride can carry padding/alignment without arithmetic at every site.
- GROUP PAIRING IS STRUCTURAL: the +1 partner relationship (even/odd oscillator of a voice) is assumed throughout the voice engine; the forward table always yields the EVEN (base) member.
- RESERVED TAIL: the highest physical units are reserved; the reverse map / IRQ demux must special-case them (route to a reserved handler, not a logical owner).

## EVIDENCE
Osctable (tables.aii) = DC.B $00,$10,$08,$18,$04,$14,... (the bit-reversed interleave of 16 group bases). Gentable = DC.B $00,$00,$08,$08,... (each pair -> its generator). gcb_xlate = DC.B gen0_gcb,gen1_gcb,... (the GCB DSect offsets). WhichVol/SetVolume `lda OscTable,x`; fsynth_irq `lda gentable,x / ... / lda gcb_xlate,x`; set_gcb/Gen_stat/StopSound all index gcb_xlate. StartPlaying's comment 'If the generator numbering ever changes this call will have to change' is the source-grounded statement of the public-name invariant.

## PROVENANCE
GS/OS 6.0.1 Sound Tool Set v3.0 tables.aii (Osctable/Gentable/gcb_xlate) - Mike Askins, Steven Glass (Jun-1988); (c) Apple 1985-1991. occ. 1 (used pervasively). Behavior understanding; no Apple code copied. Each individual lookup occ-bumps bounded_table_lookup; sibling of indirect_param_remap.

## IMPL (LAYER 2)

; ===== prim.io.logical_channel_map - logical<->physical resource indirection triad =====
; OWNED, RE-AUTHORED. Re-drawing of the Sound Osctable/Gentable/gcb_xlate idiom.
; Three consistent static byte tables: FORWARD (logical->physical group base),
; REVERSE (physical->logical owner), RECORD-OFFSET (logical->state-record offset).
;
; Forward: physical base of logical L's group (groups are contiguous; +1 = partner).
        MACRO
&lab    _MapLogToPhys &fwdtbl   ; X = logical#  ->  A = physical base of its group
&lab    lda   &fwdtbl,x
        MEND
; Reverse: owning logical of a physical unit (both group members share it).
        MACRO
&lab    _MapPhysToLog &revtbl   ; X = physical#  ->  A = owning logical#
&lab    lda   &revtbl,x
        MEND
; Record offset: state record of logical L (stride carried IN the table).
        MACRO
&lab    _MapLogToRecord &offtbl ; X = logical#  ->  A = byte offset of its state record
&lab    lda   &offtbl,x
        MEND
; NOTE: each is a bounded_table_lookup instance (caller bounds the logical/physical#
; before indexing). The VALUE here is the consistent forward/reverse INVERSE pair +
; the record-offset-as-table; the tables themselves are generated from the group layout.
