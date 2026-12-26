        machine 65816
        pea #<$01A600

; ORCA register-width emit pseudos used throughout GS/OS SCSI sources.
        shortmx
        longmx

; Backslash continuation may precede a column comment; indentation on the next
; physical line is source layout and must not become a logical trailing comment.
continuation_hi equ 20
continuation_lo equ 6
continuation_value equ continuation_hi\        ; continued subtraction
        -continuation_lo
        if continuation_value = 14 goto .continuation_ok
        aerror 'Indented backslash continuation was discarded'
.continuation_ok anop

; Bare word operators are native ORCA syntax, not an optional extension.
word_op_value equ 128
        if (word_op_value = 0) or (word_op_value = 128) or (word_op_value = 192) goto .word_or_ok
        aerror 'ORCA bare OR chain evaluated incorrectly'
.word_or_ok anop
        if word_op_value = 64 or word_op_value = 128 goto .word_precedence_ok
        aerror 'ORCA word OR precedence is below comparison'
.word_precedence_ok anop
        if (word_op_value = 128) and (14 MOD 4 = 2) goto .word_and_ok
        aerror 'ORCA word AND precedence is below comparison'
.word_and_ok anop
        if (14 MOD 4) = 2 goto .word_mod_ok
        aerror 'ORCA bare MOD evaluated incorrectly'
.word_mod_ok anop

; ORCA decrementing records allocate each field before the current downward
; offset. This is the idiom used for direct-page layouts based at $100.
Downward record $100,decrement
down_long ds.l 1
down_word ds.w 1
        endr
        if Downward.down_long = $FC goto .down_long_ok
        aerror 'RECORD DECREMENT long offset is incorrect'
.down_long_ok anop
        if Downward.down_word = $FA goto .down_word_ok
        aerror 'RECORD DECREMENT word offset is incorrect'
.down_word_ok anop

; A following RECORD or PROC implicitly closes an ORCA record declaration.
ImplicitOne record 0
first_member dc.w 0
ImplicitTwo record 0
second_member dc.l 0
ImplicitCode proc
implicit_target nop
        brl implicit_target
        if ImplicitOne.first_member = 0 goto .implicit_one_ok
        aerror 'Adjacent RECORD did not close its predecessor'
.implicit_one_ok anop
        if ImplicitTwo.second_member = 0 goto .implicit_two_ok
        aerror 'Implicitly closed RECORD field is incorrect'
.implicit_two_ok anop
        endp

; GS/OS includes generic structure offsets, then intentionally specializes
; them with DSECT layouts.  The DSECT definition must replace the EQU value.
;
; Ledger ASM-33.  These assertions had never been EVALUATED: `IF cond GOTO label`
; did not branch, so every aerror below ran unconditionally, and AERROR itself
; printed `Error at line N` and exited 0.  With both fixed, the layout assertion
; failed -- and it was the fixture that was wrong, not the assembler.  It
; declared its members with bare `word`/`long`, which are not ORCA storage
; directives: in Apple's own sources (StdFile/GlobalEqu.aii) they are MACROS
; that expand to `&lab equ DummyPC` + `DummyPC SET DummyPC+n`, which is why
; asmiigs reserves nothing for a bare one and all three members landed on
; offset 0.  ORCA's storage directive is `ds`, so use it, and make the overlay
; test DISCRIMINATING: the pre-DSECT value is 99, so `vcr_name` can only read 2
; if the DSECT really did replace it.
vcr_name equ 99
        dsect 0
vcr_id  ds 2
vcr_name ds 4
vcr_status ds 2

        if vcr_id = 0 goto .base_ok
        aerror 'DSECT base offset is incorrect'
.base_ok anop
        if vcr_name = 2 goto .overlay_ok
        aerror 'DSECT did not overlay generic EQU'
.overlay_ok anop
        if vcr_status = 6 goto .layout_ok
        aerror 'DSECT layout offset is incorrect'
.layout_ok anop

; File-level storage between ENDP and the following PROC is global in ORCA/M.
; It must not inherit the preceding procedure segment's private scope.
GlobalsOwner proc
        rtl
        endp

shared_state ds 2

; ORCA also permits constants between adjacent PROC declarations.  A source
; reader sees them after the preceding procedure, while the following PROC
; consumes them as ordinary bare constants.  Rosetta keeps a one-time bare
; fallback as well as the authoritative per-PROC spelling so this streaming
; ambiguity is deterministic without merging reused scratch EQU names.
between_proc_opcode equ $6B

BoundaryConsumer proc
        lda #between_proc_opcode
        if between_proc_opcode = $6B goto .boundary_ok
        aerror 'EQU between PROC declarations was not visible'
.boundary_ok anop
        rtl
        endp

; A Record Export body is real data: each member is a LABEL at its own address,
; reachable by the qualified `Record.member` spelling and -- when no bare symbol
; of that name already exists -- by the bare spelling too.
;
; Ledger ASM-33 / ASM-40.  This block previously asserted `data_cell = 3`, i.e.
; that the record body REPLACES a pre-existing generic EQU of the same name.  It
; never ran (see the DSECT note above), and the claim is unverified: asmiigs
; keeps the first definition, so the bare name stays 10 while the qualified name
; gives the member's address.  Whether ORCA/M overlays instead is an open
; question in the ledger (ASM-40) and needs the ORCA manual or a licensed build
; to settle -- so this asserts what is checkable without one: the qualified
; member resolves to its address, the SECOND (unshadowed) member's bare name
; resolves to the same place, and the two agree.  A regression in record member
; addressing fails here; the overlay question stays filed, not quietly answered.
data_cell equ 10
ExportedData record export
data_cell ds 2
other_cell ds 4
        endr

        if data_cell = 10 goto .data_first_def_ok
        aerror 'a pre-existing EQU no longer wins over a Record Export member'
.data_first_def_ok anop
; Ledger ASM-40, closed.  The BARE spelling of a Record Export member used to
; disagree with the qualified one -- `other_cell` read 6 where
; `ExportedData.other_cell` was $14 -- because the bare alias was defined only
; when absent and so kept its PASS 1 value while the qualified name tracked the
; settled layout.  Now asserted, since only one of the two can be right and it
; is the qualified one.
        if other_cell = ExportedData.other_cell goto .bare_agrees
        aerror 'the bare spelling of a Record Export member disagrees with the qualified one'
.bare_agrees anop
        if ExportedData.other_cell = ExportedData.data_cell+2 goto .data_layout_ok
        aerror 'Record Export member layout is incorrect'
.data_layout_ok anop

; '$' is legal inside an ORCA identifier and is not a hex-literal boundary.
@cmd_$800A dc.b $0A
        lda #@cmd_$800A
        lda #^@cmd_$800A

GlobalsUser proc
move_bank equ $E12000
done    nop
        mvn move_bank,move_bank
        lda shared_state
        rtl
        endp

SectionReuse section
SectionProc1 proc
done    nop
        rts
        endp
SectionProc2 proc
done    nop
        rts
        endp

; The open-code `AIF C:name,.past` guard that stood here moved to
; orca_open_aif.s (ledger ASM-191): AIF is an ORCA/M and APW directive, and
; this file reads as MPW IIGS (PROC, IF ... GOTO), where AIF is an error.

; Dot and underscore locals are PROC-scoped, even when generated procedures
; sharing one segment reuse their scratch spellings.
LocalNames1 proc
.nobug nop
_1      bra .nobug
        bra _1
        endp
LocalNames2 proc
.nobug nop
_1      bra .nobug
        bra _1
        endp

; A digit-leading @ token is ambiguous with ORCA's octal notation.  A label in
; the active outer scope wins; an otherwise-unbound token remains an octal
; constant.  This must work without a hidden environment switch.
NumericAtLocal proc
        bra @10
        nop
@10     nop
        if @77 = 63 goto .octal_ok
        aerror '@77 stopped behaving as an octal literal'
.octal_ok
        rtl
        endp

First   proc
mem_needed equ $FE
        rtl
        endp

Second  proc
work    equ 234
mem_needed equ work
list    equ mem_needed+2

        nop
        dsect 3
@handle long
@pointer long
@next   lda <@handle
        sta <list
        rtl
        endp
