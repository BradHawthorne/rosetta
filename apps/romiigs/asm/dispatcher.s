;-----------------------------------------------------------------------------
; dispatcher.s - Packed-ROM Tool Dispatcher (JSL $E10000 tool-call intercept)
;
; Authored as a fixed, reviewable 65816 template; assembled to raw bytes by
; romiigs RomPacker via BuildRunner.assemble_and_link(output_format="binary"),
; then asserted <= DISPATCHER_SIZE (2048) and 0xEA-padded into the ROM image.
;
; STRUCTURAL CONTRACT (asserted by rom_packer.py + rom_file.py):
;   * The assembled image's FIRST BYTES MUST be the exact ASCII PACKED_SIGNATURE
;     ("; PACKED Tool Dispatcher").  Packed-ROM detection (rom_file._is_packed)
;     and the build round-trip both key off offset 0; changing the leading
;     `dc c'...'` below breaks detection.  The signature is data, never
;     executed -- control entry is at Dispatch, below the header.
;   * Assembled length must be <= 2048 bytes (RomPacker pads the remainder
;     with $EA so the region is exactly DISPATCHER_SIZE).
;
; RUNTIME CONTRACT (functional; gated on the gssquared boot-gate -- DEFERRED):
;   On a tool call the tool number is in the low byte of A (16-bit).  We:
;     1. isolate the tool number, *2 -> word index into TOOL_TABLE,
;     2. a non-zero TOOL_TABLE entry is a resident (tier-1) tool address:
;        self-modify the JML operand and jump straight to it,
;     3. a zero entry means the tool lives compressed in the tier-2 blob:
;        fall through to LoadTool, look up its blob-directory entry, call
;        DECOMPRESS_TOOL, then jump to the decompressed RAM copy.
;
; Build-time -D defines (RomPacker supplies these from the PackedRomLayout;
; each has a safe in-file default so the template also assembles stand-alone
; for the structural gate):
;   TOOL_TABLE_ADDR  abs addr of the word-entry resident tool table
;   DECOMPRESS_ADDR  abs addr of DECOMPRESS_TOOL (decompressor.s entry)
;   DIRECTORY_ADDR   abs addr of the 13-byte/entry blob directory
;-----------------------------------------------------------------------------

        MACHINE 65816
        LONGA   ON
        LONGI   ON

; --- Layout addresses (overridable with -D NAME=value) -----------------------
;   Each guard skips its default when RomPacker pre-defined the symbol with -D,
;   so the linked image targets the real layout; absent any -D the in-file
;   default lets the template assemble stand-alone for the structural gate.
        AIF     DEF(TOOL_TABLE_ADDR),have_tt
TOOL_TABLE_ADDR equ $00C000
have_tt ANOP
        AIF     DEF(DECOMPRESS_ADDR),have_dc
DECOMPRESS_ADDR equ $00C800
have_dc ANOP
        AIF     DEF(DIRECTORY_ADDR),have_dir
DIRECTORY_ADDR  equ $00CA00
have_dir ANOP

ENTRY_SIZE      equ 13              ; blob-directory entry stride (see below)

        PROC    Dispatcher

; --- Signature header --------------------------------------------------------
;   Consumed as data only; execution starts at Dispatch.  h'0D0A' = CR LF.
Start   ENTRY
        dc  c'; PACKED Tool Dispatcher'
        dc  h'0D0A'
        dc  c'; romiigs RomPacker - compressed tool loader'
        dc  h'0D0A'

; --- Tool-call entry ---------------------------------------------------------
Dispatch ENTRY
        phb                         ; save caller data bank
        phk
        plb                         ; DBR = PBR (resolve our own labels)
        rep #$30                    ; 16-bit A / X / Y
        pha                         ; save full incoming tool word
        and  #$00FF                 ; isolate tool number
        asl  a                      ; *2 -> word index
        tax
        lda  TOOL_TABLE_ADDR,x      ; resident tool address (0 = not resident)
        beq  LoadTool
        sta  JmpResident+1          ; self-modify the JML operand (low 16 bits)
        pla                         ; drop saved tool word
        plb                         ; restore caller data bank
JmpResident ENTRY
        jml  $000000                ; -> tier-1 resident tool (operand patched)

; --- Decompress-and-run path (tier-2) ---------------------------------------
LoadTool ENTRY
        pla                         ; recover tool number word
        and  #$00FF
        jsr  LookupBlob             ; X -> directory entry for this tool#
        jsl  >DECOMPRESS_ADDR       ; unpack tier-2 blob to its RAM home
        plb                         ; restore caller data bank
RunRam  ENTRY
        jml  $000000                ; -> decompressed RAM copy (loader-patched)

; --- LookupBlob: find directory entry whose tool# == A ----------------------
;   Blob directory layout (matches rom_packer._generate_blob_directory):
;     +0  count (word)
;     then count * ENTRY_SIZE(13)-byte entries:
;       +0 tool#(w)  +2 blob_off(w)  +4 comp(w)  +6 decomp(w)
;       +8 ram_addr(long,4)  +12 algo(byte)
;   On exit X = abs addr of the matching entry (or the entry past the end
;   if the tool is absent -- caller treats that as "load failed").
LookupBlob ENTRY
        pha                         ; keep target tool# (A clobbered by cpx math)
        ldy  #0                     ; entry index
        ldx  #DIRECTORY_ADDR+2      ; -> first entry
@scan   cpy  DIRECTORY_ADDR         ; index >= count? -> exhausted
        bcs  @done
        lda  $0000,x                ; this entry's tool#
        cmp  1,s                    ; vs the saved target on stack
        beq  @done
        iny
        txa
        clc
        adc  #ENTRY_SIZE
        tax
        bra  @scan
@done   pla
        rts

        ENDP
        END
