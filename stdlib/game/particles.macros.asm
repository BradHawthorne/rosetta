;-----------------------------------------------------------
; particles.macros.asm - Simple Particle System Macros
; Part of the Rosetta Standard Library
;
; Provides a lightweight particle system for visual effects
; like explosions, sparks, smoke, and trails.
;-----------------------------------------------------------

;-----------------------------------------------------------
; PARTICLE STRUCTURE
;
;   +0: X position (16.8 fixed point)
;   +4: Y position (16.8 fixed point)
;   +8: X velocity (8.8 fixed point)
;  +10: Y velocity (8.8 fixed point)
;  +12: Life (frames remaining, 0=dead)
;  +14: Max life (initial life value)
;  +16: Color (palette index)
;  +18: Size (1-4 pixels)
;  +20: Flags (bit 0=active, bit 1=gravity)
;-----------------------------------------------------------

PART_X          equ 0
PART_Y          equ 4
PART_VX         equ 8
PART_VY         equ 10
PART_LIFE       equ 12
PART_MAXLIFE    equ 14
PART_COLOR      equ 16
PART_SIZE       equ 18
PART_FLAGS      equ 20
PART_SIZE_      equ 22          ; Structure size

PARTF_ACTIVE    equ $0001
PARTF_GRAVITY   equ $0002
PARTF_FADE      equ $0004       ; Fade color over lifetime
PARTF_SHRINK    equ $0008       ; Shrink size over lifetime

;-----------------------------------------------------------
; PARTICLE SYSTEM STRUCTURE
;
;   +0: Particle array pointer (long)
;   +4: Max particles (word)
;   +6: Active count (word)
;   +8: Gravity value (8.8 fixed point)
;  +10: Spawn callback (long, optional)
;-----------------------------------------------------------

PSYS_PARTICLES  equ 0
PSYS_MAXPART    equ 4
PSYS_ACTIVE     equ 6
PSYS_GRAVITY    equ 8
PSYS_SPAWNCB    equ 10
PSYS_SIZE       equ 14

;-----------------------------------------------------------
; _ParticleSystemInit - Initialize particle system
;
; INPUT:
;   &psys = particle system structure
;   &particles = particle array pointer
;   &max = maximum particles
;-----------------------------------------------------------
        MACRO
&lab    _ParticleSystemInit &psys,&particles,&max
&lab    lda #<&particles
        sta &psys+PSYS_PARTICLES
        lda #>&particles
        sta &psys+PSYS_PARTICLES+2
        lda #&max
        sta &psys+PSYS_MAXPART
        stz &psys+PSYS_ACTIVE
        lda #$0040              ; Default gravity (0.25)
        sta &psys+PSYS_GRAVITY
        stz &psys+PSYS_SPAWNCB
        stz &psys+PSYS_SPAWNCB+2
        ; Clear all particles
        ldx #0
        lda #<&particles
        sta @psi_ptr
        lda #>&particles
        sta @psi_ptr+2
@psi_clr
        cpx #&max
        bcs @psi_done
        lda #0
        ldy #PART_FLAGS
        sta (@psi_ptr),y        ; Clear active flag
        lda @psi_ptr
        clc
        adc #PART_SIZE_
        sta @psi_ptr
        bcc @psi_nc
        inc @psi_ptr+2
@psi_nc inx
        bra @psi_clr
@psi_done
        bra @psi_exit
@psi_ptr ds 4
@psi_exit
        MEND

;-----------------------------------------------------------
; _ParticleSpawn - Spawn a new particle
;
; INPUT:
;   &psys = particle system
;   &x = X position (16-bit)
;   &y = Y position (16-bit)
;   &vx = X velocity (8.8 signed)
;   &vy = Y velocity (8.8 signed)
;   &life = lifetime in frames
;   &color = color index
;   &size = size (1-4)
;   &flags = flags
;
; OUTPUT:
;   A = particle index (or -1 if full)
;-----------------------------------------------------------
        MACRO
&lab    _ParticleSpawn &psys,&x,&y,&vx,&vy,&life,&color,&size,&flags
&lab    ; Find free particle
        lda &psys+PSYS_PARTICLES
        sta @ps_ptr
        lda &psys+PSYS_PARTICLES+2
        sta @ps_ptr+2
        ldx #0
@ps_find
        cpx &psys+PSYS_MAXPART
        bcs @ps_full
        ldy #PART_FLAGS
        lda (@ps_ptr),y
        and #PARTF_ACTIVE
        beq @ps_found
        ; Next particle
        lda @ps_ptr
        clc
        adc #PART_SIZE_
        sta @ps_ptr
        bcc @ps_nnc
        inc @ps_ptr+2
@ps_nnc inx
        bra @ps_find
@ps_found
        ; Initialize particle
        stx @ps_idx
        ldy #PART_X
        lda #&x
        sta (@ps_ptr),y
        iny
        iny
        lda #0                  ; Fractional part
        sta (@ps_ptr),y
        ldy #PART_Y
        lda #&y
        sta (@ps_ptr),y
        iny
        iny
        lda #0
        sta (@ps_ptr),y
        ldy #PART_VX
        lda #&vx
        sta (@ps_ptr),y
        ldy #PART_VY
        lda #&vy
        sta (@ps_ptr),y
        ldy #PART_LIFE
        lda #&life
        sta (@ps_ptr),y
        ldy #PART_MAXLIFE
        sta (@ps_ptr),y
        ldy #PART_COLOR
        lda #&color
        sta (@ps_ptr),y
        ldy #PART_SIZE
        lda #&size
        sta (@ps_ptr),y
        ldy #PART_FLAGS
        lda #&flags
        ora #PARTF_ACTIVE
        sta (@ps_ptr),y
        ; Increment active count
        inc &psys+PSYS_ACTIVE
        lda @ps_idx
        bra @ps_done
@ps_full
        lda #$FFFF              ; Return -1
@ps_done
        bra @ps_exit
@ps_ptr ds 4
@ps_idx ds 2
@ps_exit
        MEND

;-----------------------------------------------------------
; _ParticleUpdate - Update all particles
;
; INPUT:
;   &psys = particle system
;
; Updates positions, applies gravity, decrements life.
;-----------------------------------------------------------
        MACRO
&lab    _ParticleUpdate &psys
&lab    lda &psys+PSYS_PARTICLES
        sta @pu_ptr
        lda &psys+PSYS_PARTICLES+2
        sta @pu_ptr+2
        ldx #0
@pu_lp  cpx &psys+PSYS_MAXPART
        bcs @pu_done
        phx
        ; Check if active
        ldy #PART_FLAGS
        lda (@pu_ptr),y
        and #PARTF_ACTIVE
        beq @pu_next
        ; Decrement life
        ldy #PART_LIFE
        lda (@pu_ptr),y
        dec a
        sta (@pu_ptr),y
        bne @pu_alive
        ; Particle died
        ldy #PART_FLAGS
        lda #0
        sta (@pu_ptr),y
        dec &psys+PSYS_ACTIVE
        bra @pu_next
@pu_alive
        ; Apply gravity if flagged
        ldy #PART_FLAGS
        lda (@pu_ptr),y
        and #PARTF_GRAVITY
        beq @pu_nograv
        ldy #PART_VY
        lda (@pu_ptr),y
        clc
        adc &psys+PSYS_GRAVITY
        sta (@pu_ptr),y
@pu_nograv
        ; Update X position: x += vx
        ldy #PART_VX
        lda (@pu_ptr),y
        sta @pu_vel
        ; Sign extend velocity for 32-bit add
        bpl @pu_xpos
        lda #$FFFF
        bra @pu_xext
@pu_xpos
        lda #0
@pu_xext
        sta @pu_velh
        ldy #PART_X
        lda (@pu_ptr),y
        clc
        adc @pu_vel
        sta (@pu_ptr),y
        iny
        iny
        lda (@pu_ptr),y
        adc @pu_velh
        sta (@pu_ptr),y
        ; Update Y position: y += vy
        ldy #PART_VY
        lda (@pu_ptr),y
        sta @pu_vel
        bpl @pu_ypos
        lda #$FFFF
        bra @pu_yext
@pu_ypos
        lda #0
@pu_yext
        sta @pu_velh
        ldy #PART_Y
        lda (@pu_ptr),y
        clc
        adc @pu_vel
        sta (@pu_ptr),y
        iny
        iny
        lda (@pu_ptr),y
        adc @pu_velh
        sta (@pu_ptr),y
@pu_next
        ; Advance to next particle
        lda @pu_ptr
        clc
        adc #PART_SIZE_
        sta @pu_ptr
        bcc @pu_nnc
        inc @pu_ptr+2
@pu_nnc plx
        inx
        bra @pu_lp
@pu_done
        bra @pu_exit
@pu_ptr ds 4
@pu_vel ds 2
@pu_velh ds 2
@pu_exit
        MEND

;-----------------------------------------------------------
; _ParticleGetActive - Get active particle count
;
; INPUT:
;   &psys = particle system
;
; OUTPUT:
;   A = number of active particles
;-----------------------------------------------------------
        MACRO
&lab    _ParticleGetActive &psys
&lab    lda &psys+PSYS_ACTIVE
        MEND

;-----------------------------------------------------------
; _ParticleClearAll - Kill all particles
;
; INPUT:
;   &psys = particle system
;-----------------------------------------------------------
        MACRO
&lab    _ParticleClearAll &psys
&lab    lda &psys+PSYS_PARTICLES
        sta @pca_ptr
        lda &psys+PSYS_PARTICLES+2
        sta @pca_ptr+2
        ldx #0
@pca_lp cpx &psys+PSYS_MAXPART
        bcs @pca_done
        ldy #PART_FLAGS
        lda #0
        sta (@pca_ptr),y
        lda @pca_ptr
        clc
        adc #PART_SIZE_
        sta @pca_ptr
        bcc @pca_nc
        inc @pca_ptr+2
@pca_nc inx
        bra @pca_lp
@pca_done
        stz &psys+PSYS_ACTIVE
        bra @pca_exit
@pca_ptr ds 4
@pca_exit
        MEND

;-----------------------------------------------------------
; EFFECT HELPERS
;-----------------------------------------------------------

;-----------------------------------------------------------
; _ParticleBurst - Spawn burst of particles
;
; INPUT:
;   &psys = particle system
;   &x = center X
;   &y = center Y
;   &count = number of particles
;   &speed = max speed (8.8)
;   &life = lifetime
;   &color = color
;
; Spawns particles in random directions.
;-----------------------------------------------------------
        MACRO
&lab    _ParticleBurst &psys,&x,&y,&count,&speed,&life,&color
&lab    ldx #&count
@pb_lp  phx
        ; Random velocity
        _Rand16XOR
        and #$00FF              ; 0-255
        sec
        sbc #128                ; -128 to 127
        ; Scale by speed
        sta @pb_vx
        _Rand16XOR
        and #$00FF
        sec
        sbc #128
        sta @pb_vy
        ; Spawn particle
        _ParticleSpawn &psys,&x,&y,@pb_vx,@pb_vy,&life,&color,2,PARTF_GRAVITY
        plx
        dex
        bne @pb_lp
        bra @pb_done
@pb_vx  ds 2
@pb_vy  ds 2
@pb_done
        MEND

;-----------------------------------------------------------
; _ParticleTrail - Spawn trail particle
;
; INPUT:
;   &psys = particle system
;   &x = position X
;   &y = position Y
;   &life = lifetime
;   &color = color
;
; Spawns a single stationary particle (for trails).
;-----------------------------------------------------------
        MACRO
&lab    _ParticleTrail &psys,&x,&y,&life,&color
&lab    _ParticleSpawn &psys,&x,&y,0,0,&life,&color,1,PARTF_FADE
        MEND


