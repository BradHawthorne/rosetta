# cciigs: floating-point storage is unimplemented — `float`/`double` in memory is garbage

**Status:** confirmed, root-caused, NOT fixed (dedicated subsystem work — see plan).
**Found:** 2026-07-22, by the Tier-1 value harness (first ever value-probe of float).
**Severity:** high, but isolated to floating point. Integer codegen is unaffected.

## Symptom

Every float operation that touches memory produces garbage — even storing a
constant:

```c
volatile float *p = (float*)0x4000;
*p = 1.0f;        /* stores 0x400FAD0A-ish garbage, not 0x3F800000 */
```

`fadd/fsub/fmul/fdiv`, `(float)int`, `(int)float`, and plain float constant
stores all fail. Two different constants store the *same* garbage — the value is
not reaching memory at all.

## Root cause — a three-way size contradiction

| Layer | What it thinks a `float` is |
|---|---|
| C type system (`apps/cciigs/src/types.c:107`) | **4 bytes** (`double` = 8) |
| cg type mapping (`sema.c`, `cc_to_cg_type`) | `CG_TYPE_EXTENDED` = **10 bytes** ("All floats use SANE Extended on stack") |
| store-indirect (`gen.c`, `PC_STO`) | has cases for quad(8)/long(4)/**else word(2)** — **no EXTENDED case** |

So for `*p = 1.0f`:

1. The constant is emitted as an 80-bit SANE **extended** value — 5 words
   (`PEA $3FFF / $8000 / $0000 / $0000 / $0000`). Correct for the SANE *compute*
   format.
2. The store type is `CG_TYPE_EXTENDED`. `cg_type_is_quad_sized(EXTENDED)` is
   **false** (it only matches `LLONG`/`ULLONG`), so `PC_STO` falls through to
   the **word** path and stores **2 bytes** of the 10-byte value, with the stack
   left wildly imbalanced.
3. No extended→single conversion happens, and even if it did, the C front-end
   only reserved **4 bytes** for the variable — storing 10 would overflow.

The model is "everything is 80-bit extended, everywhere". That is right for the
SANE *working* format on the stack, but there is **no distinct in-memory
single/double storage format and no conversion between them and extended.**

## What the runtime already has, and what it lacks

Present in `stdlib/runtime/rt.s`: `~FADD ~FSUB ~FMUL ~FDIV ~FCMP ~FNEG ~FABS`
(extended-on-stack arithmetic) and `~ITOF ~LTOF ~QTOF ~FTOI ~FTOL ~FTOQ`
(int↔extended). So **float arithmetic in registers/stack may work**; it is
storage that is missing.

**Absent:** extended↔single (`~X2S`/`~S2X`) and extended↔double conversions —
the routines a load/store of a 4-byte `float` or 8-byte `double` variable needs.

## Fix plan (dedicated effort — do not bolt on piecemeal)

1. **Runtime:** add `~X2S`/`~S2X` (extended↔32-bit single) and `~X2D`/`~D2X`
   (extended↔64-bit double) SANE conversions.
2. **Store:** `PC_STO` (and `PC_LOD`) gain `CG_TYPE_REAL` (4-byte) and
   `CG_TYPE_DOUBLE` (8-byte) cases; assignment to a `float`/`double` lvalue
   converts the extended stack value to the storage format first.
3. **Type mapping:** keep `EXTENDED` as the *compute* type on the stack, but the
   *storage* type of a `float`/`double` variable must be `REAL`/`DOUBLE` (4/8
   bytes) so frame/global/struct layout matches memory access. Loads convert
   storage→extended.
4. **Verify** with the value harness against known IEEE-754 bit patterns
   (`1.0f`=0x3F800000, `0.5f`=0x3F000000, `3.0f*4.0f`=0x41400000, etc.).

Integer codegen is fully validated and unaffected; this can be scheduled as its
own milestone. Until then, treat `float`/`double` as non-functional for anything
that reaches memory.

## Regression test

`tools/value_harness.py` XFAIL `float_const_store` (flip to a normal case once
fixed). Minimal repro:

```c
void main(void){ volatile float *p=(float*)0x4000; *p=1.0f; }  /* want 0x3F800000 */
```
