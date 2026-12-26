# OMF address conventions in Rosetta

**Status:** normative. Ledger **LNK-01** closed on this decision.

This document exists because the ambiguity *was* the defect. Two places in the
toolchain computed the same address, one of them added a segment origin the other
had already added, and each was internally reasonable. Neither was written down,
so neither could be called wrong. This file makes one of them wrong.

## The rule

> **Every address an OMF object file carries about its own contents is relative to
> the start of the segment that contains it. The origin lives in exactly one
> place: the segment header's `ORG` field.**

Concretely, for a segment whose header says `ORG = $1000`, holding a label
`ofunc` at the segment's first byte:

| field | value | why |
|---|---|---|
| segment header `ORG` | `$001000` | the one and only statement of where this segment loads |
| `cRELOC` / `RELOC` `OFFSET` | `$0000` | byte position of the patch site within the segment body |
| `cRELOC` / `RELOC` `OPERAND` | `$0000` | address of `ofunc` **within the segment** |
| `GLOBAL` value for `ofunc` | `$000000` | same |
| `cINTERSEG` / `INTERSEG` `OPERAND` | offset within the **target** segment | not the referring one |

The consumer — `linkiigs` when the object is linked, the GS/OS System Loader when
it is not — adds the segment's actual load address. `linkiigs` does this at
`apps/linkiigs/src/linker.c` in `process_relocations()`
(`target_addr = seg_addr + reloc->value`) and in `assign_addresses()`
(`sym->value += iseg->assigned_addr`). Both are correct **given this rule** and
neither should subtract anything.

## What is not rebased

- **Absolute symbols.** A `GEQU $00C030` is not an address in any segment. It has
  no `segment` (asmiigs assigns one only for relocatable expressions —
  `apps/asmiigs/src/dir_symbol.c:81`) and is exported verbatim.
- **Zero-`ORG` segments.** The entire relocatable corpus. Subtracting zero is a
  no-op, and objects assembled from zero-`ORG` sources are byte-identical across
  this change — which is how the change was checked.
- **`tempOrg` regions.** ORCA `tempOrg` deliberately leaves OMF `ORG` at zero and
  drives its own logical base (`codegen_reloc_cursor()` in
  `apps/asmiigs/src/codegen.c`). There is no origin in the header to subtract, and
  the same-segment `cRELOC` path is skipped for it in any case.

## Why the origin is removed in asmiigs rather than added-back in linkiigs

Both would fix the linked path. Only one fixes the direct-load path.

An asmiigs object is a valid OMF load file: the header carries `ORG`, and the
System Loader will apply the relocations itself with no linker involved. If the
operands stay ORG-absolute and `linkiigs` compensates by subtracting `seg->org`,
then every object that is *loaded* rather than *linked* is still wrong, and the
compensation has to be duplicated into every future consumer. Removing it at the
source leaves one rule for all of them.

It is also the reading the format already forced on half of each record. The
`OFFSET` field was made segment-relative when a `$D000` header PROC recorded its
fixups `$D000` bytes into a much shorter segment body. The `OPERAND` field was
left alone. A single `cRELOC` therefore carried two coordinate systems:

    cRELOC size=4 shift=0 off=$0003 val=$1000     <- offset seg-relative, value ORG-absolute

and linking it produced `off=$1003 val=$2000` for a label that lives at `$1000`.

## How this survived

No registered test assembled a segment with a non-zero `ORG`. The relocatable
corpus is entirely `ORG`-less, so both conventions agree on every byte of it, and
a test built from either understanding passes. `linkiigs_org_relocation`
(`apps/linkiigs/tests/test_org_relocation.py`) is the first test that distinguishes
them; it asserts the object-level values, the linked result, and the two
non-rebased cases above, so an over-correction fails it as loudly as the original
defect.
