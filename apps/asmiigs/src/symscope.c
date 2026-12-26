/**
 * @file symscope.c
 * @brief The scope-key serializer -- see symscope.h.
 */
#include "symscope.h"

#include <stdio.h>

#define SYMSCOPE_FMT_SEG   "_s%u_%s"
#define SYMSCOPE_FMT_OUTER "_s%u_l%u_%s"

void symscope_init(symscope_t *s, symbol_table_t *symbols) {
    if (!s) return;
    s->symbols = symbols;
}

const char *symscope_make_key(symscope_t *s, const char *name,
                              symscope_class_t cls, uint16_t seg, uint32_t outer_id,
                              char *out, size_t out_sz) {
    (void)s;
    if (!name || !out || out_sz == 0) return name;
    switch (cls) {
        case SYMSCOPE_SEG:
            snprintf(out, out_sz, SYMSCOPE_FMT_SEG, (unsigned)seg, name);
            return out;
        case SYMSCOPE_OUTER:
            snprintf(out, out_sz, SYMSCOPE_FMT_OUTER,
                     (unsigned)seg, (unsigned)outer_id, name);
            return out;
        case SYMSCOPE_GLOBAL:
        default:
            return name;
    }
}
