# prim.hi.window_record — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.hi.window_record`
**TAGS:** `{level: structural, form: spec-only}`  **DOMAIN:** `hi/`

> Owned-redrawn distillation (GS/OS 6.0.1 Window Manager). No Apple code copied.
> ROLE: The window-record model — a relocatable Memory Manager handle whose fixed 212-byte header (WHEADERSIZE) EMBEDS a complete 170-byte QuickDraw GrafPort at offset wPort(4), so a window IS-A port: every toolbox/QuickDraw call is handed `port-ptr = record-ptr + wPort` and draws the window's chrome and content straight through the embedded port. The same header also carries the z-order link (wNext), the pluggable behavior (wDefProc + wContDraw callbacks), the three cached regions (wStrucRgn / wContRgn / wUpdateRgn), the two control-list heads (wControls / wFrameCtls), and the packed frame-type/state word (wFrame). `get_portptr` / `get_wptr` are the null-preserving ±wPort bias that converts between the two identities. This is the substrate every other Window Manager primitive dereferences.

## ALGORITHM
A window is a single Memory Manager handle laid out as {wNext link | embedded 170-byte GrafPort | trailing header fields | defProc-declared extra bytes}. NewWindow negotiates the total size with the frame's definition proc (it dispatches the `wRecSize` variation code and adds the returned extra to `#WHEADERSIZE`), allocates the handle, dereferences it to a pointer, zeroes the whole record, stamps `wFrame = F_ALLOCATE` (so DisposeWindow knows the Window Manager owns the storage and must free it), and then `_OpenPort`s a real GrafPort IN PLACE at `record + wPort` (the port pointer it passes to OpenPort is exactly `get_portptr`'s result). From that point the window and its port are one object addressed at two constant-offset pointers. Two exported converters bridge them, both null-preserving over the 24-bit pointer:
- `get_portptr` (window → port): if the pointer is null (both words 0) return null; else `clc / adc #wPort / bcc / inx` — add wPort(4), carry into the high word.
- `get_wptr` (port → window): null-preserving the same way; else `sec / sbc #wPort / bcs / dex` — subtract wPort(4), borrow out of the high word — then store into `<wind>`.
Field access everywhere is the `lda [<wind],y` idiom with `y` set to a `wXxx` equate (the shared `pushandle`/`pushWlong` helper "pushes a long from the window record"); embedded-port sub-fields are reached as `wPort + GP_*` (e.g. `wPort+GP_VisRgn`, `wPort+GP_Bounds+x1`, `wPort+GP_BkPat`), and every z-order walk chases `wNext` until it reads 0 (the bottom window).

## DATA MODEL
Header offsets (WindMgrEquates.asm, "Window record header offsets"; all "long" = 4-byte pointer/handle):
- `wNext` (0): next window toward the BACK of the z-order; 0 = bottommost.
- `wPort` (4): a complete 170-byte QuickDraw GrafPort embedded in the record (sub-fields via `GP_PortInfo`(0) / `GP_Bounds`(8) / `GP_PortRect`(16) / `GP_ClipRgn`(24) / `GP_VisRgn`(28) / `GP_BkPat`(32) …). `wDefProc = wPort+170` fixes the port span at exactly 170 bytes.
- `wDefProc` (174): the window definition proc — the frame's behavior plug-in, dispatched by the `wDraw`/`wHit`/`wCalcRgns`/`wNew`/`wRecSize`/`wPosition`/… variation codes.
- `wRefCon` (178): reserved for the application.
- `wContDraw` (182): content-draw callback (invoked in the app's bank/DP during an update).
- `wReserved` (186).
- `wStrucRgn` (190): region handle — the window's ENTIRE region (frame + content).
- `wContRgn` (194): region handle — content only.
- `wUpdateRgn` (198): region handle — accumulated damage to be redrawn.
- `wControls` (202): control-list head — content controls.
- `wFrameCtls` (206): control-list head — frame chrome controls (title bar / scroll bars / grow box …).
- `wFrame` (210): one 16-bit word packing composition/type flags — predominantly the HIGH bits (`F_TITLE`/`F_CLOSE`/`F_ALERT`/`F_RSCRL`/`F_BSCRL`/`F_GROW`/`F_FLEX`/`F_ZOOM`, i.e. which chrome the frame carries, `F_FLEX` being the "don't move the origin" config bit) — together with dynamic STATE and a few more config flags packed into the LOW bits (`F_MOVE` allow-title-drag, `F_QCONTENT` reuse-button-in-content, `F_VIS` visible, `F_INFO` content-inset-from-left, `F_CTL_TIE`, `F_ALLOCATE` WM-owns-the-record, `F_ZOOMED`, `F_HILITED`). It is NOT a clean byte split and is never read as two separate bytes: every bit is set/cleared with the full-word `F_*` OR-masks and `_F_*` AND-masks applied across the whole 16-bit word.
- `WHEADERSIZE` (212 = `wFrame+2`): the fixed header size; any defProc-declared extra bytes follow it.

## INVARIANTS
- WINDOW IS-A PORT VIA A CONSTANT +wPort BIAS: the record physically embeds a real GrafPort at `wPort`(4), so `port-ptr = record-ptr + wPort` and `record-ptr = port-ptr − wPort`; every QuickDraw call draws through the window with no separate port object, and the two pointers name the same allocation. [channel: internal] (a container_of / IS-A relationship)
- NULL IS PRESERVED ACROSS THE CONVERSION: both `get_portptr` and `get_wptr` test for the (0,0) pointer FIRST and pass null through unchanged, so a null window maps to a null port and vice-versa; the ±wPort add/subtract propagates carry/borrow across the 24-bit pointer (`inx`/`dex` on the high word). [channel: internal]
- FIXED 212-BYTE HEADER PREFIX + DEFPROC-DECLARED TAIL: `WHEADERSIZE` is constant; a window's variable size lives ENTIRELY in the defProc-negotiated extra bytes appended after `wFrame`, so every header field offset is position-invariant across every window kind — code can hard-index `wStrucRgn`, `wFrame`, etc. without knowing the concrete window class. [channel: internal]
- Z-ORDER IS A SINGLY-LINKED LIST THROUGH wNext: front-to-back order is the `wNext` chain (0 terminates at the bottom window); all occlusion, hit-test, and repaint walks chase `wNext`, never an array index. [channel: internal]
- wFrame PACKS COMPOSITION/TYPE + STATE + CONFIG IN ONE 16-BIT WORD (NOT a clean hi-byte/lo-byte split): the frame's chrome composition (title / close / alert / scroll bars / grow / zoom, plus the `F_FLEX` fixed-origin config bit) sits predominantly in the HIGH bits, while the LOW bits interleave live STATE (visible / zoomed / hilited / WM-allocated) with further config flags (`F_MOVE` allow-title-drag, `F_QCONTENT` reuse-button-in-content, `F_INFO` content-inset, `F_CTL_TIE`). Every access is a full-word `F_*` OR / `_F_*` AND against all 16 bits — the byte boundary is never used. [channel: internal]
- THE RECORD OWNS ITS BEHAVIOR + ITS STORAGE VERDICT: `wDefProc` (frame behavior plug-in) and `wContDraw` (content callback) are stored IN the record, so a window carries its own polymorphic draw/hit/calc logic; and `F_ALLOCATE` in `wFrame`, stamped by NewWindow when the Window Manager (not the app) allocated the handle, is the flag DisposeWindow reads to decide whether to free it. [channel: side-effect]

## IMPROVEMENT
none

## EVIDENCE
- `WindMgrEquates.asm` "Window record header offsets": the equate chain `wNext`(0) → `wPort`=wNext+4 → `wDefProc`=wPort+170 (proving the embedded port is exactly 170 bytes) → `wRefCon` → `wContDraw` → `wReserved` → `wStrucRgn` → `wContRgn` → `wUpdateRgn` → `wControls` → `wFrameCtls` → `wFrame` → `WHEADERSIZE`=wFrame+2 (=212). GrafPort sub-field equates `GP_PortInfo`/`GP_Bounds`/`GP_PortRect`/`GP_ClipRgn`/`GP_VisRgn`/`GP_BkPat`. Frame flags `F_TITLE`…`F_HILITED` and their `_F_*` AND-mask complements; variation codes `wDraw`…`wRecSize`.
- `windmgr.asm` `get_wptr` PROC (EXPORT get_wptr): `tay / bne` null-guard, `sec / sbc #wport / bcs / dex`, `sta <wind`. `get_portptr` PROC (EXPORT get_portptr, with the `get_portp2` re-entry): `bne` null-guard, `clc / adc #wport / bcc / inx`.
- `windmgr.asm` `pushandle` / `pushWlong` PROC: the shared `lda [<wind],y` "push a long from the window record" field-access helper.
- `windmgr.asm` NewWindow allocation site: `ldx #wRecSize` → `dispatch2` (ask defProc for extra size), `adc #WHEADERSIZE`, `allocate`, deref handle → pointer, zero loop (`lop3`), `ldy #wframe / lda #F_ALLOCATE / sta [<wind],y`, `jsr get_portptr` + `_OpenPort` (GrafPort constructed IN PLACE), `ldy #wDefProc` store of the defProc address.
- Field-usage witnesses in `windmgr.asm`: `wport+GP_VisRgn`, `wport+GP_Bounds+x1`, `wport+GP_BkPat` (embedded-port access through the record base) and `ldy #wnext` / `ldy #wnext+2` (z-order link walk).
- (Recovered by the PASS-2 Toolbox DEPTH re-walk; source is CR-terminated so LABELS were trusted, not line numbers; each equate and PROC verified against the actual source before writing.)

## PROVENANCE
GS/OS 6.0.1 Window Manager (GSToolbox/WindMgr: `windmgr.asm` + `WindMgrEquates.asm`; original equates credited to Dan Oliver in the source header). Apple 1988-92. occ. 1 (NEW; PASS-2 Toolbox DEPTH re-walk 2026-07-07). Cross-refs: `prim.system.container_of_offset` (the −field-offset recovery idiom — `MakeGPIntoWP` in the Control Manager is `get_wptr`'s cousin); `prim.hi.window_from_template` (NewWindow, which negotiates, allocates, and initializes this record); `prim.hi.window_frame_geometry`, `prim.hi.frame_control_factory`, and `prim.graphics.window_occlusion_clip` (consumers that dereference `wFrame`, `wStrucRgn`/`wContRgn`, `wFrameCtls`, and the `wNext` chain).
