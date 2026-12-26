# prim.io.manifest_driven_image_loader — CANONICAL SPEC (the config-filtered multi-module image manifest loader)

**CANONICAL PRIMITIVE:** prim.io.manifest_driven_image_loader
**TAGS:** {level: structural, form: spec-only}  DOMAIN: io/

> MODE-S distillation of the GS/OS 6.0.1 Fizzy second-stage boot loader (the header-record table walk: size_loop / load_loop / call_loop, test_load, load_one). Owned-redrawn. How a loader installs a VARIABLE set of modules from one image, each module self-describing its placement + the configurations it applies to. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The image is preceded by a MANIFEST: a contiguous array of fixed-size HEADER records, terminated by a zero-byte-count record. Each header describes one module: {byteSize, firstBlock, blockCount, loadAddr(long), maxRomVersion, whichOS, hardware}. The loader walks the manifest THREE times:

1. SIZE pass (size_loop): for each module that test_load accepts under the current config, sum blockCount -> the grand total, used only to scale a progress thermometer.
2. LOAD pass (load_loop): for each accepted module, if its load bank >= 2 allocate a fixed-address handle from the memory manager (so the MM knows the region is owned), then stream its blocks (load_one) from firstBlock to loadAddr.
3. INIT/CALL pass (call_loop): for each accepted module whose load bank >= 2 (i.e. a real protocol code module, not a low-memory datum), JSL its loadAddr passing the resolved {channel in A, romVersion in X, slot in Y} — the module installs itself (a protocol-start vector).

test_load is the CONFIG FILTER, applied identically in all three passes so the passes agree: accept the module iff (header.maxRom >= machine.romVersion) AND (header.whichOS == 0 [all] OR == bootOS) AND (header.hardware == 0 [all] OR == bootHardware). A module is invisible to ALL passes if filtered out — it is never sized, loaded, or called.

## DATA MODEL

- HEADER record (fixed size): bytes(W) firstblk(W) blocks(W) addr(L) maxrom(W) whichos(W) hardware(W). whichos: 0=all/1=GS-OS/2=P8. hardware: 0=all/1=LocalTalk/2=EtherTalk.
- the manifest base + the zero-byteCount terminator.
- the resolved config tuple {romVersion, bootOS, bootHardware} the filter tests against.

## INVARIANTS

- test_load is applied IDENTICALLY in every pass; the passes MUST agree on which modules are live (a module sized but not loaded, or loaded but not called, corrupts the install).
- the manifest is zero-terminated (byteCount==0 ends every walk).
- a module's load address is SELF-DESCRIBED in its header (the loader never computes placement); bank<2 modules are low-memory data (loaded but not MM-allocated, not called).
- the call pass passes the resolved hardware context (channel/rom/slot) so each module self-configures to the live transport.
- the progress total is computed BEFORE loading (the size pass) so the thermometer is monotone.

## EVIDENCE

Fizzy.aii: the 'header record' definition (bytes/firstblk/blocks/addr/maxrom/whichos/hardware); size_loop summing header.blocks for test_load-accepted entries; load_loop's 'cmp #2 / blt skip_mm' bank gate before _NewHandle; call_loop's 'lda channel / ldx romvers / ldy ATSlot / jsl the_jump'; test_load's three-clause filter (maxrom/whichos/hardware) with the dc.b $90 skip-CLC trick. The 1-Apr-92 MSD note ('the reserved word is now the hardware type: 0=all,1=LocalTalk,2=EtherTalk') dates the filter's hardware clause.

## PROVENANCE
Mark Day (MSD), Richard B. Hoiberg (RBH), Greg Seitz, David A. Lyons (DAL), David Su (DES); Apple 1983-1993. Owned-redrawn; DES against public FIPS-46; no Apple bytes copied. occ. 1.
