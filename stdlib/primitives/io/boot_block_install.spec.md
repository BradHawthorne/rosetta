# prim.io.boot_block_install — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.io.boot_block_install`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.io.boot_block_install - CANONICAL SPEC (write a fixed-size boot-code file to device blocks 0 and 1)

**CANONICAL PRIMITIVE:** prim.io.boot_block_install
**TAGS:** {level: kernel, form: asm}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Installer FlagB boot-code path. Owned-redrawn. The special deploy op that installs a boot-block file not as a file copy but as a raw block-0/1 write to the destination device. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

When a deploy record has the BOOT flag (B) set (and is mode '2'):

1. The source file MUST be EXACTLY one boot-code size (1024 bytes = 2 blocks); any other EOF is a hard error ($008C). This size invariant is checked via Get_EOF before reading.
2. Allocate a 1024-byte fixed buffer, read the whole source file into it, close the source.
3. Resolve the DESTINATION DEVICE: isolate the destination's volume name from the current-directory path (scan to the 2nd separator), Get_Dev_Num on that volume -> the device number. (The boot blocks belong to the DEVICE, addressed by device number, not by a pathname.)
4. D_Write the 1024-byte buffer to blocks 0 and 1 of that device. Errors from the block write are deliberately IGNORED (a best-effort boot install; the file-level system install is what matters).
5. Dispose the buffer, advance to the next record.

The boot install is the ONE deploy op that bypasses the file system and writes raw device blocks - so it is gated hard (exactly the right size, mode '2', the right device).

## DATA MODEL

- BootCodeSize = 1024 (2 blocks of 512).
- the device-number-addressed D_Write parameter block (DWriteDevNum, DWriteBuffer, blocks 0/1).
- the volume-name isolation (scan the current-dir path to the 2nd ':' to get the volume).

## INVARIANTS

- the boot-code source is EXACTLY 1024 bytes; any other size is rejected ($008C) - NEVER write a wrong-size boot block.
- the boot op requires mode '2' (delete+copy semantics); any other required flag with B is a script error ($0086).
- the write targets blocks 0+1 of the DEVICE (by device number), not a file.
- after getting the device number, the user must NOT pull the disk (a documented hazard, not a code invariant) - the window is kept minimal.
- block-write errors are tolerated (best-effort); the deploy continues.

## EVIDENCE

Install.asm BootCode: the bit #FlagB / bit #Flag2 gate ($0086 if not mode 2); @GetEOFOK's GetEOFEOF+2 nonzero or != BootCodeSize => $008C; NewHandle $0400; the Read; the volume-name isolation (scan to 2nd SeparatorChar) + Get_Dev_Num => DWriteDevNum; D_Write to DWriteParms (blocks 0/1) with 'Ignore errors'; the '### NOTE: if user pulls the disk ... BIG trouble' hazard comment.

## PROVENANCE

GS/OS 6.0.1 Installer boot-code install - Ron Lichty. (C) Apple 1987-1993. occ.1. MODE-S; no Apple code copied.

## IMPL (LAYER 2) - asm on demand

asm: a small kernel {assert size==1024, read, resolve device, D_Write blocks 0/1}. A boot-image writer / installer instantiates it with its own device-resolution + size gate.
