/**
 * @file relocation.c
 * @brief Relocation Processing
 *
 * Ported from project_rosetta/linker/src/relocation.c
 * Adapted to use lib65816 APIs and liblink_ prefix.
 */

#include "liblink.h"
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#define INITIAL_RELOC_CAPACITY 256

/*===========================================================================
 * Internal Helpers
 *===========================================================================*/

static void set_error(liblink_reloc_table_t *table, const char *fmt, ...) {
    if (!table) return;

    free(table->error);
    table->error = NULL;

    va_list args;
    va_start(args, fmt);
    int len = vsnprintf(NULL, 0, fmt, args);
    va_end(args);

    if (len < 0) return;

    table->error = malloc((size_t)len + 1);
    if (!table->error) return;

    va_start(args, fmt);
    vsnprintf(table->error, (size_t)len + 1, fmt, args);
    va_end(args);
}

static bool ensure_capacity(liblink_reloc_table_t *table, size_t needed) {
    if (needed <= table->capacity) {
        return true;
    }

    size_t new_capacity = table->capacity * 2;
    if (new_capacity < needed) {
        new_capacity = needed;
    }

    liblink_reloc_entry_t *new_entries = realloc(
        table->entries,
        new_capacity * sizeof(liblink_reloc_entry_t)
    );
    if (!new_entries) {
        set_error(table, "Out of memory allocating relocation array");
        return false;
    }

    table->entries = new_entries;
    table->capacity = new_capacity;
    return true;
}

/*===========================================================================
 * Relocation Table Management
 *===========================================================================*/

liblink_reloc_table_t* liblink_reloc_table_create(void) {
    liblink_reloc_table_t *table = calloc(1, sizeof(liblink_reloc_table_t));
    if (!table) return NULL;

    table->entries = malloc(INITIAL_RELOC_CAPACITY * sizeof(liblink_reloc_entry_t));
    if (!table->entries) {
        free(table);
        return NULL;
    }

    table->capacity = INITIAL_RELOC_CAPACITY;
    table->count = 0;
    table->applied_count = 0;
    table->failed_count = 0;
    table->error = NULL;

    return table;
}

void liblink_reloc_table_free(liblink_reloc_table_t *table) {
    if (!table) return;

    free(table->entries);
    free(table->error);
    free(table);
}

const char* liblink_reloc_table_get_error(const liblink_reloc_table_t *table) {
    return table ? table->error : NULL;
}

/*===========================================================================
 * Relocation Collection
 *===========================================================================*/

bool liblink_reloc_collect_from_segment(
    liblink_reloc_table_t *table,
    liblink_segment_t *segment
) {
    if (!table || !segment) {
        set_error(table, "Invalid parameters to collect_from_segment");
        return false;
    }

    /* Collect intra-segment relocations. The OMF reader stores parsed $F5
     * RELOC (and SUPER-expanded) records in seg->relocs[] / seg->reloc_count,
     * NOT the generic seg->records[] array (which the reader never populates).
     * Iterating records[] here silently collected zero relocations for every
     * real loaded segment; read the arrays the reader actually fills. */
    for (size_t i = 0; i < segment->reloc_count; i++) {
        const liblink_reloc_t *rec = &segment->relocs[i];

        if (!ensure_capacity(table, table->count + 1)) {
            return false;
        }

        liblink_reloc_entry_t *entry = &table->entries[table->count++];
        memset(entry, 0, sizeof(liblink_reloc_entry_t));

        entry->offset = rec->offset;
        entry->size = rec->size;
        entry->shift = rec->shift;
        entry->type = LIBLINK_RELOC_ABSOLUTE;
        entry->target_value = rec->value;
        entry->symbol_name = NULL;
        entry->target_segment_num = 0;
        entry->target_offset = 0;
        entry->segment = segment;
        entry->is_applied = false;
    }

    /* Collect inter-segment relocations ($F6 INTERSEG / SUPER-expanded) from
     * seg->intersegs[] / seg->interseg_count. */
    for (size_t i = 0; i < segment->interseg_count; i++) {
        const liblink_interseg_t *rec = &segment->intersegs[i];

        if (!ensure_capacity(table, table->count + 1)) {
            return false;
        }

        liblink_reloc_entry_t *entry = &table->entries[table->count++];
        memset(entry, 0, sizeof(liblink_reloc_entry_t));

        entry->offset = rec->offset;
        entry->size = rec->size;
        entry->shift = rec->shift;
        entry->type = LIBLINK_RELOC_INTERSEG;
        entry->target_value = 0;
        entry->symbol_name = NULL;
        entry->target_segment_num = rec->seg_num;
        entry->target_offset = rec->seg_offset;
        entry->segment = segment;
        entry->is_applied = false;
    }

    return true;
}

bool liblink_reloc_collect_from_map(
    liblink_reloc_table_t *table,
    const liblink_map_t *map
) {
    if (!table || !map) {
        set_error(table, "Invalid parameters to collect_from_map");
        return false;
    }

    for (size_t i = 0; i < map->count; i++) {
        if (!liblink_reloc_collect_from_segment(table, map->placements[i].segment)) {
            return false;
        }
    }

    return true;
}

/*===========================================================================
 * Relocation Resolution & Application
 *===========================================================================*/

bool liblink_reloc_resolve(
    liblink_reloc_table_t *table,
    const liblink_map_t *map,
    const liblink_symbol_table_t *symbols
) {
    if (!table || !map) {
        set_error(table, "Invalid parameters to resolve");
        return false;
    }

    (void)symbols;  /* For future external symbol support */

    for (size_t i = 0; i < table->count; i++) {
        liblink_reloc_entry_t *reloc = &table->entries[i];

        liblink_placement_t *placement = liblink_map_find_placement(
            (liblink_map_t *)map,
            reloc->segment
        );
        if (!placement) {
            set_error(table, "Relocation %zu: cannot find segment placement", i);
            return false;
        }

        if (reloc->type == LIBLINK_RELOC_ABSOLUTE) {
            reloc->target_value = placement->base_address + reloc->target_value;
        }
        else if (reloc->type == LIBLINK_RELOC_INTERSEG) {
            liblink_placement_t *target_placement = liblink_map_find_by_segnum(
                (liblink_map_t *)map,
                reloc->target_segment_num
            );

            if (!target_placement) {
                set_error(table, "Relocation %zu: cannot find target segment %u",
                         i, reloc->target_segment_num);
                return false;
            }

            reloc->target_value = target_placement->base_address + reloc->target_offset;
        }

        /* Apply shift.  The OMF shift byte is SIGNED: positive shifts the
         * target_value left, negative shifts it right by |shift|.  The
         * canonical bank-byte relocation uses shift = -16 (stored 0xF0=240);
         * treating it as unsigned (>= 32 -> error) wrongly rejected valid
         * ORCA/GS-OS object files.  lib65816's patch_at already uses
         * (int8_t)shift, so the two engines now agree.  Valid OMF shifts are
         * within +-24 (byte/word/bank extraction). */
        int8_t shift = (int8_t)reloc->shift;
        if (shift > 24 || shift < -24) {
            set_error(table, "Relocation %zu: shift %d out of range (expected -24..24)",
                     i, (int)shift);
            return false;
        }
        if (shift >= 0) reloc->target_value <<= shift;
        else            reloc->target_value >>= (-shift);

        /* Validate (skip 1-byte for intentional truncation) */
        if (reloc->size > 1 && reloc->target_value != 0 &&
            !liblink_reloc_validate_value(reloc)) {
            set_error(table, "Relocation %zu: value 0x%X doesn't fit in %u bytes",
                     i, reloc->target_value, reloc->size);
            return false;
        }
    }

    return true;
}

bool liblink_reloc_apply(liblink_reloc_table_t *table) {
    if (!table) {
        set_error(table, "Invalid parameters to apply");
        return false;
    }

    table->applied_count = 0;
    table->failed_count = 0;

    for (size_t i = 0; i < table->count; i++) {
        liblink_reloc_entry_t *reloc = &table->entries[i];

        if (liblink_reloc_apply_single(reloc)) {
            table->applied_count++;
        } else {
            table->failed_count++;
            set_error(table, "Failed to apply relocation %zu at offset 0x%X",
                     i, reloc->offset);
            return false;
        }
    }

    return true;
}

bool liblink_reloc_apply_single(liblink_reloc_entry_t *reloc) {
    if (!reloc || !reloc->segment) {
        return false;
    }

    if (reloc->size == 0) {
        reloc->is_applied = true;
        return true;
    }

    uint8_t *data = reloc->segment->data;
    size_t data_size = reloc->segment->data_len;

    bool success = false;
    if (reloc->size == 1) {
        success = liblink_patch_byte(data, data_size, reloc->offset,
                                     (uint8_t)reloc->target_value);
    } else if (reloc->size == 2) {
        success = liblink_patch_word(data, data_size, reloc->offset,
                                     (uint16_t)reloc->target_value);
    } else if (reloc->size == 3) {
        success = liblink_patch_long(data, data_size, reloc->offset,
                                     reloc->target_value & 0xFFFFFF);
    } else if (reloc->size == 4) {
        success = liblink_patch_dword(data, data_size, reloc->offset,
                                      reloc->target_value);
    }

    if (success) {
        reloc->is_applied = true;
    }

    return success;
}

/*===========================================================================
 * Patching Functions
 *===========================================================================*/

bool liblink_patch_byte(uint8_t *data, size_t data_size, uint32_t offset, uint8_t value) {
    if (!data || offset + 1 > data_size) {
        return false;
    }
    data[offset] = value;
    return true;
}

bool liblink_patch_word(uint8_t *data, size_t data_size, uint32_t offset, uint16_t value) {
    if (!data || offset + 2 > data_size) {
        return false;
    }
    data[offset] = value & 0xFF;
    data[offset + 1] = (value >> 8) & 0xFF;
    return true;
}

bool liblink_patch_long(uint8_t *data, size_t data_size, uint32_t offset, uint32_t value) {
    if (!data || offset + 3 > data_size) {
        return false;
    }
    data[offset] = value & 0xFF;
    data[offset + 1] = (value >> 8) & 0xFF;
    data[offset + 2] = (value >> 16) & 0xFF;
    return true;
}

bool liblink_patch_dword(uint8_t *data, size_t data_size, uint32_t offset, uint32_t value) {
    if (!data || offset + 4 > data_size) {
        return false;
    }
    data[offset] = value & 0xFF;
    data[offset + 1] = (value >> 8) & 0xFF;
    data[offset + 2] = (value >> 16) & 0xFF;
    data[offset + 3] = (value >> 24) & 0xFF;
    return true;
}

/*===========================================================================
 * Validation
 *===========================================================================*/

bool liblink_reloc_all_resolved(const liblink_reloc_table_t *table) {
    if (!table) return false;
    return true;  /* All resolved during liblink_reloc_resolve() */
}

bool liblink_reloc_all_applied(const liblink_reloc_table_t *table) {
    if (!table) return false;

    for (size_t i = 0; i < table->count; i++) {
        if (!table->entries[i].is_applied) {
            return false;
        }
    }

    return true;
}

bool liblink_reloc_validate_value(const liblink_reloc_entry_t *reloc) {
    if (!reloc) return false;

    uint32_t max_value;
    if (reloc->size == 1) {
        max_value = 0xFF;
    } else if (reloc->size == 2) {
        max_value = 0xFFFF;
    } else if (reloc->size == 3) {
        max_value = 0xFFFFFF;
    } else if (reloc->size == 4) {
        max_value = 0xFFFFFFFF;
    } else {
        return false;
    }

    return reloc->target_value <= max_value;
}

/*===========================================================================
 * Debugging
 *===========================================================================*/

void liblink_reloc_print(const liblink_reloc_table_t *table, FILE *out) {
    if (!table || !out) return;

    fprintf(out, "=== Relocation Table ===\n\n");

    fprintf(out, "Total Relocations: %zu\n", table->count);
    fprintf(out, "Applied:           %zu\n", table->applied_count);
    fprintf(out, "Failed:            %zu\n\n", table->failed_count);

    if (table->count > 0) {
        fprintf(out, "%-6s %-10s %-10s %-6s %-6s %-10s %s\n",
               "Index", "Offset", "Target", "Size", "Shift", "Type", "Applied");
        fprintf(out, "%-6s %-10s %-10s %-6s %-6s %-10s %s\n",
               "-----", "------", "------", "----", "-----", "----", "-------");

        for (size_t i = 0; i < table->count && i < 20; i++) {
            const liblink_reloc_entry_t *r = &table->entries[i];
            fprintf(out, "%-6zu 0x%08X 0x%08X %-6u %-6u %-10s %s\n",
                   i,
                   r->offset,
                   r->target_value,
                   r->size,
                   r->shift,
                   liblink_reloc_type_name(r->type),
                   r->is_applied ? "yes" : "no");
        }

        if (table->count > 20) {
            fprintf(out, "... (%zu more relocations)\n", table->count - 20);
        }
    }

    fprintf(out, "\n");
}

void liblink_reloc_print_detailed(const liblink_reloc_table_t *table, FILE *out) {
    if (!table || !out) return;

    fprintf(out, "=== Detailed Relocation Information ===\n\n");

    for (size_t i = 0; i < table->count; i++) {
        const liblink_reloc_entry_t *r = &table->entries[i];

        fprintf(out, "Relocation %zu:\n", i);
        fprintf(out, "  Offset:       0x%08X\n", r->offset);
        fprintf(out, "  Target Value: 0x%08X\n", r->target_value);
        fprintf(out, "  Size:         %u bytes\n", r->size);
        fprintf(out, "  Shift:        %u bits\n", r->shift);
        fprintf(out, "  Type:         %s\n", liblink_reloc_type_name(r->type));
        fprintf(out, "  Applied:      %s\n", r->is_applied ? "yes" : "no");

        if (r->segment) {
            fprintf(out, "  Segment:      %s\n", r->segment->seg_name);
        }

        fprintf(out, "\n");
    }
}

void liblink_reloc_print_stats(const liblink_reloc_table_t *table, FILE *out) {
    if (!table || !out) return;

    fprintf(out, "Relocation Statistics:\n");
    fprintf(out, "  Total:    %zu\n", table->count);
    fprintf(out, "  Applied:  %zu\n", table->applied_count);
    fprintf(out, "  Failed:   %zu\n", table->failed_count);

    size_t word_count = 0, long_count = 0, other_count = 0;
    for (size_t i = 0; i < table->count; i++) {
        if (table->entries[i].size == 2) {
            word_count++;
        } else if (table->entries[i].size == 3) {
            long_count++;
        } else {
            other_count++;
        }
    }

    fprintf(out, "\nBy Size:\n");
    fprintf(out, "  2-byte (word): %zu\n", word_count);
    fprintf(out, "  3-byte (long): %zu\n", long_count);
    fprintf(out, "  Other:         %zu\n", other_count);

    size_t abs_count = 0, seg_count = 0, interseg_count = 0;
    for (size_t i = 0; i < table->count; i++) {
        switch (table->entries[i].type) {
            case LIBLINK_RELOC_ABSOLUTE: abs_count++; break;
            case LIBLINK_RELOC_SEGMENT: seg_count++; break;
            case LIBLINK_RELOC_INTERSEG: interseg_count++; break;
        }
    }

    fprintf(out, "\nBy Type:\n");
    fprintf(out, "  Absolute:  %zu\n", abs_count);
    fprintf(out, "  Segment:   %zu\n", seg_count);
    fprintf(out, "  Interseg:  %zu\n", interseg_count);
}

const char* liblink_reloc_type_name(liblink_reloc_type_t type) {
    switch (type) {
        case LIBLINK_RELOC_ABSOLUTE: return "ABSOLUTE";
        case LIBLINK_RELOC_SEGMENT:  return "SEGMENT";
        case LIBLINK_RELOC_INTERSEG: return "INTERSEG";
        default:                     return "UNKNOWN";
    }
}
