/**
 * @file strings.c
 * @brief String detection for disassembly
 *
 * Detects and classifies string data in binary files:
 * - C strings (null-terminated)
 * - Pascal strings (length-prefixed)
 * - GS/OS strings (2-byte length prefix)
 * - High-ASCII strings (bit 7 set)
 *
 * Part of Sprint 1.2 modularization.
 */

#include "disasm_internal.h"
#include <stdlib.h>
#include <string.h>

/*===========================================================================
 * String Management
 *===========================================================================*/

/**
 * Add a detected string to the context
 */
void add_string(disasm_context_t *ctx, uint32_t addr, uint16_t length,
                string_type_t type, bool high_bit) {
    if (!ctx->strings) {
        ctx->string_capacity = 64;
        ctx->strings = (string_info_t*)alloc_zero(
            ctx->string_capacity * sizeof(string_info_t));
    }

    if (ctx->string_count >= ctx->string_capacity) {
        size_t new_cap = ctx->string_capacity * 2;
        string_info_t *new_arr = (string_info_t*)realloc_safe(ctx->strings,
                                     new_cap * sizeof(string_info_t));
        if (!new_arr) return;
        ctx->strings = new_arr;
        ctx->string_capacity = new_cap;
    }

    string_info_t *s = &ctx->strings[ctx->string_count++];
    s->addr = addr;
    s->length = length;
    s->type = type;
    s->high_bit = high_bit;
}

/*===========================================================================
 * String Detection
 *===========================================================================*/

/**
 * Scan binary data for string patterns
 *
 * Detects:
 * - Pascal strings: length byte (1-63) followed by that many printable chars
 * - C strings: 3+ printable chars followed by null terminator
 * - High-ASCII strings: characters with bit 7 set
 */
void detect_strings(disasm_context_t *ctx) {
    size_t i = 0;

    while (i < ctx->data_size) {
        uint8_t b = ctx->data[i];

        /* Check for Pascal string (length byte followed by printable chars).
         *
         * Phase 15 — D1: extended detection range from [1, 63] to [1, 255].
         * Apple Toolbox routinely uses Pascal strings up to 255 chars long
         * (window titles, dialog text, file paths) — the old cap missed them
         * and emitted as DB hex.  False-positive rate is naturally bounded
         * by the all-printable check below: for random bytes ~50% are
         * printable, so P(N-char false positive) ≈ 0.5^N — drops sharply
         * with length.  The min-3 floor and required printability are the
         * two filters; expanding the upper limit doesn't materially
         * increase noise. */
        if (b > 0 && i + b < ctx->data_size) {
            bool valid = true;
            bool has_high = false;
            for (size_t j = 1; j <= b; j++) {
                uint8_t c = ctx->data[i + j];
                if (!IS_ANY_PRINTABLE(c)) {
                    valid = false;
                    break;
                }
                if (c >= 0x80) has_high = true;
            }
            if (valid && b >= 3) {
                add_string(ctx, ctx->base_address + (uint32_t)i, b + 1, STRING_PASCAL, has_high);
                /* Mark as data — but not over is_code bytes, so label
                 * generation stays consistent (is_code wins), matching the
                 * high-ASCII pass below. */
                for (size_t j = 0; j <= b; j++) {
                    size_t idx = i + j;
                    if (ctx->is_data &&
                        !(ctx->is_code && (ctx->is_code[idx / 8] & (1 << (idx % 8)))))
                        ctx->is_data[idx / 8] |= (1 << (idx % 8));
                }
                i += b + 1;
                continue;
            }
        }

        /* Check for C string (printable chars followed by null) */
        if (IS_PRINTABLE(b)) {
            size_t len = 0;
            bool has_high = false;
            while (i + len < ctx->data_size) {
                uint8_t c = ctx->data[i + len];
                if (c == 0x00) {
                    /* Found terminator */
                    if (len >= 3) {
                        add_string(ctx, ctx->base_address + (uint32_t)i, (uint16_t)(len + 1), STRING_C, has_high);
                        /* Mark as data — but not over is_code bytes (is_code
                         * wins), matching the high-ASCII pass. */
                        for (size_t j = 0; j <= len; j++) {
                            size_t idx = i + j;
                            if (ctx->is_data &&
                                !(ctx->is_code && (ctx->is_code[idx / 8] & (1 << (idx % 8)))))
                                ctx->is_data[idx / 8] |= (1 << (idx % 8));
                        }
                        i += len + 1;
                        goto next_iter;
                    }
                    break;
                }
                if (!IS_ANY_PRINTABLE(c)) break;
                if (c >= 0x80) has_high = true;
                len++;
            }
        }

        i++;
        next_iter:;
    }

    /*-----------------------------------------------------------------------
     * High-ASCII string detection pass
     *
     * Apple II programs (pre-GS) commonly store text with bit 7 set on every
     * byte: 'A' = $C1, space = $A0, carriage return = $8D.  The Pascal and
     * C-string passes above only detect low-ASCII ($20-$7E) content, so a
     * third pass is needed to find pure high-ASCII text blocks.
     *
     * To avoid false positives in binaries that use low-ASCII, we first
     * check whether the binary is predominantly high-ASCII.  If fewer than
     * 60% of the printable bytes (in data regions) are high-ASCII, we skip
     * this pass entirely.
     *-----------------------------------------------------------------------*/
    {
        size_t high_count = 0;
        size_t low_count = 0;
        size_t hi;

        /* Count high-ASCII vs low-ASCII printable bytes across ALL bytes.
         * We include code-marked bytes because after inline param re-trace,
         * high-ASCII text often has is_code set from garbled flow tracing. */
        for (hi = 0; hi < ctx->data_size; hi++) {
            if (IS_HIGH_PRINTABLE(ctx->data[hi]))
                high_count++;
            else if (IS_PRINTABLE(ctx->data[hi]))
                low_count++;
        }

        /* Run high-ASCII scan if high-ASCII is significant (>40%).
         * The threshold was lowered from 60% because after inline param
         * re-trace, code bytes are included in the count and dilute the
         * ratio.  40% still safely distinguishes Apple II high-ASCII
         * text from binaries that use standard ASCII. */
        if (high_count > 0 && high_count * 100 > (high_count + low_count) * 40) {
            size_t saved_string_count = ctx->string_count;
            (void)saved_string_count;

            for (hi = 0; hi < ctx->data_size; /* advanced inside */) {
                uint8_t hc;
                size_t run_start;
                size_t run_len;
                bool already_detected;
                size_t si;
                uint32_t run_addr;
                bool null_terminated;

                /* NOTE: We intentionally do NOT skip is_code bytes here.
                 * After inline param re-trace, high-ASCII text bytes often
                 * have is_code set from garbled flow tracing ($C8=INY,
                 * $A0=LDY#, etc.).  The output walker correctly identifies
                 * these as data regions at render time.  By detecting strings
                 * here regardless of is_code, find_string_at() will return
                 * matches and the data region renderer emits ASC directives
                 * instead of raw DB hex. */

                /* Skip bytes already covered by a previously detected string */
                already_detected = false;
                {
                    uint32_t addr_here = ctx->base_address + (uint32_t)hi;
                    for (si = 0; si < ctx->string_count; si++) {
                        if (addr_here >= ctx->strings[si].addr &&
                            addr_here < ctx->strings[si].addr + ctx->strings[si].length) {
                            /* Jump past this existing string */
                            hi = (size_t)(ctx->strings[si].addr + ctx->strings[si].length
                                          - ctx->base_address);
                            already_detected = true;
                            break;
                        }
                    }
                }
                if (already_detected)
                    continue;

                hc = ctx->data[hi];

                /* Start of a potential high-ASCII run?
                 * Accept: $A0-$FE (IS_HIGH_PRINTABLE), $8D (CR), $87 (BEL) */
                if (!IS_HIGH_PRINTABLE(hc) && hc != 0x8D && hc != 0x87) {
                    hi++;
                    continue;
                }

                /* Measure the run length.  Allow $A0-$FE, $8D, $87 within
                 * the run.  Both $8D (CR) and $87 (BEL) are legitimate
                 * control chars in Apple II high-ASCII strings.
                 * A $00 (null) can terminate the run but is not part of the
                 * printable content. */
                run_start = hi;
                run_len = 0;
                while (hi + run_len < ctx->data_size) {
                    uint8_t rc = ctx->data[hi + run_len];

                    /* NOTE: Don't break on is_code — see comment above */

                    if (IS_HIGH_PRINTABLE(rc) || rc == 0x8D || rc == 0x87) {
                        run_len++;
                    } else {
                        break;  /* non-high-ASCII byte ends the run */
                    }
                }

                if (run_len < 4) {
                    hi += (run_len > 0) ? run_len : 1;
                    continue;
                }

                /* Content-quality filter: reject runs that look like
                 * coincidental high-ASCII from 6502 opcode bytes.
                 * Real Apple II text is virtually always UPPERCASE.
                 * Bytes $E0-$FA map to backtick and lowercase a-z —
                 * these come from common opcodes (CPX, SBC, INC, BEQ, BNE)
                 * and are almost never present in genuine Apple II strings. */
                {
                    bool has_lowercase = false;
                    for (si = 0; si < run_len; si++) {
                        uint8_t qc = ctx->data[hi + si];
                        if (qc >= 0xE0 && qc <= 0xFA) has_lowercase = true;
                    }
                    if (has_lowercase) {
                        hi += run_len;
                        continue;
                    }
                }

                /* Check for null terminator immediately after the run */
                null_terminated = false;
                if (hi + run_len < ctx->data_size &&
                    ctx->data[hi + run_len] == 0x00) {
                    null_terminated = true;
                }

                run_addr = ctx->base_address + (uint32_t)run_start;

                if (null_terminated) {
                    /* Include the null byte in the string length */
                    add_string(ctx, run_addr, (uint16_t)(run_len + 1),
                               STRING_C, true);
                    /* Mark as data — but only if is_code is NOT set,
                     * to avoid confusing label generation (is_code wins). */
                    for (si = 0; si <= run_len; si++) {
                        size_t idx = run_start + si;
                        if (ctx->is_data &&
                            !(ctx->is_code && (ctx->is_code[idx / 8] & (1 << (idx % 8)))))
                            ctx->is_data[idx / 8] |= (1 << (idx % 8));
                    }
                    hi += run_len + 1;
                } else {
                    add_string(ctx, run_addr, (uint16_t)run_len,
                               STRING_HIGH_ASCII, true);
                    /* Mark as data — but only if is_code is NOT set */
                    for (si = 0; si < run_len; si++) {
                        size_t idx = run_start + si;
                        if (ctx->is_data &&
                            !(ctx->is_code && (ctx->is_code[idx / 8] & (1 << (idx % 8)))))
                            ctx->is_data[idx / 8] |= (1 << (idx % 8));
                    }
                    hi += run_len;
                }
            }
        }
    }
}

/*===========================================================================
 * String Lookup
 *===========================================================================*/

/**
 * Find a string at the given address
 * Note: This function is implemented in disasm.c as it's a shared helper
 * declared in disasm_internal.h
 */
