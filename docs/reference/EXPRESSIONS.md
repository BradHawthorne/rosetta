# The asmiigs Expression Language

Reference specification for the expression evaluator used by `asmiigs` for every
instruction operand, every data-directive value, `EQU`/`SET`, conditional-assembly
predicates and directive arguments.

**Status.** This document describes **actual measured behaviour** of the working tree.
Re-measured 2026-08-29 after **ASM-10**, **ASM-22** and **ASM-30** closed; the
sections they touch (§5.4, §8.3, §6.3, §12) carry both the before and after
readings, because the before reading is what a user of an older build still sees. Where behaviour is a known defect, it is documented as behaviour
first, with the intended behaviour marked explicitly as intent and cross-referenced to
the maintainer audit ledger in the private development repository. See
[Open defects affecting this document](#open-defects-affecting-this-document).

**Primary source of truth.** `apps/asmiigs/src/expressions.c`. That file *is* the
grammar: the evaluator is a hand-written recursive-descent parser with no separate
table, so its call graph and its precedence table are the same object. Operand
splitting happens earlier, in `apps/asmiigs/src/parser.c`; the conversion of an
evaluated value into an operand width happens later, in `apps/asmiigs/src/codegen.c`.
All three are cited below.

---

## 1. How to read this document

Every behavioural claim carries one of two kinds of authority:

- **`file.c:line`** — read from the source. The cited line is the branch that
  implements the claim.
- **MEASURED** — reproduced against a freshly built assembler. The fixture, the
  command and the raw bytes are given, so any claim can be re-checked in two lines.

The measurement environment for every MEASURED result in this document:

```
assembler : asmiigs built from the working tree at cf69598
compiler  : gcc (msys2 ucrt64), CMAKE_BUILD_TYPE=Debug
sanitizer : -fsanitize=undefined -fsanitize-undefined-trap-on-error
            -fno-sanitize=shift-base
command   : asmiigs FIXTURE.s --format bin -o out.bin  ;  xxd out.bin
```

`--format bin` is used throughout because it makes the emitted bytes the whole
observable result. Multi-byte data directives emit **little-endian**, so a `DW` of
`$1234` reads `34 12` in the dump. Where relocation behaviour is the subject, OMF
output is used instead and inspected with `dumpiigs`.

Because the sanitizer traps rather than reports, **undefined behaviour appears as
`Illegal instruction` and exit status 132** (128 + SIGILL). That is a positive
result, not a harness failure, and it is called out where it occurs.

The one deliberate exception to the environment above is
[§8.2](#82-signed-overflow-is-undefined-and-reachable), which contrasts the
sanitizer build against a release build (`build/apps/asmiigs/asmiigs.exe`,
`CMAKE_BUILD_TYPE=Release`, same compiler) to show what ships.

---

## 2. The evaluation model

### 2.1 One value, one type

The evaluator has exactly one value type: `int32_t`. There is no floating point, no
unsigned mode, no width tracking inside an expression. Every literal, symbol, and
intermediate result is a signed 32-bit integer; truncation to the operand's actual
width (1, 2, 3 or 4 bytes) happens *after* evaluation, in the emitting code.

This single fact explains most of the surprising results in later sections. An
expression cannot know how wide its consumer is, so `&HIBYTE(x)` cannot mean "the
high byte of however wide `x` is" — it can only mean `(x >> 8) & 0xFF`
(`expressions.c:573`).

### 2.2 Entry point and result

`expr_evaluate(expr, ctx, result)` (`expressions.c:1671`) is the only public entry
point. It zeroes the `expr_result_t` (`expression.h:21-65`), runs the parser, and
then performs three *post-hoc* analyses over the original expression **text**:

1. a leading-identifier scan that assigns `segment` / `is_relocatable`
   (`expressions.c:1726-1930`),
2. a whole-expression relocatable-term net count
   (`expr_net_reloc_count`, `expressions.c:1551-1665`; consumed at `2017-2069`),
3. a bare-current-PC fallback (`expressions.c:2138-2165`).

That these run on the text rather than on a parse tree is the root of several
documented limitations: the parser builds no tree, so the classifier re-lexes the
string with a simpler, independent scanner whose idea of the grammar is coarser
than the evaluator's. §10 gives the consequences.

### 2.3 Recursion and its guard

Nesting depth is capped at `MAX_EXPR_DEPTH` 64 (`expressions.c:277`). The counter
is incremented only by `parse_expr_arg` (`expressions.c:318`), which is the sole
route into a parenthesised group (`expressions.c:508`) and into every `&FUNC(...)`
argument. Ordinary operator recursion (`parse_unary` calling itself for `- - - x`)
is *not* counted, so the limit is specifically a bracket-nesting limit.

MEASURED — depth of parenthesis nesting:

```
        ORG $0800
        DW  ((((...1...))))          ; n pairs
```

| n | bytes | note |
|---|---|---|
| 63 | `01 00` | evaluates |
| 64 | `01 00` | evaluates |
| 65 | `00 00` | overflow, value replaced by 0 |
| 200 | `00 00` | overflow |

Overflow sets `result->overflow` and returns `-1` (`expressions.c:1719-1724`), but
see §12: in a data directive that is discarded and the fabricated zero ships.

### 2.4 Whitespace, case, and trailing text

Whitespace is skipped between every token (`skip_ws`, `expressions.c:330`) using a
lookup table (`g_expr_charclass`, `expressions.c:34`) that treats space, tab, CR, LF,
VT and FF as space. Operator words and function names are case-insensitive
(`match_dotted_op` `:349`, `match_word_op` `:376`, `strncasecmp` throughout). Symbol
names are **case-sensitive** (they go through `symtab_get_value`, not a case-folding
lookup).

**The parser stops at the first thing it cannot use and does not complain.** There is
no end-of-input check. MEASURED:

```
        ORG $0800
        DW  1 2         ->  01 00      the `2` is discarded
        DW  3)          ->  03 00      the `)` is discarded
        DW  4 zz        ->  04 00      the symbol is discarded
        DW  $12+        ->  12 00      the dangling `+` is discarded
```

The only protection is the malformed-operand test (`expressions.c:1698-1717`), which
fires when *zero* characters were consumed or *zero* primaries matched. Partial
consumption is not detected. This is the single most important thing to know about
the parser: **a typo that terminates an expression early is silent.**

---

## 3. Precedence and associativity

### 3.1 Why this table is authoritative rather than descriptive

The evaluator is recursive descent with one C function per binding level. A function
parses its own operators in a loop and obtains each operand by calling the function
one level tighter. Therefore:

- the set of levels **is** the set of functions,
- a level's operator set **is** the set of branches in that function's loop,
- associativity **is** the loop shape (a `while` loop folding into `left` is
  left-associative; recursion into the same function is right-associative).

There is no precedence table in the source to disagree with the code, because the
code is the table. The table below was derived by reading the call chain, not by
transcribing another assembler's manual.

Two comments in the tree do disagree with the code and should be disregarded:

- `expression.h:158-167` gives a seven-level C-shaped table (`|` looser than `^`
  looser than `&` looser than shifts, all looser than `+ -`). **Every part of that
  ordering is wrong**: those five operators share one level, and that level binds
  *looser* than `+ -`, not tighter. The header comment also omits comparisons, the
  logical operators and the ternary entirely.
- `expressions.c:334-347` states that `.AND.` is handled in `parse_factor` and
  `.OR.`/`.EOR.` in `parse_term`. They are handled in `parse_logical_and`
  (`:1353`) and `parse_logical` (`:1378, :1381`). The comment describes an earlier
  placement.

### 3.2 The table

Loosest binding first. "Fn" is the implementing function and the line of its
definition.

| # | Fn (`expressions.c`) | Operators | Assoc. |
|---|---|---|---|
| 1 | `parse_expr` :1408 | `? :` (ternary) | right |
| 2 | `parse_logical` :1371 | `\|\|` `.OR.` `.EOR.` `OR` `EOR` `XOR` | left |
| 3 | `parse_logical_and` :1345 | `&&` `.AND.` `AND` | left |
| 4 | `parse_comparison` :1300 | `=` `==` `!=` `<>` `<` `<=` `>` `>=` | left |
| 5 | `parse_bitwise` :1268 | `&` `\|` `^` `<<` `>>` | left, **one level** |
| 6 | `parse_term` :1241 | `+` `-` | left |
| 7 | `parse_factor` :1196 | `*` `/` `%` `**` `MOD` | left |
| 8 | `parse_unary` :1129 | prefix `-` `+` `~` `<` `>` `^` `!` `.NOT.` `\xC5` | right |
| 9 | `parse_primary` :427 | literal, `*` (PC), symbol, `( )`, `&FUNC( )` | — |

Level 8 is right-associative because each prefix operator recurses into
`parse_unary` rather than into `parse_primary` (`expressions.c:1156, 1163, 1170,
1174, 1178, 1182, 1186`), so `- - 5` is `-(-5)` and `<>x` is `<(>x)`.

The ternary is right-associative because both arms are parsed by a recursive
`parse_expr` (`expressions.c:1419, 1428`).

### 3.3 The rule that matters: level 5 is a single left-to-right level

`parse_bitwise` (`expressions.c:1268-1298`) is one `while` loop containing five
branches — `&` `:1274`, `|` `:1277`, `^` `:1280`, `<<` `:1283`, `>>` `:1287` — all
folding into the same accumulator. C gives these operators four distinct levels
(`<< >>`, then `&`, then `^`, then `|`). Here they share one, so **mixed bitwise
expressions evaluate strictly left to right.**

MEASURED — fixture `div.s`, one `DW` per row; the C column is the same expression
under C's precedence:

| expression | asmiigs | C | diverges |
|---|---|---|---|
| `1\|2&4` | 0 | 1 | yes |
| `4\|1<<2` | 20 (`$14`) | 4 | yes |
| `1&3<<1` | 2 | 0 | yes |
| `6\|3^5` | 2 | 6 | yes |
| `1^2&3` | 3 | 3 | no |
| `4\|2^1` | 7 | 7 | no |
| `8>>1&3` | 0 | 0 | no |
| `1&2\|4` | 4 | 4 | no |
| `5&3^1` | 0 | 0 | no |

```
$ asmiigs div.s --format bin -o div.bin && xxd div.bin
00000000: 0000 1400 0200 0200 0300 0700 0000 0400  ................
00000010: 0000 0000 0100                           ......
```

Note carefully: **the divergence is not systematic**. Five of the nine mixed
expressions above agree with C by coincidence, because left-to-right happens to
match C's ordering for that particular operator pair. This is worse than a uniform
difference — it means testing a few cases and concluding "it behaves like C" is a
trap.

**Practical rule: when porting an expression from C, parenthesise every mixed
bitwise expression.** Do not rely on the agreeing cases.

### 3.4 Level 5 binds looser than `+ -`

Because `parse_bitwise` obtains each operand from `parse_term`, every operand of a
bitwise or shift operator is a complete additive expression.

MEASURED:

```
        DW  1<<2+3      ->  20 00   = 32   ; shift count is (2+3)
        DW  8>>1+1      ->  02 00   = 2
        DW  6 & 3 + 1   ->  04 00   = 4    ; right operand is (3+1)
        DW  8 | 1 + 1   ->  0a 00   = 10
        DW  (1<<2)+3    ->  07 00   = 7
```

C parses `1<<2+3` the same way (additive binds tighter than shift in C too), so this
particular pair is **not** a divergence from C — it is only a divergence from the
`expression.h` comment. The genuine divergences are the ones in §3.3.

### 3.5 Comparisons bind looser than bitwise

`parse_comparison` (`:1300`) obtains operands from `parse_bitwise`, so a bitwise
expression on either side of a comparison is completed first. C is the other way
round for `&`, `^`, `|`.

MEASURED:

```
        DW  4 = 4 & 1   ->  00 00   ; asmiigs: 4 = (4 & 1) = (4 = 0) -> 0
                                    ; C `4==4&1`: (4==4)&1 = 1
        DW  2 & 2 = 2   ->  01 00   ; asmiigs: (2 & 2) = 2  ->  (2 = 2) -> 1
                                    ; C `2&2==2`: 2&(2==2) = 2&1 = 0
        DW  1+1 = 2     ->  01 00   ; arithmetic completes first (agrees with C)
```

The C values here are from ISO C 9899 §6.5.9-6.5.12 (equality binds tighter than
`&`, `^`, `|`), not from a measured C run; the asmiigs values are measured.

### 3.6 Word operators bind looser than comparisons

`AND` sits in `parse_logical_and` and `OR`/`EOR`/`XOR` in `parse_logical`, both
below `parse_comparison`. This is deliberate and the reason is recorded at
`expressions.c:1341-1344`: native ORCA sources write `OSFlag=128 AND Other=1`, and
each comparison must complete before the word operator combines the results.

MEASURED:

```
        DW  1 = 1 AND 2 = 2   ->  01 00
        DW  1 = 1 AND 2 = 3   ->  00 00
        DW  1 = 2 OR 3 = 3    ->  01 00
        DW  6 AND 3 OR 8      ->  0a 00   = 10  ; (6 AND 3) OR 8
        DW  8 OR 6 AND 3      ->  0a 00   = 10  ; 8 OR (6 AND 3)
```

The last two rows confirm that `AND` really is a distinct, tighter level than `OR`;
the answer is 10 either way only because `|` and `&` happen to agree here for these
operands. The parenthesisations shown are the ones the parser actually builds.

---

## 4. Operators

### 4.1 Arithmetic (levels 7 and 6)

| Op | Line | Semantics |
|---|---|---|
| `*` | :1205 | signed 32-bit multiply |
| `/` | :1208 | signed division, truncating toward zero |
| `%` | :1217 | signed remainder, sign of the dividend |
| `MOD` | :1224 | identical to `%`; bare word form, gated (§4.5) |
| `**` | :1202 | **bitwise AND** (ORCA/M spelling), not exponentiation |
| `+` | :1247 | signed add |
| `-` | :1250 | signed subtract |

MEASURED — C truncation semantics, not floor semantics:

```
        DW  -5/2   ->  fe ff   = -2
        DW  -5%2   ->  ff ff   = -1
        DW  5/-2   ->  fe ff   = -2
```

Division and modulo by zero, and the `INT32_MIN / -1` case, are covered in §8.3.

### 4.2 `**` and the current-PC `*`

`*` in operand position is the current program counter (`expressions.c:442`,
returning `ctx->pc`). That makes `A**B` lexically ambiguous with `A * (*)` —
multiply by PC.

The disambiguation is a two-character lookahead placed **before** the single-`*`
branch (`expressions.c:1202`):

```c
if ((*p)[0] == '*' && (*p)[1] == '*') { (*p) += 2; left &= parse_unary(...); }
else if (**p == '*')                  { (*p)++;    left *= parse_unary(...); }
```

Order is load-bearing. If the branches were swapped, the first `*` would be consumed
as multiplication and the second would reach `parse_primary` as the PC symbol, so
`$FFF4**$FF` would silently mean `$FFF4 * pc`. The worked fixture in the test suite
is `apps/asmiigs/tests/unit/40_orca_bitwise_and.asm`, whose header comment states
exactly this requirement.

Because the test is on two *adjacent* characters, whitespace changes the meaning.

MEASURED, with `ORG $0002` so the PC of the first `DW` is known:

```
        ORG $0002
        DW  2 * *    ->  04 00    ; 2 * pc, pc = $0002
        DW  2**3     ->  02 00    ; 2 AND 3
```

```
        ORG $0800
        DW  $FFF4**$FF  ->  f4 00
        DW  $A5**$0F    ->  05 00
```

**Rationale.** ORCA/M has no C-style `&`; it spells bitwise AND as `**`. Rosetta
accepts both, so `**` is a compatibility spelling rather than a new operator. The
alternative — dropping `**` and requiring `&` — would have made real ORCA sources
unassemblable, and those are the project's primary corpus. Rationale for choosing a
lookahead over a lexer-level token is not recorded; there is no lexer.

### 4.3 Bitwise and shift (level 5)

| Op | Line | Semantics |
|---|---|---|
| `&` | :1274 | bitwise AND. Not matched when followed by `&` (that is `&&`). |
| `\|` | :1277 | bitwise OR. Not matched when followed by `\|`. |
| `^` | :1280 | bitwise XOR. No lookahead guard; there is no `^^`. |
| `<<` | :1283 | left shift |
| `>>` | :1287 | arithmetic right shift (sign-propagating, `int32_t`) |

Both shifts are **range-guarded**: a shift count outside `[0, 32)` yields 0 rather
than invoking undefined behaviour (`expressions.c:1286, 1290`).

MEASURED:

```
        DL  1<<31   ->  00 00 00 80    ; $80000000
        DL  1<<30   ->  00 00 00 40
        DL  3<<31   ->  00 00 00 80    ; wraps
        DL  -1>>1   ->  ff ff ff ff    ; arithmetic, sign preserved
        DL  1<<32   ->  00 00 00 00    ; guarded
        DL  1<<-1   ->  00 00 00 00    ; guarded
        DL  1>>32   ->  00 00 00 00    ; guarded
```

`1<<31` and `3<<31` shift into the sign bit of a signed type, which is undefined in
C. They did **not** trap in the measured build only because that build carries
`-fno-sanitize=shift-base`. Their behaviour above is *observed*, not *guaranteed* —
treat a shift that reaches bit 31 as unspecified and mask the operand instead.

### 4.4 Comparisons (level 4)

All comparisons yield exactly `1` or `0` (`expressions.c:1306-1333`).

| Spelling | Line | Meaning | Dialect |
|---|---|---|---|
| `=` | :1323 | equal | MPW / ORCA |
| `==` | :1319 | equal | C |
| `!=` | :1306 | not equal | C |
| `<>` | :1309 | not equal | MPW |
| `<` | :1327 | less than | |
| `<=` | :1313 | less or equal | |
| `>` | :1330 | greater than | |
| `>=` | :1316 | greater or equal | |

The single-character `<` and `>` branches carry explicit negative lookahead so they
never steal `<<`, `<=`, `<>`, `>>`, `>=` (`expressions.c:1327, 1330`). Ordering
within the `if`/`else if` chain puts every two-character form first.

MEASURED: `3 = 3`, `3 == 3`, `3 != 4`, `3 <> 4`, `3 < 4`, `3 <= 3`, `4 > 3` all give
`01 00`; `4 >= 5` gives `00 00`.

Comparisons are signed. There is no unsigned comparison operator.

### 4.5 Logical, dotted and bare word operators (levels 3 and 2)

This is the part of the language most likely to surprise, because **three spellings
of "and" mean two different things.**

| Spelling | Line | Semantics | Normalises operands? |
|---|---|---|---|
| `&&` | :1350 | C logical AND, result 0/1 | yes (C `&&`) |
| `.AND.` | :1353 | ORCA boolean AND | **yes** — `expr_bool_norm` both sides |
| `AND` | :1356 | **bitwise** AND | **no** — plain `&=` |
| `\|\|` | :1375 | C logical OR, result 0/1 | yes |
| `.OR.` | :1378 | ORCA boolean OR | **yes** |
| `OR` | :1384 | **bitwise** OR | **no** |
| `.EOR.` | :1381 | ORCA boolean XOR | **yes** |
| `EOR` / `XOR` | :1387 | **bitwise** XOR | **no** |
| `MOD` | :1224 | modulo, at level 7 | n/a |

`expr_bool_norm(v)` is `v ? 1 : 0` (`expressions.c:419`). The dotted operators apply
it to *both* operands before the bit operation, which is why `5 .AND. 2` is 1 and
not 0.

MEASURED — fixture `words.s`:

```
        DW  5 .AND. 2   ->  01 00     ; (1) & (1)
        DW  5 AND 2     ->  00 00     ; 5 & 2
        DW  4 .OR. 2    ->  01 00
        DW  4 OR 2      ->  06 00     ; 4 | 2
        DW  5 .EOR. 3   ->  00 00     ; (1) ^ (1)
        DW  5 EOR 3     ->  06 00     ; 5 ^ 3
        DW  5 XOR 3     ->  06 00
        DW  .NOT. 5     ->  00 00
        DW  6 MOD 4     ->  02 00
        DW  $F0 ** $3C  ->  30 00
```

```
$ xxd words.bin
00000000: 0100 0000 0100 0600 0000 0600 0600 0000  ................
00000010: 0200 3000                                ..0.
```

The audit's claim — dotted forms keep boolean normalisation, bare word forms stay
bitwise — is confirmed.

**Rationale.** The dotted forms are ORCA's own (`expressions.c:334-347` cites ORCA's
`Asm.asm TOKLIST` / `FEval SLOGK`), and ORCA has no bitwise `&`/`|`/`^` at all. The
bare word forms are the MPW/ORCA IIgs-assembler spelling of the *bitwise* operators
(`expressions.c:367-375`), used pervasively as `display_buffer AND $FFFF` to mask.
Keeping both, with different meanings, is required to assemble both source corpora
unchanged. The alternative — unifying them — would silently change the value of
either every masking idiom or every boolean guard in the owned GS/OS sources.

#### Word-boundary rule

`match_word_op` (`expressions.c:376-390`) requires that the character *after* the
token is not `[A-Za-z0-9_.]`, so an identifier that merely starts with an operator
name is safe. It is also only ever called in *operator* position (after a left
operand has been parsed), so a symbol literally named `AND` still reads as a symbol
in primary position.

MEASURED:

```
android EQU $05
ANDY    EQU $06
AND     EQU $07
        DW  android    ->  05 00     ; not mis-lexed as an operator
        DW  1+ANDY     ->  07 00     ; $06 + 1
        DW  AND        ->  07 00     ; symbol wins in primary position
        DW  6 AND 3    ->  02 00     ; operator wins in operator position
        DW  6AND3      ->  06 00     ; boundary rejects; `AND3` silently discarded
```

The last row is the hazard: without whitespace the operator does not match, the
expression ends at `6`, and nothing is reported (§2.4).

#### Gating

Both word-operator families are always recognized.  They were gated by
`ROSETTA_WORD_OPS` (bare `AND` / `OR` / `EOR` / `XOR`) and `ROSETTA_WORD_OP_MOD`
(bare `MOD`), default ON; ledger ASM-184 removed both switches.

MEASURED before the removal — the off state reproduced the historical failure shape:

```
$ ROSETTA_WORD_OPS=0    asmiigs wb.s ...   6 AND 3  ->  06 00
$ ROSETTA_WORD_OP_MOD=0 asmiigs wm.s ...   6 MOD 4  ->  06 00
```

In both cases the operator was not recognised, parsing stopped after the left operand,
and the **left operand passed through unchanged with no diagnostic**. Exactly this
shape shipped a one-byte-too-large GS/OS System Loader segment before `MOD` was
implemented.

### 4.6 The ternary (level 1)

`cond ? a : b` (`expressions.c:1408-1441`). Right-associative.

Both arms are always *parsed* — they must be, to consume their text — but only the
live arm's resolution state propagates (`expressions.c:1431-1436`). This is
deliberate and documented at `:1398-1407`: it makes `&DEFINED(X) ? safe : undef`
statically evaluable when `X` is defined, instead of the dead arm's undefined symbol
poisoning the whole expression. If the *condition* is itself unresolved, the result
is conservatively unresolved.

MEASURED:

```
        DW  1 ? $22 : $33               ->  22 00
        DW  0 ? $22 : $33               ->  33 00
        DW  1 ? $22 : 0 ? $33 : $44     ->  22 00    ; right-assoc
        DW  0 ? $22 : 1 ? $33 : $44     ->  33 00
        DW  &DEFINED(nope) ? nope : $55 ->  55 00    ; no unresolved warning
        DW  1 ? $22                     ->  22 00    ; missing `:` accepted
        DW  0 ? $22                     ->  00 00    ; empty false arm = 0
```

The missing-`:` rows are a defect of omission: the `:` is consumed only `if` present
(`expressions.c:1423`), so a mistyped ternary silently acquires an empty arm worth
zero.

A related trap: a bare leading `?` is absorbed as a ternary. `DW ?foo` parses `?` as
the ternary operator with an empty (value 0, unresolved) condition, `foo` as the
true arm and an empty false arm; the result is 0. The only signal is an "unresolved
expression" warning in an instruction operand, and nothing at all in a data
directive.

---

## 5. Prefix and forcing operators

Six characters — `<` `>` `^` `|` `!` `~` — are meaningful as prefixes. **Some are
consumed by `parser.c` before the evaluator runs, and some reach the evaluator.**
Which is which depends on the operand's syntactic position, and getting this wrong
is the single largest correctness hazard in the language today.

### 5.1 Who consumes what

`parse_operand` (`apps/asmiigs/src/parser.c:997`) strips prefixes in two places.

**After `#` (immediate)** — `parser.c:1109-1118`:

| char | effect | reaches evaluator? |
|---|---|---|
| `<` | sets `force_dp` | **no**, consumed |
| `\|` | sets `force_abs` | **no**, consumed |
| `!` | sets `force_abs` | **no**, consumed |
| `>` | *not stripped* | **yes** |
| `^` | *not stripped* | **yes** |
| `~` | *not stripped* | **yes** |

**In address position (no `#`)** — `parser.c:1216-1224`:

| char | effect | reaches evaluator? |
|---|---|---|
| `<` | sets `force_dp` | **no**, consumed |
| `\|` | sets `force_abs` | **no**, consumed |
| `!` | sets `force_abs` | **no**, consumed |
| `>` | sets `force_long` | **no**, consumed |
| `^` | *not stripped* | **yes** |
| `~` | *not stripped* | **yes** |

So `>` is a **width forcer** in address position and a **high-byte extract** in
immediate position — the same character, two meanings, decided by whether a `#`
preceded it.

An operand consisting only of prefix characters is rejected early
(`parser.c:1040-1050`): `LDA #<`, `LDA #!`, `LDA #-` are located errors, because
after stripping they would leave an empty expression string, which `expr_evaluate`
treats as a resolved zero (`expressions.c:1677-1680`).

MEASURED:

```
$ asmiigs mal3.s --format bin -o out.bin
mal3.s:2:13: error: Invalid operand: #<
          LDA #<
              ^
```

### 5.2 The evaluator's unary operators

`parse_unary` (`expressions.c:1129-1191`), applied to whatever text survives the
parser:

| Op | Line | Semantics |
|---|---|---|
| `-` | :1155 | negate |
| `+` | :1181 | identity |
| `~` | :1159 | bitwise complement — **only when not followed by a letter or `_`**, because `~name` is a private-label prefix (`:1161-1163`) |
| `\xC5` | :1144 | bitwise complement; the high-ASCII byte ORCA/M sources use for one's complement. Always on (the `ROSETTA_NOT_C5=0` switch was removed by ASM-184). |
| `<` | :1169 | low byte: `v & 0xFF` |
| `>` | :1173 | high byte: `(v >> 8) & 0xFF` |
| `^` | :1177 | bank byte: `(v >> 16) & 0xFF` |
| `!` | :1185 | logical NOT: `v ? 0 : 1` |
| `.NOT.` | :1151 | boolean NOT: `expr_bool_norm(v) ^ 1` |

Right-associative, so they chain.

MEASURED:

```
        DW  <$123456   ->  56 00
        DW  >$123456   ->  34 00
        DW  ^$123456   ->  12 00
        DW  ~$00FF     ->  00 ff     ; $FFFFFF00 truncated to 16 bits
        DW  !0         ->  01 00
        DW  !5         ->  00 00
        DW  -5         ->  fb ff
        DW  +5         ->  05 00
        DW  - -5       ->  05 00
        DW  --5        ->  05 00     ; second `-` is unary (ORCA)
        DW  <>$1234    ->  12 00     ; low byte of high byte
        DW  2--3       ->  05 00     ; 2 - (-3)
```

`--` deserves a note. `parse_term` consumes one `-` and lets `parse_unary` take the
second (`expressions.c:1250-1258`), so `A--B` is `A-(-B)` = `A+B`. MPW's
`--`-as-XOR is deliberately **not** implemented; the comment at `:1251-1257` records
that the reference dialect is ORCA and no corpus or test uses `--` as an operator.

### 5.3 Address-position forcing works

MEASURED — fixture `force2.s`:

```
        LDA <$12        ->  a5 12          direct page
        LDA |$0012      ->  ad 12 00       forced absolute
        LDA !$0012      ->  ad 12 00       `!` is a synonym for `|`
        LDA >$001234    ->  af 34 12 00    forced long
        LDA $0012       ->  a5 12          auto-promoted to DP
        LDA $1234       ->  ad 34 12       absolute
        LDA.L $1234     ->  af 34 12 00    `.L` suffix
        LDA.W $0012     ->  ad 12 00       `.W` suffix
```

`select_addr_mode` honours `force_dp` / `force_long` / `force_abs` for absolute
modes at `codegen.c:1759-1774`.

An explicit `<` is the direct-page **selector**, not an assertion that the value is
below `$100`: the operand byte is the offset from D, i.e. the value's low byte.
`LDA <$1234` assembles as `a5 34`; GS/OS `GSOS.CDA.src` depends on this
(`pea #gsos_dir_page / pld` makes D = `$BD00`, then `lda <gsos_dir_page,x` with
`gsos_dir_page equ $00BD00` is `b5 00`).  No diagnostic is issued in either
strict-emit mode (first-principles plan A5 / decision D2; test
`asmiigs_explicit_dp_selector`).  Without `<`, a value above `$FF` is simply
absolute (`LDA $1234` -> `ad 34 12`), so inference never produces an oversized
direct-page operand.  The 3+ hex-digit "assembled as dp" warning is likewise not
issued for an explicit `<`.

### 5.4 `#<`, `#>` and `#^` are value operators, not width forces (ASM-22, closed)

**This section described a defect until 2026-08-29.** It is kept, rewritten, because the
resolution turned on a distinction that is easy to get backwards.

`select_addr_mode` (`codegen.c`) handles `AM_IMMEDIATE` **first**, mapping it to
`AM_IMMEDIATE_M` or `AM_IMMEDIATE_X` from the mnemonic alone and returning immediately;
it never reaches the `force_dp` / `force_abs` / `force_long` branches below. The operand
*width* therefore comes entirely from `lib65816_opcode_operand_size`, i.e. from the M/X
flag state — `#<` cannot and does not change how many bytes the immediate occupies.

What was actually wrong was upstream: `parser.c` **consumed** the `<` after `#` and set
`force_dp`, so the evaluator's low-byte operator never ran. The value was not masked and
the width was not forced, so `#<` did nothing at all except under an 8-bit accumulator,
where it appeared to work by truncation.

The fix leaves the `<` in place for the evaluator (except after `PEA`, which has its own
handling). `#<expr` now means *the low byte of expr*, `#>expr` the high byte and `#^expr`
the bank byte — a **value** operator whose result is then placed in whatever width M/X
dictates.

**MEASURED (2026-08-29, this working tree):**

```
        ORG $0800
        LONGA ON
        LONGI ON
        LDA #<$1234      ->  a9 34 00     low byte $34, in a 16-bit immediate
        LDX #<$1234      ->  a2 34 00     low byte $34, in a 16-bit immediate
        LDA #>$1234      ->  a9 12 00     high byte $12
        LDA #^$123456    ->  a9 12 00     bank byte $12
        LDA #$1234       ->  a9 34 12     unmodified
        LONGA OFF
        LONGI OFF
        LDA #<$1234      ->  a9 34
        LDA #>$1234      ->  a9 12
```

Compare the first two rows with the pre-fix measurement, which read `a9 34 12` and
`a2 34 12` — the full word, with the `<` silently discarded.

**Why not make `#<` force one byte?** That was the acceptance line originally proposed
for **ASM-22**, and it was deliberately not taken. The corpus uses `#<` and `#>` **as a
pair** to load a 16-bit address into two 8-bit halves — 686 `#<` and 551 `#>` uses. Under
`LONGA OFF` both spellings already produce one byte, from the width rule; under
`LONGA ON` forcing a 1-byte immediate would emit an instruction whose length disagrees
with the accumulator width, which the CPU decodes as garbage. Masking the value and
leaving the width to M/X is the reading that keeps every existing use correct. The
divergence from the ledger's proposed acceptance is recorded in **ASM-22** itself.

### 5.5 The `.B` / `.W` / `.L` suffixes

Handled in `parser.c:703-736`, before operand parsing. For a *directive* base
(`DC`, `DS`, `DCB`, `EQUDS`, `DC.P`) the suffix is folded into the mnemonic. For an
*instruction*:

- `.L` sets a deferred `force_long`, applied at `parser.c:977`,
- `.W` sets a deferred `force_abs`, applied at `parser.c:978`,
- `.B` and `.A` are commented "ignore" (`parser.c:734`) — **and the source pointer
  is not advanced.**

**DEFECT.** Because `p` is not advanced for `.B`/`.A`, the suffix stays in the
operand text. `parse_primary` then reads `.B` as a dot-prefixed local label, which is
undefined, and the real operand becomes trailing garbage (§2.4).

MEASURED:

```
        ORG $0800
        LDA.B $12    ->  ad 00 00   + Warning: Unresolved expression: .B $12
        LDA.A $12    ->  ad 00 00   + Warning: Unresolved expression: .A $12
```

Correct forms, for contrast:

```
        DC.B  $12       ->  12
        DC.W  $1234     ->  34 12
        DC.L  $123456   ->  56 34 12 00
        LDA.W $1234     ->  ad 34 12
        LDA.L $1234     ->  af 34 12 00
```

**Practical rule.** Never write `.B` or `.A` on an instruction. Use no suffix (the
assembler auto-promotes to DP when the value fits) or the `<` prefix.

This defect is not currently in the ledger.

---

## 6. Literals

`expr_parse_number` (`expressions.c:99-190`) and `expr_parse_char`
(`expressions.c:192-271`). Both return a character count, or 0 for "not a literal",
which is how `parse_primary_inner` chains them (`expressions.c:490-503`).

### 6.1 Numeric bases

| Form | Introducer | Line | Digits |
|---|---|---|---|
| hexadecimal | `$` or `0x` / `0X` | :119 | `0-9 A-F a-f` |
| binary | `%` or `0b` / `0B` | :138 | `0 1` |
| octal | `@` | :157 | `0-7` |
| decimal | leading digit | :171 | `0-9` |

Every base accepts `_` as a digit separator anywhere after the first digit
(`:131, :150, :164, :173`); underscores are skipped, not counted.

A base introducer with no valid digit after it returns 0 — "not a number" — which
sends the text down the character/paren/function/symbol chain and usually ends as a
malformed operand (`:129, :148, :162`).

MEASURED:

```
        DW  $1234        ->  34 12
        DW  %1010_1010   ->  aa 00
        DW  @77          ->  3f 00     = 63
        DW  0x1234       ->  34 12
        DW  0b1111       ->  0f 00
        DW  1234         ->  d2 04
        DW  $12_34       ->  34 12
```

### 6.2 The `@` ambiguity

`@` introduces octal, but `@name` is also ORCA's local-label prefix, so `@7` is
lexically ambiguous.  `@` followed by alphanumerics is ONE lexeme, resolved by
`parse_primary` in `expressions.c`:

1. If any character after the `@` is not an octal digit (`@5_2`, `@8`, `@09`), it
   is a **local label**.
2. Otherwise, if the current `@` scope defines a label of that name, it is that
   **local label** (scope = the enclosing non-`@` label, in a `PROC`, a `SEG`, or
   flat file-scope code alike).
3. Otherwise it is an **octal literal**.

A token's meaning does not depend on the pass.  The one case a pass cannot
decide - an all-octal token whose label has not been defined *yet*, in pass 1 -
is reported unresolved like any forward reference, so the layout is sized
conservatively and the settled passes (which see the whole scope) read it as the
label or, if nothing defines it, as the octal literal.  Before this rule a
forward `bcc @10` was read as octal 8 for good (a branch to address 8, expanded
to 5 bytes), and in file-scope code the lookup never ran at all.  The old
`ROSETTA_ATLOCAL_NUM` switch ("always a label") is gone; it is the same answer
whenever a label exists, and it made `@77` an undefined symbol.

MEASURED (`test_at_forward_num.py`):

```
        bcc @10 ... @10 rol a     ->  90 01     (forward label; was octal 8, 5 bytes)
        DW  @77                   ->  3f 00     (no label @77 in scope: octal 63)
        a label @10 in ANOTHER @ scope does not capture this scope's @10 (octal 8)
```

### 6.3 Accumulation width and silent truncation

`expr_parse_number` accumulates in a `uint32_t` and casts to `int32_t` at return
(`expressions.c:103-107, 184-188`). The comment records why: pre-fix the accumulator
was `int32_t`, and left-shifting a hex digit into the sign bit of a signed type is
undefined per C11, which a literal like `$8000_0000` does every time. The fix moved
the arithmetic into unsigned and left the sign reinterpretation to a single
implementation-defined cast at the end.

The accumulator is **fixed at 32 bits and there is no overflow check.** Digits past
32 bits shift out the top silently.

MEASURED:

```
        DL  $1_2345_6789      ->  89 67 45 23    = $23456789   (leading $1 lost)
        DL  12345678901234    ->  f2 2f ce 73    = $73CE2FF2
```

Neither produces a diagnostic and both exit 0.

**Why this matters.** It is not merely that very large literals are unusable — the
whole evaluator is 32-bit, so the truncation is consistent with the rest of the
language. The problem is that the loss is *invisible*. A 24-bit IIgs address written
one digit too long, or a checksum constant pasted from a 64-bit tool, becomes a
different number with no signal. Assume any hex literal you write is exactly eight
digits and check it.

### 6.4 Character constants

Single quotes: **one or more** characters, packed big-endian (first character most
significant), ORCA/M convention (`expressions.c:198-249`). Empty `''` is rejected
(`:242`).

Double quotes: exactly **two** characters, packed **little-endian**
(`expressions.c:251-268`) — the opposite order.

MEASURED:

```
        DW  'A'      ->  41 00              = $0041
        DW  'RT'     ->  54 52              = $5254   'R' high, 'T' low
        DW  "AB"     ->  41 42              = $4241   reversed relative to 'AB'
        DL  'ABCD'   ->  44 43 42 41        = $41424344
```

The two quote forms differ. This is not a typo in the table: `'AB'` is `$4142` and
`"AB"` is `$4241`. Rationale for the double-quote order is not recorded.

Escapes inside single quotes (`expressions.c:225-233`):

| Escape | Value |
|---|---|
| `\n` | `$0A` |
| `\r` | `$0D` |
| `\t` | `$09` |
| `\0` | `$00` |
| `\\` | `$5C` |
| `\'` | `$27` |
| anything else | the character itself |

Plus one special case checked **before** the loop (`expressions.c:210-213`): the
exact three-byte sequence `'\'` yields `$5C`. ORCA/M sources spell the backslash
character that way, and the comment records that Desk Manager, Menu Manager and
LaserWriter sources require it.

**That special case shadows `\'`.** Because `'\''` begins with the three bytes `'\'`,
it matches the special case and returns `$5C`, leaving a stray `'` in the stream that
is then discarded as trailing garbage.

MEASURED:

```
        DW  '\''    ->  5c 00      = backslash, NOT a quote
        DW  '\'     ->  5c 00      = backslash (the ORCA form)
        DW  '\t'    ->  09 00
        DW  '\0'    ->  00 00
        DW  '\q'    ->  71 00      = 'q'
        DW  ''''    ->  00 00      rejected -> malformed -> silent zero in a DW
```

**There is no working spelling for the single-quote character in a character
constant.** Use `$27` or `39`.

A trailing backslash at end of operand is rejected as unterminated rather than read
past the NUL (`expressions.c:220-224`).

---

## 7. Symbols in expressions

### 7.1 Lexical form

`parse_primary_inner`'s symbol branch (`expressions.c:820-861`).

**First character** may be `A-Z a-z _ @ ? . : ~ &`. Leading `.` and `:` are both
normalised to `.` internally (`:824-826`); `~` is kept (private label, `:827`); `@`
is kept (`:830`); `&` is *dropped* (MPW macro variable — the symbol is stored
without it, `:833-835`).

**Continuation characters** are `A-Z a-z 0-9 _ @ ~ $` (`:840-841`). ORCA permits
embedded `~` and `$` in ordinary identifiers, which is why `Format~Vol` and
`@cmd_$800A` are single tokens.

**Record field access**: a `.` followed by a letter or `_` continues the name
(`:849-860`), so `MyRec.field` is one symbol.

`?` is in the first-character set but in no continuation set and no leading branch,
so a leading `?` consumes nothing — see the ternary trap in §4.6.

MEASURED:

```
a_$800A     EQU $42
Format~Vol  EQU $43
        DW  a_$800A     ->  42 00
        DW  Format~Vol  ->  43 00
```

**Names are truncated to 63 characters.** The buffer is `char sym_name[64]` and the
guard is `len < sizeof(sym_name) - 1` (`:842`); characters past that are consumed but
discarded. Two names differing only at position 64 collide.

MEASURED — 63 `A`s plus `X` versus 63 `A`s plus `Y`:

```
$ asmiigs trunc2.s --format bin -o out.bin
warning: MULTIDEF 'AAAA...A' first-def trunc2.s:1 val=$000011 ;
         redef trunc2.s:2 val=$000022 ... (value FROZEN at first-def)
$ xxd out.bin
00000000: a511 a511                                ....
```

The collision is at least **loud** — MULTIDEF is reported — and last-value-wins is
not used: the first definition's value is frozen.

### 7.2 The resolution ladder

Once the name is lexed, `parse_primary_inner` walks a fixed ladder of scoped keys,
returning the first hit (`expressions.c:905-1039`). Each rung builds a mangled key
with `symscope_make_key` and calls `symtab_get_value`.

| # | Rung | Line | Applies to | Gate |
|---|---|---|---|---|
| 1 | `SYMSCOPE_OUTER` with `outer_label_id` | :911-933 | names starting `@` | `segment > 0` |
| 2 | `SYMSCOPE_OUTER` with `outer_label_id` (for `.`) or `proc_scope_id` (for `_`) | :941-956 | `_` and `.` locals | `ctx->local_proc_scope` |
| 3 | `SYMSCOPE_SEG` | :957-970 | `.` `@` `_` locals | `segment > 0` |
| 4 | `SYMSCOPE_OUTER` with `proc_scope_id` | :980-993 | alpha-initial names | `segment > 0` **only** |
| 5 | **WITH members**, innermost first | :998-1011 | names with no `.` | `with_depth > 0` |
| 6 | `SYMSCOPE_SEG` | :1016-1029 | alpha-initial names | `segment > 0` |
| 7 | unscoped global | :1030-1035 | all | — |
| — | miss: `*resolved = false`, value 0 | :1036-1038 | | |

Rung 5 is the WITH rung. `WITH rec` pushes a record-name prefix
(`dir_structure.c:185-209`, maximum depth 8); rung 5 tries `<prefix>.<name>` for each
active prefix from innermost outward. It sits **between** rung 4 (the PROC-scoped
alpha rung) and rung 6 (the segment-scoped alpha rung), so an explicit PROC-local
alias still wins over a record member, but a record member beats an unrelated
file-level symbol of the same bare name.

MEASURED:

```
fieldB  EQU $77
MyRec   RECORD 0
fieldA  DS.B 2
fieldB  DS.B 2
        ENDR
        ORG $0800
        LDA MyRec.fieldB   ->  a5 02
        LDA fieldB         ->  a5 77      global EQU
        WITH MyRec
        LDA fieldA         ->  a5 00      record member
        LDA fieldB         ->  a5 02      member shadows the global
        ENDWITH
        LDA fieldB         ->  a5 77      global again
```

The classification path takes its relocation metadata from the *same* qualified
symbol (`expressions.c:1840-1855`), which matters because a value/metadata split
would change the selected opcode width.

**Note on rung 4.** The comment above it (`expressions.c:971-979`) states the rung is
"Gated (`ctx->proc_local_ref`)". The condition at `:980` tests only
`ctx->segment > 0` and alpha-initial. The gate named in the comment is absent from
the code. Whether that is an intentional later change or an oversight is not
recorded; the behaviour is as coded.

### 7.3 The second, divergent copy of the ladder

`apps/asmiigs/src/resolve.c` holds an observer-only mirror of the ladders for the
ADR-0010 divergence instrument. `RESOLVE_LADDER_FULL` (`resolve.c:69-89`) claims to
"mirror the value-eval ladder" and has **already diverged in two ways**:

1. It has **no WITH rung** — rung 5 of the live ladder is absent entirely.
2. Its alpha `SYMSCOPE_OUTER` rung **is** gated on `ctx->proc_local_ref`
   (`resolve.c:83`), which the live ladder is not (§7.2).

`resolve.c` is inert unless `ROSETTA_RESOLVE_TRACE` is set — `resolve_trace` is
called from `expressions.c:910` as a pure observer and mutates nothing — so this
divergence cannot change emitted bytes today. It matters because the instrument
exists to *detect* ladder divergence and is itself divergent, so its tally is
measuring the wrong ladder. Treat `expressions.c:905-1039` as the only specification
of resolution order.

### 7.4 Bare-function name collisions

Two `&FUNC` names are also accepted **without** the `&`, checked against the fully
lexed symbol name before any table lookup:

- `BANKADDR(bank, offset)` — `expressions.c:864-876`
- `DEFINED(sym)` — `expressions.c:879-899` (ORCA/M compatibility, Bug 322)

Both require an immediately following `(` and both are matched with `strcasecmp`, so
a symbol named `defined` or `bankaddr` is shadowed whenever it is followed by a
parenthesis. MEASURED: `DL BANKADDR(2,$1234)` gives the same `$00021234` as
`DL &BANKADDR(2,$1234)`.

---

## 8. Arithmetic semantics and their limits

### 8.1 The evaluator is `int32_t` throughout

Every operator in §4 operates on `int32_t`. Comparison is signed. `>>` is arithmetic.
There is no unsigned mode and no way to request one. Values are truncated to the
operand width only at emit time.

Two helpers deliberately reinterpret through `uint32_t` — `&BITCOUNT`
(`expressions.c:646`) and `&LOG2` (`:662`) — so they see all 32 bits of a negative
input rather than looping forever or short-circuiting.

### 8.2 Signed overflow is undefined and reachable

Signed overflow in C is undefined behaviour, and the evaluator performs no overflow
checks on unary `-` (`:1157`), `*` (`:1207`), `+` (`:1249`) or binary `-`
(`:1258`), nor on `&ABS` (`:706`).

**MEASURED under the sanitizer build** (`-fsanitize=undefined
-fsanitize-undefined-trap-on-error`), where a trap surfaces as `Illegal
instruction`, exit 132:

| fixture | result |
|---|---|
| `LDA #&ABS($80000000)` | Illegal instruction, **exit 132** |
| `LDA #$40000000*4` | Illegal instruction, **exit 132** |
| `LDA #2000000000+2000000000` | Illegal instruction, **exit 132** |
| `LDA #-2000000000-2000000000` | Illegal instruction, **exit 132** |

**MEASURED under the release build** (`build/apps/asmiigs/asmiigs.exe`,
`CMAKE_BUILD_TYPE=Release`, same compiler) — the same sources wrap silently and emit
a fabricated operand:

```
$ build/apps/asmiigs/asmiigs.exe rel.s --format bin -o rel.bin ; echo $? ; xxd rel.bin
LDA #$40000000*4             rc=0   a9 00 00
LDA #&ABS($80000000)         rc=0   a9 00 00
LDA #2000000000+2000000000   rc=0   a9 00 28
```

This is ledger **ASM-30**. The practically important half is the second table: in a
shipping build there is no crash, no warning and no non-zero exit — just a wrong
constant. The sanitizer build is what makes the defect visible at all.

Shifts are guarded (§4.3) and division is guarded (§8.3); the operators above are the
unguarded set.

### 8.3 Division and modulo by zero return the dividend

`expressions.c:1211` (`/`), `:1220` (`%`), `:1229` (`MOD`) all do the same thing:

```c
if (right == 0) { set_error("Division by zero"); }
else ... left /= right;
```

`set_error` writes lib65816's global error string. **Nothing in asmiigs ever reads
it** — `grep lib65816_get_error apps/asmiigs/src` returns nothing. `left` is left
unmodified, so evaluation continues with the numerator.

**MEASURED before the fix** — the numerator survived as the value:

```
        LDA #100/0        ->  a9 64 00    = 100, rc=0, no output
        LDA #100%0        ->  a9 64 00    = 100, rc=0, no output
        LDA #100 MOD 0    ->  a9 64 00    = 100, rc=0, no output
```

**MEASURED 2026-08-29** — ledger **ASM-10** is closed. `expr_result_t` gained the
`div_zero` field and the emitting paths raise `codegen_error`:

```
        LDA #100/0
        Error at line 2: division or modulus by zero in operand '100/0'
        rc=1, no object file written
```

The important half is the last clause. Reporting the error while still writing the
object would have left the wrong bytes on disk for anything that ignores the exit
code.

The `INT32_MIN / -1` and `INT32_MIN % -1` cases *are* guarded — they would raise
SIGFPE on x86 — and yield `INT32_MIN` and `0` respectively (`:1215, :1222, :1230`).
MEASURED: `LDA #$80000000/-1` gives `a9 00 00`, rc=0.

**Practical rule.** A macro that computes `size/count` silently yields `size` when
`count` is zero. If a divisor can be zero, guard it in the source: `&MAX(count,1)`.

---

## 9. The `&FUNCTION` set

Twenty functions: sixteen MPW-compatible plus the Rosetta extensions `&LOG2`,
`&ISPOW2`, `&RGB565`, `&RGB888`. All are parsed in `parse_primary_inner`'s `&`
branch (`expressions.c:515-817`).

### 9.1 Name matching

Each candidate is tested as `strncasecmp(*p, "NAME", n) == 0 && (*p)[n] == '('`
— a case-insensitive prefix match **plus a mandatory immediately-following open
parenthesis**. That second condition is what makes the match unambiguous, and it
matters more than the source ordering:

- `&LOW` is tested at `:604`, *before* `&LOWCASE` at `:626`. On input `&LOWCASE(x)`
  the `LOW` prefix matches but `(*p)[3]` is `C`, not `(`, so the branch does not fire
  and control reaches `&LOWCASE`.
- `&BANK` at `:586` precedes `&BANKADDR` at `:799` with the same protection:
  `(*p)[4]` is `A`, not `(`.
- `&LOG2` at `:655` cannot collide with `&LOW` at all — they differ at index 2.

So the effective rule **is** longest-match, but it is achieved by the `(` guard
rather than by ordering the table longest-first. Both mechanisms are needed in
principle; only one is implemented. Were the `(` guard removed, source order would
become load-bearing and `&LOWCASE(x)` would parse as `&LOW` followed by garbage —
which, per §2.4, would be silent. **If a function is ever added whose name is a
prefix of an existing one, verify the guard, not the ordering.**

`&DEFINED` is the one relaxed case: it accepts `(` *or* whitespace at `(*p)[7]`
(`:520`), so `&DEFINED (sym)` is legal. This is safe only because no other function
name begins with `DEFINED`. MEASURED: `DW &DEFINED (sym)` gives `01 00`.

An unrecognised `&NAME` is not an error. The pointer is restored to just past the `&`
(`:816`) and the text falls through to the symbol branch, where a leading `&` is
stripped as an MPW macro-variable marker (`:833-835`). MEASURED:

```
zz  EQU $34
        DW  &zz        ->  34 00      resolves the symbol `zz`
        DW  &NOSUCH    ->  00 00      undefined symbol -> silent 0 in a DW
```

### 9.2 The functions

Every "example" below is MEASURED with `DW` (or `DL` where noted); the printed value
is the evaluated result, not the byte dump.

| Function | Line | Semantics | Example |
|---|---|---|---|
| `&DEFINED(sym)` | :520 | 1 if `sym` resolves, else 0. Tries the `@`-outer and `.`/`@`/`_` segment-scoped keys before the global one (`:543-561`). Takes a **bare name**, not an expression — the argument is scanned to `)` or whitespace. | `&DEFINED(sym)` = 1; `&DEFINED(nosuch)` = 0 |
| `&HIBYTE(x)` | :568 | `(x >> 8) & 0xFF` | `&HIBYTE($1234)` = `$12`; `&HIBYTE(-1)` = `$FF` |
| `&HIGH(x)` | :595 | alias of `&HIBYTE` | `&HIGH($1234)` = `$12` |
| `&LOBYTE(x)` | :577 | `x & 0xFF` | `&LOBYTE($1234)` = `$34` |
| `&LOW(x)` | :604 | alias of `&LOBYTE` | `&LOW($FF12)` = `$12` |
| `&BANK(x)` | :586 | `(x >> 16) & 0xFF` | `&BANK($123456)` = `$12`; `&BANK(-1)` = `$FF` |
| `&BANKADDR(b,o)` | :799 | `(b << 16) \| (o & 0xFFFF)`. Warns on pass 2 if `o` exceeds 16 bits (`:807-811`). Also spelled without `&` (`:864`). | `&BANKADDR(2,$1234)` = `$00021234` (DL) |
| `&UPCASE(c)` | :613 | `c - 32` if `'a' <= c <= 'z'`, else `c` unchanged. ASCII only. | `&UPCASE('a')` = `$41`; `&UPCASE('Q')` = `$51` |
| `&LOWCASE(c)` | :626 | `c + 32` if `'A' <= c <= 'Z'`, else `c` unchanged | `&LOWCASE('A')` = `$61` |
| `&BITCOUNT(x)` | :639 | population count over the **unsigned** 32-bit reinterpretation (Kernighan loop) | `&BITCOUNT($FF)` = 8; `&BITCOUNT(-1)` = 32 |
| `&LOG2(x)` | :655 | floor(log2 x) for `x > 0`; **returns 0 for `x <= 0`** — the same answer as `&LOG2(1)`, so 0 is not a distinguishable error | `&LOG2(1024)` = 10; `&LOG2(1023)` = 9; `&LOG2(0)` = 0; `&LOG2(-8)` = 0 |
| `&ISPOW2(x)` | :668 | 1 if `x > 0 && (x & (x-1)) == 0`, else 0. Zero and negatives give 0. | `&ISPOW2(64)` = 1; `&ISPOW2(63)` = 0; `&ISPOW2(0)` = 0 |
| `&MIN(a,b)` | :677 | signed minimum | `&MIN(3,-4)` = -4 |
| `&MAX(a,b)` | :689 | signed maximum | `&MAX(3,-4)` = 3 |
| `&ABS(x)` | :701 | `x < 0 ? -x : x`. **UB at `INT32_MIN`** (§8.2). | `&ABS(-5)` = 5; `&ABS($80000000)` traps |
| `&SGN(x)` | :710 | -1 / 0 / 1 | `&SGN(-9)` = -1; `&SGN(0)` = 0; `&SGN(9)` = 1 |
| `&NOT(x)` | :719 | logical NOT: 1 if `x == 0`, else 0 | `&NOT(0)` = 1; `&NOT(7)` = 0 |
| `&STRLEN(s)` | :728 | count of characters between matching `'` or `"` quotes; a `\` escape counts as one character (`:741-745`). A **non-string** argument is evaluated and discarded, returning 0 (`:749-754`). | `&STRLEN('hello')` = 5; `&STRLEN("ab\ncd")` = 5; `&STRLEN(sym)` = 0; `&STRLEN()` = 0 |
| `&RGB565(r,g,b)` | :762 | each channel clamped to 0..255, then `((r>>3)<<11) \| ((g>>2)<<5) \| (b>>3)` | `&RGB565(255,128,0)` = `$FC00` |
| `&RGB888(r,g,b)` | :781 | each channel clamped to 0..255, then `(r<<16) \| (g<<8) \| b` | `&RGB888(255,128,0)` = `$00FF8000` (DL) |

`&HIBYTE(-1)` = `$FF` and `&BANK(-1)` = `$FF` — both correct, because both mask with
`& 0xFF` after the arithmetic shift, so the sign extension is discarded.

Every argument except `&DEFINED`'s name and `&STRLEN`'s string is a full expression
parsed via `parse_expr_arg` (`expressions.c:318`), so nesting, arithmetic and further
function calls all work, and all count against the depth guard.

Missing arguments and missing closing parentheses are **silently tolerated**: each
`,` and `)` is consumed only `if` present, and a missing operand parses as an empty
expression worth 0. MEASURED: `DW &MIN(3` gives `00 00` — `min(3, 0)`.

### 9.3 Multi-argument functions and comma-splitting directives

`DC` / `DW` / `DL` split their operand list on commas **before** the evaluator runs,
and that splitter is **not** parenthesis-aware. A multi-argument `&FUNCTION` written
directly in one of those directives is therefore torn apart.

MEASURED — `DW &MIN(3,-4)` emits **two** words:

```
        DW  &MIN(3,-4)          ->  00 00  fc ff     ; min(3,0)=0  then  -4
        DW  &MAX(3,-4)          ->  03 00  fc ff     ; max(3,0)=3  then  -4
        DW  &RGB565(255,128,0)  ->  00 f8  80 00  00 00
```

The same expressions in a single-value context are correct:

```
mn      EQU &MIN(3,-4)         ; -4
mx      EQU &MAX(3,-4)         ;  3
c565    EQU &RGB565(255,128,0) ; $FC00
c888    EQU &RGB888(255,128,0) ; $00FF8000
ba      EQU &BANKADDR(2,$1234) ; $00021234
```

```
$ xxd fn2.bin
00000000: fcff 0300 00fc 0080 ff00 3412 0200 0000  ..........4.....
```

`INCBIN`'s argument splitter *is* parenthesis-aware (`dir_data.c:1802-1808`, which
tracks depth explicitly and cites `&MIN(a,b)` as the motivating case), so the
capability exists in the tree but is not applied to `DC`/`DW`/`DL`.

**Practical rule.** Assign a multi-argument `&FUNCTION` to an `EQU` and reference the
symbol from the data directive. This is not currently in the ledger.

---

## 10. Expression classification: absolute versus relocatable

This section is load-bearing: classification decides whether a relocation record is
emitted, which decides whether the linker patches the operand.

### 10.1 What is classified

After parsing, `expr_evaluate` sets three fields that the emitters read:

- `is_relocatable` — the value shifts with the segment load address
- `is_bare_symbol` — the operand is a lone identifier (optional leading `^`) with
  **no trailing arithmetic** (`expression.h:52-55`, set at `expressions.c:1891`)
- `reloc_shift` — `0` for a low-word fixup, `-16` for a bank-byte fixup
  (`expression.h:46-50`)

A symbol is a relocatable base when it is not `SYM_EXTERNAL` and does not carry
`SYMF_ABSOLUTE` (`expr_sym_is_reloc`, `expressions.c:1544-1550`). `EQU <constant>`
produces an absolute symbol; a label produces a relocatable one.

`EQU *` is special-cased: an expression that is *exactly* the current-PC primary is
forced relocatable (`expressions.c:2138-2165`), because its value tracks the emit PC
and must shift in lockstep with labels when branches relax. An expression that merely
*starts* with `*` (for example `*-label`) is excluded by the `goto` at `:2158`,
because forcing it would overwrite the cancellation analysis of §10.2 and turn a
same-segment size into a relocatable address.

MEASURED — classification is observable through DP promotion, which
`select_addr_mode` skips for relocatable operands (`codegen.c:1802-1815`):

```
        ORG $0000
lbl1    NOP
lbl2    NOP
kon     EQU $0002
        LDA kon          ->  a5 02        absolute EQU -> promoted to DP
        LDA lbl2         ->  ad 01 00     relocatable -> not promoted
        LDA lbl2-lbl1    ->  a5 01        rel-rel folded to absolute -> promoted
        LDA 4-lbl2       ->  a5 03        classified absolute (see §10.3)
        LDA lbl2+0       ->  ad 01 00     relocatable base survives
```

```
        ORG $0000
        NOP
loc     EQU *
kon     EQU $0001
        LDA loc          ->  ad 01 00     relocatable
        LDA kon          ->  a5 01        absolute
```

### 10.2 The net relocatable-term count

`expr_net_reloc_count` (`expressions.c:1551-1665`) re-scans the expression **text**
with its own simplified lexer, assigning each identifier a sign from the additive
context, and reports:

- `net` — `+1` per added relocatable base, `-1` per subtracted one
- `complex` — true if any of `* / % & | ^ ~ ! ? : ( ) = < >` or a dotted operator
  appears
- `reloc_terms` — count of relocatable bases at any sign
- `base_sym` — the surviving base when `net == ±1`

Only two decisions are taken from it (`expressions.c:2017-2069`), both conservative:

1. `net == 0 && reloc_terms >= 2` in a non-complex expression: the bases cancel
   (`end - start`), so the result is **absolute** — drop the relocation.
2. `net == 1 && reloc_terms == 1` and the legacy first-identifier scan missed it:
   mark relocatable and take the segment from `base_sym`.

Anything `complex` falls back to the legacy first-identifier decision unchanged.

MEASURED — OMF output, inspected with `dumpiigs`:

```
        START
lbl1    NOP
lbl2    NOP
        DW  lbl2          ; +$0002
        DW  lbl2-lbl1     ; +$0004
        DL  lbl2          ; +$0006
        DL  ^lbl2         ; +$000A
        END
```

```
$ dumpiigs omf.omf
  segment 1  bytecnt=96  dispdata=59  name="CODE"
    +000059  $0E CONST       len=14
    +000074  $F5 cRELOC      size=2 shift=0   off=$0002 val=$0001
    +000081  $F5 cRELOC      size=4 shift=0   off=$0006 val=$0001
    +000088  $F5 cRELOC      size=4 shift=-16 off=$000A val=$0001
    +000095  $00 END
```

Three relocations for four values: `lbl2-lbl1` at offset `$0004` correctly has none.
The `^lbl2` fixup carries `shift=-16` and the **full** segment-relative offset, so
the loader computes `(load + offset) >> 16` — the runtime bank — rather than baking
the link-time bank (`expressions.c:1897-1900`).

### 10.3 Known gaps in classification

**`const - label` is silently absolute.** Rule 2 above rescues only `net == +1`. For
`4-lbl2` the net is `-1`, and the legacy scan starts at the literal `4` (digits are
in its identifier char class, `expressions.c:1748-1750`), so no symbol is found and
`is_relocatable` stays false. MEASURED: `DW 4-lbl2` emits no relocation. A negated
relocatable base is not expressible as an OMF fixup, so folding is arguably the only
option, but it happens with no diagnostic.

**Data directives used to relocate only bare symbols.** The relocation was gated on
`is_bare_symbol`; instruction operands were not.

MEASURED:

```
        START
lbl1    NOP
lbl2    NOP
        DW  lbl2+1     ; +$0002
        DW  4-lbl2     ; +$0004
        DW  lbl2*1     ; +$0006
        LDA lbl2       ; operand at +$0009
        LDA lbl2+1     ; operand at +$000C
        END
```

```
$ dumpiigs omf3.omf
    +000074  $F5 cRELOC      size=2 shift=0 off=$0009 val=$0001
    +000081  $F5 cRELOC      size=2 shift=0 off=$000C val=$0002
```

The two instruction operands relocated; **none of the three `DW`s did** (a measurement
from before ledger ASM-60). Today `DW lbl2+1` relocates like `DW lbl2`, and the other
two lines are located errors (ASM-179: `4-lbl2` and `lbl2*1` have no OMF record that
can carry them). Measured on the current build with only the valid lines (ASM-184
removed the `ROSETTA_DCW_LABEL_RELOC=0` switch that restored the old output):

```
        START
lbl1    NOP
lbl2    NOP
        DW  lbl2+1     ; +$0002
        LDA lbl2       ; operand at +$0005
        LDA lbl2+1     ; operand at +$0008
        END

$ asmiigs omf3c.s -o omf3c.omf && dumpiigs omf3c.omf
    +000070  $F5 cRELOC      size=2 shift=0 off=$0002 val=$0002
    +000077  $F5 cRELOC      size=2 shift=0 off=$0005 val=$0001
    +000084  $F5 cRELOC      size=2 shift=0 off=$0008 val=$0002
```

The relocated form is what a real GS/OS ExpressLoad dispatch table needs (ASM-60:
46 of Apple's toolbox modules changed bytes, every tool-set call table is
`dc.l Proc-1`).

---

## 11. Forward references and pass behaviour

### 11.1 Why a forward reference changes an instruction's size

`select_addr_mode` promotes `AM_ABSOLUTE` to `AM_DIRECT_PAGE` when the value fits in
a byte, but **only when the expression is resolved and not relocatable**
(`codegen.c:1802-1806`):

```c
if (is_resolved && !is_relocatable && mode == AM_ABSOLUTE && value <= 0xFF) { ... }
```

The `is_resolved` guard exists because an unresolved expression evaluates to 0, and 0
fits in a byte — without the guard every pass-1 forward reference would be sized as 2
bytes and every pass-2 resolution to a large address would need 3.

The guard trades one problem for another. On pass 1 a forward-referenced **small**
constant is unresolved, so the instruction is sized 3 bytes; on pass 2 it resolves to
`$10`, is promoted, and emits 2. Every label after it moves one byte earlier than the
symbol table says.

### 11.2 The settle loop

`assembler.c:2480-2555` re-walks the source as pass 2 in *layout-only* mode (no
bytes, no relocations; labels redefined at their actual PC) until
`codegen_layout_checksum` reaches a fixpoint, up to 64 iterations. It runs after
branch relaxation and before the real pass 2.

The loop always runs (on by default since 2026-07-29; ledger ASM-184 removed the
`ASM_LAYOUT_SETTLE=0` switch). The rationale is recorded in place: with the pass off, Ultima III's ULT3 reassembled 196 of 17408 bytes wrong
and EXOD 91 of 26208, every diff an address operand shifted by a constant per region.
With it on, all three titles are byte-identical to the shipped 1983 binaries. The cap
was raised from 8 to 64 because PROC-scoped re-resolution can shrink a mis-relaxed
long branch, and that size delta cascades.

Non-convergence is reported loudly (`assembler.c:2549-2554`):

```
warning: layout did not reach a fixpoint after 64 settle passes -- emitted addresses
may be out of phase and the output should NOT be trusted as byte-exact.
```

### 11.3 MEASURED — the hazard the settle loop covers (ASM-31)

```
        ORG $0800
        LDA fwd
here    DW  here
fwd     EQU $10
```

```
$ asmiigs fwd.s --format bin -o fwd.bin && xxd fwd.bin
00000000: a510 0208                                ....
                 ^^^^^ here = $0802 -- correct

$ ASM_LAYOUT_SETTLE=0 asmiigs fwd.s --format bin -o fwd0.bin && xxd fwd0.bin   # before ASM-184
00000000: a510 0308                                ....
                 ^^^^^ here = $0803 -- one byte off, rc=0, no diagnostic
```

The instruction is two bytes long in both builds. With the settle pass off, `here`
retained the pass-1 value computed while `LDA fwd` was three bytes wide. This is
ledger **ASM-31**: two-pass sizing is not self-consistent, and correctness depends on
the settle re-walk.

**Practical rules.**

1. Define constants **before** use where you can. A backward-referenced `EQU` never
   participates in the phase problem.
2. Force the width where a forward reference must stay a fixed size: `LDA |fwd` pins
   absolute, `LDA <fwd` pins direct page. Both are honoured in address position
   (§5.3) — unlike the immediate case (§5.4).
4. Treat the non-convergence warning as a build failure. It means the emitted
   addresses are unreliable.

---

## 12. Failure modes

Every way an expression can go wrong, what happens today, and whether it is loud.
"Data directive" means `DC`/`DW`/`DL`/`DS`; "instruction" means an instruction
operand. All rows are MEASURED.

| # | Situation | In an instruction | In a data directive | Loud? |
|---|---|---|---|---|
| 1 | Undefined symbol (`nosuchsym`) | `Warning: Unresolved expression: ... (treated as external)`, operand 0, rc 0. `--strict-symbols` makes it an error, **rc 1** (was -1 before **ASM-32**). | **Nothing.** Emits 0, rc 0. `--strict-symbols` does not apply. `ASM_EXPR_STRICT=1` makes it an error, rc 1. | partly |
| 2 | Unparseable operand (`$$$`, `]1`, `#[`) | `error: cannot parse operand expression '...'`, **rc 1** | **Nothing.** Emits 0, rc 0. `ASM_EXPR_STRICT=1` catches it. | partly |
| 3 | Operand is only prefix operators (`#<`, `#!`, `#-`) | `error: Invalid operand: #<` with a caret, **rc 1** (`parser.c:1040-1050`) | n/a | **yes** |
| 4 | Trailing garbage (`DW 1 2`, `$12+`, `6AND3`) | silently truncated at the first unusable character | same | **no** |
| 5 | Nesting deeper than 64 parens/args | reported only as the generic `Unresolved expression` warning; operand 0 | **Nothing.** Emits 0, rc 0. | **no** |
| 6 | Division or modulo by zero | `error: division or modulus by zero in operand '...'`, **rc 1**, no object written (**ASM-10**, closed) | same, `in data operand` | **yes** |
| 7 | Signed overflow in `+ - *` `<<` or `&ABS` | `Warning: ... signed 32-bit overflow in operand '...'; using the wrapped value $NNNNNNNN`, rc 0; the value is the defined two's-complement wrap (**ASM-30**, closed). Before: UBSan trapped at exit 132 with an empty stderr, release wrapped silently | same, `in data operand` | **yes** (warning) |
| 8 | Literal wider than 32 bits | truncated to the low 32 bits | same | **no** |
| 9 | `#<expr` / `#>expr` / `#^expr` | value operator: low / high / bank byte of `expr`, placed in the width M/X dictates (**ASM-22**, closed). Before: the `<` was consumed by the parser and the value was not masked | n/a | n/a — no longer a defect |
| 10 | `LDA.B` / `LDA.A` | suffix not stripped; operand becomes `.B`, emits `ad 00 00` with an `Unresolved expression` warning | n/a | partly |
| 11 | Multi-argument `&FUNC(a,b)` in `DC`/`DW`/`DL` | n/a | operand split on the comma; emits one value per fragment | **no** |
| 12 | Missing `&FUNC` argument or `)` | missing operand parses as 0 | same | **no** |
| 13 | Ternary with no `:` | false arm is empty, worth 0 | same | **no** |
| 14 | `'\''` (quote character) | parses as backslash `$5C` | same | **no** |
| 15 | `''''` (empty char literal) | malformed -> error | emits 0, rc 0 | partly |
| 16 | Word operator with no surrounding space (`6AND3`) | expression ends at `6` | same | **no** |
| 17 | Symbol name longer than 63 chars | truncated; a collision is reported as `MULTIDEF ... value FROZEN at first-def` | same | **yes** |
| 18 | Forward-referenced small `EQU` | correct: the settle walk always runs (**ASM-31**; the `ASM_LAYOUT_SETTLE=0` opt-out was removed by ASM-184) | same | n/a |
| 19 | Settle loop fails to converge in 64 passes | `warning: layout did not reach a fixpoint ...` | same | **yes** |
| 20 | Explicit `<` on a value that does not fit a direct-page byte (`LDA <$1234`) | direct-page selector: emits the low byte (`A5 34`), no diagnostic (A5/D2) | same | **no** |
| 21 | `const - label` in a linked build | classified absolute, no relocation emitted | same | **no** |
| 22 | `DC.W label+1` in a linked build | n/a (instructions do relocate) | relocates like `DC.W label` (ASM-60) | n/a |

### 12.1 The two switches worth turning on

Rows 1, 2 and 5 all become loud with one environment variable:

```
ASM_EXPR_STRICT=1
```

(`dir_data.c:139-145`.) It makes any data-directive expression that fails to resolve
in pass 2 a located `codegen_error` with exit 1, exempting genuine linker-resolved
externals. MEASURED:

```
$ ASM_EXPR_STRICT=1 asmiigs mal2.s --format bin -o out.bin ; echo $?
Error at line 2: unresolved data expression: '$$$'
Error at line 3: unresolved data expression: ']1'
Assembly failed: 2 error(s), 0 warning(s)
1
```

For instruction operands the equivalent is the documented `--strict-symbols` flag,
which promotes the "treated as external" warning to an error
(`codegen.c:3305-3318`).

**Recommendation: build with both.** Neither is on by default because both would
break existing linked builds that legitimately rely on link-time resolution. But for
a flat binary — where there is no linker coming — an unresolved expression is always
a bug.

### 12.2 Exit codes

MEASURED on Windows:

| condition | exit |
|---|---|
| success | 0 |
| any failure: parse, codegen, malformed operand, `--strict-symbols`, strict-emit, `ASM_EXPR_STRICT`, division by zero | 1 |
| undefined behaviour under a sanitizer build | 132 (SIGILL) |
| silent failure (rows 4, 5, 8, 11-14, 16, 21, 22) | 0 |

The -1/1 split was ledger **ASM-32**, closed: every failure path in `main.c` returns
`1` and the driver ends `return result == 0 ? 0 : 1;` (`main.c:807`). MEASURED
2026-08-29: unparseable operand rc 1, prefix-only operand rc 1, `--strict-symbols`
on an undefined symbol rc 1, `DC.W 100/0` rc 1. The 132 row stays, because a
sanitizer build can still trap on UB elsewhere in the assembler — just no longer in
the expression evaluator's arithmetic (**ASM-30**).

---

## 13. Two-line fixtures for every rule

Every claim in this document is checkable with a file of this shape:

```
        ORG $0800
        DW  <expression>
```

assembled and dumped with:

```
asmiigs f.s --format bin -o f.bin && xxd f.bin
```

Remember that `DW` emits little-endian, so `$1234` reads `34 12`. Use `DL` for values
above 16 bits, an instruction operand (`LDA #...`) when the question is about
immediate width, and OMF output plus `dumpiigs` when the question is about
relocation.

---

## Open defects affecting this document

These behaviours are described above as they are today and are expected to change.
Each is filed in the maintainer audit ledger in the private development repository.

These IDs were renumbered on 2026-08-29. This document cited **ASM-25/26/27**
for the three defects above before they were filed; the ledger had meanwhile used
those numbers for unrelated defects that are now named in source comments and
tests. Map **ASM-25→ASM-30**, **ASM-26→ASM-31**, **ASM-27→ASM-32**. See
*Renumbering note* in the ledger.

| ID | Affects | Summary |
|---|---|---|
| **ASM-10** | §8.3, §12 row 6 | Division and modulo by zero return the **dividend** silently. The guards call lib65816's `set_error()`, whose string asmiigs never reads. Proposed fix: a `div_zero` field on `expr_result_t` plus a `codegen_error` at each emit site. |
| **ASM-22** | §5.4, §12 row 9 | `#<expr` records `force_dp` and the immediate width path ignores it. Under `LONGA ON`, `LDA #<$1234` emits `A9 34 12`. `#>expr` never sets `force_long`. Acceptance: `LDA #<$1234` emits `A9 34`. |
| **ASM-30** | §6.3, §8.2, §12 rows 7-8 | **Closed 2026-08-29.** Signed overflow in the evaluator was undefined behaviour — a UBSan build aborted with exit 132 and an empty stderr, a release build wrapped silently. The arithmetic is now done in unsigned/64-bit form (the same bytes, *defined*) and every site reports a located warning. Literals wider than 32 bits still truncate with no diagnostic; that half is not fixed. |
| **ASM-31** | §11, §12 row 18 | Two-pass sizing is not self-consistent; correctness depends on the settle re-walk, which is **default-ON** since 2026-07-29. The `ASM_LAYOUT_SETTLE=0` opt-out, which put a forward-referenced small `EQU` out of phase with rc 0, was removed by ASM-184. |
| **ASM-32** | §12.2 | **Closed.** Every failure path in `main.c` returns `1`, and the driver ends `return result == 0 ? 0 : 1;` (`main.c:807`). No `return -1` remains. |

Additional discrepancies found while writing this document that are **not** currently
in the ledger:

- **`.B` / `.A` instruction suffixes are not stripped** (`parser.c:704-735`, §5.5).
  `LDA.B $12` emits `ad 00 00` — absolute zero — with only an "unresolved
  expression" warning. The code comments the case as "ignore" but does not advance
  the source pointer.
- **`DC`/`DW`/`DL` split their operand list on commas without tracking
  parentheses** (§9.3), so `DW &MIN(3,-4)` emits two words. `INCBIN`'s splitter
  (`dir_data.c:1802-1808`) already does this correctly and cites `&MIN(a,b)` as the
  motivating case.
- **`expression.h:158-167` documents a precedence table that no longer matches the
  code**, and the sense of the mismatch is dangerous: it presents C-shaped ordering
  where the implementation has one bitwise level below `+ -` (§3.1).
- **`expressions.c:334-347` places the dotted operators in `parse_factor` /
  `parse_term`**; they are implemented in `parse_logical_and` / `parse_logical`
  (§3.1).
- **`resolve.c`'s `RESOLVE_LADDER_FULL` has diverged from the live ladder** it exists
  to mirror — it omits the WITH rung and gates the alpha OUTER rung on
  `proc_local_ref`, which the live ladder does not (§7.3). It is observer-only and
  inert unless `ROSETTA_RESOLVE_TRACE` is set, so it cannot change emitted bytes; but
  a divergence instrument that is itself divergent measures the wrong thing.
- **The comment above `expressions.c:980` names a `ctx->proc_local_ref` gate that the
  condition does not test** (§7.2).
