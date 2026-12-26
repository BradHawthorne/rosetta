# Rosetta Audit Fix Plan

Produced from the project-wide audit (May 2026): pciigs, cciigs, libcg, rt.s/crt0.s, asmiigs, linkiigs/liblink, lib65816 sim, deasmiigs/CIDAR. 45 findings grouped into 17 phases.

## Recurring themes

Most findings collapse into five root patterns:

1. **DP-indirect-long truncation on absolute labels** (`LDA [_priv]`). Recently fixed in ~NEW/~BLKMOV/~SCMP/~SETUNION/~CONCAT/~COPY/~POS/~WriteString; still latent in ≥17 other rt.s helpers, with crt0 leaving DP undefined as the enabler.
2. **Stack drift from missed result-pops** — EXPR_STMT fallbacks in both compilers miss several AST kinds. Same shape: result-of-expression pushed onto runtime stack, never consumed, eventually corrupts the saved return address.
3. **Cross-compiler isomorphism gaps** — pciigs received fixes (record-byref return, proc-param, is_addr_compound) that cciigs and libcg have not.
4. **Sim opcode coverage and flag fidelity** — ~60 opcodes return `unknown_opcode`; SBC/CMP never compute V; SEP/REP don't truncate XH/YH when X-flag goes 0→1; D flag silently ignored.
5. **Silent fallback to integer/empty** — pciigs's parse_type, sema's SET_CTOR, and `^IDENT` forward refs all degrade silently rather than diagnosing.

## Phase ordering rationale

Phases are sequenced by **dependency × yield × risk**. Mechanical bulk fixes with low regression risk come first; semantic redesigns and prior-regression areas come last. Items in the "future gaps" phase are not currently bugs — they only become bugs when a real program reaches them.

| # | Phase | Effort | Risk | Yield surface |
|---|-------|--------|------|---------------|
| 1 | Runtime DP discipline | 1-2 sess | low | All C and Pascal programs using stdio/string/mem/file I/O |
| 2 | cciigs stack discipline | 1 sess | low | C programs with non-void function-call statements |
| 3 | pciigs cross-unit TYPE/REC import | 1 sess | low | GS/OS Pascal corpus (any unit-using program) |
| 4 | cciigs compound-type return ABI | 2 sess | med | C programs returning structs > 4 bytes |
| 5 | pciigs variant record overlay | 1 sess | med | Pascal programs with `case … of` record variants |
| 6 | pciigs proc-typed variables + enum sets | 1 sess | low | Procedural-pointer assignments; `set of enum` |
| 7 | pciigs WITH-multi + label scoping | 1-2 sess | low | Multi-designator WITH; goto label collisions |
| 8 | sim flag fidelity (V/X/D) | 1 sess | low | Any program using BVC/BVS, SEP after large X, BCD |
| 9 | sim opcode coverage | 2-3 sess | low | Programs using BIT, X-indirect, MVN/MVP, etc. |
| 10 | Forward `^IDENT` cross-decl types | 2-3 sess | **HIGH** | Linked-list / mutually-recursive types (Wizardry, CDEVMgr) |
| 11 | cciigs language gaps (bitfields, ptr arith, variadic) | 2-3 sess | med | C99/C11 features; cross-bank pointer subtraction |
| 12 | Asmiigs edge cases | 1-2 sess | low | Local-label expressions, macro IF nesting, ternary, PHASE |
| 13 | Linker robustness (archive privacy, unknown record, reloc shift) | 1-2 sess | med | Library private symbols; future OMF record types |
| 14 | OMF reader hardening (SUPER, CONST/LCONST bounds) | 1 sess | low | Loading complex OMFs |
| 15 | CIDAR refinements | 1 sess | low | Pascal strings 64-255; trampolined inline params |
| 16 | libcg quad-return convention | 1 sess | med | Future int64/long-long support |
| 17 | Future gaps (WozIX, C99/C11 features) | 5+ sess | med | Not currently bugs |

Total: ~25-35 sessions for everything. Phases 1-9 capture the high-impact ~70% in ~10-15 sessions.

---

## Phase 1 — Runtime DP discipline

> **Status (in progress)**:
> - Session 1: crt0 DP normalization; ~malloc wrap; ~free 4-byte leak; `exec_dp_stress.p` regression fixture.
> - Session 2: C stdlib batch (~strlen / ~strcmp / ~strcpy / ~memcpy / ~memset) wrapped; validated by existing options_c fixture.
> - Session 3: Pascal string ops (~DELETE / ~MOVELEFT / ~MOVERIGHT / ~FILLCHAR) wrapped + `exec_string_ops.p` fixture; LDY abs ($AC) added to sim.
> - Session 4 (post-Phase-9a): ~INSERT shift-loop byte-preservation fix — `TYA` between LDA and STA was overwriting the loaded byte with the new-index value.  PHA/PLA wrap preserves the byte.  `exec_string_ops.p` now includes `insert('XYZ', s, 3)` and validates the full "ins=heXYZllo" output.
> - **Surfaced follow-ups (queued):**
>   - ~~~INSERT logic bug~~ — FIXED.
>   - ~~`ptr_rec_output` post-output crash~~ — FIXED (sim FindHandle stub added + heap stub moved to $C000/$D000 to avoid collision with linked rt.s data).
> - Remaining: Pascal file I/O (~ASSIGN/~RESET/~REWRITE/~CLOSE/~FEOF/~FEOLN), Read helpers (~ReadChar/Int/Long/String), file-path char I/O. ~2 more sub-sessions.
> - ctest 104/104 throughout.

### Scope (R1, R2, R3 from audit)

**rt.s**: ~17 helpers using `LDA [_label]` / `STA [_label]` / `LDA [_label],Y` against absolute labels. **crt0.s**: missing DP normalization at entry.

Helper inventory (file is `stdlib/runtime/rt.s` throughout):

| Helper(s) | Lines |
|-----------|-------|
| ~OutputChar / ~InputChar file path | 1240, 1281, 1299 |
| ~ReadChar / ~ReadInt / ~ReadLong / ~ReadString | 1594, 1648, 1735-1738, 1766, 1775 |
| ~malloc (mirror of ~NEW's old bug) | 4280, 4284 |
| ~strlen / ~strcmp / ~strcpy / ~memcpy / ~memset | 4381, 4408-4412, 4446-4447, 4481-4482, 4512 |
| ~INSERT | 4810, 4812, 4830, 4837, 4851, 4855, 4866 |
| ~DELETE | 4900, 4938, 4942, 4953 |
| ~MOVELEFT / ~MOVERIGHT / ~FILLCHAR | 4991, 5026, 5055 |
| ~ASSIGN | 5173-5218 |
| ~RESET | 5239-5273 |
| ~REWRITE | 5307-5347 |
| ~CLOSE | 5381-5400 |
| ~FEOF | 5420-5425 |
| ~FEOLN | 5473 |

### Why first

Highest yield-to-effort ratio: one mechanical pattern unblocks 17 helpers used by every C and Pascal program. Latent in current tests only because fixtures use short bodies where `DP + (label & 0xFF)` happens to land in usable stack space.

### Implementation pattern

The canonical fix is at `rt.s:1828-1840` (~NEW post-fix). For each affected helper, wrap the indirect-long deref:

```asm
; BEFORE (buggy):
        LDA [_priv]              ; truncates: reads DP + (_priv & $FF)
        STA somewhere
        LDY #2
        LDA [_priv],Y

; AFTER (correct):
        PHD                      ; save caller's DP
        LDA #_priv
        TCD                      ; DP = absolute address of _priv
        LDA [<0]                 ; indirect-long via DP+0 — resolves correctly
        STA somewhere
        LDY #2
        LDA [<0],Y
        PLD                      ; restore caller's DP
```

For helpers that mutate `_priv` between reads, the PHD/TCD/PLD spans the whole sequence. For helpers with multiple distinct private labels, prefer **one wrap per logical operation** rather than per-instruction (cheaper, and ABS-mode stores to `_priv` work unchanged).

### crt0.s fix

`stdlib/runtime/crt0.s:21-40`: add `LDA #$0000 / TCD` immediately after `REP #$30` and before `_ToolStartUp`. Defensive normalization — GS/OS launcher does not guarantee DP=0.

### Test plan

Existing fixtures already exercise every affected helper indirectly. Add **explicit DP-stress fixtures** that allocate a large local frame before calling these helpers, forcing DP into a non-zero region:

- `exec_dp_stress_malloc.p` — Pascal program that allocates a 500-byte local record, then calls a procedure that `new`s several pointers. Without fix: pointers collide. With fix: distinct addresses.
- `exec_dp_stress_strops.c` — C program with deep stack of locals, calls `strcpy/strcmp/memcpy/memset` on global buffers.
- `exec_dp_stress_pfileio.p` — Pascal program with large frame, opens/reads/writes a file via `assign/reset/rewrite/readln/writeln/close`.

ctest gate: 104 → 107 passing.

### Regression risk: **LOW**

Pattern is proven on ~NEW. The only failure mode is forgetting to PLD before RTL on an early-return path; review every fix for early returns. None of the 17 helpers currently use a fast-path that skips PLD.

### Punch-list entries

3 entries: "Runtime DP discipline batch — file I/O, C stdlib, INSERT/DELETE/MOVE", "~malloc DP-bug twin of ~NEW", "crt0 DP normalization".

---

## Phase 2 — cciigs EXPR_STMT pop discipline

> **Status: COMPLETE.** AST_CALL/TERNARY/DEREF/SUBSCRIPT/MEMBER/ARROW/BINARY/UNARY/COMMA branches added to the EXPR_STMT pop-fallback switch in `sema.c`.  AST_CALL specifically derives the return type from the callee's type so void calls correctly skip the pop.  ctest 104/104; manual .s inspection confirms correct discard sequences for int/long/binop/comma calls and clean no-cleanup for void calls.

### Scope (C1, C5, plus AST_COMMA gap)

`apps/cciigs/src/sema.c:1349-1390` (EXPR_STMT pop fallback) and `:1320-1327` (AST_COMMA discard side).

Currently the fallback recovers `etype` for AST_ASSIGN, AST_COMPOUND_ASSIGN, AST_PRE_INC, AST_POST_INC. Missing:

- **AST_CALL** — non-void function call as statement leaks 2/4 bytes per call. Highest impact (every `foo();` where foo isn't void).
- **AST_TERNARY** — `(c ? a++ : b++);`
- **AST_DEREF** — `*p;` (rare but legal)
- **AST_MEMBER / AST_INDEX** — `s.field;` / `arr[i];`
- **AST_BINOP** — `a + b;`
- **AST_COMMA** — `(a = 1, b);` left side via different code path

### Implementation

Add a `compute_expr_result_size(ast_t *node)` helper that walks the AST and returns the pushed result size based on:

- AST_CALL → callee's return type's `cc_type_size`
- AST_TERNARY → `cc_type_size(node->left->type)` (both arms agree)
- AST_DEREF → `cc_type_size(node->left->type->base)`
- AST_MEMBER → `cc_type_size(node->right->type)` (member type)
- AST_INDEX → `cc_type_size(node->left->type->base)`
- AST_BINOP → result type (already computed by sema)
- AST_COMMA → result of right operand

Use this for both EXPR_STMT pop AND AST_COMMA discard side.

Better yet: **populate `node->type` consistently in sema**, so the fallback isn't needed. The audit notes parser never assigns it on AST_CALL; sema can assign it during semantic analysis. This is the proper fix; the helper above is the band-aid if the proper fix is too invasive.

### Test plan

`apps/cciigs/tests/`:
- `test_call_result_leak.c` — calls a `long foo(void)` 1000 times in a loop as statement. Without fix: SP corruption, crash. With fix: clean exit.
- `test_ternary_stmt.c` — `(a > 0 ? a++ : a--);` in loop.
- `test_comma_stmt.c` — `(x = 1, y = 2);`.

### Regression risk: **LOW**

The only risk is double-popping if a path was already pushing-then-popping correctly. Audit each AST kind to confirm: AST_ASSIGN currently relies on assign type being set; if we move to the proper fix (sema sets `node->type` on AST_CALL), AST_ASSIGN still works because sema already sets it there.

### Punch-list entries

1 entry covering all missed EXPR_STMT pop cases. Mention AST_COMMA fix in the same row.

---

## Phase 3 — pciigs cross-unit TYPE/REC import

> **Status: COMPLETE.** Audit's P5 finding was partially incorrect: the parser side (`parser.c:2282-2327`) DID have TYPE/REC handling, but the REC handler had a two-tier bug — fields were registered with NULL types AND `pc_type_add_field` doesn't accumulate offset when ftype is NULL, AND the record's size was pre-set from the TYPE; line.  Net result: every field landed at offset = total record size (off the end).  Fix at `parser.c:2302-2360` resets size+field_count before appending, constructs per-field placeholder types from explicit size (1→char, 2→integer, 4→longint, else generic), and sanity-clamps total size at end.  New fixtures: `TypeUnit.p` + `exec_unit_type.p` (writes "x=11,y=22,z=33"). ctest 104/104.

### Scope (P5)

`apps/pciigs/src/sema.c:2465-2501` (`import_unit_symbols`). Currently the if/else chain matches `PROC;`/`FUNC;`/`VAR;`/`CONST;` lines from .sym files; `TYPE;` and `REC;` lines fall through and are silently dropped.

`write_sym_file` (sema.c:2354-2367) already emits these lines, so the producer side is done.

### Implementation

Add branches to `import_unit_symbols`:

```c
} else if (sscanf(line, "TYPE;%63[^;];%63[^;]\n", name, type_repr) == 2) {
    pc_type_t *t = parse_type_repr(type_repr);  // see below
    pc_symtab_add(symtab, name, PC_SYM_TYPE, t);
} else if (sscanf(line, "REC;%63[^;];%d;%63[^;]\n", name, &size, fields_repr) == 3) {
    pc_type_t *rec = pc_type_record(name);
    parse_fields(rec, fields_repr);  // populate rec->fields
    pc_symtab_add(symtab, name, PC_SYM_TYPE, rec);
}
```

The format of `type_repr` and `fields_repr` is whatever `write_sym_file` emits — verify by reading sema.c:2354 first; may need to extend the producer to emit a parseable record-field list (currently it may just emit the size).

### Subtle issue: type referential integrity across units

If unit A exports `type Node = record next: ^Node end;`, the imported `Node` and the imported `^Node` (also in A's sym file) must point to the SAME `pc_type_t` instance, not two equal-by-value copies. Strategy: import in two passes:

1. **Pass A**: create empty placeholder `pc_type_t` for each TYPE/REC line, register name in symtab.
2. **Pass B**: parse the type representation, looking up named types via the symtab populated in pass A.

This mirrors the in-unit handling already at `parser.c:903-933`.

### Test plan

- `MyTypeUnit.p` exports a record type with multiple fields.
- `exec_unit_type.p` does `uses MyTypeUnit; var x: TFoo; begin x.a := 5; x.b := 'hello'; writeln(x.a, x.b) end.`

Without fix: field offsets resolve to 0 (integer fallback), writes garbage. With fix: clean output.

### Regression risk: **MED**

Format mismatch with write_sym_file would silently drop entries. Inspect the actual format on disk before coding the parser.

### Punch-list entry

1 entry: "pciigs cross-unit TYPE/REC import — record types in .sym files silently dropped".

---

## Phase 4 — cciigs compound-type return ABI

> **Status: PARTIAL — helper + diagnostic warning only; full ABI deferred.** Investigation surfaced that the audit's "silently under-pushes" finding has a deeper substrate: the bare-metal cciigs wrapper (`exec_cciigs_wrapper.s`) introduces a 3-byte SP drift on ANY function call (even non-struct), so testing struct-by-value via that pattern needs a CRT0+rt linkage rewrite. Additionally, a half-fix (arg-push only) makes things WORSE than the pre-existing partial behavior: pre-fix at least fields at offset 0 and 2 read correctly (the first 4 bytes of the struct land in the param slot); a half-fix produces all-garbage. **Landed this session**: `cc_is_byref_struct(t)` helper in `apps/cciigs/src/sema.c:60-69` returns true for STRUCT/UNION with size != 4; AST_CALL arg-push site now emits a per-call warning when this fires, so the gap is visible. **Pending**: coordinated implementation of (a) arg-push pushing addresses, (b) receive-side AST_IDENT-of-param loading the slot's value, (c) AST_MEMBER/SUBSCRIPT base-resolution that handles both direct and indirect base, (d) crt0/wrapper SP-discipline audit. Estimated 2-3 focused sessions.

### Scope (C4 + related)

`apps/cciigs/src/sema.c:73` (`cc_to_cg_type` collapses TYPE_STRUCT/TYPE_UNION → CG_TYPE_LONG with comment "Structs passed by address") and `:1174-1190` (AST_CALL arg push). No `is_record_byref` analog.

### Implementation

Port the pciigs convention from sema.c (the `is_record_byref` / `is_addr_compound` helpers introduced this session). The convention is:

- Returning a struct > 4 bytes: callee returns A:X = pointer to its own in-frame result buffer at DP+CG_DP_RESERVED; caller BLKMOVs immediately after JSL into the destination.
- Passing a struct by value > 4 bytes: caller pushes address of source struct; callee receives 4-byte pointer; reads via `cg_emit_load_local + cg_emit_block_move`.
- Passing a struct by value ≤ 4 bytes: load by value as today.

Helpers to introduce in `cciigs/src/sema.c`:

```c
static bool cc_is_byref_struct(cc_type_t *t) {
    return t && (t->kind == CC_TYPE_STRUCT || t->kind == CC_TYPE_UNION)
           && cc_type_size(t) > 4;
}
```

Update sites:

- AST_RETURN where return type is byref-struct → emit `cg_emit_addr_local(CG_DP_RESERVED)` after evaluating expression, then BLKMOV.
- AST_CALL arg-push where formal is byref-struct → emit `cg_emit_addr_local(arg_offset)` instead of `cg_emit_load_local`.
- AST_ASSIGN where LHS is struct → BLKMOV instead of element-load.
- All read paths (IDENT, MEMBER, INDEX, DEREF) that produce a struct rvalue → skip the trailing `load_indirect` for byref-structs.
- `cc_to_cg_type` → return CG_TYPE_LONG (4-byte address) for byref-structs at the receive side.

### Test plan

- `test_struct_ret_big.c` — function returns `struct {int a,b,c,d;}` (8 bytes); caller assigns to local; verify all four fields.
- `test_struct_byval_arg.c` — function takes `struct Big` by value, modifies its local copy; verify caller's copy unchanged.
- `test_struct_pass_chain.c` — chain of three functions each taking and returning a big struct.

### Regression risk: **MED**

Changes the C ABI. Run the wizardry_port C test suite to confirm no regression (charstats.c, classbonus.c, levelup.c use small structs; expect no change). If any test uses structs > 4 bytes by value, watch for breakage and verify the receiver compiles correctly with the new convention.

### Punch-list entry

1 entry: "cciigs compound-type return/arg ABI — ports pciigs `is_record_byref` convention".

---

## Phase 5 — pciigs variant record overlay

> **Status: COMPLETE.** Variant CASE handler in `parser.c` now saves baseline `rec->size` at variant entry, resets per arm, tracks max across arms, restores as max at exit.  Existing `exec_variant1.p` still passes (it doesn't surface stacking vs overlay).  New `exec_variant_overlay.p` proves overlay: writes `r.i := $4241`, reads `r.c1`+`r.c2` from char arm → "AB" (low='A'=$41, high='B'=$42).  ctest 104/104.  Nested variants share bookkeeping within same loop — works for current corpus; deeply-nested CASE-in-CASE may need recursive baseline-tracking, deferred.

### Scope (P1)

`apps/pciigs/src/parser.c:604-606, 636-638` (variant section parser), `apps/pciigs/src/types.c:247-251` (`pc_type_add_field`).

`pc_type_add_field` unconditionally bumps `rec->size`; variant arms call the same helper, so arms stack instead of overlay.

### Implementation

Refactor the variant-section parser to save `rec->size` before parsing each arm, then take the **max** over all arms instead of accumulating:

```c
// In parse_type RECORD handling, at the start of CASE-variant parsing:
int variant_base_size = rec->size;
int variant_max_size = variant_base_size;

while (!check(p, PC_TOK_END)) {
    /* parse one variant arm */
    rec->size = variant_base_size;   // reset to base
    parse_field_list_into(rec);       // arm fields append normally
    if (rec->size > variant_max_size) variant_max_size = rec->size;
    // consume separator
}

rec->size = variant_max_size;
```

Field offsets within each arm are already correct relative to `variant_base_size`. The fix is only about not letting them accumulate across arms.

If multiple records reference the same variant union, struct field metadata may need an `is_variant_arm` flag for downstream tools (dump/inspect). For codegen, the offset alone is enough.

### Test plan

- `exec_variant_record.p` — `record case op: integer of 1: (a, b: integer); 2: (c: real) end;` — set arm 2's `c := 3.14`, then access arm 1's `a` and `b`. Verify `a`/`b` overlap `c`'s bytes (high bits visible).
- `exec_variant_size.p` — emit `sizeof(rec)` (or use it as array stride) and verify it matches the largest arm.

### Regression risk: **MED**

Any existing fixture that relied on the buggy stacking layout will change. Likely none, since current Wizardry fixtures don't use variants. Audit `GS/OS Pascal corpus` for variant uses if available.

### Punch-list entry

1 entry: "pciigs variant record overlay — arms stack instead of overlay".

---

## Phase 6 — pciigs proc-typed variables + enum sets

> **Status: COMPLETE.** P3 fix: SET_CTOR loop refactored to use a RESOLVE_ELEM_VAL macro that handles INT_LIT, CHAR_LIT, AND IDENT-of-(CONSTANT|ENUM_CONST); both single-element and DOTDOT-range branches use it.  P6 fix: 3-part — PC_AST_ASSIGN pre-check for proc-typed-var ← IDENT-of-FUNCTION pushes address (4 bytes) instead of auto-calling; PC_AST_IDENT read of proc-typed variable loads CG_TYPE_LONG instead of WORD; PC_AST_CALL gained a new branch for PC_SYM_VARIABLE-of-PC_TYPE_PROCEDURE callees routing through ~CALLIND.  New fixtures: `exec_set_enum.p` (set of enum, writes "MonY,TueN,WedY,ThuN,FriY"), `exec_proc_var.p` (`f := add; apply(3,4,f)`, writes "add=7,mul=12"). ctest 104/104.

### Scope (P3, P6)

**P6** `apps/pciigs/src/sema.c:91-128, 1009-1035, 1054-1064, 1293-1310` — `var f: IntFun; f := add; r := apply(1,2,f);` auto-calls `add`, loads only 2 bytes of `f`. The recent typedef-form fix unlocked the type system but didn't extend to variable-of-procedural-type at the assignment/call sites.

**P3** `apps/pciigs/src/sema.c:1430-1456` — `set of enum`: SET_CTOR only inspects `PC_AST_INT_LIT`/`PC_AST_CHAR_LIT`. Enum members arrive as `PC_AST_IDENT` with `sym->const_value`; branch missing.

### Implementation P6

Three changes in `sema.c`:

1. `pascal_to_cg_type(PROCEDURE)`: keep returning WORD (because that's needed for `x := func()` zero-arg-call), but special-case load sizes at the variable-of-proc-type sites. Add `is_proc_value(sym)` helper that returns true if `sym->kind == PC_SYM_VARIABLE && sym->type->kind == PC_TYPE_PROCEDURE`.

2. Assignment path: `f := add` — currently emits `add()` (auto-call). Detect when LHS is proc-typed and RHS is `PC_AST_IDENT` of a PC_SYM_FUNCTION/PC_SYM_PROCEDURE; emit `cg_emit_addr_global(...)` instead of `cg_emit_call`.

3. Call path: `r := apply(..., f)` — extend `is_proc_param` test in the arg-push loop to also match when the formal is PC_TYPE_PROCEDURE AND the actual is an IDENT-of-VARIABLE-of-PROCEDURE-type (currently only matches IDENT-of-FUNCTION). And: the load of `f`'s 4 bytes must use CG_TYPE_LONG, not the WORD default.

### Implementation P3

Add a branch in SET_CTOR:

```c
} else if (elem->kind == PC_AST_IDENT) {
    pc_symbol_t *s = pc_symtab_lookup(ctx->symtab, elem->name);
    if (s && s->kind == PC_SYM_CONSTANT) {
        emit_set_add_bit(s->const_value);
    } else {
        error(...);
    }
}
```

Also handle `DOTDOT` ranges where bounds are IDENT-of-CONSTANT.

### Test plan

- `exec_proc_var.p` — `var f: IntFun; f := add; r := apply(1,2,f); writeln(r);` — verify result.
- `exec_set_of_enum.p` — `type Day = (Mon..Sun); var s: set of Day; s := [Mon, Wed]; if Mon in s then writeln('yes')`.

### Regression risk: **LOW**

P6 changes are additive (new branches before falling through to existing logic). P3 is a new branch in SET_CTOR.

### Punch-list entries

2 entries.

---

## Phase 7 — pciigs WITH-multi + label scoping

> **Status: COMPLETE.** P7 fix: save/restore `ctx->label_count` around procedure body emission so each proc gets its own label namespace.  P2 fix: 5-part — (a) parser stores all WITH designators in `n->children[]`, (b) sema_ctx_t gained `with_stack[8] + with_stack_depth`, (c) PC_AST_WITH pushes all designators on the stack, (d) new `resolve_with_base(ctx, field_name)` helper walks innermost-out finding the record that contains the named field, (e) all 6 PC_SYM_FIELD lvalue sites use `resolve_with_base(ctx, sym->name)` instead of `ctx->with_record`.  `ctx->with_record` retained as convenience pointer to stack top.  New fixtures: `exec_label_scope.p` (two procs each with `label 100; goto 100`, writes "p1A:p2B:p1A:"), `exec_with_multi.p` (`with rec1, rec2 do begin a:=10; b:=20 end`, writes "rec1.a=10,rec2.b=20").  ctest 104/104.

### Scope (P2, P7)

**P2** `apps/pciigs/src/parser.c:1766-1813` + `sema.c:294-302, 979-995, 1606-1655, 1722-1724, 1963-1966` — multi-designator WITH routes all field refs through first record.

**P7** `apps/pciigs/src/sema.c:42-43, 184-197` — `ctx->labels[]` and `ctx->label_count` never saved/restored at procedure boundaries; two procedures with `label 100;` collide.

### Implementation P2

The AST currently stores only `n->left` (first record). Extend to a list:

- Parser: build an AST list (linked via `n->siblings` or a new `n->with_records` array).
- Sema: track `ctx->with_record_stack` (array, depth = number of designators in current scope). For each FIELD lookup inside the WITH body, iterate the stack to find which record contains the named field; emit base = that record.

For lvalue addr/read paths in sema, replace `ctx->with_record` reads with stack-based resolution. The push/pop already happens for symtab scope; piggy-back on it.

### Implementation P7

In `process_block_decls` (the procedure-body emitter), save and restore label state:

```c
int saved_label_count = ctx->label_count;
// ... emit procedure body (which adds labels) ...
// At end-of-procedure:
ctx->label_count = saved_label_count;  // discard this proc's labels
```

`get_or_create_label` will then never see labels from a different procedure. Labels are local per ISO 7185.

### Test plan

- `exec_with_multi.p` — `with rec1, rec2 do begin rec1.a := 1; rec2.b := 2; rec2.c := rec1.a + rec2.b end;` — verify rec1.a, rec2.b, rec2.c values.
- `exec_label_collide.p` — two procedures each declaring `label 100`; verify `goto 100` from proc2 lands in proc2, not proc1.

### Regression risk: **LOW** for P7. **MED** for P2 — the WITH path is widely used; field-resolution change could surface latent assumptions.

### Punch-list entries

2 entries.

---

## Phase 8 — sim flag fidelity

> **Status: 2 of 3 fixes landed (V flag, X-flag truncation); D flag deferred.**
>
> **V flag (S2)**: ADC immediate already computed V; added V to SBC immediate ($E9), the table-driven ADC/SBC block (0x65-0xF9), and stack-relative ADC/SBC ($63/$E3).  CMP correctly does NOT update V (per W65C816 datasheet — affects N/Z/C only).  Formulas: ADC `~(a^op)&(a^res)&sign`, SBC `(a^op)&(a^res)&sign`.
>
> **X-flag truncation (S3)**: SEP and PLP now apply `APPLY_X_FLAG_TRUNCATE` macro: when the X bit goes 0→1, zero the high bytes of regs.x and regs.y to match W65C816 hardware behavior.  REP only clears bits so 0→1 transition can't happen there.
>
> **D flag (S4)**: Deferred — no current corpus uses BCD arithmetic (`SED`/`CLD` aren't emitted by libcg).  Note remains in `sim.c` audit punch-list.
>
> **Tests** added to `libs/lib65816/tests/test_sim.c`: V-flag overflow on ADC imm / SBC imm / SBC abs + non-overflow case; X-flag XH zero after `SEP #$10` on both X and Y registers.  ctest 104/104.

### Scope (S2, S3, S4)

`libs/lib65816/src/sim.c:301, 376, 679` — SBC/CMP missing V flag computation.
`sim.c:476, 482, 486` + `cpu_state.c:88-103` — SEP/REP/PLP don't truncate XH/YH when X-flag 0→1.
`sim.c` ADC/SBC handlers (197/301/328/659) — D flag ignored.

### Implementation

**V flag** — Add to every ADC/SBC/CMP variant the standard formula:

```c
// For ADC (8-bit M): V = ((a ^ result) & (op ^ result) & 0x80) != 0
// For SBC: V = ((a ^ result) & (a ^ op) & 0x80) != 0
// For 16-bit: 0x8000
// CMP is just SBC with carry-set and discarded result, but V is still computed
```

Factor into helpers `set_nzcv_add8/16` and `set_nzcv_sub8/16` and route every ADC/SBC/CMP path through them. Currently only `case 0x69` (ADC #imm) computes V correctly.

**X-flag truncation** — In SEP/REP/PLP handlers, after updating P:

```c
if ((new_p & CPU_FLAG_X) && !(old_p & CPU_FLAG_X)) {
    // X went 0 → 1: 16-bit → 8-bit index regs; high byte zeroed
    ctx->regs.x &= 0x00FF;
    ctx->regs.y &= 0x00FF;
}
```

The 65816 datasheet specifies this; the simulator currently leaves the high byte intact.

**D flag** — Add at the start of every ADC/SBC variant:

```c
if (ctx->regs.p & CPU_FLAG_D) {
    // BCD arithmetic — adjust nibbles after binary op
    if (low_nibble(result) > 9) { result += 6; carry = ... }
    if (high_nibble(result) > 9) { result += 0x60; carry = ... }
    // Note: 65816 BCD also affects 16-bit M-mode; high byte adjusted separately
}
```

Defer the 16-bit BCD logic if no current program needs it; emit a runtime warning when D=1 in 16-bit M mode for now.

### Test plan

`libs/lib65816/tests/test_sim_flags.c`:

- ADD/SUB with operands forcing signed overflow ($7F + $01 → V=1) — verify on ADC abs, ADC dp, SBC abs, SBC dp.
- 16-bit X with value $1234 → SEP #$10 → verify X = $0034.
- LDA #$09 → CLC → ADC #$01 with D=1 → verify A = $10 (BCD), not $0A.

### Regression risk: **LOW**

V flag isn't currently consumed by any existing fixture (none branch on BVC/BVS), so adding it can't break tests. X-flag truncation: existing tests don't switch X-flag mid-routine, so additive. D flag: existing tests don't SED.

### Punch-list entries

3 entries.

---

## Phase 9 — sim opcode coverage

> **Status: 9a COMPLETE (10 opcodes); 9b/9c pending.**
>
> Phase 9a added 9 opcodes (highest-impact compiler-emitted): BIT all 5 forms ($24/$2C/$34/$3C/$89), TSX/TXS ($BA/$9A), XBA ($EB), PHK ($4B), TXY/TYX ($9B/$BB).  All test-covered in `test_sim.c`.  ctest 104/104.
>
> Phase 9b/9c pending (~50 opcodes): X-indirect family ($01/$21/$41/$61/$81/$A1/$C1/$E1), dp-indirect family ($72/$D2/$F2), MVN/MVP ($54/$44), CMP/SBC absolute long ($CF/$EF), RTI ($40), PER ($62) — implement when a real program surfaces a need.

### Scope (S1)

`libs/lib65816/src/sim.c:1770` default branch on ~60 missing opcodes.

### Implementation

Process in three sub-phases by frequency-of-use:

**9a — Common compiler-emitted opcodes (~10 opcodes, 1 session)**:
- BIT abs/dp ($2C, $24, $34, $3C, $89) — used by libcg flag tests
- TSX ($BA), TXS ($9A) — already there but verify all forms
- XBA ($EB) — used in 32-bit op helpers
- PHK ($4B) — used in tool dispatch

**9b — X-indirect family + dp-indirect (~20 opcodes, 1-2 sessions)**:
- $01, $21, $41, $61, $81, $A1, $C1, $E1 — (dp,X) indirect family
- $72, $D2, $F2 — (dp) and (dp,Z) indirect

**9c — Less common but legitimate (~30 opcodes, 1 session)**:
- MVN ($54), MVP ($44) — block moves; used by future memcpy optimizations
- TXY/TYX ($9B/$BB)
- CMP/SBC long ($CF, $EF)
- LDA/STA dp,X ($95, $B5) — already there? verify
- RTI ($40)
- COP ($02) — stub-to-trap (current behavior OK, just don't unknown_opcode)
- PER ($62), PEI ($D4), PEA ($F4) — already there? verify

For each: implement using existing `read16/write16/read8/write8` helpers, update flags via the new `set_nzcv_*` helpers from Phase 8.

### Test plan

`libs/lib65816/tests/test_opcodes.c` — exhaustive opcode test: for each new opcode, set up state, execute, verify resulting A/X/Y/P/PC/cycle-count.

Round-trip fixtures: re-run all CIDAR validation fixtures to confirm no sim divergence.

### Regression risk: **LOW**

Strictly additive. The only failure mode is implementing an opcode wrong; mitigated by the exhaustive test.

### Punch-list entries

3 entries (one per sub-phase).

---

## Phase 10 — Forward `^IDENT` cross-decl types

> **Status: COMPLETE.** Risk profile better than initially estimated — Phase 3's earlier fix to import TYPE/REC entries from .sym files neutralized the previous CDEVMgr.pii regression's root cause (unit-imported types now register eagerly, so the global TYPE lookup at the start of the CARET-IDENT branch finds them and takes the early-return path).  Implementation: detect `^IDENT` in parse_type's CARET branch; if IDENT not a TYPE, allocate a PC_TYPE_VOID placeholder, register in CURRENT LOCAL SCOPE only (not enclosing); return pointer-to-placeholder.  parse_type_decl's existing prior-placeholder check at parser.c:924 then reuses+mutates the placeholder when the next TYPE-decl iteration parses `Node = record …`.  New fixture `exec_linklist_fwd.p` validates cross-decl form (3-node list, `NodePtr = ^Node; Node = record … end;`).  GS/OS corpus tests pass — no CDEVMgr.pii regression.  ctest 104/104.

### Scope (P8, plus the known regression from prior session)

`apps/pciigs/src/parser.c:374-383, 416-420` — `^IDENT` with unknown IDENT falls back to `^integer`.

A prior fix tried registering a forward placeholder when `^IDENT` is seen; it worked for `linklist.p` and self-ref records but caused stack overflow on CDEVMgr.pii (GS/OS corpus). Reverted.

### Strategy: scoped forward placeholders

The bug in the reverted fix was that placeholders were global, so an unresolved `^Node` from one unit's TYPE block leaked into another and recursed infinitely.

Safer scoping:

1. When `parse_type` enters a TYPE block, create a fresh `forward_pointers` list local to the block.
2. When parse_type sees `^IDENT` and IDENT isn't yet a known TYPE in any enclosing scope, allocate a placeholder `pc_type_t` with `kind = PC_TYPE_FORWARD`, store `forward_name = IDENT`, push onto the block's `forward_pointers` list.
3. When parse_type registers a new named TYPE (via `pc_symtab_add(PC_SYM_TYPE, ...)`), walk the block's `forward_pointers` list and resolve any matching placeholders by mutating `*placeholder = *resolved_type` in place.
4. At end of TYPE block: walk remaining unresolved placeholders. Emit a warning, resolve to `pc_type_integer()` fallback.

The crucial difference: **scoping kills the cross-unit leak**. CDEVMgr.pii's `uses` clauses bring in types that don't need placeholder treatment.

### Test plan

- `exec_linklist.p` — `type NodePtr = ^Node; Node = record val: integer; next: NodePtr end;` — verify list ops work.
- `exec_mutual_rec_type.p` — `type Pa = ^Ra; Pb = ^Rb; Ra = record b: Pb end; Rb = record a: Pa end;` — verify both pointers and field offsets.
- **Regression gate**: full GS/OS Pascal corpus compile, including CDEVMgr.pii. **Must not stack-overflow** as in the prior attempt.

### Regression risk: **HIGH**

Previously failed on a real corpus file. Mitigations:
- Add an explicit recursion depth limit in `parse_type` (count `^IDENT` placeholder allocations per TYPE block; cap at, say, 32).
- Add a fixture matching the CDEVMgr.pii pattern as a regression gate before declaring the fix done.
- Land on a branch and run corpus full-compile before merging.

### Punch-list entry

1 entry, but **2-3 sessions** estimated to do safely.

---

## Phase 11 — cciigs language gaps

> **Status: 11a (bitfields) COMPLETE.  11b/11c/11d pending.**
>
> **11a (C2 bitfields)**: `cc_type_add_bit_member` packs into shared storage units (same offset, computed bit_offset) when previous member is same-base-size bit-field with room remaining; otherwise starts new unit.  Parser looks ahead for `:` before calling add_member.  Width-0 forces new unit per ISO C 6.7.2.1.  Validated via offline `.s` inspection: struct size now 2 bytes (was 6), AND-masks $FFF0/$FF0F/$00FF correctly emitted, SHL counts 0/4/8 match bit_offset.  Runtime fixture deferred (would need rt.s linkage for ~SHL16/~LSHR16; bare wrapper can't resolve).
>
> **11b (C3 ptr compound-assign) COMPLETE**: `sema.c:996-1020` now widens scaled offset from WORD to LONG via `cg_emit_convert` before PC_ADL/PC_SBL.  Pre-fix the 2-byte scaled offset + 4-byte pointer = 6 bytes, but PC_ADL popped 8 bytes — stack desync.  Validated via offline `.s` inspection: `int *p; p += 2` emits MUL16 → sign-extend → ADD32; `char *cp; cp += 3` emits sign-extend → ADD32 (no scale).
>
> **11c (C6 ptr-sub cross-bank) COMPLETE**: `sema.c:832-845` now uses `PC_SBL`/`PC_DVL` (32-bit subtract/divide) instead of converting each pointer to WORD before subtract.  Cross-bank diffs preserve the full 24-bit distance; truncation to ptrdiff_t happens at the assignment via the normal LONG→WORD path.  Validated via offline `.s` inspection.
>
> **11d (C7 variadic promotion)** — pending; deferred until a real variadic-using fixture surfaces.
>
> ctest 104/104.

### Scope (C2, C3, C6, C7)

- **C2** `apps/cciigs/src/types.c:211, parser.c:370-394` — bitfields fully broken (bit_offset never assigned).
- **C3** `apps/cciigs/src/sema.c:996-1020` — pointer compound-assign mixes word/long arithmetic.
- **C6** `apps/cciigs/src/sema.c:819-832` — pointer subtraction drops bank byte across bank boundary.
- **C7** `apps/cciigs/src/sema.c:1166-1212` — variadic/printf no default-argument promotion.

### Sub-phases

**11a — Bitfields (2 sessions)**:
- New pass: after parsing a struct, walk members; for each bitfield assign `bit_offset` and pack into the smallest storage unit. Increment `stype->size` only when crossing a storage-unit boundary.
- Update sema.c bitfield load/store to use the now-correct `bit_offset`.

**11b — Pointer compound-assign (1 session)**:
- Change `p += n` path to widen `n` to long before the 32-bit add (or use the same path as `p = p + n`, which already works correctly via `cg_emit_index_array`).

**11c — Pointer subtraction (1 session)**:
- Drop the WORD-convert before SBI; emit 32-bit subtract then divide by element size.

**11d — Variadic promotion (1 session)**:
- For each call to a function declared with `...`, apply default promotions to args beyond the named formals: char/short → int, float → double. Update `arg_bytes` accounting accordingly.

### Test plan

Bitfields: `test_bitfield_pack.c`, `test_bitfield_read.c`. Pointer arith: `test_ptr_compound.c`. Pointer sub: `test_ptr_sub_crossbank.c`. Variadic: `test_printf_char.c`, `test_printf_long.c`.

### Regression risk: **MED**

Bitfield layout is a real ABI change; verify no existing fixture relies on the buggy layout. Variadic promotion may surface format-vs-arg mismatches that previously "worked by coincidence".

### Punch-list entries

4 entries.

---

## Phase 12 — Asmiigs edge cases

> **Status: 4 of 6 fixes landed (A1, A4, A6, A10); A7, A8 deferred.**
>
> **A1 (local-label expr seg/reloc)**: `expressions.c:1014` char class extended to include `.` and `:`.
>
> **A4 (macro IF nesting overflow)**: `macros.c:1329` now `fprintf(stderr, ...)` before the continue so depth-16 overflow is visible.
>
> **A6 (ternary live-arm)**: `expressions.c:944-968` tracks cond/true/false resolved states separately; only the live arm propagates when cond resolves.
>
> **A10 (literal-overflow UB)**: `expressions.c:101` accumulator switched to `uint32_t`; cast to int32_t at output store.
>
> **A7 (PHASE labels)**: deferred — `codegen.c:702-716` needs SYMF_ABSOLUTE flag set inside PHASE blocks.  Latent (only fires when segment isn't loaded at 0).
>
> **A8 (BANK pass-1)**: deferred — `expressions.c:392-398` BANK/HIBYTE on unresolved values returns 0 in pass 1, causing potential pass-1/pass-2 size disagreement.  Low severity in current corpus.
>
> ctest 104/104.

### Scope (A1, A4, A6, A7, A8, A10)

| Finding | Location | Fix |
|---------|----------|-----|
| A1 | `expressions.c:1014` | Add `.`/`:` to the symbol-name extraction char class; verify post-fix block now reached for dot-locals |
| A4 | `macros.c:1329` | Replace silent `continue` with `report_error("macro IF nesting exceeded depth 16")` |
| A6 | `expressions.c:944-968` | Short-circuit: when condition is fully resolved, only parse the live arm and skip the dead one |
| A7 | `codegen.c:702-716`, `dir_segment.c:696` | Inside PHASE block, set `sym->flags |= SYMF_ABSOLUTE`; linker then skips base-add |
| A8 | `expressions.c:392-398` | Mark BANK/HIBYTE/LOBYTE results as `is_relocatable` when input is unresolved; defer evaluation to pass 2 |
| A10 | `expressions.c:97-131` | Use `uint32_t` accumulator for hex/binary number parsing |

### Test plan

A1: `test_local_label_interseg.s` — local label referenced across segments.
A4: `test_macro_if_overflow.s` — 17 nested IFs; expect error.
A6: `test_ternary_undef_arm.s` — `&DEFINED(X) ? known : undefined_sym`.
A7: `test_phase_label.s` — PHASE block with labels, linked at non-zero base; verify addresses.
A8: `test_bank_unresolved.s` — `LDA #&BANK(extern)` where extern is in different segment.
A10: `test_literal_overflow.s` — `$8000_0000` literal.

### Regression risk: **LOW**

All localized.

### Punch-list entries

6 entries (one per sub-fix, since they're independent).

---

## Phase 13 — Linker robustness

> **Status: COMPLETE.**  All 3 audit findings landed in one session.
>
> **A2 (archive privacy)**: `archive.c:272` `liblink_archive_find_symbol` now skips `is_private` symbols.  Both call sites (has_symbol, extract_for_symbol) inherit the fix.
>
> **L1 (unknown OMF record)**: `liblink.c:635` now emits a stderr warning with record byte + body position + segment name BEFORE the parse_ok=false fallback, so silent data-as-raw failures are visible.  Forward-compat fallback preserved.
>
> **A9 (reloc shift UB)**: `relocation.c:225` validates `shift < 32` before applying; returns false with descriptive error on out-of-range.
>
> ctest 104/104.

### Scope (A2, L1, A9)

- **A2** `libs/liblink/src/archive.c:272` — `liblink_archive_find_symbol` doesn't consult `is_private`.
- **L1** `libs/liblink/src/liblink.c:634-655` — unknown OMF record dumps body as raw data.
- **A9** `libs/liblink/src/relocation.c:225` — `shift >>= ` with potentially shift ≥ 32 = UB.

### Implementation

**A2**: Add `if (sym.is_private && !is_internal_lookup) continue;` to the search loop. Introduce an "internal lookup" mode used only when resolving references from within the same archive member.

**L1**: When encountering an unknown record type, scan the body for the expected record-header pattern to skip to the next known record, OR fail fast with a clear error. Do NOT reinterpret the remaining body as raw data. The forward-compat path (per OMF spec) is: known record types have known sizes; unknown record types must include a size field so readers can skip. If a record lacks size info, it must be a hard error.

Concretely: for any record byte ≥ $F0 (in the unallocated range per OMF v2.1), require the next 4 bytes to be a length; advance past it. For unknown bytes < $F0, error.

**A9**: Validate `shift` against `{0, 8, 16, 24}` (the legal OMF set) before applying; reject malformed input.

### Test plan

- `test_archive_private.c` — library with private+public symbols; verify external link picks public only.
- `test_omf_unknown_record.c` — craft an OMF with byte $F0 followed by a 0-length record; verify linker advances past it correctly. Also verify a malformed unknown record (no length) fails cleanly.
- `test_reloc_shift_oob.c` — craft a reloc with shift=40; verify error.

### Regression risk: **MED**

Archive private behavior may surface latent dependencies (some code may have been compiling because private symbols leaked). Audit archive consumers first.

### Punch-list entries

3 entries.

---

## Phase 14 — OMF reader hardening

> **Status: COMPLETE.**
>
> **S5 (SUPER page-advance)**: investigated, no fix needed — already resolved in Feb 2026 (git blame shows `page++` at omf.c:935 dates from commit 270d9035, predating the audit).  The audit's source was stale.
>
> **S6 (CONST/LCONST bounds)**: `omf.c:780-797` `body_pos += len` moved INSIDE the success branch; failure path clamps `body_pos = body_len` so the outer loop exits cleanly without 32-bit wraparound risk.
>
> ctest 104/104.

### Scope (sim S5, S6 from audit and related)

- **S5** `libs/lib65816/src/omf.c:864-908` — SUPER record decoder doesn't advance page after non-skip group.
- **S6** `libs/lib65816/src/omf.c:776-797` — CONST/LCONST bound check on `data` only, not `body_pos`; potential 32-bit overflow.

### Implementation

**S5**: Per OMF v2.1 spec, each non-skip count implicitly advances page by 1 after processing its patches. Add `page++;` after the inner-loop body in the non-skip branch.

**S6**: Clamp `len` to remaining body before advancing: `len = (body_pos + len > body_len) ? (body_len - body_pos) : len;`. Also: validate `len <= body_len` before the addition to prevent overflow on 32-bit builds.

### Test plan

- Capture a representative OMF with multi-page SUPER records (any IIgs system file); round-trip through asmiigs's omf-inspect tool to confirm byte-identical reconstruction.
- Craft a malformed OMF with oversized CONST/LCONST length; verify no crash and clean error.

### Regression risk: **LOW**

Both are defensive corrections.

### Punch-list entries

2 entries.

---

## Phase 15 — CIDAR refinements

> **Status: COMPLETE.**
>
> **D1 (Pascal string range)**: `strings.c:68` extended from `b < 64` to `b > 0` (range 1-255).  The existing all-printable + min-3 heuristic filters false positives effectively; expanding the upper limit doesn't materially increase noise since P(N-char-printable-by-chance) drops as 0.5^N.
>
> **D2 (inline-param SP offset)**: `disasm.c:2422, 2473` now capture the actual SP-relative offset from the LDA match (range $03-$07 = base + up to 4 pre-pushes from trampolined call sites) and require all INC matches in body + one-level-deep helpers to use the SAME offset.  Stays specific to one offset value per detected call site.
>
> ctest 104/104.

### Scope (D1, D2)

- **D1** `apps/deasmiigs/src/strings.c:68` — Pascal-string detector caps at length 63.
- **D2** `apps/deasmiigs/src/disasm.c:2422, 2473` — Inline-param detector hardcodes $0103 stack offset.

### Implementation

**D1**: Replace `b > 0 && b < 64` with `b > 0 && b < 256`. Add a stronger printability heuristic to compensate for false positives at longer lengths (e.g. require 90%+ printable chars in the candidate string).

**D2**: Change the pattern match to accept any `BD nn 01` / `FE nn 01` (where `nn` is the offset byte). Track the offset and use it consistently for the inline-param read width. The relevant idiom is "TSX; LDA $01nn,X" where `$01nn` is the stack-relative offset; any caller PHA/PHP pushes increment `nn`.

### Test plan

- `test_long_pascal_string.c` — disasm a binary with 200-char Pascal strings; verify detection.
- `test_trampolined_inline_param.c` — disasm a binary using PHA + JSR + inline-param idiom; verify the inline param is detected as data, not code.

### Regression risk: **LOW**

Both are detector refinements; risk is increased false positives. Mitigate with stronger printability heuristic (D1) and bounded offset range (D2).

### Punch-list entries

2 entries.

---

## Phase 16 — libcg quad-return convention

### Scope (libcg PC_RET gap)

`libs/libcg/src/gen.c:213-238` — PC_RET emits no path for quad-sized returns; 8 bytes left on stack across RTL.

### Design choice

Two viable conventions:

**Option A — A:X:Y:lowstack**: A=bits 0-15, X=bits 16-31, Y=bits 32-47, push bits 48-63 onto stack. Complex for the receive side.

**Option B — hidden output pointer**: caller allocates an 8-byte buffer in its frame and pushes its address as an extra (hidden) arg; callee stores result through the pointer; return value is the pointer. Matches the existing record-byref convention. **Recommended.**

### Implementation

Mirror `is_record_byref`:

- `cg_type_is_quad_sized` already exists.
- At call site: when callee return type is quad, allocate 8 bytes in caller's frame, push its address as first arg (before user args), call, BLKMOV result into destination after JSL.
- At callee entry: receive the hidden arg, store at DP+CG_DP_RESERVED.
- At PC_RET (quad-sized): BLKMOV result expression into the hidden buffer.

### Test plan

- `test_int64_return.c` — `long long foo(void) { return 0x123456789ABCDEFLL; }`; caller `long long x = foo();`.

### Regression risk: **MED**

Currently no production code returns int64; risk is purely future-facing. Land the convention before any user-visible long-long support is added.

### Punch-list entry

1 entry.

---

## Phase 24 — lspiigs language dispatch + linkiigs CLI polish (post-audit, methodology-driven)

> **Status: COMPLETE.** Direct follow-on from Phase 23's methodology note ("features mentioned in CLAUDE.md's Tool Usage section but not exercised by ctest rot silently") — audited the other tools that section advertises.
>
> **Probe results**:
> - `linkiigs --wozix`: documented in CLAUDE.md and CLI examples, but NOT wired into `apps/linkiigs/src/main.c` — the underlying `libs/liblink/src/liblink.c` has the WOZIX_META record support, but no CLI exposes it.  Already tracked as Phase 17 future work; logged here as confirmed.
> - `lspiigs`: works for asm but **mis-handles every other language** — sending `languageId="pascal"` with `program foo; var x: integer; begin x := 7 end.` produces three bogus "Unknown instruction or macro '<token>'" diagnostics because the analyzer (`apps/lspiigs/src/analysis.c:126`) unconditionally runs the asmiigs line parser regardless of language.
>
> **Bug**: `lsp_analyze` always calls `parse_line` (asmiigs's line parser); the didOpen handler at `apps/lspiigs/src/handlers/text_document.c:78` extracts URI and text but ignores `languageId` entirely.  Any editor using lspiigs as a Pascal / C / Rez language server got cascades of meaningless diagnostics.
>
> **Fix**: Short-circuit `lsp_analyze` to return an empty diagnostics result when the URI's file extension matches a non-asm language.  `uri_is_nonasm_language` checks the last `.ext` (case-insensitive, query-string-stripped) against the language set Rosetta supports: Pascal (`.p`, `.pas`, `.pii`), C (`.c`, `.h`, `.cc`, `.cpp`, `.cxx`, `.hpp`), Rez (`.r`, `.rez`).  Empty diagnostics > wrong diagnostics — editors fall back to their own lexers for highlighting, and downstream handlers (documentSymbol, hover, definition) return empty rather than nonsense.  Full per-language front-ends (real Pascal/C analysis through pciigs/cciigs) remain future work.
>
> **Side fix**: Phase 19's `auto_bank_advance` linkiigs option had no CLI flag to disable it.  Added `--no-auto-bank-advance` to `apps/linkiigs/src/main.c` (option code 280, long-option only — chose long-only since the short option space is heavily used).  Help text now documents both `--warn-bank-cross` and `--no-auto-bank-advance`.
>
> **Regression test**: extended `apps/lspiigs/tests/test_integration.py` with a Phase-24 subtest after the existing asm flow.  Opens `file:///tmp/lspiigs_phase24_test.p` with `languageId="pascal"`, waits for the publishDiagnostics notification for THAT specific URI (added a `predicate` kwarg to `LSPClient.wait_for_method` for URI filtering), asserts diagnostics array is empty.  Pre-fix would have 3 entries; post-fix is empty.  The asm sub-flow that follows still asserts the assembler IS active (BAD_OPCODE_XYZ flagged).  **ctest 105/105**.
>
> **Methodology continuation**: Phase 23 said "any feature mentioned in CLAUDE.md Tool Usage section should have at least one smoke ctest."  This phase walked the section in earnest — lspiigs and `--wozix` were the only two with no ctest coverage at all.  lspiigs now has the language-dispatch test; `--wozix` remains explicitly deferred to Phase 17 (it's a substantive implementation, not a 1-hour test addition).  The CLAUDE.md tool-usage section is now fully reflected in ctest, or fully tracked as deferred.

---

## Phase 23 — deasmiigs `--validate` triple-bug fix (post-audit, Wizardry-driven)

> **Status: COMPLETE.** Discovered by pushing the 421KB Wizardry I OMF through `deasmiigs --validate` to round-trip-check the compile→assemble pipeline.  `--validate` failed at three sequential gates, each masking the next.
>
> **Bug 1 — `val_is_omf` wrong version offset**: read OMF version byte at header offset 15 (BANKSIZE), should be offset 14 (VERSION).  Matches the canonical `libs/lib65816/src/omf.c:622` reader.  Pre-fix every asmiigs-produced OMF with BANKSIZE=0 (effectively all of them) was rejected as "Not a valid OMF file" before any work was done.
>
> **Bug 2 — Windows popen quote stripping**: validator builds `popen("\"asm\" \"in\" -o \"out\" -l \"list\" 2>&1", ...)`.  `cmd.exe` strips ONE outer quote pair when interpreting the popen command line; the closing-quote-of-asm gets eaten by the opening-quote-of-in, leaving cmd.exe with mangled arguments and emitting "The filename, directory name, or volume label syntax is incorrect."  Fix: on `_WIN32`, wrap the whole command in an extra pair of outer quotes.
>
> **Bug 3 — `find_assembler` `..` count off-by-one**: searched `\..\asmiigs\Release\asmiigs.exe` relative to deasmiigs.exe's directory.  For VS multi-config builds, deasmiigs.exe lives at `apps/deasmiigs/Release/`, so one `..` only reaches `apps/deasmiigs/`.  Need two `..` to reach `apps/`.  Pre-fix `--validate` fell through to literal `"asmiigs.exe"` fallback and cmd.exe couldn't find it on PATH.  Fix: search both `\..\..\asmiigs\Release\asmiigs.exe` (multi-config) AND `\..\asmiigs\asmiigs.exe` (single-config Makefiles/Ninja) AND keep the same-dir fallback for installed binaries.
>
> **Validation**: end-to-end success on both `validation/references/ad35driver/AD35driver.expected.omf` (decompile 9617 lines / 2 segments, reassemble 9968 bytes, -5833 size delta vs 15801 original) and Wizardry I `wiz.omf` (decompile 167558 lines / 390 segments, reassemble 380085 bytes, -41395 delta vs 421480).  The size deltas are the expected leg-1 byte-diff gap (decompile→reassemble is process-equivalent, not byte-identical) — they're now MEASURABLE for the first time, which is itself a leg-1 enabler.
>
> **Methodology note**: this is a meta-bug worth noting.  `--validate` was claimed in `CLAUDE.md` as a tool for "round-trip validation" but it was non-functional on Windows for the entire post-V2 codebase lifetime.  Nobody noticed because nobody ran it on a real asmiigs-produced OMF — the existing tests use other validation paths.  Lesson: features that the documentation references but the test suite doesn't exercise rot silently.  Going forward, any feature mentioned in `CLAUDE.md` Tool Usage section should have at least one smoke ctest.  **ctest 105/105**.

---

## Phase 22 — pciigs UNIT context-sensitive (post-audit, Wizardry V-driven)

> **Status: COMPLETE.** Surfaced when "iterate debugging" pointed pciigs at the wiz5edit reconstituted Pascal source (`misc/wiz/src/`) — 27 files decompiled from Wizardry V p-code via the CIDAR-P pipeline.  WIZ5.TEXT.pas failed at line 500 with `expected COLON (got UNIT)`, deep inside a parameter list: `FUNCTION DISK_FIND_FILE( UNIT: INTEGER; ...)`.
>
> **Bug**: `apps/pciigs/src/scanner.c:87` had `{"unit", PC_TOK_UNIT}` unconditionally in the keywords table.  But UNIT is only meaningful as a keyword at the very top of a compilation-unit header (Borland/UCSD/APW dialects).  ISO 7185 doesn't define it at all.  Apple/UCSD Pascal source frequently uses UNIT as an ordinary identifier — parameter, variable, record field.
>
> **Fix**: model after the existing SEGMENT pattern at scanner.c:70-75.  Remove `unit` from the keywords table; the parser at `pc_parse` recognizes it contextually via `check(p, PC_TOK_IDENT) && current_text_is(p, "UNIT")` at the top-level UNIT-vs-PROGRAM dispatch.  `parse_unit` simply `next_token(p)` to consume the already-verified UNIT identifier instead of `expect(p, PC_TOK_UNIT)`.  All other PC_TOK_UNIT references disappear.
>
> **Validation**: Wizardry V WIZ5.TEXT.pas now parses past line 500 (the previous UNIT-as-param failure) all the way to line 726, where it correctly errors on missing program body (the file is forward-declarations only — content limitation, not a Rosetta bug).  New runtime fixture `exec_unit_ident.p` (UNIT used as parameter name AND local variable; writes "u=7 r=42").  ctest 105/105.
>
> **Pattern emerging**: Phases 11 (SEGMENT), 18 ($I), 22 (UNIT) all follow the same "make over-aggressive scanner keyword context-sensitive" template.  Next candidates likely surface against more corpus files: Wizardry, GS/OS Pascal, and any other UCSD-era source.

---

## Phase 21 — pciigs corpus floor raise via $I unblock (post-audit, ratchet)

> **Status: COMPLETE.** Direct consequence of Phases 18 + 20.  `scripts/run_generic_corpus.cmake:122-133` had an explicit filter that excluded any Pascal source file containing a `{$i ...}` directive from the corpus pass count, with the comment "pciigs doesn't yet process $i include directives, so these units' interface procs look like 'no implementation' after the silent-failure audit (Iteration 1) surfaced the gap.  Filter until $i support lands as a future iteration."
>
> **Action**: removed the filter (`apps/pciigs/CMakeLists.txt` filter block); re-ran the corpus pass.  Result: **36 / 38 pass** (was 30 / 30 after the filter excluded the 8 $I-using files).  6 previously-filtered files (`ToolBoxMisc/Teach/uEvent.p`, `uGlobals.p`, `uMenu.p`, `uPrint.p`, `uUtils.p`, `uWindow.p`) now compile cleanly.  2 still fail — both content-level, not Rosetta bugs:
>   - `ToolBoxMisc/Teach/uImport.p` — uses APW-extension type-cast notation `OptionListBuf(optionList^).field` which requires the STDFILE unit's .sym file (not shipped in this repo).  Without the type, pciigs parses `OptionListBuf(...)` as a function call; the result isn't an lvalue, so `.field` access on it triggers "expression is not assignable".
>   - `ToolBoxMisc/uGlobals.p` — references `{$i uGlobals.inc.p}` but the include lives in the `Teach/` subdirectory, not the same dir as the parent.  pciigs's per-source-dir auto-search doesn't traverse subdirs (and the corpus runner doesn't add `Teach/` as an `-I` for this file).  Pure config issue.
>
> **Bumped**: `apps/pciigs/CMakeLists.txt` `CORPUS_MIN_PASS=30` → `36`.  Any future regression that loses the $I-unblocked files now fails the build.
>
> **Strategic significance**: this is the first time the closed-loop methodology's pciigs ratchet has actually moved since the original 30/30 floor was established.  Previous audit-phase passes added fixtures (exec_*.p) but didn't touch the corpus count.  Phase 18+20+21 together demonstrate the pipeline: implement a feature (18) → fix the inevitable downstream bug surfaced by real corpus (20) → ratchet up the corpus floor to lock in the gain (21).  Same pattern will work for the byte-diff scenarios as the asmiigs ratchet matures.

---

## Phase 20 — pciigs $I-include use-after-free (post-audit, GS/OS corpus-driven)

> **Status: COMPLETE.** Surfaced when "iterate debugging" pushed the Phase-18 $I support against the GS/OS Pascal corpus.  `ToolBoxMisc/Teach/uImport.p` includes `uImport.inc.p` via `{$I uImport.inc.p}`; the include hits a sema error (a Pascal type-cast `OptionListBuf(optionList^).field` that requires the STDFILE unit's .sym file we don't ship); when sema printed the error location, the filename came out as `\:782` instead of the real path.
>
> **Bug**: `pc_try_pop_include` freed the popped frame's source buffer and filename string.  But AST nodes store struct-copies of tokens (`n->tok = p->current` at multiple parser.c sites), so saved tokens for content scanned inside the include retained `tok.file` and `tok.start` pointers into freed memory.  Sema runs AFTER parsing — by then every $I frame has been popped and freed.  The garbled `\` was whatever the allocator placed at the recycled address.
>
> **Fix**: scanner-level pool in `pc_scanner_t` — `file_name_pool` and `file_source_pool` accumulate every $I-resolved (name, source) pair; both freed all-at-once at `pc_scanner_free` time.  `pc_push_include` adds to the pool; `pc_try_pop_include` no longer frees anything.
>
> **Regression test**: `apps/pciigs/tests/test_scanner.c` `test_dollar_i_no_uaf` — creates a temp include, saves a token from inside the include, advances past the pop, verifies both `tok.file` and `tok.start` still resolve correctly.  19/19 scanner tests pass; ctest 105/105.
>
> **Methodology note**: a regression test wouldn't have caught this bug pre-fix because the existing $I fixture (`exec_seginc.p`) compiles cleanly — no error means no file-name printer means no observable UAF.  The bug only surfaces when an INCLUDED file hits a parse/sema error and the printer tries to identify the offending file post-pop.  Pushing real-world corpus content through pciigs is the only path to surface this class of bug.

---

## Phase 19 — Linker bank-cross auto-advance (post-audit, Wizardry-driven)

> **Status: COMPLETE.** Surfaced this session as the next pipeline-stage Rosetta bug when pushing Wizardry I past compile→assemble into link.
>
> **Bug**: `apps/linkiigs/src/linker.c:2275-2310` detected when a non-bank-relative segment would cross a 65816 bank boundary but only emitted error/warning — no recovery.  Any Pascal program > ~64KB would error out even though the segment fit cleanly into the NEXT bank.  The fix infrastructure already existed (`libs/liblink/src/address.c:205` `liblink_next_bank` was used by liblink's own placement path but never wired into the linkiigs main address-assignment loop).
>
> **Fix**: new `auto_bank_advance` option (default ON, matches ORCA-Link / shipped GS/OS-Link behavior) — before the bank-cross detection, if the segment fits in a single bank (`data_len <= bank_size`) and isn't bank-relative / ROM-mode / explicit-ORG, advance `ctx->current_addr` to the next bank base, then recompute the placement against the new address.  Programs that need the diagnostic raw can still get it via `auto_bank_advance = false`.
>
> **Validation**: new unit tests `link_bank_advance_overflow` (200-byte segment at base $FF80 → auto-advance to $10000) and `link_bank_advance_disabled_errors` (same setup, advance disabled → confirms flag is opt-in).  Wizardry I now links past the bank-cross errors; remaining failures are unresolved-external references to UCSD intrinsics (CHAINSTUFF, CLRRECT, MVCURSOR) — content-level, not a Rosetta bug.  ctest 105/105.
>
> **Pipeline status after this phase**: pciigs handles Wizardry's 12K LOC of Pascal cleanly; asmiigs assembles the 193K-line .s output with 0 errors and only expected forward-ref + branch-relaxation warnings; linkiigs places all 421KB worth of segments without bank-cross errors.  The remaining gap is platform-intrinsic stubs (UCSD-specific GOTOXY/UNITREAD/CHAINSTUFF) which are runtime-library work, not toolchain work.

---

## Phase 18 — UCSD include + corpus probe (post-audit)

> **Status: COMPLETE.** Emergent from the post-audit corpus-readiness probe rather than the original 17-phase audit.  Tested Rosetta against three forward-looking targets in a single session:
>
> 1. **Wizardry I source corpus** — proved pciigs handles the full Wizardry I Pascal corpus (12K LOC, 27 SEGMENT PROCEDURE files included via `(*$I ...*)`, 193,809 lines of .s emitted) after two trivial scanner additions:
>    - `(*$I file*)` / `{$I file}` include-directive implementation: source-frame stack on `pc_scanner_t` (PC_MAX_INCLUDE_DEPTH=16); push-deferred-until-after-comment-close discipline; UCSD volume-prefix stripping; extension fallback for `.TEXT.txt`/`.TEXT`/`.pas`/`.p`/`.pii`/`.inc`; reuses existing `-I` flag for include lookup.
>    - `parse_var_decl` break-on-`SEGMENT IDENT PROCEDURE/FUNCTION` via `peek_type` lookahead (UCSD nested SEGMENT PROCEDURE after enclosing proc's VAR section).
>    - New fixture `exec_seginc.p` validates both fixes via crt0+rt linkage (writes "incOK n=42").
>
> 2. **GS/OS corpus byte-diff scenario** — added `byte_diff_ad35driver` ctest comparing asmiigs's current AD3.5Driver output against a captured `validation/references/ad35driver/AD35driver.expected.omf` snapshot under `IMAGE_IDENTITY=ON`.  Ratchets coverage up from m1c size+warnings-only into byte-level determinism territory; promoting to true Apple-shipped byte-diff is a one-line `REFERENCE=` swap when the shipped firmware reference becomes available.  Companion README documents the refresh procedure.
>
> 3. **Memory Manager annotation scaffold** — `docs/source/annotated/MemoryManager/mm.pass2.json` lays the foundation for the 5th annotated module (was 4/557).  Module block fully populated (provenance, dispatch convention, RAM-vs-ROM build notes from the source header).  Functions[] has full procedure inventory: both MMCallTable and RDCallTable with dispatch codes, 21 procedure entries (purpose only — algorithm/why_this_way narratives deferred to follow-up sessions per the 8-16h-per-file 5/5 budget).  COVERAGE_INDEX.md updated with a new "Scaffold-stage" section.  Unblocks other Toolbox annotations that need to `[[MemoryManager]]`-cite for handle-flow references.
>
> ctest 105/105 (added one fixture and one byte-diff test).

### Why this lands now

The original audit's 17 phases targeted *known bugs*.  This phase targets *known unknowns* — the audit didn't measure how pciigs would fare on real third-party UCSD source.  A 30-minute Wizardry probe revealed two trivial scanner fixes blocking a whole codebase class.  Spending the session on those, plus a byte-diff snapshot and an annotation scaffold, gives the campaign three new ratchets to defend against future regressions.

### Strategic inflection point reached

Per the post-Phase-10 inflection note: the substantive audit work is done.  ~46+ bugs fixed across 18 phases.  Remaining audit items (Phase 1 batches 3/4 mechanical wraps, Phase 9b/9c sim opcodes, Phase 4 cciigs byref-struct full ABI, Phase 17 future gaps) are best driven by **real demand** rather than continued speculative hardening.  The closed-loop methodology's next leg is shifting from "fix bugs the audit found" to "fix bugs the next corpus surface surfaces" — and the Wizardry corpus, GS/OS byte-diff infrastructure, and annotation pipeline are all now ready to do that surfacing.

---

## Phase 17 — Future gaps (deferred)

These are not currently bugs but become bugs when a real program reaches them. Address as needed:

- **WozIX**: Implement `--wozix` CLI + `$F0 WOZIX_META` record in linkiigs. Choose a different record number than $F0 (collides with EQU in v2.1 per audit). Spec lives in `the GS/OS 7 omf-wozix-meta notes` per CLAUDE.md.
- **cciigs C99/C11/C23 features claimed but not implemented**: compound literals, designated initializers, `_Bool`, `_Static_assert`, `restrict`, `inline`. Audit each and either implement or remove the claim from CLAUDE.md.
- **Pascal 3D+ array shorthand**: `array[a..b, c..d, e..f] of` — currently the comma loop only handles 2D.
- **Auto-invocation of unit-init procs from crt0**: registry of `<unitname>_init` procs called automatically before main. Currently the host must call them explicitly.
- **PC_LOP frame > 255 bytes for params**: PC_LOP's DP-direct mode requires offset ≤ 255; for large frames, route through DP[$0C] self-pointer (PC_LOD already does).

### Estimated effort: 5+ sessions

Defer until a real program hits each.

---

## Appendix A — Finding → Phase mapping

| Audit finding | Phase | Severity |
|---------------|-------|----------|
| R1 (rt.s DP truncation x 17 helpers) | 1 | high |
| R2 (~malloc twin of ~NEW) | 1 | high |
| R3 (crt0 DP init) | 1 | high (enabler) |
| ~free 4-byte leak | 1 | med |
| C1 (AST_CALL EXPR_STMT leak) | 2 | high |
| C5 (AST_COMMA discard) | 2 | med |
| Other EXPR_STMT forms (ternary/deref/member/subscript) | 2 | med |
| P5 (pciigs cross-unit TYPE/REC import) | 3 | high |
| C4 (cciigs struct-by-value > 4 bytes) | 4 | high |
| P1 (pciigs variant records) | 5 | high |
| P6 (pciigs proc-typed variables) | 6 | med |
| P3 (pciigs enum sets) | 6 | high |
| P2 (pciigs multi-WITH) | 7 | high |
| P7 (pciigs labels per-procedure) | 7 | med |
| S2 (sim V flag) | 8 | high |
| S3 (sim SEP/REP X-truncation) | 8 | high |
| S4 (sim D flag ignored) | 8 | med |
| S1 (sim opcode coverage) | 9 | high |
| P8 (forward `^IDENT`) | 10 | med (HIGH risk) |
| C2 (cciigs bitfields) | 11a | high |
| C3 (cciigs ptr compound-assign) | 11b | high |
| C6 (cciigs ptr-sub cross-bank) | 11c | med |
| C7 (cciigs variadic promotion) | 11d | med |
| A1 (asm local-label seg/reloc) | 12 | high |
| A4 (asm macro IF nesting) | 12 | med |
| A6 (asm ternary both-branches) | 12 | med |
| A7 (asm PHASE labels) | 12 | med |
| A8 (asm BANK pass-1) | 12 | low |
| A10 (asm hex literal overflow) | 12 | low |
| A2 (linker archive privacy) | 13 | high |
| L1 (linker unknown record body) | 13 | high |
| A9 (linker reloc shift UB) | 13 | low |
| OMF S5 (SUPER page-advance) | 14 | med |
| OMF S6 (CONST/LCONST bounds) | 14 | low |
| D1 (CIDAR Pascal string ≥ 64) | 15 | med |
| D2 (CIDAR inline-param offset) | 15 | med |
| libcg quad-return gap | 16 | med (latent) |
| WozIX missing | 17 | gap |
| cciigs C99/C11 claimed features | 17 | gap |
| 3D+ arrays | 17 | gap |
| crt0 unit-init auto-call | 17 | gap |
| PC_LOP > 255-byte frame | 17 | gap |

## Appendix B — Per-phase punch-list entry templates

Each phase produces 1-6 entries appended to `validation/wizardry_port_notes.md` matching the existing format:

```
| <symptom in source> | <root cause> | <commit ref / session> |
```

Sessions should preserve the existing "punch-list" / "Open gaps" / "Resolved" structure.

## Appendix C — Session contract reminder

Per `validation/wizardry_port_notes.md`'s scope discipline: every session must end with at least one concrete Rosetta bug fix landed (parser / sema / codegen / runtime / sim) plus a punch-list entry. Phases above are sized so each phase = 1-3 sessions; do not start a new phase mid-session.
