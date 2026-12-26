# prim.io.staged_bootstrap_chain — CANONICAL SPEC (the size-bounded self-relocating multi-stage bootstrap hand-off)

**CANONICAL PRIMITIVE:** prim.io.staged_bootstrap_chain
**TAGS:** {level: manager, form: spec-only}  DOMAIN: io/

> MODE-S source-input distillation of the GS/OS 6.0.1 AppleTalk net-boot chain (Boot.aii -> Fizzy.aii -> Stub.aii -> GLoader). Owned-redrawn. The discipline by which a tiny ROM-loaded boot block bootstraps a full OS image it has no room to hold, stage by stage, each stage loading + jumping to the next at a fixed address. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

A boot device can only deliver a tiny first block (here one 512-byte boot block, the size constraint is HARD). That block (STAGE 1) cannot contain the OS; it can only contain enough code to fetch the next, larger stage. The chain:

1. STAGE 1 (the boot block) runs in the most-constrained environment (emulation mode, minimal RAM). It carries an embedded self-identifying VERSION+signature at its very start (a JMP past a 'ATLK',version word) so the ROM/device that loaded it can re-validate it. It establishes which transport it was loaded over, then fetches STAGE 2 by reading a SIGNATURE/HEADER block first (verify a magic, e.g. 'GSOSBOOT'), and from that header learns STAGE 2's length-in-blocks. It downloads STAGE 2 to a fixed load address and JMPs to it. STAGE 1 passes forward exactly the minimum state STAGE 2 needs at FIXED low-memory cells (here: the hardware-medium byte at $E0E, the server address in the NBP buffer, the boot-unit number).
2. STAGE 2 (the loader proper) runs in a richer environment (it can init the tool/memory manager). It reads a MANIFEST (the multi-module image header table) and loads each listed module to its own fixed address (see manifest_driven_image_loader), filtering by the running configuration. It then JMPs to the final STAGE (the FST stub / OS loader).
3. The FINAL STAGE installs the permanent contract (here the FST stub's boot-volume info + the GLoader handoff) and starts the OS.

The load-address discipline is the keystone: every stage has a COMPILE-TIME-FIXED load+entry address ($1000 Fizzy, $2000 stub/FST, $6800 START.GS.OS) so an earlier stage can jmp to a later one by a literal address; stages that overlap in time are relocated out of the way first (reloc.aii / bootstrap_relocate).

## DATA MODEL

- a fixed low-memory HANDOFF block: each stage reads/writes agreed cells (BootHardware=$E0E, the NBP/server buffer $C00, boot_unit $43, MSlot $07F8) — there is no parameter passing other than these conventions.
- the stage SIGNATURE: the first bytes of each delivered block are a magic ('ATLK'+version, 'GSOSBOOT') so a stage can verify the next before trusting it.
- per-stage FIXED {loadAddr, entryAddr}.

## INVARIANTS

- the first stage is SIZE-BOUNDED to the device's first-block size; it MUST do nothing but fetch + verify + hand off (the 'lobotomized' constraint — Dispatcher.aii is explicitly capped at 3 pages).
- every cross-stage jump target is a compile-time constant address; the build links each stage to its fixed ORG.
- a stage VERIFIES the next stage's signature before jumping (boot is an untrusted-input path).
- forward state travels ONLY through the agreed fixed cells, never registers across a re-load.
- a stage that will be overwritten by a later stage relocates itself (or the later stage) out of the overlap first.

## EVIDENCE

Boot.aii: the embedded 'jmp @continue / dc.b ATLK / dc.w $2000' self-version at offset 0; the 'GSOSBOOT' checkbytes verify of the header block before reading Fizzy; fizzylen read from the header to size the Fizzy download; 'jmp fizzy' ($1000). Fizzy.aii: ORG-implied $1000; the headerloc=$E00 header-block parse; 'jmp FST_stub' ($2000); the START.GS.OS @ $6800 / GLoader2 @ $6803. Stub.aii: 'start_loc equ $6800'; the readinfile of START.GS.OS then 'jmp GLoader2'. The fixed handoff cells (BootHardware $E0E set by Boot, read by Fizzy; MSlot $07F8 set by Fizzy for GLoader).

## PROVENANCE
Mark Day (MSD), Richard B. Hoiberg (RBH), Greg Seitz, David A. Lyons (DAL), David Su (DES); Apple 1983-1993. Owned-redrawn; DES against public FIPS-46; no Apple bytes copied. occ. 1.
