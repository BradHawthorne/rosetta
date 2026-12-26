ALGORITHM — generate a series of self-relative field-offset equates from a running 'dummy PC' assembler counter, so record/stack/DP layouts are declared positionally instead of error-prone hand-chained equates. DSect &v sets the counter to &v; DefineStack sets it to 1 (the classic stack-offset base). Each field macro (BYTE/WORD/LONG/BLOCK &size) equates the label to the current counter then advances it by the field width (1/2/4/&size). DSectSize equates a label to the current counter (the running size). GlobalDSect makes the equates global. So a layout reads: 'DSect 0 / fld1 LONG / fld2 WORD / fld3 BLOCK 8' and the macros compute fld1=0, fld2=4, fld3=6, etc.

DATA MODEL — a single assembler SET symbol (DummyPC) is the cursor; the field macros are pure compile-time; no runtime cost.

INVARIANTS: (a) the counter is a single SET symbol — nesting two DSects without re-basing collides (one active layout at a time, or use distinct base values). (b) field order in source == field order in memory (positional declaration). (c) BLOCK with an empty label only advances (a reserved gap). (d) DefineStack bases at 1 because stack offsets are 1-relative (the byte at S+1).

EVIDENCE — dsect.macros read in full; the SET-counter mechanism, the per-width advance, DefineStack's base-1, and DSectSize are explicit. The header credits Don Marsh & Steven Glass, 11 Sep 87, and gives the motivating before/after example.

PROVENANCE — DSect macros (Don Marsh, Steven Glass, 11 Sep 1987). (occ. many — every record/frame layout in the corpus)
