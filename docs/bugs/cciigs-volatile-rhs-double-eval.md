# cciigs: assignment to a `volatile` lvalue double-evaluates its RHS

**Status:** FIXED for the statement case (2026-07-23); a narrow value-used
**Closed 2026-08-30 (ledger CC-09).** The residual described below — the
value-used-volatile case — is fixed. It needed no stack swap: the converted
value is duplicated before the store, popped into a frame slot, and reloaded
after, so the address underneath is never disturbed. `value_harness` asserts it
at `-O0` and `-O2`, and the harness now has no `XFAIL` entries at all.

The original text is kept below as the record of what was wrong.
**Found:** 2026-07-22, by the Tier-1 value harness.
**Severity:** medium-high. Silent on the common paths; wrong when the RHS has a
side effect (a function call, `++`, another assignment). Relevant to embedded
IIgs code, which assigns to hardware registers through `volatile` pointers.

## Fix (2026-07-23)

The double-eval only mattered because the assignment left its value on the
stack (by re-emitting the RHS) even when nothing consumed it. The overwhelming
majority of volatile writes are **statements** — `HW_REG = compute();` — whose
value is unused. `sema.c` now carries a statement-discard signal
(`ctx->stmt_discard`): `emit_statement` (and the `for`-init/step) set it before
emitting the outermost expression; `emit_expression` captures and clears it at
entry so only that outermost node sees it (a nested `a=b` inside `foo(a=b)` is
never affected); a value-leaving node — assign, compound-assign, `++`/`--` —
that sees it stores **once** and leaves nothing, reporting back so the caller
skips the pop. No re-emit, no re-read, so a side-effecting RHS runs exactly
once. This also removes the redundant lvalue re-read from every non-volatile
assignment statement. Guard: `volatile_rhs_stmt_once` in `value_harness.py`.

### Residual (still open)

When the assignment's value **is** used — `u = (v = inc());` with `v` volatile
— the value must be left on the stack, and the only side-effect-free way to do
that today still re-emits the RHS, so `inc()` runs twice. This needs the
mixed-width swap described below (the existing `PC_SWP` swaps only two single
words; here a 1–2-word value must move past a 2-word far address). Rare idiom;
tracked by XFAIL `volatile_rhs_value_used`.

## Symptom

The right-hand side of an assignment to a `volatile` lvalue is evaluated
**twice**:

```c
int calls = 0;
int inc(void){ calls++; return 5; }
...
volatile int v;
v = inc();          /* calls inc() TWICE: calls == 2, not 1 */

volatile int w;
int i = 5;
w = ++i;            /* i becomes 7, not 6 */
```

The stored value is correct (`v` holds 5); only the RHS **side effects** are
doubled. A non-volatile assignment (`int v; v = inc();`) evaluates once and is
fine.

## Root cause

An assignment expression must leave the assigned value on the stack (so
`a = b = c` and `x = (y = f())` work). For a normal lvalue, cciigs re-reads the
lvalue after the store. For a `volatile` lvalue that re-read would be an extra
side-effecting I/O access, so the code instead **re-emits the RHS**
(`apps/cciigs/src/sema.c`, AST_ASSIGN, the `is_volatile` branch):

```c
if (assign_type && assign_type->is_volatile) {
    emit_expression(ctx, node->right);   /* <-- re-runs the RHS, side effects and all */
    ...
}
```

Re-emitting `node->right` re-executes any side effect it contains. The value is
right; the second evaluation is the bug. Because an assignment *statement*
leaves a value that is then discarded, this fires for the ubiquitous
`vreg = compute();` statement, not only when the assignment value is used.

## Why the obvious fixes don't work

- **Re-read the volatile lvalue instead:** trades a double-eval for an extra
  volatile access — also wrong (an unintended second I/O read).
- **`dup` the value before storing:** `store_indirect` consumes `[addr, value]`
  with the value on top and the 2-word address beneath it. To keep a copy of
  the value *below* the address (so it survives the store) you must interpose
  the address between two value copies — `[value, addr, value]` — which needs a
  stack **swap**. cg exposes only `cg_emit_dup` and `cg_emit_pop`
  (`libcg_ir.h`), no swap/tuck/pick.

## Fix plan

Add a `cg_emit_swap` primitive (swap the top two operands, widths W and 2 for
value/address), then in the AST_ASSIGN volatile branch:

```
emit value              ->  [value]
convert to dst          ->  [value']
dup                     ->  [value', value']
emit_lvalue(&dest)      ->  [value', value', addr]
swap(addr, value')      ->  [value', addr, value']
store_indirect          ->  [value']            # correct value, RHS evaluated ONCE
```

This also lets the *non-volatile* path stop re-reading the lvalue, and would fix
the analogous double-read in compound-assignment-as-value for volatile lvalues.
The mixed-width swap must be verified on the 65816 stack machine (value 1–2
words, address 2 words) before wiring in — which is why it is scoped separately
rather than bolted on here.

## Regression test

`tools/value_harness.py` XFAIL `volatile_rhs_double_eval` (flip to a normal case
once fixed). Minimal repro:

```c
int calls=0; int inc(void){ calls++; return 5; }
void main(void){ volatile int *p=(int*)0x4000;
                 volatile int v; v=inc(); *p=calls; }   /* want 1, gets 2 */
```
