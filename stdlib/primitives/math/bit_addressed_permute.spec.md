# prim.math.bit_addressed_permute — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.math.bit_addressed_permute`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `math/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Given an N-entry permutation table where entry i holds a 1-based SOURCE bit number, produce an output bit string whose bit i = source-bit table[i]. The engine: for each table index x, load b=table[x]; convert b to (byte,bitmask) by repeatedly subtracting 8 from b until <=0 then adding 8 back (giving the bit-within-byte 1..8 in a register) and indexing des_msk[]={1,2,4,8,16,32,64,128}; AND the mask against source[byte] to get carry=(bit set); then ROL the carry into the output byte string (a multi-byte rol chain with php/plp to carry between bytes). Loop until x==N. This is the single mechanism behind every DES permutation (IP 64, IP-inv 64, PC-1 56, PC-2 48, E 48, P 32).

## DATA MODEL
in: table[] (1-based source bit#s), source byte string. out: output byte string (the rol target). helpers: des_msk[8] power-of-two table; the sbc#8/bcs loop = (b-1) DIV 8 with remainder = bit-in-byte.

## INVARIANTS
- Table entries are 1-based; bit 1 = MSB of byte 0 in this convention (des_msk indexed from the high mask after the dec).
- The DIV-by-8 is done by repeated subtraction (no MUL/DIV opcode), leaving the remainder for the mask index - a classic 65816 idiom.
- The output is built MSB-first via a ROL chain across the output bytes (php/plp carries the bit between bytes).
- Runs in 8-bit mode; the engine is permutation-WIDTH-agnostic (the cpx #N terminator is the only per-permutation parameter).

## EVIDENCE
The IDENTICAL sbc#8/bcs + des_msk + rol-chain loop body appears verbatim in DES.aii at keysched(pc1tbl), keyf(pc2tbl), ecd1(iniptbl), ecd7(etbl), ptbl1(ptbl), ecd14(invptbl) - 6 instances differing only by the table pointer and the cpx terminator. That repetition IS the recognized primitive.

## PROVENANCE
Scott Kuechle (CDEV+AFP/ASP client), Michael V. Stein/MSD, David A. Lyons (DAL), G. Branche (GAB), David Su/tde/Rick Hoiberg/srk (DES kernel, Paramis Corp + Apple 1986-91). MODE-S owned-redrawn. occ. 1.
