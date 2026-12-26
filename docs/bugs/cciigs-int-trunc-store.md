# cciigs: `(int)(direct 32-bit expression)` store corrupts the destination pointer

**Status:** FIXED 2026-07-22 (`apps/cciigs/src/sema.c`, `AST_CAST`).
**Found:** 2026-07-22, by the Tier-1 value harness while probing pointer subtraction.
**Severity:** high — silent wrong result on a common idiom; compiled clean.

## The fix

The `AST_CAST` emitter guarded its conversion on `node->left->type` being
non-NULL. A binary expression like `a-b` carries no materialized `->type` (it is
derived on demand), so for `(int)(a-b)` the guard failed and **no truncation was
emitted** — the long result reached the word store-indirect as 2 words. The
scalar-assignment path already handled this with a `cc_typeof_expr` fallback;
the cast path did not. Fix: same fallback in `AST_CAST`.

Verified end-to-end: `(int)(a-b)`, `(int)(a*b)`, `(int)(a+b)`, `(int)(q-r)`
(pointer difference), `(int)((char*)q-(char*)r)` all now compute correctly;
regression battery (conversions, arithmetic, shifts, functions) 7/7.

> **Separate byte-truncation bug — found while regression-testing this fix,
> NOT caused by it (confirmed on the pre-fix binary), now ALSO FIXED**
> (`cbb8a0f`, `libs/libcg/src/gen.c` PC_CNV): `(unsigned char)a` / `(char)a` did
> **not** truncate to 8 bits — `int a=0x1234; (unsigned char)a` yielded `0x1234`
> not `0x34`, because PC_CNV had no word/long/quad → byte narrowing branch at
> all. Added one (mask low 8 bits; sign-extend for signed char), checked before
> the word-sized branches since `cg_type_is_word_sized()` counts byte types.

---

## (Historical) original analysis

## Symptom

Storing an explicit `(int)` cast of a *direct* 32-bit (long) arithmetic
expression writes to the wrong address, so the intended destination is never
updated:

```c
long a=0x12340005, b=0x11110003;
*p = (int)(a - b);      /* WRONG: p is never written (reads stale/0) */
```

Every *indirect* form is correct:

```c
long t = a - b; *p = (int)t;   /* ok */
int  t = a - b; *p = t;        /* ok (implicit truncation to int var) */
int trunc(long x){return (int)x;} *p = trunc(a-b);  /* ok */
```

Confirmed across operators: `(int)(a-b)`, `(int)(a*b)`, `(int)(a+b)` all fail;
also `(int)(q - r)` and `(int)((char*)q-(char*)r)` for pointers (pointer
subtraction itself is correct — `long d=q-r; (int)d` gives the right value).

## Root cause

For `a-b = 0x01230002` (result_lo=`0x0002`, result_hi=`0x0123`), the destination
pointer `p` (=`0x4000`) is pushed, then `~SUB32` leaves the 2-word result on the
stack. The store-indirect of the truncated int then pulls in the wrong order:

```asm
        JSL ~SUB32
        ; store indirect            (BAD)
        PLA            ; result_lo (0x0002) -> A
        TAX            ;   save in X
        PLA            ; result_hi (0x0123) -> A
        STA 2          ;   DP[2] = 0x0123   <-- result_hi used as the POINTER
        PLY            ; the real pointer (0x4000) -> Y, then DISCARDED
        TXA            ; A = result_lo (0x0002)
        STA ($02)      ; store 0x0002 via DP[2]=0x0123  -> writes $0123, not $4000
```

The correct (working) `long t=a-b; (int)t` path pulls all three words in order:

```asm
        JSL ~SUB32
        PLA / STA 4    ; result_lo -> DP[4]
        PLA / STA 6    ; result_hi -> DP[6]
        PLA / STA 2    ; pointer    -> DP[2]     <-- pointer correctly recovered
        ...
        LDA 4 / STA ($02)   ; store low word via the real pointer
```

So the defect is specifically in the code path that stores an **`(int)`-truncated
value taken directly from a 32-bit expression temporary via a pointer**: it
consumes only one result word as "the value" and treats the *second* result word
as the destination pointer, discarding the real pointer. The truncation must
drop the high word of the 2-word temporary *before* the pointer is consumed by
the indirect store.

## Where to look — the truncation node is elided, not miscoded

The two relevant emitters in `libs/libcg/src/gen.c` are both individually
correct:

- **Long→word truncation** (gen.c:1395) does the right thing:
  `PLA` (low) / `PLX` (discard high) / `PHA` — leaves exactly one word.
- **Word-sized store-indirect** (gen.c:771, `PC_STO`) assumes the stack holds
  exactly `bank, addr, value` with a **one-word** value on top:
  `PLA`→value, `PLA`→addr, `PLY`→discard bank.

The defect is that for `*p = (int)(a-b)` the truncation node is **never
emitted**: the IR goes straight from `~SUB32` (2-word result) into `PC_STO`
typed `int`. The store-indirect then reads the 2-word value as if it were
`value(1w) + addr(1w)` — so `result_hi` becomes the destination pointer and the
real pointer is pulled as the "bank byte" and discarded.

The working `long t=a-b; (int)t` path emits the truncation because the cast
operand is a *variable load*, not a fold-through-to-store expression.

**Fix belongs in IR lowering (sema.c / IR build), not the gen.c emitter:** an
`(int)` cast of a wider expression feeding a store must materialize the
long→word truncation (or `PC_STO`'s word path must discard a high word when its
value operand is wider than the store type — but `PC_STO` does not currently
carry the source width, so the front-end fix is cleaner). Do NOT "fix" this by
unconditionally discarding a word in the word-store path — that would corrupt
every correct 1-word store.

## Regression test

`tools/value_harness.py` self-test includes `int_trunc_direct_store`
(expect_pass once fixed; currently documents the failure). Minimal repro:

```c
void main(void){ volatile int *p=(int*)0x4000;
                 long a=0x12340005,b=0x11110003; *p=(int)(a-b); }  /* want 2 */
```
