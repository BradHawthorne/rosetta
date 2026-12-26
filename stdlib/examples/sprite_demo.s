;-----------------------------------------------------------
; sprite_demo.s - Sprite and Tile Map Demonstration
;
; Shows how to use the graphics macros for game development:
; - Sprite initialization and movement
; - Collision detection
; - Tile map setup and scrolling
;
; To assemble:
;   asmiigs sprite_demo.s -o sprite_demo.omf -I ../
;-----------------------------------------------------------

        MACHINE 65816
        LONGA   ON
        LONGI   ON

;-----------------------------------------------------------
; Include graphics macros
;-----------------------------------------------------------
        INCLUDE 'util/util.macros.asm'
        INCLUDE 'math/random.macros.asm'
        INCLUDE 'hardware/iigs_hw.macros.asm'
        INCLUDE 'graphics/sprites.macros.asm'
        INCLUDE 'graphics/tilemap.macros.asm'

;-----------------------------------------------------------
; Constants
;-----------------------------------------------------------

SCREEN_W        equ 320
SCREEN_H        equ 200

;-----------------------------------------------------------
; Main Program
;-----------------------------------------------------------

        PROC    SpriteDemo

Start   ENTRY
        _Native16

        ; Initialize random seed
        _RandSeedFromTick

        ; Initialize player sprite (8x8 pixels = 4 bytes wide)
        _SpriteInit PlayerSprite,4,8,PlayerGfx,PlayerMask
        _SpriteSetPos PlayerSprite,80,100

        ; Initialize enemy sprite
        _SpriteInit EnemySprite,4,8,EnemyGfx,0
        _SpriteSetPos EnemySprite,200,100
        _SpriteSetAnim EnemySprite,4,10    ; 4 frames, 10 ticks each

        ; Initialize tile map
        _TileMapInit LevelMap,64,25,TilesetGfx,LevelData,16

        ; Switch to SHR mode
        _SHRMode
        _FastMode

;-----------------------------------------------------------
; Main Loop
;-----------------------------------------------------------

MainLoop
        _VBLWait

        ; Animate enemy sprite
        _SpriteAnimate EnemySprite

        ; Move player (would read joystick in real game)
        ; For demo, just move right
        _SpriteMoveBy PlayerSprite,1,0

        ; Check collision between player and enemy
        _BoxCollide PlayerSprite,EnemySprite
        beq @nocollision

        ; Collision! Flash screen or something
        sep #$20
        longa off
        lda #$0F
        sta BORDERCOLOR
        rep #$20
        longa on
        bra @aftercol

@nocollision
        sep #$20
        longa off
        lda #$00
        sta BORDERCOLOR
        rep #$20
        longa on

@aftercol
        ; Scroll tilemap (simulate side-scrolling)
        _TileMapScroll LevelMap,1,0

        ; Check for key to exit
        _ReadKey
        bpl MainLoop

        ; Cleanup
        _SlowMode
        _TextModeIIgs

        rtl

;-----------------------------------------------------------
; Sprite Data
;-----------------------------------------------------------

; Player sprite (8x8 pixels, 4 bytes per line)
; Simple square pattern
PlayerGfx
        dc h'11111111'          ; Line 0
        dc h'10000001'          ; Line 1
        dc h'10111101'          ; Line 2
        dc h'10111101'          ; Line 3
        dc h'10111101'          ; Line 4
        dc h'10111101'          ; Line 5
        dc h'10000001'          ; Line 6
        dc h'11111111'          ; Line 7

; Player mask (FF=opaque, 00=transparent)
PlayerMask
        dc h'FFFFFFFF'
        dc h'FFFFFFFF'
        dc h'FFFFFFFF'
        dc h'FFFFFFFF'
        dc h'FFFFFFFF'
        dc h'FFFFFFFF'
        dc h'FFFFFFFF'
        dc h'FFFFFFFF'

; Enemy sprite (4 animation frames)
EnemyGfx
        ; Frame 0
        dc h'00222200'
        dc h'02222220'
        dc h'22222222'
        dc h'22222222'
        dc h'22222222'
        dc h'22222222'
        dc h'02222220'
        dc h'00222200'
        ; Frame 1
        dc h'00022000'
        dc h'00222200'
        dc h'02222220'
        dc h'22222222'
        dc h'22222222'
        dc h'02222220'
        dc h'00222200'
        dc h'00022000'
        ; Frame 2
        dc h'00222200'
        dc h'02222220'
        dc h'22222222'
        dc h'22222222'
        dc h'22222222'
        dc h'22222222'
        dc h'02222220'
        dc h'00222200'
        ; Frame 3
        dc h'02222220'
        dc h'22222222'
        dc h'22222222'
        dc h'22222222'
        dc h'22222222'
        dc h'22222222'
        dc h'22222222'
        dc h'02222220'

;-----------------------------------------------------------
; Tile Data
;-----------------------------------------------------------

; Simple tileset (16 tiles, 8x8 each)
TilesetGfx
        ; Tile 0: Empty
        ds 32,0
        ; Tile 1: Solid block
        ds 32,$11
        ; Tile 2: Ground pattern
        dc h'1111111122222222'
        dc h'1111111122222222'
        dc h'2222222211111111'
        dc h'2222222211111111'
        ; ... more tiles would go here

; Level map data (64x25 tiles = 1600 bytes)
; Just define a simple ground level
LevelData
        ; First 24 rows: empty (tile 0)
        ds 64*24,0
        ; Bottom row: ground (tile 2)
        ds 64,2

;-----------------------------------------------------------
; Sprite Structures
;-----------------------------------------------------------

PlayerSprite    ds SPR_SIZE
EnemySprite     ds SPR_SIZE

;-----------------------------------------------------------
; Tile Map Structure
;-----------------------------------------------------------

LevelMap        ds TM_SIZE

        ENDP

        END
