;-----------------------------------------------------------
; call_memlock.macros.asm - primitive: counted memory-lock bracket across a call
; Part of the Rosetta Primitive Library (stdlib/primitives/)
;
; OWNED, RE-AUTHORED IP. Re-drawing of the GS/OS System Call Manager
; force_lock/force_unlock counted bracket, recognized during a MODE-S
; distillation of the GS/OS 6.0.1 SCM (gsos.os). NOT a byte-copy.
;
; CANONICAL PRIMITIVE: prim.system.call_memlock
; TAGS: {level: kernel, form: asm}
;
; ===== CANONICAL SPEC (LAYER 1 - language-neutral) =====
;   ALGORITHM:  During an OS call, prevent the memory manager from relocating the
;     blocks the call works with by wrapping the call body in a FORCE-LOCK /
;     FORCE-UNLOCK pair governed by a COUNT (nested locks do not prematurely
;     unlock). FORCE-LOCK: increment a lock count; on the 0->1 transition, lock
;     all OS-managed memory. FORCE-UNLOCK: decrement; on the 1->0 transition,
;     unlock. A compile-time switch (do_force_lock) elides the pair. The bracket
;     surrounds the relocatable-sensitive call body, not the whole front door.
;   DATA MODEL:  lock_count (16-bit) >0 => OS memory force-locked; the build flag.
;   INVARIANTS:  BALANCED (every lock matched by one unlock; count returns to its
;     entry value). COUNTED nesting (lock once on 0->1, unlock only on final 1->0;
;     locked iff count non-zero). MINIMAL bracket (the d11/d15 placement fix).
;   EVIDENCE:  SCM do_force_lock equate, force_lock/force_unlock, the dated
;     placement notes (6/19/91 d11, 8/31/91 d15), 'locked iff count non-zero'.
;   PROVENANCE: GS/OS 6.0.1 SCM - Greg Branche (GAB, lock placement), the SCuM team
;     (Askins/Jatczynski/Atsatt/Farrier/Lyons). (c) Apple 1987-93. occ. many. MODE-S.
;
; SIGNATURE: inc lock_count / cmp #1 / on 0->1 lock-all; dec / on 1->0 unlock-all;
;   build flag elides the bracket at assembly time.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _ForceLock - counted lock prologue (lock-all on the 0->1 transition)
; INPUT MACRO: &flag = build switch (1=active; 0 elides at assembly time)
; INPUT: lock_count global; OUTPUT: none. CLOBBERS: A,P
;-----------------------------------------------------------
        MACRO
&lab    _ForceLock &flag
&lab    anop
        aif '&flag'=0,.skip
        lda lock_count
        ina
        sta lock_count
        cmp #1                  ; 0->1 transition?
        bne .done
        jsl mm_lock_all_os      ; lock all OS-managed memory exactly once
.skip   anop
.done   anop
        MEND

;-----------------------------------------------------------
; _ForceUnlock - counted unlock epilogue (unlock-all on the 1->0 transition)
;-----------------------------------------------------------
        MACRO
&lab    _ForceUnlock &flag
&lab    anop
        aif '&flag'=0,.skip
        lda lock_count
        dea
        sta lock_count
        bne .done               ; still nested -> stay locked
        jsl mm_unlock_all_os    ; final 1->0 -> unlock
.skip   anop
.done   anop
        MEND
