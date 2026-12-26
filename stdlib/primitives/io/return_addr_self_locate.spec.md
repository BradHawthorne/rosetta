# prim.io.return_addr_self_locate -- CANONICAL SPEC (recover the enclosing page-aligned structure from the return address)

**CANONICAL PRIMITIVE:** `prim.io.return_addr_self_locate`
**TAGS:** `{level: kernel, form: asm}`  **DOMAIN:** `io/`

> MODE-S source-input distillation of the GS/OS 6.0.1 SCSI driver g_dib_ptr. Owned-redrawn.
> A per-instance completion routine lives at a FIXED offset inside a PAGE-ALIGNED record (the DIB). It needs
> to know WHICH record it belongs to, but it was called with no context pointer. It JSLs a fixed helper that
> reads the return address off the stack and masks it to the page boundary -> the record base. No byte-copy.

## ALGORITHM (language-neutral, owned-redrawn)

The DIB is exactly one page ($100 bytes) and its completion routine occupies the tail of that page, so the completion code's address shares the DIB's high byte (page). When the completion routine runs (called by the transport on I/O completion) it `jsl`s the fixed helper:
1. read the return address off the stack (the byte just pushed by the jsl).
2. SUBTRACT the fixed offset from the completion code's start to the record's link pointer (the known displacement of the call site within the page) -> the low word of the record base.
3. mask the high byte to the page (and #$00ff on the bank/high) -> the record's page.
4. return the record base in X (low) / Y (high) -- the completion routine now has its own DIB pointer.

The technique works because the record is page-aligned (allocated page-aligned by the MM) and the call site is at a known offset within it -- so the return address uniquely identifies the enclosing record.

## DATA MODEL

- the page-aligned record (the DIB, $100 bytes, allocated with the page-align attribute).
- the fixed displacement from the completion-call site to the record's base (a build constant).
- the recovered base returned in X (low word) / Y (high word).

## INVARIANTS

- the record MUST be page-aligned and the call site at a known fixed offset -- the recovery is exact only under those two conditions (the MM page-align attribute + the completion routine's fixed place in the page guarantee them).
- the helper reads the CALLER's return address (the jsl pushes it) and adjusts by the known displacement -- it does not need a passed pointer.
- the result is the record base, returned in registers (X/Y), ready for indirect record access.
- the completion routine must never extend beyond the page (offset $FF) -- the page-alignment invariant depends on the whole routine fitting in the DIB's page.

## EVIDENCE

SCSI Driver Mgmt g_dib_ptr: `lda <1,s / sec / sbc #dib.complet+3-dib.linkptr / tax / lda <3,s / and #$00ff / tay / rtl` -- read the return address (1,s/3,s), subtract the call-site-to-linkptr displacement, mask the page, return X/Y. The default_dib's completion routine `jsl g_dib_ptr` at the tail of the page; the `dib.complet ds.b $100-end` pad ensuring the DIB is exactly a page; the MM alloc uses attrpage (page-aligned).

## PROVENANCE

GS/OS 6.0.1 SCSI driver (Matt Gulick 1988). (C) Apple 1988-93. occ. 1. MODE-S; no Apple code copied.

## IMPL (LAYER 2)

asm: a `_SelfLocateFromReturn &callSiteOffset -> X/Y` helper that reads the return address, subtracts the call-site displacement, and masks to the page -- returning the enclosing page-aligned record base. Tests: a double-expansion + a behavioral case (a completion routine inside a page-aligned record recovers its own base).

---
