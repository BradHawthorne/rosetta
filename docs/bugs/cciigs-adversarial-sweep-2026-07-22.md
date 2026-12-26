# cciigs adversarial validation sweep — 2026-07-22

77 agents, 62 confirmed findings -> 18 distinct defects (1 test-error, 1 known-limitation filtered).
Method: 12 feature-dimension finders + independent skeptic verification of every failure.

# cciigs Miscompilation Triage — Engineering Report

**Scope:** 62 independently-CONFIRMED value-wrong findings deduplicated to **18 distinct defects** across ~10 root causes. All are `severity: high` except one parser rejection (low). The recurring theme flagged in the brief — *derived-type AST nodes carrying `NULL ->type`, so emitters that don't fall back to `cc_typeof_expr` pick a wrong default width/kind* — accounts for the single largest share (defects R2, R3, R4, R10, R12, R15 below).

Ranked by **severity × idiom frequency in real C** (most urgent first).

---

## R1 — Prefix `++`/`--` used as an rvalue returns 0/garbage
**Subsumes:** `prefix_increment_value_broken`, `prefix_inc_int_value`, `prefix_dec_int_value`, `prefix_inc_struct_member_value`, `prefix_inc_array_elem_value`, `long_prefix_inc_value_crash`, `long_prefix_dec_value_crash`, `prefix_dec_pointer_deref_value` (pointer-deref variant `*--q`).

- **Repro:** `int a=5; int b=++a; *p=b;`
- **Expected / Actual:** `6` / `0` (long variants corrupt the stack and fault the simulator).
- **Severity:** High. **Idiom:** ubiquitous (`x=++i`, `a[++k]`, `while(--n)`, `*--q`).
- **Root cause:** The side-effect (memory write-back) is emitted correctly, but the *result value* of the pre-inc/dec node is read from an uninitialized temp slot instead of the incremented value. Post-inc/dec rvalues work, so the fault is specific to the prefix operator's result materialization. For `long`/`long long` operands the result temp additionally defaults to word width → stack desync and crash.
- **Fixed** (word case 2026-07-22; long/long-long case 2026-07-23): the spurious `cg_emit_dup` was removed earlier. The long/long-long crash was a second instance of the `NULL ->type` pattern — `cc_typeof_expr` had no case for `AST_PRE_INC`/`AST_PRE_DEC`/`AST_POST_INC`/`AST_POST_DEC` (nor `AST_ASSIGN`/`AST_COMPOUND_ASSIGN`), so `long b = ++a;` saw a WORD RHS and emitted a word→long sign-extend that orphaned the high word and desynced the stack. Added those cases (return the operand's type). Guards: `adv_r1_preinc`, `adv_r1_prelong`, `adv_r1_postlong`.
- **Note:** `long_postfix_dec_value` is a width cousin — postfix works for `int` but for 32-bit `long` only the low word of the old value is pulled (`PLA;TAX`), discarding the high word and misaligning the stack. Same "inc/dec result value width" area, distinct manifestation.

## R2 — Multidimensional array subscript stride defaults to `sizeof(int)`=2
**Subsumes:** `arr3d_middle_stride`, `arr3d_deep_232`, `arr3d_sum` (3-D int, middle stride), `arr2d_long_inner_stride`, `arr2d_long_inner_stride_row0`, `arr2d_longlong_inner_stride`, `arr2d_char_inner_stride`.

- **Repro:** `long m[2][3]={{11000,22000,33000},{44000,55000,66000}}; *p=m[1][2];`
- **Expected / Actual:** `0x101D0` / `0xD6D8` (reads `m[1][1]`).
- **Severity:** High. **Idiom:** very common — every 3-D array, and every 2-D array whose element is not a plain `int`.
- **Root cause:** The recurring `NULL ->type` pattern. An intermediate/inner subscript whose element type is *not* a plain `int` — a nested array (3-D case) or a wider/narrower scalar (`char`/`long`/`long long`) — has no resolved element type, so the stride multiplier falls back to the int default (2 bytes / "1 element"). `int c[2][4]` and single subscripts pass because ×2 is coincidentally correct. Row/outer stride is computed correctly; only the *inner* multiplier is defaulted.

## R3 — `char` struct member read through an indexed/derived aggregate uses a 16-bit word load
**Subsumes:** `charmem_via_index_a_i_dot_t`, `charmem_via_derived_ptr_qplusi`, `signed_charmem_via_index_no_sign_extend`, `nested_charmem_via_outer_array_index`, `union_char_array_member_via_indexed_element`.

- **Repro:** `struct E{char t;int v;}; struct E a[2]; a[0].t=3; a[0].v=0x1234; *p=a[0].t;`
- **Expected / Actual:** `0x0003` / `0x3403` (pulls in the adjacent byte of `v`).
- **Severity:** High. **Idiom:** very common — arrays of structs / unions with `char` fields.
- **Root cause:** `NULL ->type` pattern. On the single-struct / precomputed-pointer path the loader correctly emits `SEP #$20 / LDA / REP / AND #$00FF` (and sign-extends for `signed char`). But when the member address involves an inline `index*stride` computation, the member node carries no type, so the loader defaults to a full 16-bit `LDA ($02)` — no byte mode, no mask, no sign-extension. The `signed char` variant additionally loses sign-extension (`0x34FD` instead of `0xFFFD`).

## R4 — `_Bool` conversion truncates to low byte instead of normalizing to 0/1
**Subsumes:** `bool_from_int_256_truncates_to_zero`, `bool_from_5_not_normalized`, `bool_from_pointer_not_normalized`, `bool_from_long_high_bit_truncates_to_zero`, `bool_cast_in_expression_not_normalized`, `bool_function_arg_not_normalized`.

- **Repro:** `int i=256; _Bool b=i; *p=(int)b;`
- **Expected / Actual:** `1` / `0` (`256 & 0xFF == 0`).
- **Severity:** High. **Idiom:** common — boolean flags, `_Bool` params, `!!x`-style normalization.
- **Root cause:** The int→`_Bool` conversion emits only `AND #$00FF` (truncate to byte) with no *compare-nonzero → {0,1}* step (ISO C 6.3.1.2). `b=5`→5, `b=256`→0, `b=257`→1 (accidental). The `long`→`_Bool` variant inspects only the low 16-bit word, so `0x10000`→0. Function-argument conversion passes the value entirely raw (`idb(256)`→256). One missing normalization primitive shared by the local, cast, arg, and long paths.

## R5 — Block-scope `static` aggregate initializer dropped **and** array under-allocated to one word
**Subsumes:** `static_local_int_array_init_dropped`, `static_local_int_array_index_read`, `static_local_struct_init_dropped`, `static_local_char_array_string_init_dropped`, `static_local_long_array_init_and_size`, `static_local_int_array_persist_composite`, `static_local_struct_persist_composite`, `static_local_char_array_persist_composite`.

- **Repro:** `int f(void){ static int a[3]={5,6,7}; return a[0]; }`
- **Expected / Actual:** `5` / `0`; asm emits a lone `f_a_0 DC I2'0'`.
- **Severity:** High (also **silent adjacent-memory corruption** — out-of-bounds reads/writes past the single reserved word). **Idiom:** common — static lookup tables / accumulators inside functions.
- **Root cause:** The block-scope-static data-emission path emits a single zero word for the whole aggregate: the initializer walker and the size-reservation both handle only scalars here. File-scope statics and auto locals with the identical initializer work, isolating the defect to the local-static path. The under-allocation makes every non-`[0]` access read/clobber neighbouring storage.

## R6 — `strlen` / `size_t`-returning library calls captured as 16-bit but consumed as 32-bit
**Subsumes:** `strlen_widen_to_long`, `strlen_narrow_to_int`, `strlen_in_comparison`, `strlen_last_char_index`.

- **Repro:** `#include <string.h>` … `*p=(int)strlen("abcdefghij");`
- **Expected / Actual:** `0x000A` / garbage (`0x24`, `0x403B`, stack underflow).
- **Severity:** High. **Idiom:** ubiquitous — `strlen` is in nearly every C program; affects all `size_t`-returning builtins.
- **Root cause (pinpointed):** `apps/cciigs/src/sema.c:748-752` special-cases `strlen` with `cg_emit_call(..., CG_TYPE_WORD)` (16-bit return capture: `TAY/TYA/PHA`), but `<string.h>`/`<stddef.h>` declare `size_t = unsigned long` (32-bit). The surrounding expression then treats the result as 32-bit (`~CMPU32`, 32-bit store, `long→word` truncation via `PLA/PLX`), popping a second word that was never pushed → operand-stack underflow. **Fix:** emit `~strlen` (and any `size_t`-returning builtin) with a 32-bit return type, or zero-extend the word result to `size_t` width before use.

## R7 — Sub-word (`char`) function parameters: caller/callee stride mismatch
**Subsumes:** `char_param_two_args`, `char_param_three_positional`, `char_param_probe_offsets`, `uchar_param_two_args`.

- **Repro:** `int f(char a,char b){return (int)a+(int)b;} … *p=f((char)100,(char)27);`
- **Expected / Actual:** `0x7F` / `0x64` (second param lost).
- **Severity:** High. **Idiom:** common — any function with ≥2 `char`/`unsigned char` parameters.
- **Root cause:** ABI disagreement. The caller widens each `char` argument to a padded 16-bit stack slot (2-byte stride); the callee reads its `char` params at consecutive **1-byte** direct-page offsets (`LDA 20 / LDA 21`). Every parameter after the first is read from the wrong (padding/overlapping) byte. Single-`char`-param and all-`int`-param functions pass.
- **Fixed** (2026-07-23): param offsets now advance by a word-aligned slot (`parser.c` `poff += max(size,2)` rounded up to even), and `param_size` (`sema.c`) uses the same stride, so callee reads and caller pushes agree. Guard: `adv_r7_charparam` in `value_harness.py`.

## R8 — `switch` on a `signed char` zero-extends the controlling expression
**Subsumes:** `switch_on_signed_char_zero_extends`.

- **Repro:** `signed char c=-2; switch(c){case -2: r=22; break; default: r=0;} *p=r;`
- **Expected / Actual:** `0x16` / `0` (`0xFE`→`0x00FE`=254, misses `case -2`).
- **Severity:** High. **Idiom:** common — `switch` over a `char`.
- **Root cause:** The switch controlling-expression promotion path emits `SEP #$20 / LDA / REP #$20 / AND #$00FF` (zero-extend) instead of sign-extension, violating integer promotion (6.3.1.1). `if(c==-2)` and `switch` on `int` both sign-extend correctly — the defect is isolated to the switch controlling-expression promotion.

## R9 — `for`-init clause with multiple declarators emits only the first initializer
**Subsumes:** `for_init_multideclarator_initializer_dropped`.

- **Repro:** `for(int a=1,b=2; a<5; a++){ out=b; break; } *p=out;`
- **Expected / Actual:** `2` / `0` (`b`'s slot uninitialized).
- **Severity:** High. **Idiom:** common — `for(int i=0,n=len; i<n; i++)`.
- **Root cause:** The `for`-init handler emits the initializer for only the first declarator; second and subsequent declarators are allocated but never stored. The same multi-declarator list in a plain block works, isolating it to the `for`-init path.

## R10 — 2-D array row decay to pointer (rvalue) loads element contents instead of the address
**Subsumes:** `row_decay_to_pointer_value`, `row_decay_ptr_identity`, `row_decay_in_call`.

- **Repro:** `int m[3][4]={…{8,9,10,11}}; int *row=m[2]; *p=row[0];`
- **Expected / Actual:** `8` / `0` (`row` becomes `0x00090008` = `{m[2][0],m[2][1]}`).
- **Severity:** High. **Idiom:** common — passing a matrix row to a function (`f(m[i])`), `int *row=m[i];`.
- **Root cause:** `NULL ->type` pattern. `&m[2][0]` folds correctly, but capturing the row `m[i]` as an rvalue does a *load-indirect* of the row's first bytes rather than array-to-pointer decay (`&m[i][0]`). The array-typed subexpression carries no type, so the emitter treats it as a scalar load. Direct `m[i][j]` works (address folded into the subscript).

## R11 — Member selection on a by-value struct-return temporary corrupts the stack
**Subsumes:** `member_access_on_returned_struct_temp_x`, `member_access_on_returned_struct_temp_y`.

- **Repro:** `struct P mk(int,int); … int r = mk(30,12).x; *p=r;`
- **Expected / Actual:** `0x1E` / `0` (volatile form: `0x2209`).
- **Severity:** High. **Idiom:** common — `foo().field` on functions returning small structs.
- **Root cause:** `mk` returns the struct correctly in the register pair, but when the caller selects a single member it pushes the **entire** struct into the store-indirect helper (which expects only the 2-byte member + 4-byte pointer), misaligning the stack and storing garbage. Assigning the whole result to a named local first (`struct P q=mk(...); q.x`) works.
- **Fixed** (2026-07-23): the member-on-call path (`sema.c` AST_MEMBER) now resolves the call's return type via `cc_typeof_expr` fallback (its `->type` is NULL) and shift-extracts the selected member from the 4-byte struct value. The high-word member (`.y`) additionally needed the shift count pushed as a **long** — `~LSHR32` takes a long count (operand at 8,S/10,S), so a word count read the operand off by two bytes. Guards: `adv_r11_retmem_x`, `adv_r11_retmem_y`.

## R12 — Function-pointer member of an array-of-structs element truncated to 16 bits
**Subsumes:** `fptr_array_of_structs_member_call`, `fptr_array_of_structs_varindex_call`.

- **Repro:** `struct E{int(*fn)(int,int);}; struct E t[1]; t[0].fn=add; int r=t[0].fn(20,22);`
- **Expected / Actual:** `0x2A` / garbage (`0x8340`).
- **Severity:** High. **Idiom:** moderate — dispatch tables (arrays of structs holding callbacks).
- **Root cause:** `NULL ->type` pattern. When a function-pointer member is reached via `array-index + member-offset`, the 4-byte pointer is treated as a 16-bit word — the store emits `truncate long to word` (writes only the low word) and the indirect call loads only the low word before `~CALLIND`, dropping the high word/bank. Non-array struct members and plain fn-ptr arrays push the full 4 bytes and work.
- **Fixed** (resolved by the R3/R12 `cc_typeof_expr` AST_MEMBER change committed 2026-07-22): a member reached through a derived base now resolves its real type from the base struct, so the fn-ptr member is loaded/stored at full 4-byte width. Verified as a proper top-level program (the earlier XFAIL was a test artifact — the `_c` harness wrapper made the callee a nested function). Guard: `adv_r12_fptr`.

## R13 — Pointer difference not divided by `sizeof(element)`
**Subsumes:** `inline &arr[i]-&arr[j] pointer difference not scaled by element size` (`ptrdiff-scaling`).

- **Repro:** `int arr[10]; *p=(int)(&arr[7]-&arr[2]);`
- **Expected / Actual:** `5` / `0x0A` (raw byte difference).
- **Severity:** High. **Idiom:** common — pointer subtraction / distance computation.
- **Root cause:** Pointer subtraction yields the raw byte delta with no `/sizeof(element)` scaling. `char` arrays pass (÷1 is a no-op); `long` gives `0x14`. Both constant-folded and runtime-index forms fail.

## R14 — `pointer + long index` drops the base pointer / mis-scales
**Subsumes:** `pointer + long index scaling produces garbage` (`ptr-long-index-scaling`).

- **Repro:** `int arr[5]={10,…}; int r=*(arr+(long)3); *p=r;`
- **Expected / Actual:** `0x28` / `0` (even `(long)0` reads garbage).
- **Severity:** High. **Idiom:** moderate — indexing a pointer/array with a `long` index.
- **Root cause:** With a 32-bit index, the scaled low word is added (`ADC 1,S`) to the index's own high-word stack slot instead of to the base pointer's low word — the base pointer never enters the effective address. `int`-width indices work; only a `long`-typed index breaks.

## R15 — Reversed/commutative subscript `i[arr]` picks the wrong operand as the pointer
**Subsumes:** `reversed-subscript i[arr] miscompiled` (high), `subscript_commutative_reject` (`3[a]` rejected — **low**).

- **Repro:** `int arr[5]={…40…}; int i=3; int v=i[arr]; *p=v;`
- **Expected / Actual:** `0x28` / `0` (uses `&i` as base, `&arr` as index, and takes addresses instead of values).
- **Severity:** High (value-wrong) / the `3[a]` literal-first variant is a spurious *compile error*, Low.
- **Root cause:** `NULL ->type` pattern in the additive/subscript operand-role logic. `E1[E2]` is assumed to have the pointer on the left; when `E1` is an `int` and `E2` an array, the decayed array type is unavailable, so operand-role detection fails to identify `arr` as the pointer. `subscript_commutative_reject` is the same logic rejecting an integer-first subscript as "not an lvalue."

## R16 — Multidimensional brace elision consumes one scalar per row
**Subsumes:** `flat_2d_array_brace_elision`.

- **Repro:** `int a[2][3]={1,2,3,4,5,6}; … sum`
- **Expected / Actual:** `21` / `3` (stored as `{{1,0,0},{2,0,0}}`).
- **Severity:** High. **Idiom:** common — flat-initialized 2-D arrays.
- **Root cause:** The brace-elision initializer logic (6.7.9p20) takes only one scalar per sub-aggregate row and zero-fills the rest, instead of consuming `rows×cols` scalars row-major. Explicit nested braces work.

## R17 — String-literal initialization of a struct `char[]` member compiled as a pointer store
**Subsumes:** `string_literal_init_of_struct_char_member`.

- **Repro:** `struct S{char name[4];}; struct S s={"XY"}; *p=s.name[0];`
- **Expected / Actual:** `0x58` / `0x05` (writes the 4-byte address of the string constant).
- **Severity:** High. **Idiom:** moderate — initializing struct char buffers with string literals.
- **Root cause:** The aggregate-member initializer treats a string literal as a pointer assignment (`store indirect` of `_S0`'s address) rather than a character copy. Bare `char name[4]="XY"` and per-char brace init both work — only the string-literal-into-struct-member path is wrong.

## R18 — Global/file-scope aggregate initializer emission drops struct/wide elements
**Subsumes:** `global_array_of_structs_zeroed`, `global_longlong_array_garbage`.

- **Repro:** `long long a[2]={0x1111222233334444LL, 0x0001000100010001LL}; *p=a[0];`
- **Expected / Actual:** `0x33334444/0x11112222` / `0x00014444/garbage`; emits `a DC I2'…'` (4 bytes for a 16-byte array).
- **Severity:** High. **Idiom:** moderate — global arrays of structs / wide-integer arrays.
- **Root cause:** The static aggregate data emitter writes one 16-bit `DC I2` per top-level element (int-width default — same width-defaulting family as R2/R18), so array-of-struct elements are zeroed and `long long`/`long` array elements are truncated to their low 16 bits with the rest unallocated. Scalar globals of the same types emit correct byte counts.

---

## Grouping summary (root-cause families)

| Family | Defects | Fits `NULL ->type` pattern? |
|---|---|---|
| **Derived-node width/kind defaulting** | R2, R3, R10, R12, R15, R18 (element-width variant) | **Yes** — primary offender |
| **Prefix `++`/`--` result-value materialization** | R1 (+ long postfix cousin) | No — result-slot/width defect |
| **`_Bool` normalization missing** | R4 | No — missing `!=0` primitive |
| **Block-scope static aggregate emission** | R5 | No — local-static data path |
| **`size_t`/library-return width contract** | R6 | Partly — width contract mismatch (`sema.c:748`) |
| **Sub-word parameter ABI stride** | R7 | No — caller/callee stride disagreement |
| **Promotion path defects** | R8 (switch sign-ext) | No |
| **Declaration/initializer parsing** | R9, R16, R17 | No |
| **Struct rvalue / member-selection stack handling** | R11 | No |
| **Pointer-arithmetic scaling** | R13, R14, R15 | Partly (R15) |
| **Global aggregate data emission** | R18 | Yes (width) |

## Recommended fix order
1. **R1** (prefix inc/dec rvalue) and **R2** (multidim stride) — both extremely common and value-wrong in mainstream code; fixing R2/R3/R10/R12/R15/R18 likely shares one change in the `NULL ->type` → `cc_typeof_expr` fallback.
2. **R6** — one-line locus (`sema.c:748-752`); trivial, high blast radius.
3. **R3, R4, R5, R7, R8, R9** — common idioms, independent fixes.
4. Remainder (R11–R18) — high value-wrong but lower-frequency idioms.

The `NULL ->type` fallback (audit every consumer of `node->type` for width/kind/load-mode and route through `cc_typeof_expr`) is the highest-leverage single fix — it plausibly closes R2, R3, R10, R12, R15, and the width half of R18 at once.