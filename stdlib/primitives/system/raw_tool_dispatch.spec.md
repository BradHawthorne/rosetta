# prim.system.raw_tool_dispatch — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.system.raw_tool_dispatch`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `system/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

# prim.system.raw_tool_dispatch — CANONICAL SPEC (call a toolbox function by number via the $E10000 vector)

**CANONICAL PRIMITIVE:** prim.system.raw_tool_dispatch
**TAGS:** {level: kernel, form: asm}  DOMAIN: system/

> MODE-S source-input distillation of the GS/OS 6.0.1 Monitor CDEV's `ldx #$3c10 / jsl $e10000` SetCtlValueByID call (Monitor.aii, DAL 1992). Owned-redrawn. The IIgs Toolbox is reached through a single fixed entry ($E10000) with the function selector in X = (toolset_number << 8) | function_number; this is the primitive underneath every `_ToolName` macro. A caller uses it raw when the assembly include set has no inline macro for that call.

## ALGORITHM (language-neutral, owned-redrawn)

1. Push the function's stack arguments per its Pascal-style ABI (result space first if it returns).
2. Load X := (toolset << 8) | call.  (Monitor: $3C10 = toolset $10 (16, Control Manager) / call $3C (SetCtlValueByID).)
3. jsl $E10000 — the Toolbox Dispatcher trampolines to the resolved function; it pops the args (callee-pops) and leaves any result.

The X encoding is little-endian-on-the-wire: high byte = call number, low byte = toolset number, so $3C10 reads as call $3C of toolset $10.

## DATA MODEL
- the dispatcher vector: $E10000 (the Tool Locator's master dispatch).
- the selector word in X: (call_number << 8) | toolset_number.
- the call's own Pascal ABI (args + optional result on the stack, callee-pops).

## INVARIANTS
1. SELECTOR IS (CALL<<8)|TOOLSET: the X word packs the function number in the HIGH byte and the toolset in the LOW byte; $3C10 = call $3C, toolset $10. (Getting the order backwards calls the wrong function — the recurring footgun.)
2. PASCAL ABI HOLDS WHETHER MACRO'D OR RAW: the raw form pushes EXACTLY the args the `_ToolName` macro would; the dispatcher is callee-pops, so the caller pushes result-space + args and reads the result after.
3. RAW == MACRO: `ldx #sel / jsl $E10000` is semantically identical to the inline-macro form; raw is used only when the include set lacks the macro (forward-compat: a newer toolset call can be invoked before its macro ships).
4. NATIVE 16-BIT CONTEXT: the call is made in 16-bit native mode (the standard toolbox context); E/M/X must be set per the Toolbox convention before the jsl.

## EVIDENCE
- Monitor.aii (twice): `ldx #$3c10 / jsl $e10000` each preceded by the SetCtlValueByID arg push (value, window-ptr, ID-high, ID-low) and each commented `;\t_SetCtlValueByID` — the author documents the raw call IS the macro. NewInterface.h confirms the toolset/call mapping (the inline(0xNN10,dispatcher) pattern: GetCtlHandleFromID = 0x3010 = call $30 toolset $10).

## PROVENANCE
GS/OS 6.0.1 Monitor control panel — David A. Lyons, 1992. (c) Apple 1992. occ. 1. SIBLING of prim.io.transport_dispatch (the AppleTalk RamDispatch). CROSS-LEG: the ADR-0009 bus-trace oracle keys on this $E10000 dispatch. MODE-S; no Apple code copied.

## IMPL (LAYER 2)
asm `_RawTool &toolset,&call` -> `ldx #(&call<<8)|&toolset / jsl $E10000`. INPUT: args per the called function; X loaded by the macro. CLOBBERS: per the called function.
