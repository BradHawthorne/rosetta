/**
 * deasm_bytes.h -- bounds-checked reads of the image being disassembled.
 *
 * External audit 2026-12-17, ledger EXT-04.  An instruction at the end of the
 * input had its operand bytes read whether or not they were there
 * (call_analysis.c:316, tail_calls.c:245 -> cpu_state.c:73).  The same
 * data[offset + N] shape without an offset + len <= data_size check appeared
 * about 90 times across the analysis modules.
 *
 * Prefer these helpers (or an equivalent local remaining-bytes check) over a
 * raw subscript.  A truncated instruction returns false / 0 / NULL and sets
 * *ok false (or *truncated true) so the walk can stop instead of analysing
 * bytes past the end.
 */
#ifndef DEASM_BYTES_H
#define DEASM_BYTES_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/** True when [offset, offset+n) lies inside a buffer of data_size bytes. */
static inline bool deasm_has_bytes(size_t offset, size_t n, size_t data_size) {
    return n <= data_size && offset <= data_size - n;
}

/** Bytes remaining at offset, or 0 when offset is past the end. */
static inline size_t deasm_remaining(size_t offset, size_t data_size) {
    return offset < data_size ? data_size - offset : 0;
}

static inline uint8_t deasm_read_u8(const uint8_t *data, size_t offset,
                                   size_t data_size, bool *ok) {
    if (!deasm_has_bytes(offset, 1, data_size)) {
        if (ok) *ok = false;
        return 0;
    }
    return data[offset];
}

static inline uint16_t deasm_read_u16_le(const uint8_t *data, size_t offset,
                                        size_t data_size, bool *ok) {
    if (!deasm_has_bytes(offset, 2, data_size)) {
        if (ok) *ok = false;
        return 0;
    }
    return (uint16_t)data[offset] | (uint16_t)((uint16_t)data[offset + 1] << 8);
}

static inline uint32_t deasm_read_u24_le(const uint8_t *data, size_t offset,
                                        size_t data_size, bool *ok) {
    if (!deasm_has_bytes(offset, 3, data_size)) {
        if (ok) *ok = false;
        return 0;
    }
    return (uint32_t)data[offset] | ((uint32_t)data[offset + 1] << 8) |
           ((uint32_t)data[offset + 2] << 16);
}

/**
 * Pointer to the first operand byte of an instruction at offset, or NULL when
 * the instruction (opcode + operand_len) does not fit or has no operand.
 * operand_len is the operand alone (0 for implied).  *truncated says which.
 */
static inline const uint8_t *deasm_operand(const uint8_t *data, size_t offset,
                                           size_t data_size, size_t operand_len,
                                           bool *truncated) {
    if (!deasm_has_bytes(offset, 1 + operand_len, data_size)) {
        if (truncated) *truncated = true;
        return NULL;
    }
    if (truncated) *truncated = false;
    return operand_len ? data + offset + 1 : NULL;
}

/**
 * Operand pointer for cpu_state_update(): REP, SEP and WDM read one operand
 * byte, so this is data + offset + 1 when that byte exists and NULL
 * otherwise (cpu_state_update treats NULL as "operand unknown").
 */
static inline const uint8_t *deasm_mode_operand(const uint8_t *data, size_t offset,
                                                size_t data_size) {
    return deasm_has_bytes(offset, 2, data_size) ? data + offset + 1 : NULL;
}

#endif /* DEASM_BYTES_H */
