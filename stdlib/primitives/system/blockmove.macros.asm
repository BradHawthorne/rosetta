;-----------------------------------------------------------
; blockmove.macros.asm - primitive: large indirect block move
; Part of the Rosetta Primitive Library (stdlib/primitives/)
;
; OWNED, RE-AUTHORED IP. This is a clean, parameterized re-drawing of a
; technique RECOGNIZED across the abandoned Apple-ecosystem corpus during
; source recovery. It is NOT a byte-copy of any program; it is the
; understood idiom redrawn into our macro form (the font-redraw posture).
;
; CANONICAL PRIMITIVE: prim.system.blockmove
; TAGS: {level: kernel, form: asm}   (hot/low-level memory move -> asm kernel)
;
; ===== CANONICAL SPEC (LAYER 1 — language-neutral, ISA-neutral, durable) =====
; The canonical SPEC is the UNDERSTANDING; this asm macro is the LAYER-2
; best-fit impl hand-authored from it (kernel level -> asm). 68k/other-ISA
; reference forms would re-implement the SAME spec.
;
;   ALGORITHM:  Copy N bytes src->dst expressed as (whole pages + tail bytes).
;     A "page" = 256 bytes. Walk an index 0..255 over each page copying byte
;     by byte; after each page advance both pointers by one page; repeat for
;     the page count, then copy the < 256-byte tail. For an overlapping move
;     where dst is ABOVE src, copy DESCENDING (top page first, index 255..0)
;     so not-yet-read bytes are never overwritten.
;   DATA MODEL:  src = pointer (lo,hi); dst = pointer (lo,hi); pages (count);
;     tail count (< 256). Page forms advance pointers; the byte form preserves
;     them. Each macro below declares its own nonzero count and ABI constraints.
;   INVARIANTS:  every source byte is read exactly once and written once;
;     for the descending form dst>src overlap is preserved correctly;
;     pointer high bytes end advanced by `pages`.
;   EVIDENCE:  recognized as the classic page-walking memmove (the pre-MVN/MVP
;     idiom) in the ABM recovery `move_data`; correctness argued from the
;     read-once/write-once invariant + the overlap-direction rule.
;   PROVENANCE: ABM (Muse 1980) `move_data` @ $0951 (occ. 1).
;
;   IMPLEMENTATION VARIANTS (no proven floor, ceiling or global optimum):
;     The compact 8-bit page/byte loops remain portable reference forms.
;     The 2026-10-16 owned _BlockMoveBytes pilot measured specialization gains
;     under disjoint bank-zero RAM / 8-bit A,index / count 1..255 constraints.
;     At count 1: 19 -> 15 CPU cycles, 12 -> 8 image bytes. At count 4:
;     73 -> 58 cycles, 12 -> 27 bytes. Retain code-size/speed tradeoffs;
;     see blockmove-evidence-20261016.md. These are emulator observations.
;     MVN/MVP are separate 65816 forms with different setup/clobbers and fixed
;     bank operands, not automatic replacements for the pointer ABI. Their
;     instruction cost alone is not end-to-end throughput or an optimality proof.
;     Architectural reference: WDC W65C816S datasheet, sections 3.5.9/7.8/7.18,
;     https://www.westerndesigncenter.com/wdc/documentation/w65c816s.pdf
;
; SIGNATURE (recognition fingerprint):
;   - 16-bit src/dst pointer pair in zero/direct page
;   - LDA (src),Y / STA (dst),Y inner loop, DEY/BNE
;   - outer page counter, INC of the pointer high bytes
;   - whole-page granularity, length given in pages + tail bytes
; This is the classic 6502 "page-walking" memmove that predates a 65816
; MVN/MVP block-move, found wherever 8-bit code relocates buffers, scrolls
; text pages, or stages graphics. The analyzer recognizes it by the fingerprint
; above; this macro is its canonical owned form.
;-----------------------------------------------------------

;-----------------------------------------------------------
; _BlockMovePages - copy &pages whole pages from (&src) to (&dst)
;
; The 8-bit-CPU canonical block move: walk Y from $00..$FF over a page,
; then bump both pointer high bytes and repeat for &pages pages. Forward
; copy (low->high); for overlapping moves where dst > src, copy descending
; instead (see _BlockMovePagesDown). Works on 6502/65C02/65816 (emulation
; or 8-bit-index native).
;
; INPUT:
;   &src   = direct-page address of a 16-bit source pointer (lo,hi)
;   &dst   = direct-page address of a 16-bit destination pointer (lo,hi)
;   &pages = number of 256-byte pages to copy (immediate, 1..255)
;
; OUTPUT:
;   &pages pages copied src->dst; src/dst high bytes advanced by &pages.
;
; CLOBBERS: A, X, Y, status. Assumes 8-bit A/index (SEP #$30 / emulation).
;-----------------------------------------------------------
        MACRO
&lab    _BlockMovePages &src,&dst,&pages
&lab    ldx #&pages         ; X = page counter (outer loop)
        ldy #$00            ; Y = byte index within the page
@page
        lda (&src),y        ; read source byte
        sta (&dst),y        ; write destination byte
        iny
        bne @page           ; until Y wraps $FF->$00 (one full page done)
        inc &src+1          ; advance source pointer to next page
        inc &dst+1          ; advance destination pointer to next page
        dex
        bne @page           ; repeat for all &pages pages
        MEND

;-----------------------------------------------------------
; _BlockMoveBytes - copy &count (< 256) tail bytes from (&src) to (&dst)
;
; The partial-page companion: copies a sub-page run, ascending. Pair with
; _BlockMovePages to express an arbitrary-length move as (pages + tail).
;
; INPUT:
;   &src   = DP address of 16-bit source pointer
;   &dst   = DP address of 16-bit destination pointer
;   &count = byte count, 1..255 (immediate)
;
; CLOBBERS: A, Y, status. 8-bit A/index.
;-----------------------------------------------------------
        MACRO
&lab    _BlockMoveBytes &src,&dst,&count
&lab    ldy #$00
@b
        lda (&src),y
        sta (&dst),y
        iny
        cpy #&count
        bne @b
        MEND

;-----------------------------------------------------------
; _BlockMovePagesDown - descending page move for dst > src overlap
;
; When destination overlaps and is ABOVE source, an ascending copy would
; corrupt not-yet-read bytes; walk pages top-down, Y from $FF..$00. The
; high bytes must be pre-pointed at the LAST page of each region.
;
; INPUT:
;   &src   = DP ptr to the source's LAST page (hi byte = top page)
;   &dst   = DP ptr to the dest's LAST page
;   &pages = page count (immediate)
;
; CLOBBERS: A, X, Y, status. 8-bit A/index.
;-----------------------------------------------------------
        MACRO
&lab    _BlockMovePagesDown &src,&dst,&pages
&lab    ldx #&pages
@page
        ldy #$FF
@byte
        lda (&src),y
        sta (&dst),y
        dey
        cpy #$FF            ; ran past $00 -> page complete
        bne @byte
        dec &src+1          ; step DOWN to the previous page
        dec &dst+1
        dex
        bne @page
        MEND

;-----------------------------------------------------------
; _BlockMoveNative - 65816 hardware block move, ASCENDING
;
; The native-65816 form: one MVN moves A+1 bytes from &srcbk:X to
; &dstbk:Y, incrementing X/Y and decrementing the count until it wraps to
; $FFFF. The bank operands stay fixed: offsets wrap within the selected banks.
; One invocation moves 1..65536 bytes; larger linear moves need explicit bank
; splitting. The instruction costs 7 cycles/byte, excluding setup/preservation
; and machine timing effects. Use for disjoint regions or safe forward overlap;
; same-bank dst ABOVE src overlap needs _BlockMoveNativeDown (MVP).
; MVN/MVP also exist in emulation mode with restricted index addressing; this
; macro's declared ABI intentionally requires native 16-bit A/index.
;
; INPUT (native mode e=0, 16-bit A/X/Y — e.g. REP #$30):
;   A     = byte count MINUS 1   (moves A+1 bytes; 0 => 1 byte, $FFFF => 65536)
;   X     = source offset within &srcbk
;   Y     = destination offset within &dstbk
;   &srcbk,&dstbk = source / destination bank bytes (immediate, 0..$FF)
;
; OUTPUT: A=$FFFF; X,Y advanced past the region; DBR=&dstbk.
; CLOBBERS: A, X, Y, DBR. Requires e=0 and 16-bit A/index.
;-----------------------------------------------------------
        MACRO
&lab    _BlockMoveNative &srcbk,&dstbk
&lab    mvn &srcbk,&dstbk       ; C+1 bytes, srcbk:X -> dstbk:Y, ascending
        MEND

;-----------------------------------------------------------
; _BlockMoveNativeDown - 65816 hardware block move, DESCENDING (overlap form)
;
; For an overlapping move where dst is ABOVE src: MVP copies A+1 bytes
; DECREMENTING X/Y, so X and Y must point at the LAST byte of each region.
; Same fixed-bank/count constraints as _BlockMoveNative; reverse offsets wrap
; within those banks. This is a distinct ABI from _BlockMovePagesDown.
;
; INPUT (native e=0, 16-bit A/X/Y):
;   A     = byte count MINUS 1
;   X     = source offset of the LAST byte within &srcbk
;   Y     = destination offset of the LAST byte within &dstbk
;   &srcbk,&dstbk = source / destination bank bytes (immediate)
;
; OUTPUT: A=$FFFF; X,Y stepped below the region; DBR=&dstbk.
; CLOBBERS: A, X, Y, DBR. Requires e=0 and 16-bit A/index.
;-----------------------------------------------------------
        MACRO
&lab    _BlockMoveNativeDown &srcbk,&dstbk
&lab    mvp &srcbk,&dstbk       ; C+1 bytes, srcbk:X -> dstbk:Y, descending
        MEND
