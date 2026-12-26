# prim.io.password_obfuscation_xor — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.password_obfuscation_xor`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
XOR each of 8 password bytes with a fixed 8-byte key {0x5a,0x2f,0x42,0x2b,0xe2,0x34,0xba,0x5d}. Self-inverse: the same call scrambles and unscrambles (Scramble before store, Scramble after read). Used so plaintext passwords are not visible in the APPLESHARE.PREP file image; the over-the-wire auth uses DES separately.

## DATA MODEL
in/out: char pwrd[8] (mutated in place); key[8] (compile-time constant).

## INVARIANTS
- Exactly 8 bytes, the AFP password width (null-padded before scramble).
- Self-inverse (XOR) - the same routine for encode and decode; the caller pairs Scramble-on-write with Scramble-on-read.
- This is OBFUSCATION not encryption (a static key in the binary) - it hides plaintext from casual file inspection only; the real auth crypto is DES.
- The .PREP file convention: passwords are ALWAYS stored scrambled; any code reading a stored password must Scramble it before use.

## EVIDENCE
Appleshare.c Scramble() + the key[] constant with the comment 'pseudo encryption/de-encryption of passwords for storing them in files'; the paired Scramble calls around every CopyPassword to/from Server_Password/Volume_Password in AutoLogon.c + Dialog2.c.

## PROVENANCE
Scott Kuechle (CDEV+AFP/ASP client), Michael V. Stein/MSD, David A. Lyons (DAL), G. Branche (GAB), David Su/tde/Rick Hoiberg/srk (DES kernel, Paramis Corp + Apple 1986-91). MODE-S owned-redrawn. occ. 1.
