# prim.system.stack_built_tool_thunk — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.stack_built_tool_thunk`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Invoke a routine whose entry point is published only as a 3-byte (addr,bank) value in a tool table and whose ABI is 'enter by RTL' (not JSL), by hand-constructing both the inbound and the return frame on the stack. (1) Set up the tool's parameters the way it expects (zero a FLAGS area, push long pointers to the result and input buffers, push the command number, push the dummy alignment bytes the tool's own prologue will discard). (2) Push a RETURN frame: the bank byte of a LOCAL label (^FDB_TOOL_RTN) then the (label-1) address — so when the tool finishes with its terminal RTL, it lands at FDB_TOOL_RTN in this code. (3) Read the TOOL ENTRY address as 3 bytes from the tool table (FDB_TOOL_ADDR or RD_KEY_DATA = an index*4 + $8000 slot) and push it (bank then addr). (4) Execute RTL: the RTL pops the just-pushed tool entry and transfers control INTO the tool as if returning to it — the 'RTL-as-call' trampoline. (5) The tool runs, consumes its params, and RTLs, which pops the return frame and lands at FDB_TOOL_RTN; there the code pulls the 3 garbage/alignment bytes back off and reads the RESULT from the agreed buffer. This is how the diagnostic reads the FDB (ADB key-micro) ROM byte-by-byte and the key-micro version via the GS/OS-resident FDB toolset, from ROM, without a JSL the tool ABI does not support.

## DATA MODEL
the stack frame: [params: FLAGS-zeroed, ^RESULT/|RESULT long ptr, ^POINTER/|POINTER long ptr, command#, dummy bytes] then [return frame: ^localRtn, localRtn-1] then [tool entry: ^entry, entry] with RTL as the launcher; the tool table entry = 3 bytes at (index*4 + $8000) (FDB_TOOL_ADDR=11*4+$8000, RD_KEY_DATA=10*4+$8000); RESULT = the agreed output buffer; FLAGS = the tool's status area.

## INVARIANTS
- control enters the tool by RTL (not JSL) because the tool's published entry + ABI expect it — pushing the entry address and RTL'ing is the trampoline that satisfies a routine you may only 'return into'
- the return frame (^localRtn, localRtn-1) is pushed BENEATH the tool entry so the tool's own terminal RTL lands back in this code — the caller pre-stages its OWN return address as part of the tool's stack contract
- the address pushed is (target-1) because RTL increments the popped address by one — pushing the true address would enter one byte late (the standard RTL-trampoline rule)
- the tool entry comes from a TOOL TABLE at a fixed (index*4 + $8000) slot, read at runtime — the entry is resolved indirectly, not hardcoded, so a tool relocation does not break the call
- the dummy/alignment bytes pushed before the call MUST be pulled back off at the return label — the frame the tool leaves is the frame the caller must unwind; a mismatched push/pull count corrupts the stack
- the FLAGS area is zeroed before the call (the tool reads it as in/out status) — the technique includes initializing the tool's status block, not just the param pointers

## EVIDENCE
R_FDB (USE_FDB_TOOL path) + GETVERSION (tool path) + FDB_TOOL_RTN / FDB_TOOL_RTN2 read in full in DIAG.TESTS.aii; the FLAGS-zero, the PEA-long-pointer param push, the command-number push, the dummy-byte push, the (^localRtn, localRtn-1) return-frame push, the (^entry, entry) tool-table-resolved entry push, the RTL launch, and the pull-garbage / read-RESULT epilogue are all explicit. The tool-table slots (FDB_TOOL_ADDR, RD_KEY_DATA = index*4+$8000) are in DIAG.MACROS.aii.

## PROVENANCE
Karl Grabe (KG), J.R. (JR), R.Carr, Ray Montagne (RBM), Gus Andrade (GA), Fern Bachman (FAB), BS Soh, M.S. Askins (MSA); (C) Apple 1985-1989. MODE-S owned-redrawn. occ. 1.
