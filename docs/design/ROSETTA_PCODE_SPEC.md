# Rosetta P-Code (RPC) Specification v1.0

A 65816-optimized bytecode format that serializes libcg's internal IR for portable
distribution, source-level debugging, and interpreted execution via a compact
P-Machine Emulator (PME).

Users wanting 8-bit p-code should use Apple Pascal's existing UCSD P-Machine.
Rosetta P-Code targets the 65816 exclusively.

> **Implementation status (toolchain 3.0.0).** This document specifies two layers
> that sit at different maturity levels — keep the distinction in mind while reading:
>
> - **Shipping & tested.** The p-code *intermediate representation* itself — the
>   `pcode_t` opcode set (`libs/libcg/include/libcg_ir.h`) and the `cg_type_t` type
>   system (`libs/libcg/include/libcg_types.h`) — together with its lowering to
>   native 65816 assembly in `libs/libcg/src/gen.c`. This is the path `cciigs` and
>   `pciigs` use today; it is exercised by the toolchain's **201/201** serial test
>   gate (`libs/libcg/tests/test_libcg.c`, `apps/cciigs/tests/test_codegen.c`,
>   `apps/pciigs/tests/test_codegen.c`).
> - **Specification / planned.** The `.rpc` *container format* (Section 6) and the
>   **P-Machine Emulator (PME)** interpreter (Section 7). No `rpc.c` serializer or
>   PME runtime exists in the tree yet. The opcode *byte* assignments in Section 4
>   track the `pcode_t` enum ordinal (base `$60`) and are **not frozen** until
>   `.rpc` emission ships.
>
> `3.0.0` is the canonical toolchain version; `RPC v1.0` / the `"RPC\x01"` magic is
> this container format's own revision, independent of the toolchain version.

---

## 1. Architecture Overview

```
                    Source Code
                    (C or Pascal)
                         |
                    +---------+
                    | cciigs  |  or  | pciigs |
                    +---------+      +--------+
                         |
                    +----------+
                    |  libcg   |  (p-code IR builder)
                    +----------+
                    /          \
           +-------+          +--------+
           | gen.c |          | rpc.c* |  <-- serialize IR to .rpc  (*planned)
           +-------+          +--------+
              |                   |
         .s assembly         .rpc bytecode
              |                   |
         +----------+       +----------+
         | asmiigs  |       |  PME*    |  <-- 65816 interpreter    (*planned)
         +----------+       +----------+
              |                   |
         .omf native         interpreted
         execution           execution
```

`gen.c` (left branch) is the shipping code generator; `rpc.c` and the PME
(`*`, right branch) are the specified-but-unimplemented interpreted tier.

**Three execution tiers from one source:**
- **Native compiled** *(shipping)*: pciigs/cciigs -> libcg -> gen.c -> .s -> asmiigs -> .omf (fastest)
- **Rosetta P-Code interpreted** *(planned)*: pciigs/cciigs -> libcg -> rpc.c -> .rpc -> PME (portable)
- **UCSD P-Code** *(shipping, read-only)*: `deasmiigs --format pascal` decodes Apple Pascal
  `.CODE` files (archaeology / disassembly, not compilation)

---

## 2. Type System

Directly from `libcg_types.h` (cg_type_t enum):

| ID | Type | Size | Description |
|----|------|------|-------------|
| 0 | BYTE | 1 | Signed 8-bit |
| 1 | UBYTE | 1 | Unsigned 8-bit |
| 2 | WORD | 2 | Signed 16-bit (native int) |
| 3 | UWORD | 2 | Unsigned 16-bit |
| 4 | LONG | 4 | Signed 32-bit |
| 5 | ULONG | 4 | Unsigned 32-bit |
| 6 | LLONG | 8 | Signed 64-bit |
| 7 | ULLONG | 8 | Unsigned 64-bit |
| 8 | REAL | 4 | SANE single (32-bit IEEE) |
| 9 | DOUBLE | 8 | SANE double (64-bit IEEE) |
| 10 | COMP | 8 | SANE comp (64-bit integer) |
| 11 | EXTENDED | 10 | SANE extended (80-bit IEEE) |
| 12 | STRING | var | String constant |
| 13 | VOID | 0 | No value |
| 14 | POINTER | 4 | 4-byte long pointer (24-bit effective address, 16 MB space) |

### Comparison with UCSD P-Code Types

| Feature | UCSD P-Code | Rosetta P-Code |
|---------|-------------|----------------|
| Word size | 16-bit only | 8/16/32/64-bit native |
| Integers | 16-bit signed | 8 integer types (signed+unsigned, 8-64 bit) |
| Pointers | 16-bit (64K) | 24-bit (16MB, bank-relative) |
| Floats | None (library kludge) | 4 SANE types (single/double/comp/extended) |
| Strings | Length-prefix, max 255 | Length-prefix + null-terminated |
| Sets | 256-bit (32 bytes) | 256-bit (32 bytes), same |
| Boolean | 16-bit word | 16-bit word (0=false, nonzero=true) |
| Unsigned | None | Full unsigned variants at every width |
| Type IDs | Implicit | Explicit byte in operand encoding |

---

## 3. Register Model

### PME Virtual Registers (mapped to 65816 hardware) — *planned*

| Register | 65816 Mapping | Purpose |
|----------|---------------|---------|
| SP | Hardware S | Evaluation stack pointer (grows downward) |
| FP | Hardware DP | Frame pointer (local variable base) |
| IPC | DP $02-$04 | 24-bit instruction pointer (software) |
| GP | DP $06-$08 | 24-bit global data pointer (software) |
| SEG | DP $0A-$0B | Current segment index (software) |

The DP offsets above are the PME's *proposed* overlay of the codegen-reserved
Direct-Page window (see the frame layout below). They will be finalized against
the shipping reserved-region layout when the PME is implemented; native code
generated by `gen.c` uses that window for indirect-pointer and multi-word scratch
(`libcg_types.h`), not for a software IPC.

### Stack Frame Layout (identical to native compiled code)

```
High addresses:
  [caller's frame]
  [arguments]            <- FP + local_size + 4
  [return address, 3B]   <- JSL return (bank:PC)
  [saved FP, 2B]         <- PHD
  [local variables]      <- FP + CG_DP_RESERVED ... FP + local_size - 1
  [reserved DP scratch]  <- FP $00-$0F (CG_DP_RESERVED = 16;
                             frame self-pointer at CG_DP_FP = $0C)
Low addresses:
  SP (evaluation stack top, grows down)
```

**Key design decision:** The PME uses the *exact same* stack frame layout as native
compiled code. PME-interpreted procedures can call native-compiled procedures (and
vice versa) with zero marshaling overhead. Mixed execution is free.

---

## 4. Opcode Encoding

### 4.1 Short Forms ($00-$57) -- 88 opcodes

The most common operations encoded without operand bytes:

```
$00-$1F  SLDC 0-31     Push small constant (0-31)             32 opcodes
$20-$2F  SLDL 1-16     Short load local word (offset 1-16)    16 opcodes
$30-$3F  SLDO 1-16     Short load global word (offset 1-16)   16 opcodes
$40-$47  SIND 0-7      Short indirect load (offset 0-7)        8 opcodes
$48-$4F  SSTL 1-8      Short store local word (offset 1-8)     8 opcodes
$50-$57  SSTO 1-8      Short store global word (offset 1-8)    8 opcodes
$58-$5F  (reserved)    Future short forms                       8 opcodes
```

### 4.2 Named Operations ($60-$FE) -- 159 slots

Maps 1:1 to libcg's `pcode_t` enum (**116 opcodes defined, 43 reserved**). Each
opcode's byte value is its `pcode_t` enum ordinal plus `$60`; the assignments
below are regenerated from the current enum in `libs/libcg/include/libcg_ir.h`
(`DC_GLB` = ordinal 0 = `$60` … `PC_CSP` = ordinal 115 = `$D3`).

#### Declarations ($60-$68)
```
$60  DC_GLB   W           Global variable (size)
$61  DC_LOC   W,W         Local variable (offset, size)
$62  DC_LAB   W           Label definition (label_id)
$63  DC_STR   STR         String constant (length + data)
$64  DC_CNS   D           Named constant (value)
$65  DC_PIN   ...         Procedure entry info
$66  DC_ENP   -           End of procedure
$67  DC_SYM   STR         Debug symbol record
$68  DC_PRM   W,W         Parameter declaration (offset, size)
```

#### Function Entry/Exit ($69-$6C)
```
$69  PC_ENT   W,W         Enter function (local_size, param_size)
$6A  PC_RET   UB          Return (type_id)
$6B  PC_NAM   STR         Function name
$6C  PC_LNM   W           Line number
```

#### Loads ($6D-$76)
```
$6D  PC_LDC   UB,val      Load constant (type_id + typed value)
$6E  PC_LDO   STR,UB      Load global (name, type_id)
$6F  PC_LOD   W,UB        Load local (offset, type_id)
$70  PC_LAO   STR         Load address of global (name)
$71  PC_LLA   W           Load address of local (offset)
$72  PC_LDA   W,UB        Load indirect+offset (offset, type_id)
$73  PC_IND   W,UB        Load indirect (offset, type_id)
$74  PC_LCA   W           Load string constant address (string_id)
$75  PC_LOP   W,UB        Load parameter (offset, type_id)
$76  PC_LAP   W           Load address of parameter (offset)
```

#### Stores ($77-$7B)
```
$77  PC_SRO   STR,UB      Store global (name, type_id)
$78  PC_STR   W,UB        Store local (offset, type_id)
$79  PC_STO   UB          Store indirect (type_id)
$7A  PC_COP   W           Copy block (size)
$7B  PC_CPO   W           Copy block reversed (size)
```

#### Word Arithmetic -- 16-bit ($7C-$84)
```
$7C  PC_ADI   -           Add integers       (a b -- a+b)
$7D  PC_SBI   -           Subtract integers  (a b -- a-b)
$7E  PC_MPI   -           Multiply integers  (a b -- a*b)
$7F  PC_DVI   -           Divide integers    (a b -- a/b)
$80  PC_MOD   -           Modulus            (a b -- a%b)
$81  PC_NGI   -           Negate integer     (a -- -a)
$82  PC_INC   W           Increment          (a -- a+q)
$83  PC_DEC   W           Decrement          (a -- a-q)
$84  PC_ABI   -           Absolute value     (a -- |a|)
```

#### Unsigned Word Arithmetic ($85-$87)
```
$85  PC_UMI   -           Unsigned multiply  (a b -- a*b)
$86  PC_UDI   -           Unsigned divide    (a b -- a/b)
$87  PC_UIM   -           Unsigned modulus   (a b -- a%b)
```

#### Long Arithmetic -- 32-bit ($88-$8E)
```
$88  PC_ADL   -           Add long       (a b -- a+b)
$89  PC_SBL   -           Subtract long  (a b -- a-b)
$8A  PC_MPL   -           Multiply long  (a b -- a*b)
$8B  PC_DVL   -           Divide long    (a b -- a/b)
$8C  PC_MDL   -           Modulus long   (a b -- a%b)
$8D  PC_NGL   -           Negate long    (a -- -a)
$8E  PC_ABL   -           Absolute long  (a -- |a|)
```

#### Unsigned Long ($8F-$91)
```
$8F  PC_UML   -           Unsigned multiply long
$90  PC_UDL   -           Unsigned divide long
$91  PC_ULM   -           Unsigned modulus long
```

#### Quad Arithmetic -- 64-bit ($92-$97)
```
$92  PC_ADQ   -           Add quad       (a b -- a+b)
$93  PC_SBQ   -           Subtract quad  (a b -- a-b)
$94  PC_MPQ   -           Multiply quad  (a b -- a*b)
$95  PC_DVQ   -           Divide quad    (a b -- a/b)
$96  PC_MDQ   -           Modulus quad   (a b -- a%b)
$97  PC_NGQ   -           Negate quad    (a -- -a)
```

#### Unsigned Quad ($98-$9A)
```
$98  PC_UMQ   -           Unsigned multiply quad
$99  PC_UDQ   -           Unsigned divide quad
$9A  PC_UQM   -           Unsigned modulus quad
```

#### Quad Bitwise ($9B-$A1)
```
$9B  PC_BNQ   -           Bitwise AND quad
$9C  PC_BOQ   -           Bitwise OR quad
$9D  PC_BXQ   -           Bitwise XOR quad
$9E  PC_BTQ   -           Bitwise NOT quad
$9F  PC_SLQ   -           Shift left quad
$A0  PC_SRQ   -           Shift right quad (unsigned)
$A1  PC_SAQ   -           Arith shift right quad (signed)
```

#### Float Arithmetic ($A2-$A7)
```
$A2  PC_ADR   -           Add real       (a b -- a+b)
$A3  PC_SBR   -           Subtract real  (a b -- a-b)
$A4  PC_MPR   -           Multiply real  (a b -- a*b)
$A5  PC_DVR   -           Divide real    (a b -- a/b)
$A6  PC_NGR   -           Negate real    (a -- -a)
$A7  PC_ABR   -           Absolute real  (a -- |a|)
```

#### Word Bitwise -- 16-bit ($A8-$AE)
```
$A8  PC_BAD   -           Bitwise AND    (a b -- a&b)
$A9  PC_BIO   -           Bitwise OR     (a b -- a|b)
$AA  PC_BXR   -           Bitwise XOR    (a b -- a^b)
$AB  PC_BNT   -           Bitwise NOT    (a -- ~a)
$AC  PC_SHL   -           Shift left     (a n -- a<<n)
$AD  PC_SHR   -           Shift right    (a n -- a>>n) unsigned
$AE  PC_ASR   -           Arith shift right (a n -- a>>n) signed
```

#### Long Bitwise -- 32-bit ($AF-$B5)
```
$AF  PC_BNL   -           Bitwise AND long
$B0  PC_BOL   -           Bitwise OR long
$B1  PC_BXL   -           Bitwise XOR long
$B2  PC_BTL   -           Bitwise NOT long
$B3  PC_SLL   -           Shift left long
$B4  PC_SLR   -           Shift right long (unsigned)
$B5  PC_SAR   -           Arith shift right long (signed)
```

#### Logical ($B6-$B8)
```
$B6  PC_LND   -           Logical AND (short-circuit)
$B7  PC_LOR   -           Logical OR  (short-circuit)
$B8  PC_NOT   -           Logical NOT
```

#### Comparisons ($B9-$BE)
```
$B9  PC_EQU   UB          Equal          (type_id)
$BA  PC_NEQ   UB          Not equal      (type_id)
$BB  PC_GRT   UB          Greater than   (type_id)
$BC  PC_GEQ   UB          Greater/equal  (type_id)
$BD  PC_LES   UB          Less than      (type_id)
$BE  PC_LEQ   UB          Less/equal     (type_id)
```

#### Type Conversion ($BF)
```
$BF  PC_CNV   UB,UB       Convert (from_type_id, to_type_id)
```

#### Control Flow ($C0-$C6)
```
$C0  PC_FJP   W           Jump if false (label_id)
$C1  PC_TJP   W           Jump if true  (label_id)
$C2  PC_UJP   W           Unconditional jump (label_id)
$C3  PC_XJP   W,W,W,...   Switch (min, max, default_label, table...)
$C4  PC_CUP   STR,W,UB    Call procedure (name, arg_bytes, return_type)
$C5  PC_CUI   W,UB        Call indirect (arg_bytes, return_type)
$C6  PC_STK   W           Stack cleanup (bytes_to_pop)
```
(`PC_CSP` is grouped with Miscellaneous below, matching the enum order.)

#### Memory ($C7-$C8)
```
$C7  PC_MOV   W           Block move (size)
$C8  PC_IXA   W           Index array (element_size)
```

#### Stack ($C9-$CC)
```
$C9  PC_POP   W           Discard bytes from stack
$CA  PC_DUP   UB          Duplicate top (type_id for sizing)
$CB  PC_SWP   -           Swap top two words
$CC  PC_PSH   -           Push to hardware stack (for tool calls)
```

#### Tool / System Calls ($CD-$D0)
```
$CD  PC_TL1   W           Tool call, no return (tool_number)
$CE  PC_TL2   W           Tool call, with return (tool_number)
$CF  PC_TBOX  W,W,W,STR   sigdb-driven toolbox frame: callnum ($FFTT),
                          ret_words, c_arg_bytes, packed param-kind string
                          ('w' = 1 word, 'l' = 2 words). Re-pushes the
                          C-ABI args in toolbox/Pascal order, then
                          LDX #callnum / JSL $E10000.
$D0  PC_GSOS  W,W         Class-1 GS/OS inline dispatch: selector (0x20NN),
                          c_arg_bytes. Patches the param-block pointer into
                          an inline `dc a4` slot, then JSL $E100A8.
```

#### Miscellaneous ($D1-$D3)
```
$D1  PC_NOP   -           No operation
$D2  PC_BNO   W,W         Bounds check (min, max)
$D3  PC_CSP   W           Call standard procedure (procedure_id)
```

#### Reserved ($D4-$FE) -- 43 slots for future expansion

### 4.3 Extended Escape ($FF)

```
$FF  UB       Extended opcode prefix -- next byte selects from 256 additional opcodes
```

#### Extended Opcodes ($FF $xx)

```
$FF $00  DBGFILE  STR     Debug: set source filename
$FF $01  DBGVAR   STR,W   Debug: declare variable (name, DP offset)
$FF $02  GSOS     W       GS/OS call (call_number)
$FF $03  PRODOS   UB      ProDOS 8 MLI call
$FF $04  YIELD    -       Cooperative multitasking yield
$FF $05  ASSERT   W       Debug assertion (line number)
$FF $06-$FF      (reserved for future expansion)
```

> The `$FF` extended block is **proposed** for the PME container. The shipping IR
> already handles toolbox and GS/OS calls through the first-class `PC_TBOX`,
> `PC_GSOS`, `PC_TL1`, and `PC_TL2` opcodes above (lowered natively in `gen.c`);
> `$FF $02 GSOS` here is a container-level placeholder, not a second GS/OS path.

---

## 5. Operand Encoding Formats

| Format | Size | Description |
|--------|------|-------------|
| - | 0 | No operand |
| UB | 1 | Unsigned byte (0-255) |
| SB | 1 | Signed byte (-128..+127) |
| W | 2 | Little-endian 16-bit word |
| D | 4 | Little-endian 32-bit dword |
| Q | 8 | Little-endian 64-bit qword |
| T | 10 | SANE extended (80-bit IEEE 754) |
| STR | 1+n | UB length byte + n ASCII characters |
| val | varies | Type-dependent: UB type_id followed by W/D/Q/T value |

---

## 6. File Format (.rpc)

```
Offset  Size  Description
------  ----  -----------
0x00    4     Magic: "RPC\x01"
0x04    2     Version (major.minor = 1.0)
0x06    2     Flags (bit 0: debug info present, bit 1: optimized)
0x08    2     Target CPU (0=p-code only, 1=65816, 2=65C816)
0x0A    2     Segment count
0x0C    2     Entry segment index
0x0E    2     Entry procedure index
0x10    4     String table offset (from file start)
0x14    4     String table size
0x18    4     Debug info offset (0 = none)
0x1C    4     Debug info size
0x20    4     Minimum stack size (bytes)
0x24    4     Global data size (bytes)
0x28    216   Reserved (zero-fill)
--- 256 bytes total header ---

Segment Table (32 bytes per segment, immediately follows header):
  +0   16    Name (null-terminated, space-padded)
  +16   4    Code offset (from file start)
  +20   4    Code size (bytes)
  +24   4    Data size (global/static data for this segment)
  +28   2    Procedure count
  +30   2    Kind (0=code, 1=data, 2=unit)

Procedure Table (16 bytes per proc, follows segment table):
  +0    4    Entry offset (within segment code)
  +4    2    Lex level
  +6    2    Param size (bytes)
  +8    2    Local size (bytes)
  +10   2    Return type (cg_type_t ID)
  +12   2    Flags (bit 0: forward-declared, bit 1: inline hint)
  +14   2    Name offset (into string table)

Code Sections (one per segment, at offsets given in segment table):
  Raw p-code bytecodes as defined in Section 4

String Table:
  Concatenated null-terminated strings, referenced by offset

Debug Info (optional):
  Line mapping entries: (code_offset:W, source_line:W, file_index:UB)*
  Followed by file path table: (path:STR)*
```

---

## 7. PME Interpreter Core (65816 Assembly)

### 7.1 Dispatch Loop (~20 cycles per dispatch)

```asm
; PME registers (in Direct Page):
;   DP $02-$04: IPC (24-bit instruction pointer)
;   DP $06-$08: GP  (24-bit global data pointer)
;   DP $0A-$0B: SEG (segment index)
;   S register:  SP  (evaluation stack)
;   DP register: FP  (frame pointer)

pme_dispatch:
        SEP  #$20               ; 8-bit A
        LDA  [$02]              ; fetch opcode via [IPC] (24-bit indirect)
        REP  #$20               ; 16-bit A
        AND  #$00FF             ; zero-extend
        INC  $02                ; advance IPC (low 16 bits)
        ASL  A                  ; x2 for jump table
        TAX
        JMP  (_op_table,X)      ; dispatch (~20 cycles total)
```

### 7.2 Example Handlers

```asm
; --- PC_ADI: Add two 16-bit integers ---
op_ADI:
        PLA                     ; pop B
        CLC
        ADC  1,S                ; add to A (new TOS)
        STA  1,S                ; store result
        JMP  pme_dispatch       ; ~18 cycles

; --- PC_ADL: Add two 32-bit longs ---
op_ADL:
        PLA                     ; B low
        PLX                     ; B high
        CLC
        ADC  1,S                ; add low words
        STA  1,S
        TXA
        ADC  3,S                ; add high words + carry
        STA  3,S
        JMP  pme_dispatch       ; ~30 cycles

; --- SLDC n: Push small constant (opcodes $00-$1F) ---
op_SLDC:
        ; A already contains the opcode byte = the constant value
        PHA
        JMP  pme_dispatch       ; ~8 cycles

; --- PC_LOD: Load local variable ---
op_LOD:
        JSR  fetch_word         ; read W operand (offset) into A
        JSR  fetch_byte         ; read UB operand (type) into X
        TAY                     ; Y = offset
        LDA  (FP),Y             ; load from frame (DP-relative)
        PHA
        JMP  pme_dispatch       ; ~28 cycles (word case)

; --- PC_CUP: Call user procedure ---
op_CUP:
        ; Fetch name (resolve to code address), arg_bytes, return_type
        ; Then: save IPC, set up new frame, jump to target
        ; Uses same prologue as native: TSC; SBC#n; TCS; PHD; TCD
        ...

; --- PC_TL1: Toolbox call ---
op_TOOL:
        JSR  fetch_word         ; A = tool number ($XXYY)
        TAX                     ; X = tool number
        JSL  $E10000            ; IIgs toolbox dispatch
        JMP  pme_dispatch
```

### 7.3 Performance Estimate

| Operation | UCSD PME (6502) | Rosetta PME (65816) | Native Compiled |
|-----------|:---:|:---:|:---:|
| Dispatch loop | ~40 cycles | ~20 cycles | 0 (no dispatch) |
| ADI (16-bit add) | ~80 cycles | ~38 cycles | ~6 cycles |
| ADL (32-bit add) | N/A (library) | ~50 cycles | ~20 cycles |
| LOD (load local) | ~60 cycles | ~48 cycles | ~8 cycles |
| Toolbox call | N/A | ~30 cycles + tool | ~10 cycles + tool |

**~2x faster than UCSD PME, ~5-6x slower than native** -- a good tradeoff for portability.

These cycle counts are *projected* hand-analysis targets for the PME design; the
PME is not yet implemented, so they have not been measured on hardware. The
Native-Compiled column reflects the codegen that ships today.

---

## 8. UCSD P-Code vs Rosetta P-Code

| Feature | UCSD P-Code (1978) | Rosetta P-Code |
|---------|:---|:---|
| Word size | 16-bit | 16-bit minimum, type-aware |
| Integer types | 16-bit signed only | 8/16/32/64-bit, signed+unsigned |
| Pointer size | 16-bit (64K address) | 24-bit (16MB, bank-relative) |
| Float | None (CSP math library) | SANE IEEE 754 (single/double/extended) |
| Strings | Length-prefix, max 255 | Length-prefix + null-terminated |
| Sets | 256-bit | 256-bit (same) |
| Opcodes | 128 ($80-$FF) + 128 SLDC | 116 named + 88 short + 256 extended |
| Operand encoding | UB/SB/DB/B/W | UB/SB/W/D/Q/T/STR/val |
| File format | .CODE (512-byte blocks) | .rpc (byte-aligned, modern header) |
| Segments | 16 max, 64K each | Unlimited, 16MB address space |
| Debug info | None | Source line mapping, variable names |
| Toolbox | None | First-class TOOL opcode |
| GS/OS | None | Extended GSOS opcode |
| Mixed execution | No | Yes (same stack frame as native) |
| Optimization | None (single-pass) | 6 p-code passes to fixpoint + DAG/CSE + SSA + 65816 peephole |
| Target CPU | 6502, Z80, 8080 | 65816 exclusively |

---

## 9. Prior Art & Design Rationale

Research into other platforms' bytecode systems validates the stack-based design and
highlights where Rosetta P-Code learns from 45 years of VM evolution.

### 9.1 Why Stack-Based (Not Register-Based)

Academic research (Shi et al., "Virtual Machine Showdown") shows register VMs are ~1.5x
faster in dispatch but generate ~25-45% larger bytecode. For the 65816 with its limited
address space (16MB, but typical programs < 64K), **code density wins**. The 65816's
hardware stack (S register) maps naturally to a stack VM -- PHA/PLA are single-cycle
operations that directly implement push/pop semantics. A register VM would waste cycles
moving values between virtual registers and the hardware stack for every toolbox call.

This matches the JVM (stack-based, optimized for compactness) rather than Dalvik/ART
(register-based, optimized for speed on modern hardware with abundant RAM).

### 9.2 Lessons from Wirth's Evolution (Pascal -> Modula-2 -> Oberon)

Wirth moved from stack-based (UCSD P-Machine, 1976) to RISC-like (Oberon, 1988) for
his later systems. Key insight: his RISC target had 16 general-purpose registers. The
65816 has **3** (A, X, Y) -- too few for a register VM to be practical. Wirth's RISC
bytecode achieved simplicity (2900-line compiler) through uniformity. We adopt this
principle via **type-tagged operands** -- one ADI opcode vs separate IADD/LADD/FADD
in JVM -- reducing opcode count while maintaining type safety.

### 9.3 Lessons from the JVM

The JVM's longevity (30 years) comes from three design decisions we adopt:

1. **Compact 1-byte primary opcodes** -- Most operations fit in a single byte. Our
   88 short-form opcodes ($00-$57) encode the most common operations without operands.
2. **Typed operations where it matters** -- JVM has iadd/ladd/fadd/dadd; we have
   PC_ADI/PC_ADL/PC_ADQ/PC_ADR. The type distinction enables correct codegen.
3. **Escape mechanism for extension** -- JVM's `wide` prefix; our $FF prefix byte
   opens 256 additional opcodes without bloating the primary table.

What we explicitly reject from the JVM: class file metadata overhead (constant pools,
method descriptors, attribute tables). Our .rpc format is lean -- no reflection, no
dynamic class loading. We target a single CPU with known characteristics.

### 9.4 Modern UCSD P-System Reimplementations

The ucsd-psystem-vm project (SourceForge/GitHub) proves the UCSD P-Machine architecture
remains viable for interpretation -- their modern C reimplementation runs the original
Apple Pascal binaries. However, it also exposes the limitations we address: 16-bit-only
values, no native float support, 64K address limit. The ucsd-psystem-xc cross-compiler
shows that UCSD p-code can be generated from modern hosts, but it still produces the
original 1978 bytecode format. Rosetta P-Code is the "what if UCSD p-code were designed
for the 65816 from scratch?" answer.

### 9.5 Free Pascal's Multi-Target Strategy

Free Pascal targets JVM bytecode and LLVM IR in addition to native code. This validates
our "multiple backends from one IR" architecture (libcg -> gen.c for native, libcg ->
rpc.c for p-code). However, Free Pascal's approach is heavyweight -- their compiler is
3M+ lines. Our advantage is that libcg already contains the complete IR; serializing
it to .rpc is a thin layer, not a separate compilation pipeline.

### 9.6 Key Design Decisions Summary

| Decision | Rationale |
|----------|-----------|
| Stack-based VM | 65816 has 3 registers; hardware S maps directly to eval stack |
| Type-tagged operands | Fewer opcodes than JVM while maintaining correctness |
| Same stack frame as native | Zero-overhead mixed execution (unique to Rosetta) |
| 88 short-form opcodes | Compact code for the most common patterns (JVM lesson) |
| $FF escape prefix | Future-proof without wasting primary opcode space |
| No reflection/metadata | Lean format for embedded 65816 target |
| 24-bit addresses | Full 65816 address space, not limited to 64K |
| SANE float as first-class | Apple IIgs has SANE firmware; use it natively |
