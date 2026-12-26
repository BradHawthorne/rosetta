# prim.io.code_resource_converter — CANONICAL SPEC (the relocate-on-read code-resource converter)

**CANONICAL PRIMITIVE:** `prim.io.code_resource_converter`
**TAGS:** `{level: manager, form: spec-only}`  **DOMAIN:** `io/`

> Source-input distillation of the GS/OS 6.0.1 Misc Toolset Converter (GetCodeResConverter +
> CodeResourceConverter, Steven Glass 1988-89). Owned-redrawn. A Resource-Manager converter for CODE
> resources (defprocs) that, on READ, runs the loaded bytes through the System Loader to OMF-RELOCATE
> them in place — so a code resource is loadable-and-runnable straight from the resource fork. The
> concrete instance of typed_converter_registry whose distinctive act is relocate-on-load. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

GetCodeResConverter returns the ADDRESS of the converter routine, so any client (not just the Control
Manager) can register it with the Resource Manager for the code-resource type. The converter is the
standard 3-command ResourceConverter (a command-indexed jump table, prim.io.typed_converter_registry):
- READ (cmd 0): read the raw resource bytes into memory (via the Resource Mgr's internal read, $2012),
  then RELOCATE: find the loaded data's userID, call the System Loader InitialLoad2 with input-type 4
  (memory-to-memory load that stays OUT of the loader's segment table) pointing at a {ptr,size} packet,
  yielding relocated code; FindHandle the relocated block, DISPOSE the old (unrelocated) handle, and
  store the new (relocated) handle into the resource reference record. So the resource the caller gets is
  already a runnable, relocated code segment.
- WRITE (cmd 1): write the resource bytes back to disk ($2013) — no relocation (the stored form is the
  unrelocated OMF).
- DISKSIZE (cmd 2): return GetHandleSize of the resource's handle (the on-disk byte count).
The converter sets the carry correctly on exit (`cmp #1`) and shifts the return frame up 10 bytes to
strip its parameters (the standard converter callee-pops frame).

## DATA MODEL

- ResRefRecord: {resType:W, resID:L, resOffset:L, resAttr:W, resSize:L, resHandle:L} — the converter
  reads/writes resHandle in place (swaps the unrelocated handle for the relocated one).
- converter ABI: {result:L, convertCmd:W (0/1/2), convertParam:L, resPtr:L} on the stack; cmd indexes a
  3-entry jump table (ConvertRead/Write/DiskSize).
- the relocate packet: {ptr, size} passed to InitialLoad2 with mem-type 4 (mem-to-mem, no loader table).

## INVARIANTS

- a CODE resource is RELOCATED ON READ (not at use time) — the resource fork stores unrelocated OMF, the
  converter makes it runnable; this is why a defproc resource can be loaded and JSL'd directly.
- the read path DISPOSES the original unrelocated handle after FindHandle on the relocated block — no
  handle leak; the resHandle field is updated to the relocated handle so the Resource Mgr tracks the
  right block.
- InitialLoad2 is called with input-type 4 (memory-to-memory, stays OUT of the loader's segment table) —
  the relocated code is NOT registered as a loaded segment (it is resource-owned, not loader-owned).
- the converter is the standard command-indexed ResourceConverter (typed_converter_registry shape):
  read/write/disksize via a 3-entry jump table; the frame is shifted up 10 bytes on exit (callee-pops).
- GetCodeResConverter exposes the routine address so the converter is reusable independent of the
  Control Manager (the converter is not Control-Mgr-private).

## EVIDENCE

The Misc Toolset Converter (CodeResourceConverter): `ldx ConvertCmd / jsr (ConvertCmdTable,x)` (the 3-cmd dispatch);
ConvertRead: `jsl $E100B0 ($2012 read)`, then `_InitialLoad2` with `PushWord #4` (mem-to-mem input type)
on a {ptr,size} packet, `_FindHandle`, `_DisposeHandle` (old), store new into `resRefRecord.resHandle`.
ConvertWrite: `jsl $E100B0 ($2013 write)`. ConvertDiskSize: `_GetHandleSize` of resHandle. GetCodeRes
Converter: returns `#CodeResourceConverter` address. The frame `stx RTL1+10 / plx*5` strip. SEG 1988-89.

## PROVENANCE

GS/OS 6.0.1 Misc Toolset Converter — Steven Glass (SEG), 1988-89. (C) Apple 1988-1989. occ. 1.
No Apple code copied.

## IMPL (LAYER 2) — ON DEMAND

spec-only: the relocate-on-read code-resource converter (a typed_converter_registry instance whose read
bounces through the loader). Defproc/CDEF resources (custom skin defprocs) load through
exactly this path — a custom CDEF resource is relocated-on-read into runnable code.
