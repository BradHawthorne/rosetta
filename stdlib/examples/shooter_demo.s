;-----------------------------------------------------------
; shooter_demo.s - Simple Space Shooter Demo
;
; Demonstrates the game development macros working together:
; - State machine for game flow
; - Enhanced input with edge detection
; - Particle effects for explosions
; - Timers for cooldowns and spawning
; - Sprites for player and enemies
;
; To assemble:
;   asmiigs shooter_demo.s -o shooter_demo.omf -I ../
;-----------------------------------------------------------

        MACHINE 65816
        LONGA   ON
        LONGI   ON

;-----------------------------------------------------------
; Include game macros
;-----------------------------------------------------------
        INCLUDE 'util/util.macros.asm'
        INCLUDE 'math/random.macros.asm'
        INCLUDE 'math/fixed16.macros.asm'
        INCLUDE 'hardware/iigs_hw.macros.asm'
        INCLUDE 'graphics/sprites.macros.asm'
        INCLUDE 'game/statemachine.macros.asm'
        INCLUDE 'game/input.macros.asm'
        INCLUDE 'game/particles.macros.asm'
        INCLUDE 'game/timer.macros.asm'

;-----------------------------------------------------------
; Constants
;-----------------------------------------------------------

SCREEN_W        equ 320
SCREEN_H        equ 200

PLAYER_SPEED    equ 3
BULLET_SPEED    equ 6
ENEMY_SPEED     equ 2

MAX_BULLETS     equ 8
MAX_ENEMIES     equ 6
MAX_PARTICLES   equ 32

FIRE_COOLDOWN   equ 8           ; Frames between shots
SPAWN_INTERVAL  equ 90          ; Frames between enemy spawns

;-----------------------------------------------------------
; Main Program
;-----------------------------------------------------------

        PROC    ShooterDemo

Start   ENTRY
        _Native16

        ; Initialize systems
        _RandSeedFromTick
        _InputInit InputState
        _TimerInit SpawnTimer
        _FrameCounterInit FrameCount
        _ParticleSystemInit ParticleSys,Particles,MAX_PARTICLES

        ; Initialize player
        _SpriteInit PlayerSprite,2,8,PlayerGfx,0
        _SpriteSetPos PlayerSprite,SCREEN_W/2-4,SCREEN_H-20

        ; Clear bullets and enemies
        jsr ClearBullets
        jsr ClearEnemies

        ; Initialize state machine
        _SMInit GameSM,GameStateTable,8,GSTATE_TITLE

        ; Switch to graphics mode
        _SHRMode
        _FastMode

        jsr InitPalette

;-----------------------------------------------------------
; Main Loop
;-----------------------------------------------------------

MainLoop
        _VBLWait
        _FrameCounterUpdate FrameCount
        _InputUpdate InputState

        ; Update state machine
        _SMUpdate GameSM

        ; Update particles always
        _ParticleUpdate ParticleSys

        ; Check for quit
        lda InputState+INP_LASTKEY
        and #$7F
        cmp #'Q'
        beq Exit
        cmp #'q'
        beq Exit

        bra MainLoop

Exit
        _SlowMode
        _TextModeIIgs
        rtl

;-----------------------------------------------------------
; STATE: Title Screen
;-----------------------------------------------------------

TitleEnter
        ; Clear screen
        jsr ClearScreen
        ; Draw title (simplified - just set a color)
        rts

TitleUpdate
        ; Wait for button press
        lda #BTN_BUTTON0+BTN_START
        _InputPressed InputState
        beq @nodone
        ; Start game
        lda #GSTATE_PLAY
        _SMChangeState GameSM
@nodone
        rts

;-----------------------------------------------------------
; STATE: Gameplay
;-----------------------------------------------------------

PlayEnter
        ; Reset game state
        stz Score
        stz Score+2
        lda #3
        sta Lives

        ; Position player
        _SpriteSetPos PlayerSprite,SCREEN_W/2-4,SCREEN_H-20

        ; Start spawn timer
        _TimerStartRepeat SpawnTimer,SPAWN_INTERVAL

        ; Clear cooldown
        stz FireCooldown

        ; Clear screen
        jsr ClearScreen
        rts

PlayUpdate
        ; Update cooldown
        _CooldownUpdate FireCooldown

        ; Handle player input
        jsr HandlePlayer

        ; Update bullets
        jsr UpdateBullets

        ; Update enemies
        jsr UpdateEnemies

        ; Check collisions
        jsr CheckCollisions

        ; Spawn enemies
        _TimerUpdate SpawnTimer
        bcc @nospawn
        jsr SpawnEnemy
@nospawn

        ; Draw everything
        jsr DrawGame

        ; Check for game over
        lda Lives
        bne @notover
        lda #GSTATE_GAMEOVER
        _SMChangeState GameSM
@notover
        rts

PlayExit
        _TimerStop SpawnTimer
        rts

;-----------------------------------------------------------
; STATE: Game Over
;-----------------------------------------------------------

GameOverEnter
        ; Could display game over message
        rts

GameOverUpdate
        ; Wait for button
        lda #BTN_BUTTON0+BTN_START
        _InputPressed InputState
        beq @nodone
        lda #GSTATE_TITLE
        _SMChangeState GameSM
@nodone
        rts

;-----------------------------------------------------------
; HandlePlayer - Process player input
;-----------------------------------------------------------

HandlePlayer
        ; Move left/right
        _InputDirX InputState
        beq @nomove
        ; Multiply by speed
        bmi @left
        ; Move right
        lda PlayerSprite+SPR_X
        clc
        adc #PLAYER_SPEED
        cmp #SCREEN_W-8
        bcs @nomove
        sta PlayerSprite+SPR_X
        bra @nomove
@left   lda PlayerSprite+SPR_X
        sec
        sbc #PLAYER_SPEED
        bcc @nomove
        sta PlayerSprite+SPR_X
@nomove

        ; Fire bullet
        lda #BTN_BUTTON0
        _InputButton InputState
        beq @nofire
        _CooldownReady FireCooldown
        bne @nofire
        jsr FireBullet
        _CooldownStart FireCooldown,FIRE_COOLDOWN
@nofire
        rts

;-----------------------------------------------------------
; FireBullet - Create new bullet
;-----------------------------------------------------------

FireBullet
        ; Find free bullet slot
        ldx #0
@find   lda BulletActive,x
        beq @found
        inx
        inx
        cpx #MAX_BULLETS*2
        bcc @find
        rts                     ; No free slots
@found
        ; Activate bullet
        lda #1
        sta BulletActive,x
        ; Set position (center of player)
        lda PlayerSprite+SPR_X
        clc
        adc #3                  ; Center
        sta BulletX,x
        lda PlayerSprite+SPR_Y
        sec
        sbc #4
        sta BulletY,x
        rts

;-----------------------------------------------------------
; UpdateBullets - Move all bullets
;-----------------------------------------------------------

UpdateBullets
        ldx #0
@loop   lda BulletActive,x
        beq @next
        ; Move up
        lda BulletY,x
        sec
        sbc #BULLET_SPEED
        bcs @inbounds
        ; Off screen - deactivate
        lda #0
        sta BulletActive,x
        bra @next
@inbounds
        sta BulletY,x
@next   inx
        inx
        cpx #MAX_BULLETS*2
        bcc @loop
        rts

;-----------------------------------------------------------
; SpawnEnemy - Create new enemy
;-----------------------------------------------------------

SpawnEnemy
        ; Find free enemy slot
        ldx #0
@find   lda EnemyActive,x
        beq @found
        inx
        inx
        cpx #MAX_ENEMIES*2
        bcc @find
        rts                     ; No free slots
@found
        ; Activate enemy
        lda #1
        sta EnemyActive,x
        ; Random X position
        _Rand16XOR
        and #$00FF              ; 0-255
        clc
        adc #32                 ; Offset from edge
        cmp #SCREEN_W-8
        bcc @xok
        lda #SCREEN_W-16
@xok    sta EnemyX,x
        ; Start at top
        lda #0
        sta EnemyY,x
        rts

;-----------------------------------------------------------
; UpdateEnemies - Move all enemies
;-----------------------------------------------------------

UpdateEnemies
        ldx #0
@loop   lda EnemyActive,x
        beq @next
        ; Move down
        lda EnemyY,x
        clc
        adc #ENEMY_SPEED
        cmp #SCREEN_H
        bcc @inbounds
        ; Off screen - deactivate
        lda #0
        sta EnemyActive,x
        bra @next
@inbounds
        sta EnemyY,x
@next   inx
        inx
        cpx #MAX_ENEMIES*2
        bcc @loop
        rts

;-----------------------------------------------------------
; CheckCollisions
;-----------------------------------------------------------

CheckCollisions
        ; Bullet vs Enemy
        ldx #0                  ; Bullet index
@bloop  lda BulletActive,x
        beq @bnext
        ; Check against all enemies
        ldy #0
@eloop  lda EnemyActive,y
        beq @enext
        ; Simple box check
        lda BulletX,x
        sec
        sbc EnemyX,y
        bcc @chkneg
        cmp #8                  ; Enemy width
        bcs @enext
        bra @chky
@chkneg cmp #$FFF8              ; -8
        bcc @enext
@chky   lda BulletY,x
        sec
        sbc EnemyY,y
        bcc @chkyneg
        cmp #8                  ; Enemy height
        bcs @enext
        bra @hit
@chkyneg
        cmp #$FFF8
        bcc @enext
@hit    ; Collision!
        lda #0
        sta BulletActive,x
        lda #0
        sta EnemyActive,y
        ; Add score
        inc Score
        ; Spawn explosion particles
        phx
        phy
        lda EnemyX,y
        sta @expx
        lda EnemyY,y
        sta @expy
        _ParticleBurst ParticleSys,@expx,@expy,8,64,20,2
        ply
        plx
@enext  iny
        iny
        cpy #MAX_ENEMIES*2
        bcc @eloop
@bnext  inx
        inx
        cpx #MAX_BULLETS*2
        bcc @bloop

        ; Enemy vs Player
        ldy #0
@ploop  lda EnemyActive,y
        beq @pnext
        ; Check collision with player
        lda EnemyX,y
        sec
        sbc PlayerSprite+SPR_X
        bcc @pchkneg
        cmp #8
        bcs @pnext
        bra @pchky
@pchkneg
        cmp #$FFF0
        bcc @pnext
@pchky  lda EnemyY,y
        sec
        sbc PlayerSprite+SPR_Y
        bcc @pchkyneg
        cmp #8
        bcs @pnext
        bra @phit
@pchkyneg
        cmp #$FFF0
        bcc @pnext
@phit   ; Player hit!
        lda #0
        sta EnemyActive,y
        dec Lives
        ; Player explosion
        phy
        _ParticleBurst ParticleSys,PlayerSprite+SPR_X,PlayerSprite+SPR_Y,16,80,30,1
        ply
@pnext  iny
        iny
        cpy #MAX_ENEMIES*2
        bcc @ploop
        rts

@expx   ds 2
@expy   ds 2

;-----------------------------------------------------------
; DrawGame - Render game state
;-----------------------------------------------------------

DrawGame
        ; Clear (simplified - just draw background color)
        ; In real game would double-buffer

        ; Draw player
        ; (Simplified - would call actual sprite draw)

        ; Draw bullets
        ; (Simplified)

        ; Draw enemies
        ; (Simplified)

        ; Draw particles
        ; (Would iterate particle array)

        rts

;-----------------------------------------------------------
; Utility Functions
;-----------------------------------------------------------

ClearScreen
        ; Would clear SHR buffer
        rts

InitPalette
        _SetPalette 0,0,$0000   ; Black background
        _SetPalette 0,1,$0FFF   ; White (player)
        _SetPalette 0,2,$0F00   ; Red (enemy/explosion)
        _SetPalette 0,3,$00F0   ; Green (bullet)
        rts

ClearBullets
        ldx #0
@loop   lda #0
        sta BulletActive,x
        inx
        inx
        cpx #MAX_BULLETS*2
        bcc @loop
        rts

ClearEnemies
        ldx #0
@loop   lda #0
        sta EnemyActive,x
        inx
        inx
        cpx #MAX_ENEMIES*2
        bcc @loop
        rts

;-----------------------------------------------------------
; State Table
;-----------------------------------------------------------

GameStateTable
        ; State 0: INIT (unused)
        _StateEntrySimple 0
        ; State 1: TITLE
        _StateEntry TitleEnter,TitleUpdate,0,0
        ; State 2: MENU (unused)
        _StateEntrySimple 0
        ; State 3: PLAY
        _StateEntry PlayEnter,PlayUpdate,PlayExit,0
        ; State 4: PAUSE (unused)
        _StateEntrySimple 0
        ; State 5: GAMEOVER
        _StateEntry GameOverEnter,GameOverUpdate,0,0
        ; State 6: WIN (unused)
        _StateEntrySimple 0
        ; State 7: CREDITS (unused)
        _StateEntrySimple 0

;-----------------------------------------------------------
; Game Data
;-----------------------------------------------------------

; Systems
GameSM          ds SM_SIZE
InputState      ds INP_SIZE
SpawnTimer      ds TMR_SIZE
ParticleSys     ds PSYS_SIZE
Particles       ds MAX_PARTICLES*PART_SIZE_
FrameCount      ds 4

; Game state
Score           ds 4
Lives           ds 2
FireCooldown    ds 2

; Player
PlayerSprite    ds SPR_SIZE

; Bullets (parallel arrays)
BulletActive    ds MAX_BULLETS*2
BulletX         ds MAX_BULLETS*2
BulletY         ds MAX_BULLETS*2

; Enemies (parallel arrays)
EnemyActive     ds MAX_ENEMIES*2
EnemyX          ds MAX_ENEMIES*2
EnemyY          ds MAX_ENEMIES*2

; Graphics data
PlayerGfx
        dc h'00111100'
        dc h'01111110'
        dc h'11111111'
        dc h'11111111'
        dc h'01111110'
        dc h'00111100'
        dc h'00011000'
        dc h'00011000'

        ENDP

        END
