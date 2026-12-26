;-----------------------------------------------------------
; trig.macros.asm - Trigonometry Tables and Macros
; Part of the Rosetta Standard Library
;
; Provides sine/cosine lookup tables for games and graphics.
; Uses 256-entry tables with 16.16 fixed-point values.
;
; Angle format: 0-255 represents 0-360 degrees (256 = 360)
; This makes angle math simple: just mask with $FF
;-----------------------------------------------------------

;-----------------------------------------------------------
; ANGLE CONSTANTS
;-----------------------------------------------------------

ANG_0           equ 0           ; 0 degrees
ANG_45          equ 32          ; 45 degrees
ANG_90          equ 64          ; 90 degrees
ANG_135         equ 96          ; 135 degrees
ANG_180         equ 128         ; 180 degrees
ANG_225         equ 160         ; 225 degrees
ANG_270         equ 192         ; 270 degrees
ANG_315         equ 224         ; 315 degrees

;-----------------------------------------------------------
; _SinLookup - Get sine value from table
;
; INPUT:
;   A = angle (0-255, where 256 = 360 degrees)
;
; OUTPUT:
;   X:A = sine value in 16.16 fixed point (-1.0 to +1.0)
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _SinLookup
&lab    and #$FF                ; Mask to 0-255
        asl a                   ; *2 for word index
        asl a                   ; *4 for long index
        tay
        lda SinTable,y          ; Low word
        ldx SinTable+2,y        ; High word
        MEND

;-----------------------------------------------------------
; _CosLookup - Get cosine value from table
;
; INPUT:
;   A = angle (0-255)
;
; OUTPUT:
;   X:A = cosine value in 16.16 fixed point
;
; Note: cos(a) = sin(a + 90), and 90 degrees = 64
;-----------------------------------------------------------
        MACRO
&lab    _CosLookup
&lab    clc
        adc #ANG_90             ; Add 90 degrees
        _SinLookup
        MEND

;-----------------------------------------------------------
; _SinCos - Get both sine and cosine
;
; INPUT:
;   A = angle (0-255)
;
; OUTPUT:
;   SineResult = sine value (32-bit)
;   CosResult = cosine value (32-bit)
;
; CLOBBERS: A, X, Y
;-----------------------------------------------------------
        MACRO
&lab    _SinCos
&lab    pha                     ; Save angle
        _SinLookup
        sta SineResult
        stx SineResult+2
        pla                     ; Restore angle
        _CosLookup
        sta CosResult
        stx CosResult+2
        MEND

;-----------------------------------------------------------
; _RotatePoint - Rotate point around origin
;
; INPUT:
;   &x = X coordinate (16.16 fixed)
;   &y = Y coordinate (16.16 fixed)
;   A = angle (0-255)
;
; OUTPUT:
;   RotX = rotated X (16.16)
;   RotY = rotated Y (16.16)
;
; Formula:
;   x' = x*cos(a) - y*sin(a)
;   y' = x*sin(a) + y*cos(a)
;
; Note: This is a simplified macro that stores results
; in fixed locations. Full implementation requires
; 32-bit multiplication.
;-----------------------------------------------------------
        MACRO
&lab    _RotatePoint &x,&y
&lab    _SinCos                 ; Get sin/cos into SineResult/CosResult
        ; Full rotation requires 32x32 multiply
        ; This is a placeholder - actual rotation is complex
        ; For now, just copy inputs to outputs
        lda &x
        sta RotX
        lda &x+2
        sta RotX+2
        lda &y
        sta RotY
        lda &y+2
        sta RotY+2
        MEND

;-----------------------------------------------------------
; ANGLE ARITHMETIC
;-----------------------------------------------------------

;-----------------------------------------------------------
; _NormalizeAngle - Normalize angle to 0-255
;
; INPUT:
;   A = angle (any value)
;
; OUTPUT:
;   A = normalized angle (0-255)
;-----------------------------------------------------------
        MACRO
&lab    _NormalizeAngle
&lab    and #$FF
        MEND

;-----------------------------------------------------------
; _AddAngle - Add two angles (with wraparound)
;
; INPUT:
;   A = first angle
;   &angle2 = second angle
;
; OUTPUT:
;   A = sum (normalized to 0-255)
;-----------------------------------------------------------
        MACRO
&lab    _AddAngle &angle2
&lab    clc
        adc &angle2
        and #$FF
        MEND

;-----------------------------------------------------------
; _SubAngle - Subtract angles (with wraparound)
;
; INPUT:
;   A = first angle
;   &angle2 = second angle
;
; OUTPUT:
;   A = difference (normalized to 0-255)
;-----------------------------------------------------------
        MACRO
&lab    _SubAngle &angle2
&lab    sec
        sbc &angle2
        and #$FF
        MEND

;-----------------------------------------------------------
; _AngleDiff - Get shortest angular difference
;
; INPUT:
;   A = first angle
;   &angle2 = second angle
;
; OUTPUT:
;   A = shortest difference (-128 to +127 as signed)
;
; Useful for smooth turning toward a target angle
;-----------------------------------------------------------
        MACRO
&lab    _AngleDiff &angle2
&lab    sec
        sbc &angle2
        ; Result is already -128 to +127 due to 8-bit wrap
        MEND

;-----------------------------------------------------------
; _AngleToTarget - Calculate angle from one point to another
;
; This requires atan2 which is complex. For games, often
; a lookup table or approximation is used instead.
;
; INPUT:
;   &dx = X difference (target_x - source_x)
;   &dy = Y difference (target_y - source_y)
;
; OUTPUT:
;   A = angle toward target (0-255)
;
; Note: This is a stub - full atan2 implementation is complex
;-----------------------------------------------------------
        MACRO
&lab    _AngleToTarget &dx,&dy
&lab    ; Simplified: just return 0
        ; Full implementation would use atan2 table
        lda #0
        MEND

;-----------------------------------------------------------
; SINE TABLE DATA
;
; 256 entries of 16.16 fixed-point sine values
; Range: -$10000 to +$10000 (-1.0 to +1.0)
;
; Generated for angles 0-255 (0 to 360 degrees)
;-----------------------------------------------------------

SinTable
        ; 0-15 degrees (entries 0-10)
        dc i4'$00000000'        ; sin(0) = 0.0
        dc i4'$00000648'        ; sin(1.4) = 0.0245
        dc i4'$00000C8F'        ; sin(2.8) = 0.0490
        dc i4'$000012D5'        ; sin(4.2) = 0.0735
        dc i4'$00001917'        ; sin(5.6) = 0.0980
        dc i4'$00001F56'        ; sin(7.0) = 0.1224
        dc i4'$00002590'        ; sin(8.4) = 0.1467
        dc i4'$00002BC4'        ; sin(9.8) = 0.1710
        dc i4'$000031F1'        ; sin(11.2) = 0.1951
        dc i4'$00003817'        ; sin(12.6) = 0.2191
        dc i4'$00003E33'        ; sin(14.0) = 0.2430
        dc i4'$00004447'        ; sin(15.4) = 0.2667
        dc i4'$00004A50'        ; sin(16.8) = 0.2903
        dc i4'$0000504D'        ; sin(18.2) = 0.3137
        dc i4'$0000563E'        ; sin(19.6) = 0.3369
        dc i4'$00005C22'        ; sin(21.0) = 0.3599

        ; 22.5-45 degrees (entries 16-31)
        dc i4'$000061F7'        ; sin(22.5) = 0.3827
        dc i4'$000067BD'        ; sin(23.9) = 0.4052
        dc i4'$00006D74'        ; sin(25.3) = 0.4276
        dc i4'$0000731A'        ; sin(26.7) = 0.4496
        dc i4'$000078AD'        ; sin(28.1) = 0.4714
        dc i4'$00007E2E'        ; sin(29.5) = 0.4929
        dc i4'$0000839C'        ; sin(30.9) = 0.5141
        dc i4'$000088F5'        ; sin(32.3) = 0.5350
        dc i4'$00008E39'        ; sin(33.7) = 0.5556
        dc i4'$00009368'        ; sin(35.1) = 0.5758
        dc i4'$00009880'        ; sin(36.5) = 0.5957
        dc i4'$00009D7F'        ; sin(37.9) = 0.6152
        dc i4'$0000A267'        ; sin(39.3) = 0.6344
        dc i4'$0000A736'        ; sin(40.7) = 0.6532
        dc i4'$0000ABEB'        ; sin(42.1) = 0.6716
        dc i4'$0000B085'        ; sin(43.5) = 0.6895

        ; 45-67.5 degrees (entries 32-47)
        dc i4'$0000B504'        ; sin(45) = 0.7071
        dc i4'$0000B968'        ; sin(46.4) = 0.7242
        dc i4'$0000BDB0'        ; sin(47.8) = 0.7409
        dc i4'$0000C1DB'        ; sin(49.2) = 0.7572
        dc i4'$0000C5E9'        ; sin(50.6) = 0.7730
        dc i4'$0000C9D9'        ; sin(52.0) = 0.7883
        dc i4'$0000CDAA'        ; sin(53.4) = 0.8032
        dc i4'$0000D15C'        ; sin(54.8) = 0.8176
        dc i4'$0000D4EF'        ; sin(56.2) = 0.8315
        dc i4'$0000D862'        ; sin(57.6) = 0.8449
        dc i4'$0000DBB4'        ; sin(59.0) = 0.8577
        dc i4'$0000DEE6'        ; sin(60.4) = 0.8701
        dc i4'$0000E1F7'        ; sin(61.8) = 0.8819
        dc i4'$0000E4E7'        ; sin(63.2) = 0.8932
        dc i4'$0000E7B5'        ; sin(64.6) = 0.9040
        dc i4'$0000EA61'        ; sin(66.0) = 0.9142

        ; 67.5-90 degrees (entries 48-63)
        dc i4'$0000ECEB'        ; sin(67.5) = 0.9239
        dc i4'$0000EF52'        ; sin(68.9) = 0.9330
        dc i4'$0000F197'        ; sin(70.3) = 0.9415
        dc i4'$0000F3B9'        ; sin(71.7) = 0.9495
        dc i4'$0000F5B7'        ; sin(73.1) = 0.9569
        dc i4'$0000F792'        ; sin(74.5) = 0.9638
        dc i4'$0000F949'        ; sin(75.9) = 0.9700
        dc i4'$0000FADC'        ; sin(77.3) = 0.9757
        dc i4'$0000FC4B'        ; sin(78.7) = 0.9808
        dc i4'$0000FD96'        ; sin(80.1) = 0.9853
        dc i4'$0000FEBC'        ; sin(81.5) = 0.9892
        dc i4'$0000FFBE'        ; sin(82.9) = 0.9925
        dc i4'$0000FF9B'        ; sin(84.3) = 0.9952
        dc i4'$0000FFEC'        ; sin(85.7) = 0.9973
        dc i4'$0000FFFD'        ; sin(87.1) = 0.9988
        dc i4'$0000FFFF'        ; sin(88.5) = 0.9997

        ; 90 degrees - peak
        dc i4'$00010000'        ; sin(90) = 1.0

        ; 90-180 degrees: mirror of 0-90
        dc i4'$0000FFFF'        ; sin(91.4)
        dc i4'$0000FFFD'
        dc i4'$0000FFEC'
        dc i4'$0000FF9B'
        dc i4'$0000FFBE'
        dc i4'$0000FEBC'
        dc i4'$0000FD96'
        dc i4'$0000FC4B'
        dc i4'$0000FADC'
        dc i4'$0000F949'
        dc i4'$0000F792'
        dc i4'$0000F5B7'
        dc i4'$0000F3B9'
        dc i4'$0000F197'
        dc i4'$0000EF52'
        dc i4'$0000ECEB'        ; sin(112.5)
        dc i4'$0000EA61'
        dc i4'$0000E7B5'
        dc i4'$0000E4E7'
        dc i4'$0000E1F7'
        dc i4'$0000DEE6'
        dc i4'$0000DBB4'
        dc i4'$0000D862'
        dc i4'$0000D4EF'
        dc i4'$0000D15C'
        dc i4'$0000CDAA'
        dc i4'$0000C9D9'
        dc i4'$0000C5E9'
        dc i4'$0000C1DB'
        dc i4'$0000BDB0'
        dc i4'$0000B968'
        dc i4'$0000B504'        ; sin(135)
        dc i4'$0000B085'
        dc i4'$0000ABEB'
        dc i4'$0000A736'
        dc i4'$0000A267'
        dc i4'$00009D7F'
        dc i4'$00009880'
        dc i4'$00009368'
        dc i4'$00008E39'
        dc i4'$000088F5'
        dc i4'$0000839C'
        dc i4'$00007E2E'
        dc i4'$000078AD'
        dc i4'$0000731A'
        dc i4'$00006D74'
        dc i4'$000067BD'
        dc i4'$000061F7'        ; sin(157.5)
        dc i4'$00005C22'
        dc i4'$0000563E'
        dc i4'$0000504D'
        dc i4'$00004A50'
        dc i4'$00004447'
        dc i4'$00003E33'
        dc i4'$00003817'
        dc i4'$000031F1'
        dc i4'$00002BC4'
        dc i4'$00002590'
        dc i4'$00001F56'
        dc i4'$00001917'
        dc i4'$000012D5'
        dc i4'$00000C8F'
        dc i4'$00000648'

        ; 180 degrees
        dc i4'$00000000'        ; sin(180) = 0

        ; 180-270 degrees: negative of 0-90
        dc i4'$FFFFF9B8'        ; sin(181.4) = -0.0245
        dc i4'$FFFFF371'
        dc i4'$FFFFED2B'
        dc i4'$FFFFE6E9'
        dc i4'$FFFFE0AA'
        dc i4'$FFFFDA70'
        dc i4'$FFFFD43C'
        dc i4'$FFFFCE0F'
        dc i4'$FFFFC7E9'
        dc i4'$FFFFC1CD'
        dc i4'$FFFFBBB9'
        dc i4'$FFFFB5B0'
        dc i4'$FFFFAFB3'
        dc i4'$FFFFA9C2'
        dc i4'$FFFFA3DE'
        dc i4'$FFFF9E09'        ; sin(202.5)
        dc i4'$FFFF9843'
        dc i4'$FFFF928C'
        dc i4'$FFFF8CE6'
        dc i4'$FFFF8753'
        dc i4'$FFFF81D2'
        dc i4'$FFFF7C64'
        dc i4'$FFFF770B'
        dc i4'$FFFF71C7'
        dc i4'$FFFF6C98'
        dc i4'$FFFF6780'
        dc i4'$FFFF6281'
        dc i4'$FFFF5D99'
        dc i4'$FFFF58CA'
        dc i4'$FFFF5415'
        dc i4'$FFFF4F7B'
        dc i4'$FFFF4AFC'        ; sin(225)
        dc i4'$FFFF4698'
        dc i4'$FFFF4250'
        dc i4'$FFFF3E25'
        dc i4'$FFFF3A17'
        dc i4'$FFFF3627'
        dc i4'$FFFF3256'
        dc i4'$FFFF2EA4'
        dc i4'$FFFF2B11'
        dc i4'$FFFF279E'
        dc i4'$FFFF244C'
        dc i4'$FFFF211A'
        dc i4'$FFFF1E09'
        dc i4'$FFFF1B19'
        dc i4'$FFFF184B'
        dc i4'$FFFF159F'
        dc i4'$FFFF1315'        ; sin(247.5)
        dc i4'$FFFF10AE'
        dc i4'$FFFF0E69'
        dc i4'$FFFF0C47'
        dc i4'$FFFF0A49'
        dc i4'$FFFF086E'
        dc i4'$FFFF06B7'
        dc i4'$FFFF0524'
        dc i4'$FFFF03B5'
        dc i4'$FFFF026A'
        dc i4'$FFFF0144'
        dc i4'$FFFF0042'
        dc i4'$FFFF0065'
        dc i4'$FFFF0014'
        dc i4'$FFFF0003'
        dc i4'$FFFF0001'

        ; 270 degrees - negative peak
        dc i4'$FFFF0000'        ; sin(270) = -1.0

        ; 270-360 degrees: mirror back to 0
        dc i4'$FFFF0001'
        dc i4'$FFFF0003'
        dc i4'$FFFF0014'
        dc i4'$FFFF0065'
        dc i4'$FFFF0042'
        dc i4'$FFFF0144'
        dc i4'$FFFF026A'
        dc i4'$FFFF03B5'
        dc i4'$FFFF0524'
        dc i4'$FFFF06B7'
        dc i4'$FFFF086E'
        dc i4'$FFFF0A49'
        dc i4'$FFFF0C47'
        dc i4'$FFFF0E69'
        dc i4'$FFFF10AE'
        dc i4'$FFFF1315'        ; sin(292.5)
        dc i4'$FFFF159F'
        dc i4'$FFFF184B'
        dc i4'$FFFF1B19'
        dc i4'$FFFF1E09'
        dc i4'$FFFF211A'
        dc i4'$FFFF244C'
        dc i4'$FFFF279E'
        dc i4'$FFFF2B11'
        dc i4'$FFFF2EA4'
        dc i4'$FFFF3256'
        dc i4'$FFFF3627'
        dc i4'$FFFF3A17'
        dc i4'$FFFF3E25'
        dc i4'$FFFF4250'
        dc i4'$FFFF4698'
        dc i4'$FFFF4AFC'        ; sin(315)
        dc i4'$FFFF4F7B'
        dc i4'$FFFF5415'
        dc i4'$FFFF58CA'
        dc i4'$FFFF5D99'
        dc i4'$FFFF6281'
        dc i4'$FFFF6780'
        dc i4'$FFFF6C98'
        dc i4'$FFFF71C7'
        dc i4'$FFFF770B'
        dc i4'$FFFF7C64'
        dc i4'$FFFF81D2'
        dc i4'$FFFF8753'
        dc i4'$FFFF8CE6'
        dc i4'$FFFF928C'
        dc i4'$FFFF9843'
        dc i4'$FFFF9E09'        ; sin(337.5)
        dc i4'$FFFFA3DE'
        dc i4'$FFFFA9C2'
        dc i4'$FFFFAFB3'
        dc i4'$FFFFB5B0'
        dc i4'$FFFFBBB9'
        dc i4'$FFFFC1CD'
        dc i4'$FFFFC7E9'
        dc i4'$FFFFCE0F'
        dc i4'$FFFFD43C'
        dc i4'$FFFFDA70'
        dc i4'$FFFFE0AA'
        dc i4'$FFFFE6E9'
        dc i4'$FFFFED2B'
        dc i4'$FFFFF371'
        dc i4'$FFFFF9B8'
        ; Entry 255 wraps to 0

;-----------------------------------------------------------
; Work variables for trig macros
;-----------------------------------------------------------

SineResult      ds 4            ; Last sine lookup result
CosResult       ds 4            ; Last cosine lookup result
RotX            ds 4            ; Rotated X coordinate
RotY            ds 4            ; Rotated Y coordinate


