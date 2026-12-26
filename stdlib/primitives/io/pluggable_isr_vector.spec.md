# prim.io.pluggable_isr_vector - CANONICAL SPEC (structural / published app-replaceable interrupt slot)

TAGS: {level: structural, form: asm}  DOMAIN: io/

OWNED - NO APPLE CODE COPIED.

## ALGORITHM (language-neutral)
Expose a documented EXTENSION POINT inside an interrupt path: a per-subsystem indirect slot that an application may REPLACE with its own handler (here: a custom sound 'synthesizer mode' the firmware does not implement), defaulting at power-up to a SAFE stub that fails loudly rather than running uninitialized code, and handing the caller back the PREVIOUS handler on install so handlers can chain or be restored.

The slot is reached BY EXECUTION from inside the interrupt demux (irq_source_demux): when a source's mode byte selects 'user-defined', the demux tail-calls the slot. The slot is an in-place long-jump instruction ($5C JML, the smc_jml_vector_table form) living in the subsystem work area so it is per-application state, not global.

INSTALL (the public set-vector call):
1. Verify the subsystem is started (work area present) else error.
2. READ BACK the current slot target and return it to the caller (the old-vector hand-back), so the app can save+chain or restore it.
3. Write the new target into the slot (the low/high words), and ensure the slot's leading opcode byte is the long-jump opcode (so a freshly-zeroed slot becomes a valid instruction).
There is a parallel MASTER-vector install (set the whole-subsystem IRQ entry) gated the same way -- replacing the entire service routine rather than just the per-source user mode.

DEFAULT STUB (installed at power-up): a routine that does NOT silently swallow the interrupt -- it escalates to a system-failure / error report ('unclaimed interrupt'), because an interrupt reaching the user slot when no user handler was installed means a real misconfiguration. The default is installed BEFORE the peripheral is enabled (hw_codec_reset invariant).

## DATA MODEL
- the slot: a 4-byte in-work-area JML instruction ($5C + 24-bit target); per-application (in the WAP), not global.
- a separate master-IRQ vector (the whole service routine entry).
- the 'mode' byte per source that selects firmware-handled vs user-handled (the demux branch key).
- the default stub address (the safe error escalator).

## INVARIANTS
- SAFE DEFAULT BEFORE ENABLE: the slot is pointed at the error stub at power-up, before any interrupt can fire; an interrupt that reaches an un-installed user slot escalates (SysFail) rather than executing zeros/garbage. (InitDOC installs illmode_error into user_irq_vect; the stub _SysFailMgrs.)
- RETURN THE OLD VECTOR ON INSTALL: the set call hands back the previous target so the app can chain or restore -- the slot is a cooperative extension point, not a one-way clobber. (Suirq stores the old user_irq_vect to the caller's stack before writing the new one.)
- SLOT IS A VALID INSTRUCTION ALWAYS: the leading $5C (JML) opcode is (re)written so the slot is never a half-pointer that executes as garbage (the smc_jml_vector_table consistency invariant); writes are ordered so the slot is never observed mid-update with a stale opcode.
- PER-APPLICATION, NOT GLOBAL: the slot lives in the per-app work area (WAP); a different app gets its own slot, and shutdown discards it -- additive, app-scoped extension.
- GATED ON STARTED: install fails cleanly if the subsystem is not started (no work area) -- you cannot install a handler into a nonexistent slot.
- REACHED FROM IRQ CONTEXT: the slot is tail-called from the interrupt demux in interrupt context; the user handler inherits the demux's work-area DP + processor mode contract and must return compatibly (rtl, state preserved).

## EVIDENCE
Suirq (SOUND.AII) checks wap_installed, reads back user_irq_vect/+2 to the caller's stack ($0B,s/$0D,s), writes the new low/high words, and (8-bit) writes $5C into user_irq (the JML opcode). Smirq is the master-vector parallel (_SetVector of the sound_vect_ref). InitDOC installs illmode_error into asnd_vect + user_irq_vect and writes the $5C user_irq opcode at power-up. illmode_error (StartUP.aii) is the default stub: `pea ...uncsndirq / PushLong #unc_snd_irq / _SysFailMgr` ('Unclaimed Sound Interrupt'). fsynth_irq's serve_gen 'other_mode' path `jsl sram_base+user_irq` is the from-IRQ tail-call into the slot. The 22-Oct-90 DAL note (illmode_error split to its own PROC) confirms the stub is the published default.

## PROVENANCE
GS/OS 6.0.1 Sound Tool Set v3.0 SOUND.AII (Suirq/Smirq/InitDOC) + StartUP.aii (illmode_error/SStartup) - Mike Askins, Steven Glass (Jun-1988), Dave Lyons (illmode_error PROC split 1990); (c) Apple 1985-1991. occ. 1. Behavior understanding; no Apple code copied. The slot mechanism occ-bumps smc_jml_vector_table; the install occ-bumps vector_intercept; tail-called by irq_source_demux.

## IMPL (LAYER 2)

; ===== prim.io.pluggable_isr_vector - published app-replaceable ISR slot =====
; OWNED, RE-AUTHORED. Re-drawing of the Sound Suirq/user_irq slot + illmode_error default.
; A per-app $5C-JML slot (in the work area) the app may replace; defaults to a SAFE
; error stub installed BEFORE the peripheral is enabled; install RETURNS the old target.
;
; INSTALL: gate on started; hand back the old target; write the new target; ensure $5C opcode.
        MACRO
&lab    _SetUserIsr &slot,&newlo,&newhi,&oldout  ; &slot = the in-WAP JML slot
&lab    ; (caller already verified the work area is present)
        lda   &slot+1          ; read back old target low
        sta   &oldout          ;   -> hand to caller for chain/restore
        lda   &slot+2
        sta   &oldout+2
        lda   &newlo           ; install new target
        sta   &slot+1
        lda   &newhi
        sta   &slot+2
        sep   #$20
        lda   #$5C             ; ensure the slot is a valid JML instruction
        sta   &slot
        rep   #$20
        MEND
; DEFAULT STUB (installed at power-up, before enable): escalate, do not swallow.
; e.g.  illmode:  PushLong #unclaimed_msg / _SysFailMgr   (never returns)
; NOTE: the $5C-splice mechanism = smc_jml_vector_table (cross-ref). The NEW content is
; the PUBLISHED-extension contract: safe default + old-vector hand-back + from-IRQ tail-call.
