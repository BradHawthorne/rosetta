# Public stdlib primitive spec format

These are owned, **GS/OS-compatible** primitive specs for the public Rosetta app-dev library
(`stdlib/primitives/`). Each is re-authored from *understanding* classic GS/OS 6.0.1 driver/toolbox
idioms — never byte-copied (the owned-redrawn rail). They run on **stock GS/OS on a real IIgs**;
nothing here requires any non-stock or non-standard hardware. Where a primitive later gains an
A2Fusion-accelerated variant, that variant is an **optional enhancement** — the baseline defined
here always runs, unchanged, on an unmodified IIgs; the card is never a requirement of the base.

## Layout
Specs are `*.spec.md` files grouped by domain. A few domains also ship owned `*.macros.asm`
companions, all aggregated by the top-level `primitives.macros.asm` master include.

```
primitives/
├─ FORMAT.md                 # this file — the spec-format contract
├─ primitives.macros.asm     # master macro include (pulls in each domain's *.macros.asm)
├─ graphics/                 # QuickDraw / blit / cursor / screen idioms
├─ hi/                       # human-interface: Window/Control/Menu/Dialog/List/TextEdit idioms
├─ io/                       # driver & hardware I/O: GS/OS drivers, FSTs, SmartPort, SCSI, ADB, AppleTalk
├─ loader/                   # OMF / boot / ExpressLoad / decompression idioms
├─ math/                     # SANE-style float, 16.16 fixed, RNG, codec math
├─ patch/                    # live runtime-patch idioms
├─ system/                   # memory mgmt, dispatch, toolbox glue, OS-service idioms
└─ tests/test_primitives.s   # assemble + double-expansion harness (asmiigs; PASS = exit 0)
```

Only `io/`, `loader/`, `math/`, and `system/` currently ship `*.macros.asm` companions;
the other domains are spec-only so far. `_staging/` holds work-in-progress source-recovery
candidates and is **not** part of the shipped format.

The test harness proves each owned macro **assembles clean and expands at least twice**
(collision-free macro-local labels). Behavioral correctness of an idiom is *argued* in its
`EVIDENCE`/`PROVENANCE`, not executed by the harness.

## Canonical sections
A spec opens with the title line, a `TAGS: {level, form}  DOMAIN: <domain>/` line, and the
`OWNED — NO APPLE CODE COPIED` assertion, then the body sections below. The `ALGORITHM` and
`DATA MODEL` are **re-stated in our own words** (owned redraw), not copied Apple text; "kept"
means the section is carried through the genericization pass unchanged from the owned
source-recovery draft.

| Section          | Origin | Notes                                                        |
|------------------|--------|--------------------------------------------------------------|
| `ROLE`           | owned  | one-line thesis of the idiom (newer specs)                   |
| `ALGORITHM`      | kept   | language-neutral behavior of the classic idiom               |
| `DATA MODEL`     | kept   | structures / registers / offsets (facts, re-stated)          |
| `INVARIANTS`     | kept   | the load-bearing rules                                       |
| `IMPROVEMENT`    | owned  | enhancements beyond the base idiom (often `none`)            |
| `EVIDENCE`       | kept   | the recognition signal in the recovered corpus              |
| `PROVENANCE`     | kept   | classic-source credit (see KEEP)                             |
| `SIGNATURE`      | owned  | re-stated API surface (some specs)                          |
| `IMPL (LAYER 2)` | owned  | the re-authored macros/code; may read `ON DEMAND` (spec-only-first) |

`ROLE`, `IMPROVEMENT`, `SIGNATURE`, and `IMPL` are owned-authored additions and are not present
in every spec; the `ALGORITHM`/`DATA MODEL`/`INVARIANTS`/`EVIDENCE`/`PROVENANCE` core is the kept body.

## KEEP (carried through from the owned source-recovery draft, edited only per the rules below)
- Title line, `TAGS`/`DOMAIN`
- The "OWNED — NO APPLE CODE COPIED" assertion
- `ALGORITHM`, `DATA MODEL`, `INVARIANTS`, `EVIDENCE`
- `PROVENANCE` — **retain** the classic-source credit (Apple engineers, driver file, dates, "(c) Apple …").
  Attribution is honored, **not** a license claim (historical-preservation / owned-redrawn posture). Do NOT
  strip the Apple credit; do NOT add any "based on <toolchain>" derivation line.
- `IMPL (LAYER 2)` — the owned macros / re-authored code.

## CHANGE
1. **Non-standard-hardware mentions → generic.** Any non-stock / non-standard hardware positioning aside is
   reframed to a generic, stock-hardware description of the *same* classic idiom. Remove all
   "this is the non-standard-hardware ancestor" framing. NB: genuine **period** cards named in the source
   (Slinky RAM card, NuMustang/FDHD, SCSI card) are stock IIgs hardware and **stay** — only the
   non-standard-hardware asides are reframed.
   - Exemplar (`io/linear_addr_window.spec.md` PROVENANCE; sibling = `io/glu_register_port.spec.md`):
     - before: "… the FLAT-LINEAR pole of the io/ HW-register-port family … **DIRECTLY a non-standard-hardware address-window
       ancestor**: a 24-bit linear address latch + a single auto-increment data port."
     - after: "… the FLAT-LINEAR pole of the io/ HW-register-port family (sibling of the register-file
       glu_register_port): a 24-bit linear address latch + a single auto-increment data port — the
       canonical linear auto-increment address window (e.g. on a period RAM card)."
2. **Application-integration overlay block → drop.** Any trailing overlay section carrying
   role/contract/oracle bookkeeping that is internal to a specific *consuming application* is not part
   of the reusable primitive and is removed.

## Gate
The published spec file must contain **no** non-standard-hardware reliance and **no** application-internal
integration metadata, while losing none of the reusable spec/impl/provenance. If a primitive genuinely
*requires* non-standard hardware (not merely mentions it), it is a hold-back, not a genericize — flag it,
don't write it.
