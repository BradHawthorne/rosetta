# P-code Intermediate Representation Reference

**Document Version**: 1.0.0
**Applies to**: Project Rosetta 3.0.0 (`libcg`)
**Authoritative source**: `libs/libcg/include/libcg_ir.h` (opcode enum `pcode_t`),
`libs/libcg/include/libcg_types.h` (type system), `libs/libcg/src/ir.c`
(the `pcode_names[]` table and `cg_dump_ir`).

This document is a complete reference for the p-code intermediate representation
(IR) emitted by the Rosetta language front-ends — `cciigs` (C) and `pciigs`
(Pascal) — and consumed by the shared code generator `libcg`. Every opcode listed
here is verified against the live enum; opcode names and stack effects are taken
directly from `libcg_ir.h`.

---

## Overview

P-code is a stack-based, owned intermediate representation. Its design is *inspired
by* ORCA's CGI (Code Generator Interface) — the classic IIgs code-generator
contract — but the opcode set, record layout, and lowering rules are re-authored
for Rosetta and shared by every language front-end through a single library,
`libcg`. There is **one** IR and **one** code generator; the C and Pascal
compilers differ only in how they *emit* p-code, not in what the code generator
consumes.

```
  cciigs (C)  ─┐
               ├─►  libcg p-code IR  ─►  optimize  ─►  65816 codegen  ─►  peephole  ─►  asmiigs assembly
  pciigs (Pascal) ─┘   (cg_emit_*)        (optimize/dag/ssa)    (gen.c)          (peephole.c)     (emit_asm.c)
```

The front-end calls `cg_emit_*()` builder functions (see `libcg_ir.h`) to append a
linear sequence of p-code nodes. `cg_generate()` then runs the full pipeline:
IR-level optimization (constant folding, strength reduction, DAG-based CSE, SSA
constant/copy propagation, dead-code elimination), 65816 code generation, and a
native peephole pass, finally writing `asmiigs`-syntax assembly text.

### Stack model

Operations use a conceptual evaluation stack:

- Operands are pushed onto the stack.
- Operations pop their operands and push their result.
- The code generator maps these stack effects onto 65816 registers (primarily the
  16-bit accumulator) and a direct-page (DP) stack frame.

Stack-effect notation follows the enum: `(before -- after)`. For example
`PC_ADI` has effect `(a b -- a+b)`, `PC_LDC` has `( -- value)`, and `PC_STO` has
`(addr value -- )`.

### Naming convention

| Prefix | Meaning |
|--------|---------|
| `PC_`  | Executable p-code (produces 65816 instructions) |
| `DC_`  | Declarative p-code (data / structure definitions; no direct code) |

Opcode identifiers are **uppercase** C enumerators (`PC_ADI`, `DC_GLB`, …); the
`pcode_names[]` table renders each one back to its exact identifier string for
`cg_dump_ir` output.

### IR record format

Each p-code node is a `cg_ir_node_t` (`libcg_ir.h`). The relevant fields are:

| Field | Type | Purpose |
|-------|------|---------|
| `opcode` | `pcode_t` | The operation |
| `optype` | `cg_type_t` | Operand/result type (see the type table below) |
| `q`, `r`, `s` | `int32_t` | Primary / secondary / tertiary integer operands |
| `str` | `const char *` | String operand (label name, global name, string data) |
| `operand` | union | Typed immediate for `PC_LDC` (`word_val`/`long_val`/`quad_val`/`real_val`) and `DC_STR` (`str_val`) |
| `left`, `right`, `parents` | pointers / int | DAG links + CSE reference count (built by `dag.c`) |
| `next` | pointer | Linear list link |

There is **no separate `p` field** — integer operands are `q`, `r`, `s`.

---

## Type System

Operand and result types are `cg_type_t` (`libcg_types.h`), modeled after ORCA's
base-type enumeration. The `optype` field selects the width-specific lowering for
otherwise generic operations (e.g. `PC_LDC`, `PC_CNV`, comparisons).

| Type | Width (bytes) | Description |
|------|---------------|-------------|
| `CG_TYPE_BYTE` / `CG_TYPE_UBYTE` | 1 | Signed / unsigned 8-bit |
| `CG_TYPE_WORD` / `CG_TYPE_UWORD` | 2 | Signed / unsigned 16-bit (native `int` on the 65816) |
| `CG_TYPE_LONG` / `CG_TYPE_ULONG` | 4 | Signed / unsigned 32-bit |
| `CG_TYPE_LLONG` / `CG_TYPE_ULLONG` | 8 | Signed / unsigned 64-bit (C `long long`) |
| `CG_TYPE_REAL` | 4 | SANE single-precision float |
| `CG_TYPE_DOUBLE` | 8 | SANE double-precision float |
| `CG_TYPE_COMP` | 8 | SANE 64-bit integer (`comp`) |
| `CG_TYPE_EXTENDED` | 10 | SANE 80-bit extended float |
| `CG_TYPE_STRING` | — | String constant |
| `CG_TYPE_VOID` | 0 | No value |
| `CG_TYPE_POINTER` | 4 | 32-bit pointer (bank + offset) |

The 64-bit "quad" opcode family is used only where an 8-byte integer type is in
play; in practice that is C `long long`, so the quad opcodes are effectively
C-only.

---

## Data Declarations

Declarative p-codes carry storage and debug information to the code generator.
`DC_ENP` additionally acts as the trigger that finalizes a procedure and emits its
code.

| Opcode | Operands | Description |
|--------|----------|-------------|
| `DC_GLB` | `q`=size | Global variable |
| `DC_LOC` | `q`=offset, `r`=size | Local variable |
| `DC_LAB` | `q`=label_id | Label definition |
| `DC_STR` | `str`=data | String constant |
| `DC_CNS` | `q`=value | Named constant |
| `DC_PIN` | info | Procedure/function entry info |
| `DC_ENP` | — | End of procedure (triggers code generation) |
| `DC_SYM` | info | Debug symbol record |
| `DC_PRM` | `q`=offset, `r`=size | Parameter declaration |

---

## Function Entry / Exit

| Opcode | Operands | Description |
|--------|----------|-------------|
| `PC_ENT` | `q`=local_size, `r`=param_size | Function entry (builds the DP stack frame) |
| `PC_RET` | `optype`=return type | Return from function |
| `PC_NAM` | `str`=name | Function name (debug) |
| `PC_LNM` | `q`=line_number | Source line number (debug) |

---

## Load Operations

Loads push a value or an address onto the evaluation stack.

| Opcode | Stack / Operands | Description |
|--------|------------------|-------------|
| `PC_LDC` | `( -- value)`; immediate in `operand`, typed by `optype` | Load constant |
| `PC_LDO` | `q`=displacement, `str`=name; `( -- value)` | Load global |
| `PC_LOD` | `q`=offset; `( -- value)` | Load local |
| `PC_LAO` | `str`=name; `( -- addr)` | Load address of global |
| `PC_LLA` | `q`=offset; `( -- addr)` | Load address of local |
| `PC_LDA` | `q`=offset; `(addr -- value)` | Load indirect with offset |
| `PC_IND` | `q`=offset; `(addr -- value)` | Load indirect |
| `PC_LCA` | `q`=string_id; `( -- addr)` | Load string-constant address |
| `PC_LOP` | `q`=param_offset; `( -- value)` | Load parameter |
| `PC_LAP` | `q`=param_offset; `( -- addr)` | Load address of parameter |

---

## Store Operations

| Opcode | Stack / Operands | Description |
|--------|------------------|-------------|
| `PC_SRO` | `str`=name; `(value -- )` | Store global |
| `PC_STR` | `q`=offset; `(value -- )` | Store local |
| `PC_STO` | `(addr value -- )` | Store indirect |
| `PC_COP` | `q`=size; `(src_addr dst_addr -- )` | Copy block |
| `PC_CPO` | `q`=size; `(dst_addr src_addr -- )` | Copy block, operand order reversed |

---

## Arithmetic Operations

Each width has a signed and, where applicable, an unsigned family. The `optype`
field is set on the node but the family is chosen by the opcode itself.

### Word arithmetic (16-bit, signed)

| Opcode | Stack Effect | Description |
|--------|--------------|-------------|
| `PC_ADI` | `(a b -- a+b)` | Add integers |
| `PC_SBI` | `(a b -- a-b)` | Subtract integers |
| `PC_MPI` | `(a b -- a*b)` | Multiply integers |
| `PC_DVI` | `(a b -- a/b)` | Divide integers |
| `PC_MOD` | `(a b -- a%b)` | Modulus |
| `PC_NGI` | `(a -- -a)` | Negate |
| `PC_INC` | `(a -- a+q)`, `q`=amount | Increment |
| `PC_DEC` | `(a -- a-q)`, `q`=amount | Decrement |
| `PC_ABI` | `(a -- \|a\|)` | Absolute value |

### Word arithmetic (16-bit, unsigned)

| Opcode | Stack Effect | Description |
|--------|--------------|-------------|
| `PC_UMI` | `(a b -- a*b)` | Unsigned multiply |
| `PC_UDI` | `(a b -- a/b)` | Unsigned divide |
| `PC_UIM` | `(a b -- a%b)` | Unsigned modulus |

### Long arithmetic (32-bit, signed)

| Opcode | Stack Effect | Description |
|--------|--------------|-------------|
| `PC_ADL` | `(a b -- a+b)` | Add long |
| `PC_SBL` | `(a b -- a-b)` | Subtract long |
| `PC_MPL` | `(a b -- a*b)` | Multiply long |
| `PC_DVL` | `(a b -- a/b)` | Divide long |
| `PC_MDL` | `(a b -- a%b)` | Modulus long |
| `PC_NGL` | `(a -- -a)` | Negate long |
| `PC_ABL` | `(a -- \|a\|)` | Absolute long |

### Long arithmetic (32-bit, unsigned)

| Opcode | Stack Effect | Description |
|--------|--------------|-------------|
| `PC_UML` | `(a b -- a*b)` | Unsigned multiply long |
| `PC_UDL` | `(a b -- a/b)` | Unsigned divide long |
| `PC_ULM` | `(a b -- a%b)` | Unsigned modulus long |

### Quad arithmetic (64-bit, signed — C `long long`)

| Opcode | Stack Effect | Description |
|--------|--------------|-------------|
| `PC_ADQ` | `(a b -- a+b)` | Add quad |
| `PC_SBQ` | `(a b -- a-b)` | Subtract quad |
| `PC_MPQ` | `(a b -- a*b)` | Multiply quad |
| `PC_DVQ` | `(a b -- a/b)` | Divide quad |
| `PC_MDQ` | `(a b -- a%b)` | Modulus quad |
| `PC_NGQ` | `(a -- -a)` | Negate quad |

### Quad arithmetic (64-bit, unsigned)

| Opcode | Stack Effect | Description |
|--------|--------------|-------------|
| `PC_UMQ` | `(a b -- a*b)` | Unsigned multiply quad |
| `PC_UDQ` | `(a b -- a/b)` | Unsigned divide quad |
| `PC_UQM` | `(a b -- a%b)` | Unsigned modulus quad |

### Floating-point arithmetic (SANE)

Real operations are lowered to SANE (Standard Apple Numeric Environment) calls, or
to the 16.16 fixed-point runtime (`rt_fixed.s`) when the front-end is built with
`fixed_point` / `-ffixed`.

| Opcode | Stack Effect | Description |
|--------|--------------|-------------|
| `PC_ADR` | `(a b -- a+b)` | Add real |
| `PC_SBR` | `(a b -- a-b)` | Subtract real |
| `PC_MPR` | `(a b -- a*b)` | Multiply real |
| `PC_DVR` | `(a b -- a/b)` | Divide real |
| `PC_NGR` | `(a -- -a)` | Negate real |
| `PC_ABR` | `(a -- \|a\|)` | Absolute real |

---

## Bitwise Operations

### Word bitwise (16-bit)

| Opcode | Stack Effect | Description |
|--------|--------------|-------------|
| `PC_BAD` | `(a b -- a&b)` | Bitwise AND |
| `PC_BIO` | `(a b -- a\|b)` | Bitwise OR |
| `PC_BXR` | `(a b -- a^b)` | Bitwise XOR |
| `PC_BNT` | `(a -- ~a)` | Bitwise NOT (complement) |
| `PC_SHL` | `(a n -- a<<n)` | Shift left |
| `PC_SHR` | `(a n -- a>>n)` | Shift right (unsigned / logical) |
| `PC_ASR` | `(a n -- a>>n)` | Arithmetic shift right (signed) |

### Long bitwise (32-bit)

| Opcode | Stack Effect | Description |
|--------|--------------|-------------|
| `PC_BNL` | `(a b -- a&b)` | Bitwise AND long |
| `PC_BOL` | `(a b -- a\|b)` | Bitwise OR long |
| `PC_BXL` | `(a b -- a^b)` | Bitwise XOR long |
| `PC_BTL` | `(a -- ~a)` | Bitwise NOT long |
| `PC_SLL` | `(a n -- a<<n)` | Shift left long |
| `PC_SLR` | `(a n -- a>>n)` | Shift right long (unsigned) |
| `PC_SAR` | `(a n -- a>>n)` | Arithmetic shift right long (signed) |

### Quad bitwise (64-bit)

| Opcode | Stack Effect | Description |
|--------|--------------|-------------|
| `PC_BNQ` | `(a b -- a&b)` | Bitwise AND quad |
| `PC_BOQ` | `(a b -- a\|b)` | Bitwise OR quad |
| `PC_BXQ` | `(a b -- a^b)` | Bitwise XOR quad |
| `PC_BTQ` | `(a -- ~a)` | Bitwise NOT quad |
| `PC_SLQ` | `(a n -- a<<n)` | Shift left quad |
| `PC_SRQ` | `(a n -- a>>n)` | Shift right quad (unsigned) |
| `PC_SAQ` | `(a n -- a>>n)` | Arithmetic shift right quad (signed) |

> Note the AND/NOT naming: `PC_BAD`/`PC_BNL`/`PC_BNQ` are the **AND** opcodes for
> word/long/quad, while `PC_BNT`/`PC_BTL`/`PC_BTQ` are the **NOT** opcodes.

---

## Logical Operations

Short-circuit boolean operators; results are `0` or `1`.

| Opcode | Stack Effect | Description |
|--------|--------------|-------------|
| `PC_LND` | `(a b -- a&&b)` | Logical AND |
| `PC_LOR` | `(a b -- a\|\|b)` | Logical OR |
| `PC_NOT` | `(a -- !a)` | Logical NOT |

---

## Comparison Operations

Results are `0` or `1`. Signed vs. unsigned lowering is selected by `optype`.

| Opcode | Stack Effect | Description |
|--------|--------------|-------------|
| `PC_EQU` | `(a b -- a==b)` | Equal |
| `PC_NEQ` | `(a b -- a!=b)` | Not equal |
| `PC_GRT` | `(a b -- a>b)` | Greater than |
| `PC_GEQ` | `(a b -- a>=b)` | Greater or equal |
| `PC_LES` | `(a b -- a<b)` | Less than |
| `PC_LEQ` | `(a b -- a<=b)` | Less or equal |

---

## Type Conversion

| Opcode | Operands | Description |
|--------|----------|-------------|
| `PC_CNV` | `q`=from_type, `r`=to_type; `(value -- converted)` | Convert the top-of-stack value's type |

Integer-narrowing/-widening, integer↔real, and real-precision changes all flow
through `PC_CNV`; there is a single conversion opcode parameterized by the source
and destination `cg_type_t`.

---

## Control Flow

| Opcode | Operands | Description |
|--------|----------|-------------|
| `PC_FJP` | `q`=label; `(cond -- )` | Jump if false (top of stack is 0) |
| `PC_TJP` | `q`=label; `(cond -- )` | Jump if true (top of stack is nonzero) |
| `PC_UJP` | `q`=label | Unconditional jump |
| `PC_XJP` | `q`=min, `r`=max, `s`=default; `(index -- )` | Indexed jump (switch/case dispatch) |
| `PC_CUP` | `str`=name, `q`=arg_bytes | Call user procedure |
| `PC_CUI` | `q`=arg_bytes; `(addr args… -- result)` | Call indirect (through a function pointer) |
| `PC_STK` | `q`=bytes_to_pop | Stack cleanup after a call |

---

## Memory Operations

| Opcode | Operands | Description |
|--------|----------|-------------|
| `PC_MOV` | `q`=size; `(src dst -- )` | Block move |
| `PC_IXA` | `q`=element_size; `(base index -- addr)` | Index array (compute `base + index*element_size`) |

---

## Stack Manipulation

| Opcode | Operands | Description |
|--------|----------|-------------|
| `PC_POP` | `q`=bytes | Discard bytes from the top of stack |
| `PC_DUP` | — | Duplicate the top of stack |
| `PC_SWP` | — | Swap the top two stack entries |
| `PC_PSH` | — | Push a value onto the hardware stack (for tool calls) |

---

## Tool and System Calls

| Opcode | Operands | Description |
|--------|----------|-------------|
| `PC_TL1` | `q`=tool_number | Toolbox call, no return value |
| `PC_TL2` | `q`=tool_number | Toolbox call, with return value |
| `PC_TBOX` | `q`=callnum, `r`=ret_words, `s`=c_arg_bytes, `str`=packed param kinds | Full `sigdb`-driven toolbox-call frame |
| `PC_GSOS` | `q`=class-1 selector (`0x20NN`), `r`=c_arg_bytes | Class-1 GS/OS inline dispatch |

`PC_TBOX` is the C compiler's high-level toolbox call. The front-end pushes the C
arguments right-to-left as usual; the node lowers (in `gen.c`) to the byte-proven
tool-glue frame — reserve result space, re-push the C args in toolbox/Pascal
left-to-right order by ABI width, `LDX #callnum` / `JSL $E10000`, pull the result,
clean the C args, and leave the C-ABI return value (word in `A`, long/pointer in
`A:X`). The `str` operand packs one character per parameter (`'w'` = 1 word,
`'l'` = 2 words). `callnum` is the toolbox call word — function number in the high
byte, tool number in the low byte (`0xFFTT`); e.g. `NewWindow` = `0x090E`
(function `$09` of the Window Manager, tool `$0E`).

`PC_GSOS` is the C compiler's class-1 GS/OS call. The caller pushes one 4-byte
pointer to the class-1 parameter block; the node lowers to the inline dispatch
sequence (`jsl $E100A8` / `dc i2'selector'` / inline runtime-patched `dc a4`
param-block pointer) and returns the GS/OS error word.

---

## Miscellaneous

| Opcode | Operands | Description |
|--------|----------|-------------|
| `PC_NOP` | — | No operation |
| `PC_BNO` | `q`=min, `r`=max | Bounds check (optional; Pascal range checking) |
| `PC_CSP` | `q`=procedure_id | Call standard procedure |

`PC_COUNT` is the enum terminator (the number of defined p-codes); it is not an
instruction.

---

## Direct-Page Frame Layout

Function locals live in a direct-page (DP) stack frame established by `PC_ENT`.
The code generator reserves the low `CG_DP_RESERVED` (16) bytes of every frame for
scratch (`libcg_types.h`); user locals begin above this region.

```
  DP offset   Use
  ---------   ---------------------------------------------------------
  $00-$01     reserved (future: function return slot)
  $02-$03     PC_IND / PC_STO indirect pointer
  $04-$0B     multi-word value scratch (quad / float temporaries)
  $0C-$0E     frame self-pointer (CG_DP_FP) — 24-bit; large-frame locals
              (offset > 255) via  LDA [$0C],Y  so the frame always
              resolves in bank 0 regardless of DBR
  $0F         padding (keeps the reserved region even)
  $10+        user locals  (CG_DP_RESERVED = 16)
```

---

## Higher-Level Constructs Lowered to Runtime Calls

Several source-language features have **no dedicated p-code**. The front-ends
lower them to ordinary `PC_CUP` calls into the Rosetta runtime library
(`stdlib/runtime/rt.s`, or `rt_fixed.s` under fixed-point). Documenting them here
prevents the misconception that they are IR primitives:

| Source construct | Lowered to (runtime routine) |
|------------------|------------------------------|
| Pascal set union / intersection / difference | `~SETUNION` / `~SETINTER` / `~SETDIFF` |
| Pascal set membership (`in`) | `~SETIN` |
| Pascal transcendentals (`sin`/`cos`/`sqrt`/`exp`/…) | `~Sin` / `~Cos` / `~Sqrt` / `~Exp` / … |
| Pascal `round` / `trunc` | `~Round` / SANE conversion |
| Pascal `new` / `dispose` | `~NEW` / `~DISPOSE` |
| Pascal `write` / `read` family | `~WriteInt` / `~WriteString` / `~ReadInt` / … |

Consequently the IR does **not** contain dedicated set-algebra, transcendental,
square/odd, bit-field, or pre/post-increment-load opcodes — those C and Pascal
idioms are expressed with the general load/store/arithmetic opcodes above, or
lowered to runtime calls as shown.

---

## Inspecting the IR

`cg_dump_ir()` (`libcg/src/ir.c`) writes a human-readable listing of the built IR:
a header line with function/global/string/node counts, then each function's nodes
rendered via `cg_pcode_name()` (which returns the exact enum-identifier string from
`pcode_names[]`) with per-opcode operand formatting. This dump is the ground-truth
view when debugging front-end code generation.

---

## Document History

| Version | Scope | Notes |
|---------|-------|-------|
| 1.0.0 | Reference for `libcg` p-code IR | Opcode tables, stack effects, type system, and runtime-lowering notes verified against `libs/libcg/include/libcg_ir.h`, `libcg_types.h`, and `libcg/src/ir.c`. |
