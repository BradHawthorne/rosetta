# Block-copy curation evidence, 2026-10-16

Decision: **IMPROVABLE**, with an experimental specialized implementation
retained in the fork companion. The compact library reference remains unchanged
in emitted instructions. Historical prevalence and a hardware instruction's
nominal cost do not prove this macro optimal.

The genuine reference includes `blockmove.macros.asm` and invokes
`_BlockMoveBytes $20,$22,N`. The owned candidate unrolls four byte copies per
loop and specializes the tail. Its generator and retained contract/artifact
join live in gssquared-fork's `tools/a2rail/cidarpilot.py` and
`Docs/CIDAR_EXPERIMENTS.md`. The fork's mirrored execution report is
`Docs/reports/gssquared-cidar-pilot-20261016/README.md`.

The contract is intentionally narrower than a general memmove: count 1..255,
8-bit A/index, disjoint bank-zero RAM, ascending copies, preserved source,
pointers, guards, X and SP; A/Y/status may change. Independent host-generated
bytes define outputs. CPU write windows cover bank zero and permit only the
destination. Count boundaries 1, 3, 4, 5, 16, 63, 64, 255 and two source
placements produce 32 comparisons across IIe and IIgs. No original ABM binary
is joined here; its provenance remains curator-reported recovery lineage.

| Aligned count | Reference CPU cycles | Candidate CPU cycles | Image bytes, reference/candidate |
| --- | --- | --- | --- |
| 1 | 19 | 15 | 12 / 8 |
| 4 | 73 | 58 | 12 / 27 |
| 64 | 1153 | 913 | 12 / 27 |
| 255 | 4591 | 3631 | 12 / 42 |

Images include the same unexecuted one-byte stop sentinel. CPU cost, native
master/video intervals and image bytes are separate metrics. The full evidence
retains per-PC costs and CPU write sites. It rejects incorrect outputs,
clobbered preserved registers, extra writes and capped traces. Armed/unarmed
controls preserve guest bytes and CPU cycles on both platforms.

The one-byte case refutes the old universal optimality wording. For larger
counts, compact reference and faster specialization remain useful tradeoffs.
The candidate is **not promoted into the library**: no affected caller is
rewritten, and bank/overlap/interrupt/ABI compositions and physical hardware
still need their own witnesses. These finite observations establish neither a
global floor nor ceiling. Broader observations/curation can extend this scoped
record rather than replacing it with an unqualified ranking.

The native MVN/MVP comments also needed correction. Their instruction bank
operands are fixed; a larger linear-bank operation needs orchestration. The
library ABI requires native mode with 16-bit registers, although those opcodes
also operate in emulation mode with restricted addressing. DBR changes to the
destination bank. These architectural facts are documented in the
[WDC W65C816S datasheet](https://www.westerndesigncenter.com/wdc/documentation/w65c816s.pdf),
sections 3.5.9, 7.8 and 7.18. They are not new hardware measurements from this
pilot, and nominal instruction cost does not include setup or machine effects.
