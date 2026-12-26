# prim.graphics.compiled_sprite_blit - CANONICAL SPEC (kernel / runtime code generation)

TAGS: {level: kernel, form: asm}  DOMAIN: graphics/

OWNED - NO APPLE CODE COPIED. Behavior SPEC of the idiom, re-stated in our own words.

## ALGORITHM (language-neutral)
The 'compiled sprite' (a.k.a. compiled blitter / code-as-data sprite): instead of a general blitter that RE-READS a sprite's image+mask every frame and branches per word, GENERATE -- once, at load/registration time -- a short straight-line machine-code routine that draws THIS specific sprite with NO per-word branches and NO image fetch. Drawing the sprite is then a single subroutine call into the generated code, indexed by a screen base in a register.

The generator walks the sprite's image and mask word-by-word (height x widthWords) and, per destination word, emits one of two instruction sequences:
  - SOLID word (mask == all-ones for those pixels): emit  `LDA #imageWord ; STA scrnAddr,X`  (immediate-load the literal pixels, store) -- 2 instructions, the image word baked into the operand.
  - MASKED word (mask is partial): emit  `LDA scrnAddr,X ; AND #~maskWord ; ORA #(imageWord & maskWord) ; STA scrnAddr,X`  (read-modify-write, both the inverse-mask and the pre-masked image baked into operands) -- 4 instructions.
  - TRANSPARENT word (mask == all-zero): emit NOTHING (the word is skipped at zero cost -- the absence of any instruction IS the transparency).
The destination operand (scrnAddr) is the word's offset within the sprite's bounding box; the caller supplies the per-frame screen base in X (so the same compiled code draws the sprite at any Y by setting X). A terminating RTS is appended.

The generated code lives in a Memory-Manager handle (relocatable, owned by the app's memID). The build cost is paid once; every subsequent draw is the cost of executing the minimal instruction stream -- no loop overhead, no mask test, no image indirection, transparent runs literally free.

## DATA MODEL
- INPUT: imagePtr (the pixel words), maskPtr (per-word coverage: 0=transparent, $FFFF=solid, else partial), charWidth (bytes), charHeight (rows), a codePtr (where to deposit code).
- per destination word the generator advances scrnOffset (column) and, at end of row, scrnOffset += scanLineSize (here $A0) and image/mask pointers += rowBytes.
- OUTPUT: a handle of straight-line code ending in RTS; entered with X = screen base address for the sprite's top-left word.
- the SOLID emit = {$A9 lda#, imageWord}{$9D sta abs,X, scrnAddr}; the MASKED emit = {$BD lda abs,X, scrnAddr}{$29 and#, ~mask}{$09 ora#, image&mask}{$9D sta abs,X, scrnAddr}.

## INVARIANTS
- THE GENERATED CODE IS POSITION-PARAMETERIZED ONLY BY X: a single compiled sprite draws at any screen line because the per-word operand is a within-sprite offset and X carries the line base; re-drawing at a new Y costs nothing extra.
- TRANSPARENCY IS STRUCTURAL: a fully-clear word emits ZERO instructions -- the sprite's silhouette is encoded in which words exist in the code, so cost scales with the OPAQUE area, not the bounding box.
- THE MASK IS BAKED, NOT FETCHED: ~mask and image&mask are immediate operands, so the masked path is 4 in-line instructions with no table read -- the per-pixel cost a data blitter pays in fetch+branch is moved to generation time.
- SOLID/MASKED/CLEAR IS DECIDED ONCE: the per-word classification happens at generation; the runtime never re-tests the mask. A change to the sprite's pixels requires RE-generating the code (the trade: zero runtime flexibility for maximal runtime speed).
- BANK/SCREEN CONTRACT: the generated code stores to a fixed screen bank (here the bank-1 shadowed work screen); the caller establishes DBR + X before the call and the code restores nothing (it is a leaf the orchestrator brackets).

## EVIDENCE
BuildStampCode (Glib.aii) is the literal generator: StrikeOne emits `lda #00A9 / [image word] / lda #009D / [scrnAddr]` (the immediate-load + STA abs,X) for a solid word; FlowOne emits `lda #00BD / [scrnAddr] / lda #0029 / [~mask] / lda #0009 / [image&mask] / brl slamSTA` for a partial word; mask==0 falls straight through (@NoDraw, no emit); the trailing `lda #$0060 / sta [codeptr]` writes the RTS. The header comment shows the intended emitted sequence verbatim. CreateReBlitCode (ToolHead, the sibling) emits the same shape for a rect COPY (phb/pea $0101/plb/plb header, LDA|abs/STA|abs run, plb/RTL footer) sized by _Multiply(height, rowWords)*3+8.

## PROVENANCE
GS/OS 6.0.1 Animation Toolset Tool#037 Glib.aii BuildStampCode + ToolHead.aii CreateReBlitCode -- Jim Mensch (Two Guys and a Cabbage Software), ported as Apple Computer 1990. (c) Apple 1988-1993. occ. 2 (BuildStampCode + CreateReBlitCode). Behavior understanding; no Apple code copied.
