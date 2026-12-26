# prim.graphics.white_run_skip_scan — CANONICAL SPEC

**CANONICAL PRIMITIVE:** `prim.graphics.white_run_skip_scan`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `graphics/`

> MODE-S owned-redrawn distillation (GS/OS 6.0.1). No Apple code copied.

## ALGORITHM
Two accelerations, each enabled only after a runtime probe of the color table: (1) WHITE-WORD SKIP (Pwht): if a pure-white color-table entry exists, build a 'white model' word (what 2 source bytes of all-white pixels look like), then in the byte loop compare each source word against the model; on a match, advance lineoffset by Pwht_lbinc (the linebuffer bytes one source word would have produced) and skip - jumping over large white areas (even between non-white) without per-pixel work. On the first non-white word, compute how many pixels were skipped, decrement horPcount, and drop into the per-pixel path. (2) STD-B/W 640 FAST PATH (Pbw6): if pure black AND pure white are in their standard color-table slots, handle a 640-mode byte's 4 pixels with direct compares (all-white -> skip+no-dirty; all-black -> set bit; mixed -> fall to general). Both gate on a one-time table scan at band start.

## DATA MODEL
Pwht_model: the stuffed-operand white-pattern word. Pwht_lbinc: linebuffer-index increment per source word (= hScaling x {3|1 LQ/IW} x 8 for 320/640). Pwht_enabl/Pbw6_enabl: runtime enable flags. horPcount: the horizontal pixel countdown kept coherent across skips.

## INVARIANTS
- The white/bw fast paths are ENABLED only after a runtime color-table probe finds pure white (and pure black for Pbw6) in the expected slots - never assumed.
- A skip advances BOTH the source index AND lineoffset by the exact equivalent the per-pixel path would have - so position/phase stay coherent (a skip must be position-exact).
- horPcount is decremented by the pixels skipped and the loop exits if it crosses zero - the skip respects the line width.
- In 320-mode white-scan, all 4 minipalette entries must be white for a word to count as skippable (640-mode needs only the std white slot) - a mode-dependent strictness.
- The fast path is a pure OPTIMIZATION: the general per-pixel path produces identical output; the skip is only taken when provably equivalent (the de-banding phase advance still happens).

## EVIDENCE
LQ/imager.aii PwhtScan (the `cmp #$0000` stuffed white-model compare, the `adc Pwht_lbinc` skip, the PwhtNonWht skipped-pixel recompute), Pbw6 (the 4-pixel direct-compare 640 path with Pbw6_B/W per pixel + the all-white no-dirty short-circuit), the Pfndwhite/Ppalwhite table probe building the white model, the Pbw6_enabl std-black/white probe.

## PROVENANCE
GS/OS 6.0.1 PrinterDrivers LQ/imager.aii (Jason Harper + Ben Koning, (c)1989 Apple). The content-aware output-skip root. occ.3 (the white-scan appears across the IW family).
