# prim.math.des_block_cipher — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.math.des_block_cipher`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `math/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
DES-56 ECB single-block encryption. Input: an 8-byte block (here the 'random' challenge) + an 8-byte key (the password, null-padded). (1) keysched: apply PC-1 to the 64-bit key -> 56 bits (C0/D0), then for each of 16 rounds left-rotate C and D by rotat_left[round] (1 or 2) and apply PC-2 -> a 48-bit subkey k(n); store k1..k16 (6 bytes each). (2) encode: apply the initial permutation IP to the data block -> L0/R0; for 16 Feistel rounds compute R(n)=L(n-1) XOR f(R(n-1),k(n)) where f = E-expand R to 48 bits, XOR k(n), 8 S-box substitutions (6 bits in -> 4 bits out, row=bits 7&2, col=bits 6-3), the P permutation; then L(n)=R(n-1); after 16 rounds swap halves and apply the inverse IP -> the 8-byte ciphertext. ALL permutations share ONE bit-extraction engine: for each output bit, read the table entry b (a 1-based source bit#), compute byte=(b-1)/8 and mask=des_msk[(b-1)%8] (via the repeated `sbc #8 / bcs` divide loop + the 8-entry power-of-two mask table), test the source bit, and ROL it into the output byte string.

## DATA MODEL
param block DES_Pckt {char* password(==key,8), char* randnum(==data,8), char* result(8)}; X=lo(pblk),Y=hi(pblk), jsl DES (RTL). Internal: key[8], random[8], des_work1..8, des_cd[7], k1..k16[6], the permutation tables (iniptbl/invptbl/etbl/pc1tbl/pc2tbl/ptbl/s1..s8), des_msk[8]={1,2,4,...,128}, rotat_left[16]={1,1,2,2,2,2,2,2,1,2,2,2,2,2,2,1}.

## INVARIANTS
- Runs in 8-bit mode (sep #$30 / LONGA OFF) for the bit work; the param-block access is 16-bit; the routine saves/restores 4 bytes of zero page ($C0/$C4) AND re-saves Zp0 mid-routine ('getting trashed in encoding') - a documented workaround.
- Permutation tables are 1-based source-bit numbers; the engine converts to (byte,bit) via (b-1) DIV 8 / des_msk[(b-1) MOD 8].
- Key schedule rotation amounts are the fixed DES schedule {1,1,2,2,2,2,2,2,1,2,2,2,2,2,2,1}; total = 28 = a full C/D rotation.
- S-box addressing: row = (bit7,bit2) of the 6-bit group, col = bits 6-3; saddr advances the s-table base by 64*s# (tab64l/tab64h).
- result is written via the third param-block pointer (offset +8) AFTER restoring the (trashed) zero page pointer.
- This is textbook DES with NO modes (ECB, single block) - used ONLY as the AFP randnum-exchange challenge response, not for bulk data.

## EVIDENCE
DES.aii full source: keysched/encode/swap/saddr + the complete IP/IP-inverse/E/P/PC1/PC2/S1-S8 tables match the FIPS-46 DES constants; the rotat_left schedule {1,1,2,2,2,2,2,2,1,2,2,2,2,2,2,1}; the des_msk power-of-two table + the shared sbc#8/bcs bit-extract loop appearing in keysched/encode/ptbl/iniptbl. Provenance header: David Su 1986, Paramis Corp + Apple 1987.

## PROVENANCE
Scott Kuechle (CDEV+AFP/ASP client), Michael V. Stein/MSD, David A. Lyons (DAL), G. Branche (GAB), David Su/tde/Rick Hoiberg/srk (DES kernel, Paramis Corp + Apple 1986-91). MODE-S owned-redrawn. occ. 1.
