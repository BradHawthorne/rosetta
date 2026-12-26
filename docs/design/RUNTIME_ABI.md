# Rosetta Runtime ABI

The calling contract between compiled code (`cciigs`, `pciigs`, both via `libcg`) and the
shared runtime `stdlib/runtime/rt.s`, its fixed-point sibling `stdlib/runtime/rt_fixed.s`,
and the startup stub `stdlib/runtime/crt0.s`.

**Status.** Descriptive, not aspirational. This document records what the code in the tree
does today, verified instruction by instruction and, where noted, against the assembler's
own listing and OMF output. Where the observed behaviour is wrong, it is documented as
observed and the intended behaviour is labelled as intent. Every open defect named here is
listed with its ledger ID in [Open defects](#open-defects).

**A note on line numbers.** Citations into `rt.s`, `rt_fixed.s` and `crt0.s` are against
the sources **as they stand with the `ABI` annotations applied** — i.e. the current tree.
The maintainer audit ledger in the private development repository cites the same sites by their *pre-annotation*
numbering, so the two differ; the ledger's `rt.s:505` is this document's `rt.s:638`, and
so on. Where a number is quoted from assembler listing output it is reproduced verbatim
and is therefore in the pre-annotation numbering. The `ABI` header in each routine is the
stable in-tree anchor; prefer `grep -n '^~NAME' stdlib/runtime/rt.s` over a line number
that has since moved.

**The split (2026-10-15).** `rt.s` is now a header plus `COPY rt_core1.s`, `COPY rt_sane.s`,
`COPY rt_core2.s`, assembled in the original order, so `rt.omf` is byte-identical to the
single-file build. `rt_fixed.s` assembles `rt_core1.s` and `rt_core2.s` around its own float
layer, so `rt_fixed.omf` is a self-contained drop-in for `rt.omf` (it used to lack every
non-float routine). Every routine is defined in exactly one of `rt_core1.s`, `rt_sane.s`,
`rt_core2.s` and `rt_fixed.s`. A citation of the form `rt.s:N` in this document refers to
the single file before the split; use `grep -n '^~NAME' stdlib/runtime/rt_*.s` to find a
routine now. See section 8 of the GSnux runtime notes in the private development repository.

**Why this document exists.** Before it, `rt.s` stated no calling contract, and its
per-routine headers described two mutually incompatible return conventions using the same
words — `-> result(2)`. `~CMP32` (`stdlib/runtime/rt.s:638`) genuinely leaves a word on the
stack; `~SCMP` (`:2306`) returns in `A` and never touches the stack. Reading a `~SCMP`
result off the stack yields `$20FD` where `-1` is correct. The compilers happen to do the
right thing at each site, so no program miscompiled from this directly — but the same
ambiguity is what made the comparison defect **CG-01** survive review, because a reader
who believes "the comparator returns a value" without knowing *where* cannot see that the
flags matter. The notation in the next section exists to make that distinction unstateable
in an ambiguous way.

---

## 1. Notation

Two return conventions are in use. They are distinguished throughout `rt.s`, `rt_fixed.s`
and this document by two markers, which appear in every routine's header comment:

### `=> A` — register return, caller cleans

The routine returns its value in the accumulator (`A` for 16-bit results; `A` = low word
and `X` = high word/bank for 32-bit results). It leaves every argument byte exactly where
the caller put it, and returns with `SP` unchanged apart from the `RTL`'s own pop.
**The caller removes the arguments.**

Header form:

```
; ABI => A  args 8 · SP +0 · result: A = -1/0/+1 (word) · caller removes the 8 arg bytes
```

Compiler side: `PC_CUP` in `libs/libcg/src/gen.c:1554-1608`. After the `JSL`, gen.c saves
`A` into `Y` (or `A`/`X` into DP `$04`/`$06` for a long), does `TSC / CLC / ADC #q / TCS`
to drop the `q` argument bytes, then pushes the saved value back. Emitted from
`cg_emit_call()` (`libs/libcg/src/ir.c:625-632`).

### `=> S` — stack return, callee cleans

The routine writes its result over part of the argument area, copies the three-byte return
address up over the bytes it is discarding, adds that count to `SP`, and `RTL`s. On return
the result occupies the top of the stack. **The caller removes nothing.**

Header form:

```
; ABI => S  args 8 · SP +6 · result: 2 bytes on the stack · caller removes nothing
```

Compiler side: a bare `cg_emit_jsl()` with no `PC_CUP` wrapper — for example the 32-bit
comparison at `libs/libcg/src/gen.c:1194`, whose result is consumed by the `PLA` on the
next line (`:1195`).

### Reading the numbers

- **`args N`** — bytes the caller pushed above the three-byte return address. The lowest
  argument byte is therefore at `4,S` on entry.
- **`SP +K`** — the change in `SP` measured from immediately *before* the `JSL` to
  immediately *after* the `RTL`. `K = N − M`, where `M` is the number of result bytes left
  in the argument region. A **negative** `K` means the stack grew: the widening
  conversions (`~ITOF`, `~LTOF`, `~QTOF`, `~S2X`, `~D2X`) consume a narrow argument and
  leave a 10-byte extended value, so they are `SP -8`, `-6`, `-2`, `-6`, `-2`.
- For `=> A` routines `K` is always `0` — the callee moves nothing — and the caller then
  adds `N` itself.

Both markers are greppable: `grep -n 'ABI => S' stdlib/runtime/rt.s`.

### Falsifying the numbers

Every `SP` delta in this document is countable from the source. The callee-cleans epilogue
is always the same shape — copy the return address up by `K`, then add `K` to `SP`:

```
        SEP #$20
        LDA 3,S              ; return-address bank byte
        STA (3+K),S
        REP #$20
        LDA 1,S              ; return-address low word
        STA (1+K),S
        PLA … PLA            ; K/2 times   — or —   TSC / CLC / ADC #K / TCS
```

`~CMP32` at `stdlib/runtime/rt.s:667-679` is the canonical instance: `STA 10,S` puts the
result where `a_hi` was, `LDA 3,S / STA 9,S` and `LDA 1,S / STA 7,S` slide the return
address up 6, and three `PLA`s add 6 to `SP`. `K = 6`; arguments were 8 bytes
(`b_lo` `4,S`, `b_hi` `6,S`, `a_lo` `8,S`, `a_hi` `10,S`); the 2-byte result remains.

---

## 2. Machine state

### Required on entry to every routine

| State | Requirement | Authority |
|-------|-------------|-----------|
| CPU mode | 65816 native (`E=0`) | `stdlib/runtime/crt0.s:47-48` (`CLC` / `XCE`) |
| `M` (accumulator width) | 0 — 16-bit `A` | `stdlib/runtime/rt.s:102` (`LONGA ON`); `crt0.s:49` (`REP #$30`) |
| `X` (index width) | 0 — 16-bit `X`/`Y` | `stdlib/runtime/rt.s:103` (`LONGI ON`); `crt0.s:49` |
| `DBR` | must be `$00` | see [§5](#5-bank-0-residency) — **not established by any code in the tree** |
| `D` (direct page) | unconstrained; each routine that needs DP saves and repoints it | see [§4](#4-direct-page) |
| Bank residency | the runtime segments must link into bank `$00` | see [§5](#5-bank-0-residency) |

Routines that narrow to 8-bit for byte work always restore 16-bit before returning
(`SEP #$20` … `REP #$20`), so `M=0` and `X=0` hold across every call. Verified by
inspection of all 128 segments; no `SEP` reaches an `RTL` without a matching `REP`.

### Not guaranteed on return

- **Processor flags.** See [§3](#3-the-flag-contract).
- **`X` and `Y`.** Freely clobbered. `X` additionally carries the high word of a 32-bit
  `=> A` result (`stdlib/runtime/rt.s:2202-2203`, `:5100-5101`).
- **`D`.** Restored by every routine that changes it (`PHD` … `PLD`), including on every
  exit path — `~SCMP` restores it on all three (`stdlib/runtime/rt.s:2356`, `:2360`,
  `:2364`).
- **`DBR`.** Never changed by the runtime and never established by it.

---

## 3. The flag contract

**Actual behaviour: there is none.** No routine documents, guarantees or deliberately
establishes any flag state at `RTL`. This section states what is observably true so that a
contract can be written against it.

### What the comparators actually leave in the flags

`~CMP32` (`stdlib/runtime/rt.s:638-680`) has three exit paths and they do not agree:

| Path | Last flag-setting instruction before the epilogue | `V` at `RTL` |
|------|--------------------------------------------------|--------------|
| high words differ (`_diff`, `:650-661`) | `SEC / SBC 6,S` on the high words (`:653-654`) | overflow of *that* subtraction |
| high words equal, low differ (`_udiff`, `:662-666`) | `CMP 4,S` (`:645`) — `CMP` does not affect `V` | inherited from the caller |
| equal (`:647-649`) | `CMP 4,S` | inherited from the caller |

The epilogue (`:667-679`) is `STA` / `SEP #$20` / `LDA` / `STA` / `REP #$20` / `LDA` /
`STA` / `PLA` ×3 / `RTL`. `SEP #$20` and `REP #$20` set and clear bit 5 (`M`); neither
touches bit 6 (`V`). `PLA` sets `N` and `Z` from the pulled value and leaves `V` alone.
So whatever `V` held when `_store` was reached survives to the caller.

`~CMP64` (`:2884-2935`) is structurally identical (`SEC / SBC 10,S` at `:2904-2905`).
`~FCMP` (`:4139-4195`) is worse: its last flag-setting operation before the result
computation is a `JSL $E10000` into SANE, after which `V` is entirely undefined.

### The defect this enables — CG-01

`libs/libcg/src/gen.c:1194-1195` calls `~CMP32` and pops the −1/0/+1 code with `PLA`.
For a **signed** relational, `gen.c:1226-1227` (`PC_GRT`), `:1241-1242` (`PC_LEQ`) and
`:1247-1248` (`PC_GEQ`/`PC_LES`) then apply

```
        BVC *+5
        EOR #$8000          ; "fix N for overflow"
```

to that code. That correction is the standard fix-up for an *inline 16-bit* `SEC`/`SBC`
comparison — `gen.c:1204-1212` — where `V` genuinely describes the subtraction that just
executed. Applied after `PLA` it describes nothing: `V` has arrived from inside the
comparator, where it recorded the overflow of the high-word subtract. When those high
words overflow, `V=1` reaches the correction, the `EOR` fires, and the sign of the answer
inverts.

Reproduced with `long a = 0x80000000, b = 0x00010000` (`a_hi − b_hi = $8000 − $0001 =
$7FFF`, `V=1`): `a>b`, `a<b`, `a>=b` and `a<=b` all returned the inverse; `a==b` was
correct; every unsigned form was correct. The unsigned arms survive precisely because they
branch only on `N` and `Z` (`gen.c:1221-1222`, `:1236-1237`, `:1258-1259`) and never
consult `V`.

### The contract to write

**Intent (not yet implemented).** The comparators should be specified as:

> `~CMP32`, `~CMPU32`, `~CMP64`, `~CMPU64` and `~FCMP` leave a signed 16-bit code
> (`$FFFF` / `$0000` / `$0001`) as their `=> S` result. `N` and `Z` are meaningful only
> after the caller's `PLA`. `C` and `V` are **undefined** and must not be branched on.

The compiler side is what must change: gate the `V`-correction on `!runtime_cmp` so the
runtime-comparator path uses `N`/`Z` only, exactly as the unsigned arms already do. A
`CLV` before the `PLA` would also work but hides the real defect. Rationale for choosing
`N`/`Z`-only: the −1/0/+1 code is a *value*, not the residue of a subtraction, so no
overflow correction is meaningful on it.

---

## 4. Direct page

### The compiler's footprint — stated

`libs/libcg/include/libcg_types.h:84-103` reserves the low 16 bytes of every function's
direct page:

| DP offset | Use |
|-----------|-----|
| `$00-$01` | unused (reserved for a future return slot) |
| `$02-$03` | `PC_IND` / `PC_STO` indirect pointer |
| `$04-$0B` | multi-word value scratch (quad / float) |
| `$0C-$0E` | `CG_DP_FP` — 24-bit frame self-pointer for large frames |
| `$0F` | padding |

`CG_DP_RESERVED = 16` (`libcg_types.h:100`), so user locals start at `DP+16`. gen.c's own
scratch stays inside `$02-$0A` (`gen.c:1209`, `:1575-1576`, `:1626-1627`), and the
frame self-pointer at `$0C` is written in the prologue (`gen.c:256-261`). Verified
non-overlapping.

### The runtime's footprint — previously unstated

**Actual behaviour.** `rt.s` makes **no assumption whatsoever about the caller's direct
page**, and does not need to: every routine that requires DP-relative addressing saves the
caller's `D`, repoints it at its own private storage, and restores it before returning.
The pattern is:

```
        PHD                  ; save caller's DP
        LDA #_first_local    ; 16-bit immediate = low word of the label's linked address
        TCD                  ; DP now covers this routine's private storage
        …                    ; access via <0, <2, …, and [<0],Y for indirect-long
        PLD                  ; restore caller's DP
```

Canonical instance: `~BLKMOV` at `stdlib/runtime/rt.s:1304-1307` and `:1331`, with the
DP layout spelled out in the comment. Other correct users: `~WriteString` (`:1743`),
`~NEW` (`:2192`), `~SCMP` (`:2310`), `~SETUNION`/`~SETINTER`/`~SETDIFF`/`~SETEQ`/`~SETIN`/
`~SETSUBSET`/`~SETSUPSET` (`:2394`, `:2427`, `:2460`, `:2493`, `:2531`, `:2228`, `:2620`),
`~malloc` (`:5090`), `~strlen` (`:5198`), `~strcmp` (`:5227`), `~strcpy` (`:5273`),
`~memcpy` (`:5310`), `~memset` (`:5349`), `~CONCAT` (`:5393`), `~COPY` (`:5465`),
`~POS` (`:5565`), `~INSERT` (`:5660`), `~DELETE` (`:5766`), `~MOVELEFT` (`:5859`),
`~MOVERIGHT` (`:5896`), `~FILLCHAR` (`:5936`).

**Consequence, stated as a contract:** the caller's `D` is *live* across every runtime
call and is preserved. A compiled function's frame pointer — established by
`TSC / TCD` in the `PC_ENT` prologue (`libs/libcg/src/gen.c:238-249`) — survives every
`JSL` into the runtime.

**Note on the `TCD` operand.** `LDA #_label` loads only the low 16 bits of the label's
linked address, and `TCD` places the direct page in bank `$00` unconditionally. The
pattern therefore only reaches the intended storage when the segment lives in bank `$00`.
See [§5](#5-bank-0-residency).

### Twelve routines that get this wrong — RT-02

**Actual behaviour.** Twelve routines dereference a pointer through a direct-page-truncated
operand. They write `LDA [_label]` / `STA [_label],Y` with `_label` an **absolute**
private label. The 65816 has no absolute-indirect-long addressing mode, so the assembler
silently emits the direct-page-indirect-long form with a one-byte operand equal to the
label's segment-relative offset (**ASM-02**). The load then resolves against whatever `D`
the caller left — which, per `gen.c:238-249`, is the caller's stack frame.

Listing evidence, from `asmiigs rt.s -l`:

```
1698  000058  87 5B        STA [_ptr]
```

`$87` is `STA [dp]`. `~ReadInt` writes the parsed integer through the pointer stored at
`DP+$5B` — inside the caller's frame — not through `_ptr`.

Full set, with the first affected line in each:

| Routine | `rt.s` line | Affected dereferences |
|---------|------------|------------------------|
| `~OutputChar` (file path) | `:1443` | `:1465` |
| `~InputChar` (file path) | `:1507` | `:1524`, `:1542` |
| `~ReadChar` | `:1893` | `:1902` |
| `~ReadInt` | `:1930` | `:1973` |
| `~ReadLong` | `:2006` | `:2077`, `:2080` |
| `~ReadString` | `:2111` | `:2125`, `:2134` |
| `~ASSIGN` | `:6076` | `:6094`, `:6102`, `:6107`, `:6113`, `:6124`, `:6128`, `:6136`, `:6139` |
| `~RESET` | `:6171` | `:6177`, `:6180`, `:6203`, `:6207`, `:6211` |
| `~REWRITE` | `:6256` | `:6262`, `:6265`, `:6294`, `:6298`, `:6302` |
| `~CLOSE` | `:6347` | `:6353`, `:6356`, `:6359`, `:6370`, `:6372` |
| `~FEOF` | `:6405` | `:6411`, `:6416` |
| `~FEOLN` | `:6477` | `:6483` |

**The stated defence does not work.** `crt0.s:51-80` (as it now reads; `:29-41` in the pre-correction source) claimed that forcing `D=$0000` at
startup "defends those helpers". It does not: with `D=0` these routines read a pointer out
of zero page, still never from `_ptr`. It is moot regardless, because every compiled
function's prologue executes `TSC / TCD` (`gen.c:238-249`), so `D` is the caller's stack
frame at every runtime entry — the value `crt0` set is long gone. That comment has been
corrected in this pass; the `LDA #$0000 / TCD` instructions were left untouched.

**Fix (intent).** Apply the `PHD / LDA #_x / TCD / [<0]` pattern already used by the
twenty-one routines listed above. **ASM-02** is the durable enforcement: the assembler
should reject `[expr]` whose operand resolves outside the direct page.

---

## 5. Bank-0 residency

**Actual behaviour: the runtime requires its segments to be linked into bank `$00`, and
nothing in the tree establishes or checks that.** Four independent mechanisms depend on
it.

**(a) DBR-relative absolute scratch.** Every routine's private storage is addressed
absolutely. From the listing:

```
  30  000002  8D 38 00     STA _work
```

`$8D` is `STA abs` — a two-byte operand resolved against `DBR`. `crt0.s` contains no
`PHK/PLB` and no `PLB` instruction of any kind (verified over the whole file; the only
occurrences of those mnemonics are in its comments), and `libs/libcg/src/gen.c`
emits `PEA $0000 / PLB / PLB` only for `__saveds` callbacks (`gen.c:231-237`). `DBR` at a
runtime entry is therefore whatever the GS/OS launcher left.

**(b) `TCD` to a program-bank label.** `LDA #_handle / TCD` (`rt.s:2193-2194`,
`:5091-5092`, and the twenty other DP-repointing sites) puts the direct page at the label's
low 16 bits *in bank `$00`*, because the 65816 direct page always lives in bank `$00`. If
the segment loads elsewhere, `D` points at an unrelated bank-`$00` address.

**(c) Bank `$00` hard-coded as the bank of SANE operand pointers.** Every SANE call pushes
`PEA $0000` as the bank of the operand address — `rt.s:3888`, `:3890`, `:4221`, `:4223`,
`:4565`, `:4567`, `:4618`, `:4620`, `:4783`, `:4785`, `:4830` and the rest. `PER` supplies
a program-counter-relative 16-bit displacement; the bank is a literal zero.

> **Fixed 2026-10-22 (ledger LOOPA-01).** Measured on the real loop, this made every float
> result 0 in a GS/OS-launched program (the loader placed it in bank `$04`, and `crt0`'s
> `PHK/PLB` made `DBR` the program bank). All 41 pointer sites in `rt_sane.s` now push
> `$00:DBR` (`PHB / PHB / PLA / AND #$00FF / PHA`) as the bank word -- the bank the routine's
> absolute `STA _x` staged the operand in. The value harness's `_bank04` cases run the
> shipped `crt0` at `$04/2000` under the GS/OS launch convention (`sim_runner --gsos`) and
> failed with 0 before the fix.

**(d) `~CALLIND` indirects through bank `$00`.** `JML [_ptr]` (`rt.s:1386`) assembles to
`DC 1B 00` — `JML [abs]`, opcode `$DC` — which reads its three-byte target from
**bank `$00`**, address `$001B`, regardless of `DBR` or where the segment loaded.

By contrast the GS/OS parameter blocks are bank-clean: they use relocatable `DC I4`
long addresses throughout (`rt.s:1476`, `:1551`, `:6421`, `:6426`, `:6490`, `:6495`,
`:6522`). The file layer is relocatable; the arithmetic, floating-point and indirect-call
layers are not.

**Contract, stated:**

> `rt.omf`, `rt_fixed.omf` and `crt0.omf` must be linked so their segments reside in bank
> `$00`, and `DBR` must be `$00` on entry to every `~` routine. Neither condition is
> enforced by the linker, the runtime, or `crt0`. This is **RT-04**.

Rationale for the design as it stands: **not recorded**. The likely reason is that the
`cciigs` data model assumes `DBR=$00` (`gen.c:222-230` says so explicitly for the
`__saveds` case), and the runtime was written to the same assumption without writing it
down.

---

## 6. Static state, reentrancy and interrupts

**No routine in `rt.s` is reentrant, and none is interrupt-safe.**

Every routine that needs working storage uses a **static, statically-allocated** buffer
inside its own segment — `_work`, `_src`, `_dst`, `_ext`, `_buf`, `_handle`, `_ptr` and so
on. Examples: `~MUL16._work` (`rt.s:139`), `~FADD._dst`/`._src` (`:3918-3919`),
`~CMP32` is register-only, but `~MUL32`'s `_a`/`_b`/`_res`/`_sign` at `:805-808` are not.

Consequences, all of them observable rather than theoretical:

- **An interrupt handler that performs floating point corrupts an in-flight `~FADD`.**
  `~FADD` copies both operands into `_src` and `_dst`, calls SANE, then copies `_dst` back
  to the stack (`rt.s:3864-3917`). An interrupt taken between the copy-in and the copy-back
  that itself reaches `~FADD` overwrites `_dst`, and the interrupted call returns the
  interrupting call's result.
- **Recursion through a runtime routine is unsafe.** No `~` routine calls user code, so
  this cannot arise from the runtime alone; it can arise through `~CALLIND`, which
  tail-jumps to a function pointer.
- **`~COPY` returns the address of a static buffer.** `rt.s:5539-5540` does
  `LDX #0 / LDA #_buf` — `_buf` is a 256-byte `DS` at `:5548`. Two `copy()` results live at
  once only if the caller copies the first away before making the second call. Pascal's
  `copy(copy(s,1,4),1,2)` therefore aliases.
- **`~RETBUF` aliases across nested record-returning calls.** See [§9](#9-symbols-and-linkage).
- **Globals are shared, not per-context.** `~IOFile` (`:1405`), `~IOError` (`:1414`) and
  `~RandSeed` (`:5970`) are single global words.

Rationale: **not recorded**. A stack-frame-based scratch discipline would cost a `TSC`/
`SBC`/`TCS` prologue in every routine; the static form is smaller and faster. That
trade-off is plausible but is nowhere written down in the source.

---

## 7. SANE floating point

### What is correct, and verified

**Operand order.** SANE's FP68K-style calls take *source* then *destination*, and compute
`dest := dest op src` (`docs/api/toolbox/SANE.md:301-310`). `~FADD` pushes
`PEA $0000 / PER _src`, then `PEA $0000 / PER _dst`, then the opword
(`stdlib/runtime/rt.s:3888-3894`), and copies `_dst` back over the `a` operand
(`:3896-3905`). `a` is the destination, `b` the source; `a + b` lands in `a`'s slot.
Correct.

**Tool-set routing.** `docs/api/toolbox/SANE.md:175-177` assigns `$090A` to Eight16 (basic
arithmetic, comparisons, conversions) and `$0B0A` to Elems816 (transcendental and
elementary functions). `rt.s` routes `~Sin` (`:4833`), `~Cos`, `~Exp`, `~Ln` and `~Arctan`
to `LDX #$0B0A`, and `~Sqrt` (`:4913`) plus every arithmetic and conversion call to
`LDX #$090A`. Correct.

**Committed opwords.** `docs/api/toolbox/SANE.md:181-185` gives the opword layout: bits 0-4
operation, bits 5-6 source format, bits 7-8 destination format. The committed values are
consistent with that and with the format table at `:190-195`:

| Opword | Site | Meaning |
|--------|------|---------|
| `$0000` | `rt.s:3892` | `FOADD`, Extended |
| `$0002` | `:3953`, `:4165` | `FOSUB`, Extended |
| `$0004` | `:4012` | `FOMUL`, Extended |
| `$0006` | `:4071` | `FODIV`, Extended |
| `$0012` | `:4912` | `FOSQRT` |
| `$0016` | `:4273`, `:4374`, `:4481` | `FOTTI` (truncate to integer) |
| `$008E` | `:4225` | `FOZ2X` + Integer (`4<<5 = $80`) |
| `$0090` | `:4281`, `:4787` | `FOX2Z` + Integer |
| `$00AE` | `:4329` | `FOZ2X` + LongInt (`5<<5 = $A0`) |
| `$00B0` | `:4382` | `FOX2Z` + LongInt |
| `$006E` | `:4436` | `FOZ2X` + Comp (`3<<5 = $60`) |
| `$0070` | `:4489` | `FOX2Z` + Comp |
| `$002E` | `:4682` | `FOZ2X` + Double (`1<<5 = $20`) |
| `$0030` | `:4730` | `FOX2Z` + Double |

The `FOZ2X`/`FOX2Z` base values are `$000E` and `$0010`; the format code is added shifted
left 5. Every row above is internally consistent with **Extended = 0**.

> **Superseded 2026-10-22 (ledger LOOPA-01).** Internal consistency was the problem: the
> layout above came from a wrong `SANE.md`, and every row is wrong on the real SANE.
> Apple's `Eight16` (`GSToolbox/SANE/sane.asm`) reads the format from **bits 8-10** and
> never reads bits 5-7; ORCA's `E16.SANE` gives `FFDBL $100`, `FFSGL $200`, `FFLNG $300`,
> `FFINT $400`, `FFCOMP $500` (LongInt 3, Comp 5 -- swapped relative to the table). Every
> conversion therefore ran as Extended, and `(int)337.0` came back 0 in a GS/OS-launched
> program. The ELEMS816 codes for `~Sin`/`~Cos`/`~Arctan` were also one slot off
> (`elems.asm` `ELEMSTAB`: ATANX `$18`, SINX `$1A`, COSX `$1C`). The runtime now uses
> `$040E/$0410`, `$030E/$0310`, `$050E/$0510`, `$020E/$0210`, `$010E/$0110` and
> `$001A/$001C/$0018`; the simulator model and `rt_sane_format_codes` decode Apple's encoding.

### What is wrong — RT-01

`stdlib/runtime/rt.s:4519` asserts:

> `SANE format codes: Single=0, Double=1, Extended=2, Comp=3, Integer=4, LongInt=5.`

`docs/api/toolbox/SANE.md:190-195` says the opposite for the first three: **0 Extended,
1 Double, 2 Single, 3 Comp**. The committed conversions in the same file agree with the
reference, not with the comment — `Comp=3`, `Integer=4`, `LongInt=5` are an ordering only
consistent with `Extended=0`.

The two uncommitted conversions are therefore encoded wrong:

| Site | Present | Meaning as written | Correct |
|------|---------|--------------------|---------|
| `rt.s:4574` (`~S2X`) | `PEA $000E` | `FOZ2X` + **Extended** | `PEA $004E` (`2<<5 = $40`) |
| `rt.s:4628` (`~X2S`) | `PEA $0010` | `FOX2Z` + **Extended** | `PEA $0050` |

Consequence: `~S2X` makes SANE read 10 bytes from a 4-byte source; `~X2S` makes it write
10 bytes into the 4-byte `_sgl` (`rt.s:4648`), which is the last storage in its segment, so
the 6-byte overrun lands in whatever the linker placed next. This is the root cause of the
`float_const_store` xfail carried by the value harness.

The neighbouring `~D2X` / `~X2D` (`$002E` / `$0030`) are correct and are the model.

**This document does not change those operands.** The two lines carry a comment naming the
correct value; the fix is tracked as **RT-01**.

### Startup — RT-04

`crt0.s:88-101` is:

```
        LDX #$020A
        JSL $E10000
```

with nothing pushed. `docs/api/toolbox/SANE.md:291-297` gives SANEStartUp's input as a
user-ID word and a direct-page address word. With no parameters pushed, the tool reaches
under the return address and consumes the launcher's stack as its parameters, removing
them — so SANE receives a garbage direct page *and* the stack is permanently unbalanced
for the life of the program. There is no Memory Manager allocation for SANE's direct page
anywhere in `crt0.s`.

`TextStartUp` (`crt0.s:82-85`) genuinely takes no parameters in this usage and is not
affected.

### Transcendental and `~Round` conventions — RT-03

**Actual behaviour.** `~Sin` (`rt.s:4819-4847`), `~Cos` (`:4859`), `~Sqrt` (`:4899`),
`~Exp` (`:4939`), `~Ln` (`:4979`) and `~Arctan` (`:5019`) all do the same thing:

1. copy the 10-byte operand from `4,S`…`12,S` into `_dst` (`:4820-4829`);
2. push `PEA $0000 / PER _dst`, the opword, and the tool number, and `JSL $E10000`;
3. copy `_dst` back to `4,S`…`12,S` (`:4835-4844`);
4. `RTL` with **no stack adjustment at all**.

So: `=> S`, `args 10`, `SP +0`, and the result *is* the argument slot. Nothing is returned
in `A`.

`~Round` (`:4771-4806`) is different: it stores a 2-byte integer at `12,S` (`:4792`),
slides the return address up 8 (`:4793-4798`), and adds 8 to `SP` (`:4799-4802`). So:
`=> S`, `args 10`, `SP +8`, `result 2 bytes`.

**What the compilers do.** `apps/pciigs/src/sema.c:768-793` calls all six transcendentals
as `cg_emit_call(name, 10, CG_TYPE_EXTENDED)`; `apps/cciigs/src/sema.c:787-798` maps
`sin`/`cos`/`sqrt`/`exp`/`log`/`atan` to the same routines. `cg_emit_call` produces
`PC_CUP`, whose non-void arm (`libs/libcg/src/gen.c:1585-1592`) emits
`TAY / TSC / CLC / ADC #$000A / TCS / TYA / PHA` — discarding the 10-byte result and
pushing two bytes of `A`. `~Round` fails in the other direction: `sema.c:761` (Pascal) and
`sema.c:836` (C) call it with `q=10, CG_TYPE_LONG`, so the caller pops another 10 after the
callee already popped 8, and the stack finishes 8 bytes high.

**Which side should change, and why: the compiler.** A 10-byte extended result has no
register to return in. "The result replaces the argument in place, and the callee cleans
nothing" is the only workable convention for a 10-byte value, and it is already what
`~FADD`/`~FSUB`/`~FMUL`/`~FDIV` use for their result slot (`rt.s:3896-3905`). libcg needs a
stack-operation call form (`q=0`, no return-value push) for the six transcendentals, and
`~Round` should be emitted the way `~FTOI` and `~FTOL` already are — bare `cg_emit_jsl`
with the result consumed from the stack.

---

## 8. Arithmetic edge cases

### Shift counts are masked, not saturated

| Routine | Mask | `rt.s` line |
|---------|------|-------------|
| `~SHL16`, `~LSHR16`, `~ASHR16` | `AND #$000F` | `:397`, `:424`, `:451` |
| `~SHL32`, `~LSHR32`, `~ASHR32` | `AND #$001F` | `:1185`, `:1224`, `:1263` |
| `~SHL64`, `~LSHR64`, `~ASHR64` | `AND #$003F` | `:3696`, `:3750`, `:3803` |

So `x << 16` on a 16-bit value computes `x << 0`, and `x << 32` on a 32-bit value computes
`x << 0` — the shift count wraps rather than producing zero. C leaves an out-of-range shift
undefined, so this is legal there. **Pascal's semantics do not permit it**, and `pciigs`
adds no guard.

### Integer division by zero returns all ones, silently — RT-06

Every divide and modulus uses a restoring-division loop. With a zero divisor the trial
subtraction always succeeds, so the quotient fills with ones. `~UDIV16`
(`rt.s:318-350`) is the smallest instance: `_work+2` (the divisor) is zero, `SBC _work+2`
never borrows, `BCC _dskip` is never taken, and `ROL _work+4` shifts in a set carry
sixteen times.

Measured: `100u / 0u` → `$FFFF`; the 64-bit form → `$FFFFFFFFFFFFFFFF`. Affected:
`~DIV16` `:183`, `~MOD16` `:258`, `~UDIV16` `:318`, `~UMOD16` `:358`, `~DIV32` `:866`,
`~UDIV32` `:970`, `~MOD32` `:1029`, `~UMOD32` `:1116`, `~DIV64` `:3205`, `~UDIV64` `:3367`,
`~MOD64` `:3462`, `~UMOD64` `:3596`.

No error is raised and `~IOError` is not set. C permits a garbage value; Pascal requires a
runtime error. A silent all-ones satisfies neither.

---

## 9. Symbols and linkage

### `~HALT` is defined twice — RT-07 / ASM-05

`stdlib/runtime/rt.s:2277` and `:6567` both open a segment named `~HALT`.

**What actually ships.** `dumpiigs` on the assembled object:

```
$ dumpiigs build/stdlib/rt.omf
segment 48   bytecnt=61  dispdata=60  name="~HALT"
  +000060  $00 END
segment 127  bytecnt=94  dispdata=60  name="~HALT"
  +000060  $14 CONST       len=20
  +000081  $E6 GLOBAL      sym=~HALT type=$4E priv=0 val=$000000
  +000093  $00 END
```

The first segment contributes **zero body bytes and no `GLOBAL` export**. The second
contributes the 20-byte body and the sole `~HALT` global. **The second definition wins.**

**The assembler's warning names the wrong one:**

```
warning: MULTIDEF '~HALT' first-def rt.s:2277 val=$000000 ; redef rt.s:6567 …
         (first-flags=$805; value FROZEN at first-def)
```

The symbol value freezes at the *first* definition while the *second* body is what ships.
A reader following the warning goes to the definition that contributes nothing.

**Currently benign by coincidence.** The two bodies are byte-identical — both are
`JSL $E100A8` / `DC I2'$2029'` / `DC I4'<qparms>'` / `BRK $FF` plus an 8-byte parameter
block — 4+2+4+2+8 = 20 bytes, matching the `CONST len=20` above. Any edit to one and not the other silently changes program
behaviour with no diagnostic. Both definitions now carry a cross-reference comment.

### `~RETBUF` is a static buffer with an unenforced size

`rt.s:6600-6602` is `DS 256` inside a segment named `~RETBUF`, pulled in by the linker only
when referenced. `apps/pciigs/src/sema.c:135` declares `#define PC_RETBUF_SIZE 256` with the
comment "Must match the `DS` size of the ~RETBUF segment in stdlib/runtime/rt.s". **Nothing
enforces the match** — no assertion, no generated header, no test. A change to either side
alone produces a silent buffer overrun.

Being static, it also **aliases**: `sema.c:2653-2661` copies a >4-byte record result into
`~RETBUF` in the callee's epilogue and returns its address. Two record-returning calls live
at once — `f(g(x))`, or a recursive record-returning function — and the inner call's result
overwrites the outer's.

### `~COPY` returns a static buffer

Same hazard, smaller blast radius: `rt.s:5540` returns `#_buf`, the 256-byte `DS` at
`:5548`. See [§6](#6-static-state-reentrancy-and-interrupts).

---

## 10. Routine table

`args` and `SP` are as defined in [§1](#1-notation). All line numbers are
`stdlib/runtime/rt.s`.

### `=> S` — stack return, callee cleans

| Routines | Lines | args | SP | Result |
|----------|-------|------|----|--------|
| `~MUL16` `~UMUL16` `~DIV16` `~MOD16` `~UDIV16` `~UMOD16` `~SHL16` `~LSHR16` `~ASHR16` | `:112` `:147` `:183` `:258` `:318` `:358` `:395` `:422` `:449` | 4 | +2 | 2 bytes |
| `~ADD32` `~SUB32` `~AND32` `~OR32` `~XOR32` `~MUL32` `~UMUL32` `~DIV32` `~UDIV32` `~MOD32` `~UMOD32` | `:477` `:502` `:544` `:567` `:590` `:726` `:816` `:866` `:970` `:1029` `:1116` | 8 | +4 | 4 bytes |
| `~SHL32` `~LSHR32` `~ASHR32` (count is a full 32-bit long) | `:1176` `:1220` `:1259` | 8 | +4 | 4 bytes |
| `~NEG32` `~NOT32` | `:528` `:613` | 4 | +0 | 4 bytes, in place |
| `~CMP32` `~CMPU32` | `:638` `:693` | 8 | +6 | 2 bytes, `-1`/`0`/`+1` |
| `~ADD64` `~SUB64` `~AND64` `~OR64` `~XOR64` `~MUL64` `~UMUL64` `~DIV64` `~UDIV64` `~MOD64` `~UMOD64` | `:2676` `:2709` `:2764` `:2795` `:2826` `:2989` `:3129` `:3205` `:3367` `:3462` `:3596` | 16 | +8 | 8 bytes |
| `~SHL64` `~LSHR64` `~ASHR64` (count is a full 64-bit long long) | `:3688` `:3746` `:3799` | 16 | +8 | 8 bytes |
| `~NEG64` `~NOT64` | `:2742` `:2857` | 8 | +0 | 8 bytes, in place |
| `~CMP64` `~CMPU64` | `:2884` `:2947` | 16 | +14 | 2 bytes, `-1`/`0`/`+1` |
| `~FADD` `~FSUB` `~FMUL` `~FDIV` | `:3864` `:3928` `:3987` `:4046` | 20 | +10 | 10 bytes |
| `~FNEG` `~FABS` | `:4105` `:4119` | 10 | +0 | 10 bytes, in place |
| `~FCMP` | `:4139` | 20 | +18 | 2 bytes, `-1`/`0`/`+1` |
| `~ITOF` | `:4205` | 2 | **−8** | 10 bytes |
| `~LTOF` `~S2X` | `:4308` `:4548` | 4 | **−6** | 10 bytes |
| `~QTOF` `~D2X` | `:4411` `:4657` | 8 | **−2** | 10 bytes |
| `~FTOI` | `:4258` | 10 | +8 | 2 bytes |
| `~FTOL` `~X2S` | `:4360` `:4606` | 10 | +6 | 4 bytes |
| `~FTOQ` `~X2D` | `:4467` `:4714` | 10 | +2 | 8 bytes |
| `~Round` | `:4771` | 10 | +8 | 2 bytes — **compiler calls it as `=> A`, RT-03** |
| `~Sin` `~Cos` `~Sqrt` `~Exp` `~Ln` `~Arctan` | `:4819` `:4859` `:4899` `:4939` `:4979` `:5019` | 10 | +0 | 10 bytes, in place — **compiler calls them as `=> A`, RT-03** |
| `~BLKMOV` | `:1298` | 10 | +10 | none |
| `~CALLIND` | `:1368` | 4 | +4 | tail-transfers to the pointer; the target's own args sit below |

### `=> A` — register return, caller cleans

| Routine | Line | args | Result in `A` |
|---------|------|------|----------------|
| `~OutputChar` | `:1443` | 0 | none — char passed **in `A`**; internal helper, not a `PC_CUP` target |
| `~InputChar` | `:1507` | 0 | character (word, high byte zero); `$000D` on error or EOF |
| `~WriteChar` | `:1564` | 2 | none |
| `~WriteLn` | `:1577` | 0 | none |
| `~WriteInt` | `:1589` | 2 | none |
| `~WriteLong` | `:1658` | 4 | none |
| `~WriteString` | `:1742` | 4 | none |
| `~WriteBool` | `:1781` | 2 | none |
| `~WriteReal` | `:1840` | 10 | none — emits the literal `<real:unimpl>`; deliberate, gated by `check_rt_writereal_new.cmake` |
| `~ReadChar` | `:1893` | 4 | none |
| `~ReadInt` | `:1930` | 4 | none |
| `~ReadLong` | `:2006` | 4 | none |
| `~ReadString` | `:2111` | 4 | none |
| `~ReadLn` | `:2147` | 0 | none |
| `~NEW` | `:2167` | 2 | `A` = pointer low word, `X` = bank; `A=0, X=0` on failure |
| `~DISPOSE` | `:2225` | 4 | none |
| `~HALT` | `:2277` / `:6567` | 0 | does not return |
| `~SCMP` | `:2306` | 8 | `-1` / `0` / `+1` |
| `~SETUNION` `~SETINTER` `~SETDIFF` | `:2392` `:2426` `:2459` | 8 | none — `a` modified in place |
| `~SETEQ` `~SETSUBSET` `~SETSUPSET` | `:2492` `:2577` `:2619` | 8 | `1` / `0` |
| `~SETIN` | `:2530` | 6 | `1` / `0` |
| `~malloc` | `:5065` | 2 | `A` = pointer low word, `X` = bank; `A=0, X=0` on failure |
| `~free` | `:5121` | 4 | none |
| `~exit` | `:5165` | 2 | does not return |
| `~strlen` | `:5197` | 4 | length (word) |
| `~strcmp` | `:5226` | 8 | signed word |
| `~strcpy` | `:5272` | 8 | `A`/`X` = `dst` |
| `~memcpy` | `:5309` | 10 | `A`/`X` = `dst` |
| `~memset` | `:5348` | 8 | `A`/`X` = `dst` |
| `~CONCAT` | `:5388` | 8 | none — `dst` modified in place |
| `~COPY` | `:5460` | 8 | `A`/`X` = address of a **static** 256-byte buffer |
| `~POS` | `:5560` | 8 | 1-based index, or `0` |
| `~INSERT` | `:5659` | 10 | none |
| `~DELETE` | `:5765` | 8 | none |
| `~MOVELEFT` `~MOVERIGHT` | `:5858` `:5895` | 10 | none |
| `~FILLCHAR` | `:5935` | 8 | none |
| `~RANDOM` | `:5981` | 0 | `0`…`32767` |
| `~RANDOMIZE` | `:6002` | 0 | none |
| `~FSetOutput` | `:6025` | 4 | none |
| `~FResetIO` | `:6040` | 0 | none |
| `~ASSIGN` | `:6076` | 8 | none |
| `~RESET` `~REWRITE` `~CLOSE` | `:6171` `:6256` `:6347` | 4 | none |
| `~FEOF` `~FEOLN` | `:6405` `:6477` | 4 | `1` / `0` |
| `~IORESULT` | `:6543` | 0 | last error code; the global is cleared as a side effect |

### Data-only segments

`~IOFile` (`:1405`, 4 bytes), `~IOError` (`:1414`, 2 bytes), `~RandSeed` (`:5970`, 2 bytes),
`~RETBUF` (`:6600`, 256 bytes).

### Conventions that could not be determined

None. All 124 code segments in `rt.s` and all 20 in `rt_fixed.s` were classified from the
instruction sequence: the presence or absence of a return-address slide plus an `SP`
adjustment before the terminal `RTL` decides the family, and the highest `n,S` operand
bounds the argument extent. The two are consistent in every case.

`~OutputChar` and `~InputChar` are the only entries whose classification is partly by
context rather than by stack shape: they take no stack arguments at all (`~OutputChar`
receives its character in `A`), so `args 0 · SP +0` is compatible with both families. They
are recorded as `=> A` because that is how the rest of the runtime calls them
(`rt.s:1566`, `:1579`, `:1638`, `:1843`) and because `~InputChar` returns in `A`.

---

## 11. `rt_fixed.s` divergences

`rt_fixed.s` is the `-ffixed` drop-in: it shadows the SANE names so float code generation
retargets to 16.16 fixed point with no change to the generated code (`rt_fixed.s:1-19`,
plus the calling-convention block at `:20-62`). It must therefore match `rt.s`'s ABI
exactly. It does for every symbol it defines, with **one exception** — and it does not
define all of them:

| Routine | `rt.s` | `rt_fixed.s` |
|---------|--------|--------------|
| `~Round` | args 10, `SP +8`, **2-byte** result (`rt.s:4771-4803`) | args 10, `SP +6`, **4-byte** result (`rt_fixed.s:1615-1652`) |

The two are not interchangeable: swapping the runtimes changes both the result width and
the stack delta at every `round()` site. `apps/pciigs/src/sema.c:761` and
`apps/cciigs/src/sema.c:836` both declare the call as `CG_TYPE_LONG`, which matches
`rt_fixed.s` and not `rt.s`. Recorded here as an observation; it is a facet of **RT-03**
and is not separately ledgered.

Everything else matches: `~FADD`/`~FSUB`/`~FMUL`/`~FDIV` are args 20, `SP +10`;
`~FNEG`/`~FABS` args 10, `SP +0`; `~FCMP` args 20, `SP +18`; `~ITOF` `SP −8`;
`~FTOI` `SP +8`; `~LTOF` `SP −6`; `~FTOL` `SP +6`; `~QTOF` `SP −2`; `~FTOQ` `SP +2`; and
the six transcendentals are args 10, `SP +0`, result in place.

`rt_fixed.s` provides no `~S2X`/`~X2S`/`~D2X`/`~X2D`, so a `-ffixed` program that stores
through a `float` or `double` *variable* has no conversion routine to link against.

---

## Open defects

The behaviours described above that are expected to change. IDs refer to
the maintainer audit ledger in the private development repository.

| ID | Section | Summary |
|----|---------|---------|
| **RT-01** | [§7](#what-is-wrong--rt-01) | `~S2X`/`~X2S` pass SANE format code `0` (Extended) where `2` (Single) is meant; `$000E`→`$004E`, `$0010`→`$0050`. Root cause of the `float_const_store` xfail. |
| **RT-02** | [§4](#twelve-routines-that-get-this-wrong--rt-02) | Twelve routines dereference a direct-page-truncated pointer. |
| **RT-03** | [§7](#transcendental-and-round-conventions--rt-03) | The six transcendentals and `~Round` use `=> S`; libcg calls all seven as `=> A`. The compiler is the side to change. |
| **RT-04** | [§5](#5-bank-0-residency), [§7](#startup--rt-04) | `crt0.s` calls SANEStartUp with no parameters and establishes no data bank; bank-`$00` residency is an unstated requirement. |
| **RT-05** | — | "Record the runtime ABI." This document. Its remaining half is the source-side annotation, applied in the same pass. |
| **RT-06** | [§8](#integer-division-by-zero-returns-all-ones-silently--rt-06) | Integer division by zero returns all ones with no diagnostic. |
| **RT-07** | [§9](#halt-is-defined-twice--rt-07--asm-05) | `~HALT` is defined twice in `rt.s`; the runtime-source half of ASM-05. |
| **RT-08** | — | `~DISPOSE` (`rt.s:2225`) lacks the NULL check and carry check that `~free` (`:5121`) has, so `dispose(nil)` hands a null handle to `DisposeHandle` invisibly. |
| **CG-01** | [§3](#the-defect-this-enables--cg-01) | Signed 32/64-bit and float comparisons invert on high-word overflow because gen.c applies a `V`-based correction to a value `PLA` did not define `V` for. |
| **ASM-02** | [§4](#twelve-routines-that-get-this-wrong--rt-02) | `[expr]` on a symbol outside the direct page is silently truncated to a one-byte DP operand. The mechanism behind RT-02. |
| **ASM-05** | [§9](#halt-is-defined-twice--rt-07--asm-05) | Two segments with one name: the first body is discarded and the MULTIDEF warning names the wrong definition. |

**RT-05** and **RT-07** are referenced by other rows in the 2026-08-28 ledger
(`:120`, `:244`, `:1380`, `:1398`, `:2228`) but do not yet carry standalone `###` entries
there. Recorded here so the reference resolves.

---

## Cross-references

- `stdlib/runtime/rt.s` — the runtime; per-routine `ABI` headers use the notation in [§1](#1-notation).
- `stdlib/runtime/rt_fixed.s` — the `-ffixed` drop-in; same ABI, one divergence ([§11](#11-rt_fixeds-divergences)).
- `stdlib/runtime/crt0.s` — startup; establishes CPU mode ([§2](#2-machine-state)).
- `libs/libcg/src/gen.c` — `PC_ENT` prologue `:238-249`, comparisons `:1168-1271`, `PC_CUP` `:1554-1608`.
- `libs/libcg/include/libcg_types.h:84-103` — the compiler's direct-page reservation.
- `docs/api/toolbox/SANE.md` — opword layout `:181-186`, format codes `:190-195`, tool sets `:175-177`, SANEStartUp `:291-297`, `dest = dest op src` `:301-310`.
- `docs/api/toolbox/MEMORY_MANAGER.md` — NewHandle `$0902` `:399-406`, DisposeHandle `$1002` `:530-537`.
- `docs/api/toolbox/TEXT_TOOLS.md` — TextStartup `$020C` `:182`, WriteChar `$180C` `:222`, ReadChar `$220C` `:237`.
- `docs/api/gsos/OS/SCM/SCM.md:125-147` — GS/OS call numbers used by the file layer: OPEN `$2010`, READ `$2012`, WRITE `$2013`, CLOSE `$2014`, SET_MARK `$2016`, GET_MARK `$2017`, SET_EOF `$2018`, GET_EOF `$2019`, QUIT `$2029`.
- [`docs/SHARED_FOUNDATION.md`](../SHARED_FOUNDATION.md) — why this contract must stay general across consumers.
