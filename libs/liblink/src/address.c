/**
 * @file address.c
 * @brief Bank-Aware Address Assignment
 *
 * Ported from project_rosetta/linker/src/address_assignment.c
 * Standalone implementation using liblink types.
 */

#include "liblink.h"
#include <stdarg.h>

#define INITIAL_PLACEMENT_CAPACITY 64

/*===========================================================================
 * Internal Helpers
 *===========================================================================*/

static void set_error(liblink_map_t *map, const char *fmt, ...) {
    if (!map) return;

    free(map->error);
    map->error = NULL;

    va_list args;
    va_start(args, fmt);
    int len = vsnprintf(NULL, 0, fmt, args);
    va_end(args);

    if (len < 0) return;

    map->error = malloc((size_t)len + 1);
    if (!map->error) return;

    va_start(args, fmt);
    vsnprintf(map->error, (size_t)len + 1, fmt, args);
    va_end(args);
}

static bool ensure_capacity(liblink_map_t *map, size_t needed) {
    if (needed <= map->capacity) {
        return true;
    }

    size_t new_capacity = map->capacity * 2;
    if (new_capacity < needed) {
        new_capacity = needed;
    }

    liblink_placement_t *new_placements = realloc(
        map->placements,
        new_capacity * sizeof(liblink_placement_t)
    );
    if (!new_placements) {
        set_error(map, "Out of memory allocating placement array");
        return false;
    }

    map->placements = new_placements;
    map->capacity = new_capacity;
    return true;
}

/*===========================================================================
 * Link Map Management
 *===========================================================================*/

liblink_map_t* liblink_map_create(void) {
    liblink_map_t *map = calloc(1, sizeof(liblink_map_t));
    if (!map) return NULL;

    map->placements = malloc(INITIAL_PLACEMENT_CAPACITY * sizeof(liblink_placement_t));
    if (!map->placements) {
        free(map);
        return NULL;
    }

    map->capacity = INITIAL_PLACEMENT_CAPACITY;
    map->count = 0;
    map->total_size = 0;
    map->lowest_address = 0xFFFFFFFF;
    map->highest_address = 0;
    map->banks_used = 0;
    map->error = NULL;

    return map;
}

void liblink_map_free(liblink_map_t *map) {
    if (!map) return;

    free(map->placements);
    free(map->error);
    free(map);
}

const char* liblink_map_get_error(const liblink_map_t *map) {
    return map ? map->error : NULL;
}

liblink_config_t liblink_config_default(void) {
    liblink_config_t config;
    config.base_address = 0x2000;
    config.alignment = 1;
    config.respect_org = true;
    config.pack_segments = true;
    config.check_bank_boundaries = true;
    return config;
}

/*===========================================================================
 * Segment Collection
 *===========================================================================*/

bool liblink_map_add_segment(
    liblink_map_t *map,
    liblink_segment_t *segment,
    const char *source_file
) {
    if (!map || !segment) {
        set_error(map, "Invalid parameters to add_segment");
        return false;
    }

    if (!ensure_capacity(map, map->count + 1)) {
        return false;
    }

    liblink_placement_t *placement = &map->placements[map->count++];
    memset(placement, 0, sizeof(liblink_placement_t));

    placement->segment = segment;
    placement->size = segment->length;
    placement->is_absolute = (segment->org != 0);
    placement->base_address = 0;
    placement->end_address = 0;
    placement->bank = 0;
    placement->source_file = source_file;

    return true;
}

static int compare_segments(const void *a, const void *b) {
    const liblink_placement_t *pa = (const liblink_placement_t *)a;
    const liblink_placement_t *pb = (const liblink_placement_t *)b;

    /* Absolute segments first */
    if (pa->is_absolute && pb->is_absolute) {
        if (pa->segment->org < pb->segment->org) return -1;
        if (pa->segment->org > pb->segment->org) return 1;
        return 0;
    }
    if (pa->is_absolute) return -1;
    if (pb->is_absolute) return 1;

    /* Then by segment kind */
    uint16_t kind_a = pa->segment->kind & 0x00FF;
    uint16_t kind_b = pb->segment->kind & 0x00FF;

    int priority_a = (kind_a == LIBLINK_KIND_CODE) ? 0 :
                    (kind_a == LIBLINK_KIND_DATA) ? 1 :
                    (kind_a == LIBLINK_KIND_INIT) ? 2 : 3;
    int priority_b = (kind_b == LIBLINK_KIND_CODE) ? 0 :
                    (kind_b == LIBLINK_KIND_DATA) ? 1 :
                    (kind_b == LIBLINK_KIND_INIT) ? 2 : 3;

    if (priority_a != priority_b) {
        return priority_a - priority_b;
    }

    /* Same priority: sort by alignment */
    if (pa->segment->align > pb->segment->align) return -1;
    if (pa->segment->align < pb->segment->align) return 1;

    return 0;
}

void liblink_map_sort_segments(liblink_map_t *map) {
    if (!map || map->count == 0) return;

    qsort(map->placements, map->count, sizeof(liblink_placement_t), compare_segments);
}

/*===========================================================================
 * Alignment & Bank Handling
 *===========================================================================*/

uint32_t liblink_align_address(uint32_t address, uint32_t alignment) {
    if (alignment <= 1) {
        return address;
    }
    uint32_t mask = alignment - 1;
    return (address + mask) & ~mask;
}

bool liblink_fits_in_bank(uint32_t address, uint32_t size) {
    uint32_t bank_start = (address / LIBLINK_BANK_SIZE) * LIBLINK_BANK_SIZE;
    /* Bytes left in this bank starting at `address`.  address-bank_start is in
     * [0, BANK_SIZE-1], so bank_remaining is in [1, BANK_SIZE] and never wraps.
     * Computing bank_start+BANK_SIZE (the old bank_end) overflows to 0 for the
     * top bank, and address+size wraps for an org near 0xFFFFFFFF, both of which
     * made an out-of-space segment wrongly report as fitting. */
    uint32_t bank_remaining = LIBLINK_BANK_SIZE - (address - bank_start);
    return size <= bank_remaining;
}

uint16_t liblink_get_bank(uint32_t address) {
    return (uint16_t)(address / LIBLINK_BANK_SIZE);
}

uint32_t liblink_next_bank(uint32_t address) {
    uint32_t bank = (address / LIBLINK_BANK_SIZE) + 1;
    return bank * LIBLINK_BANK_SIZE;
}

/*===========================================================================
 * Address Assignment
 *===========================================================================*/

bool liblink_map_assign_addresses(liblink_map_t *map, const liblink_config_t *config) {
    if (!map || !config) {
        set_error(map, "Invalid parameters to assign_addresses");
        return false;
    }

    if (map->count == 0) {
        return true;
    }

    uint32_t current_address = config->base_address;

    for (size_t i = 0; i < map->count; i++) {
        liblink_placement_t *placement = &map->placements[i];
        liblink_segment_t *seg = placement->segment;

        if (placement->is_absolute && config->respect_org) {
            placement->base_address = seg->org;
        } else {
            uint32_t alignment = seg->align;
            if (alignment < config->alignment) {
                alignment = config->alignment;
            }
            current_address = liblink_align_address(current_address, alignment);

            if (config->check_bank_boundaries &&
                !liblink_fits_in_bank(current_address, placement->size)) {
                current_address = liblink_next_bank(current_address);
            }

            placement->base_address = current_address;
        }

        placement->end_address = placement->base_address + placement->size;
        placement->bank = liblink_get_bank(placement->base_address);

        if (placement->base_address < map->lowest_address) {
            map->lowest_address = placement->base_address;
        }
        if (placement->end_address > map->highest_address) {
            map->highest_address = placement->end_address;
        }
        if (placement->bank + 1 > map->banks_used) {
            map->banks_used = placement->bank + 1;
        }

        map->total_size += placement->size;

        if (!placement->is_absolute || !config->respect_org) {
            current_address = placement->end_address;
        }
    }

    return true;
}

bool liblink_map_resolve_symbols(liblink_map_t *map, liblink_symbol_table_t *symbols) {
    if (!map || !symbols) {
        set_error(map, "Invalid parameters to resolve_symbols");
        return false;
    }

    /* Iterate through all symbols in the table */
    for (size_t i = 0; i < symbols->count; i++) {
        liblink_symbol_entry_t *sym = &symbols->entries[i];
        if (sym->type != LIBLINK_SYMBOL_UNDEFINED && sym->segment > 0) {
            liblink_placement_t *placement = liblink_map_find_by_segnum(map, sym->segment);
            if (placement) {
                /* Update symbol value with resolved address */
                sym->value = placement->base_address + sym->value;
                sym->type = LIBLINK_SYMBOL_DEFINED;
            }
        }
    }

    return true;
}

liblink_placement_t* liblink_map_find_placement(
    liblink_map_t *map,
    const liblink_segment_t *segment
) {
    if (!map || !segment) return NULL;

    for (size_t i = 0; i < map->count; i++) {
        if (map->placements[i].segment == segment) {
            return &map->placements[i];
        }
    }

    return NULL;
}

liblink_placement_t* liblink_map_find_by_segnum(
    liblink_map_t *map,
    uint16_t segnum
) {
    if (!map) return NULL;

    for (size_t i = 0; i < map->count; i++) {
        if (map->placements[i].segment &&
            map->placements[i].segment->seg_num == segnum) {
            return &map->placements[i];
        }
    }

    return NULL;
}

/*===========================================================================
 * Validation
 *===========================================================================*/

bool liblink_map_validate(const liblink_map_t *map) {
    if (!map) return false;

    if (liblink_map_has_overlaps(map)) {
        return false;
    }

    if (liblink_map_has_bank_violations(map)) {
        return false;
    }

    return true;
}

bool liblink_map_has_overlaps(const liblink_map_t *map) {
    if (!map || map->count < 2) return false;

    for (size_t i = 0; i < map->count; i++) {
        for (size_t j = i + 1; j < map->count; j++) {
            const liblink_placement_t *a = &map->placements[i];
            const liblink_placement_t *b = &map->placements[j];

            if (a->base_address < b->end_address &&
                b->base_address < a->end_address) {
                return true;
            }
        }
    }

    return false;
}

bool liblink_map_has_bank_violations(const liblink_map_t *map) {
    if (!map) return false;

    for (size_t i = 0; i < map->count; i++) {
        const liblink_placement_t *p = &map->placements[i];
        if (!liblink_fits_in_bank(p->base_address, p->size)) {
            return true;
        }
    }

    return false;
}

/*===========================================================================
 * Output
 *===========================================================================*/

void liblink_map_print(const liblink_map_t *map, FILE *out) {
    if (!map || !out) return;

    fprintf(out, "=== Link Map ===\n\n");

    fprintf(out, "Segments: %zu\n", map->count);
    fprintf(out, "Total Size: %u bytes (0x%X)\n", map->total_size, map->total_size);
    fprintf(out, "Address Range: 0x%08X - 0x%08X\n",
           map->lowest_address, map->highest_address);
    fprintf(out, "Banks Used: %u\n\n", map->banks_used);

    fprintf(out, "%-4s %-20s %-10s %-10s %-10s %-6s\n",
           "Bank", "Segment", "Base", "End", "Size", "Kind");
    fprintf(out, "---- -------------------- ---------- ---------- ---------- ------\n");

    for (size_t i = 0; i < map->count; i++) {
        const liblink_placement_t *p = &map->placements[i];
        const char *segname = p->segment->seg_name;

        fprintf(out, "%-4u %-20s 0x%08X 0x%08X 0x%08X %-6s\n",
               p->bank,
               segname,
               p->base_address,
               p->end_address,
               p->size,
               liblink_kind_name(p->segment->kind));
    }

    fprintf(out, "\n");
}

static const char* symbol_type_str(liblink_symbol_type_t type) {
    switch (type) {
        case LIBLINK_SYMBOL_UNDEFINED: return "UNDEF";
        case LIBLINK_SYMBOL_DEFINED:   return "DEFINED";
        case LIBLINK_SYMBOL_EXPORTED:  return "EXPORT";
        case LIBLINK_SYMBOL_IMPORTED:  return "IMPORT";
        default: return "UNKNOWN";
    }
}

static void json_write_string(FILE *out, const char *value) {
    const unsigned char *p = (const unsigned char *)(value ? value : "");
    for (; *p; p++) {
        switch (*p) {
            case '\"': fputs("\\\"", out); break;
            case '\\': fputs("\\\\", out); break;
            case '\b': fputs("\\b", out); break;
            case '\f': fputs("\\f", out); break;
            case '\n': fputs("\\n", out); break;
            case '\r': fputs("\\r", out); break;
            case '\t': fputs("\\t", out); break;
            default:
                if (*p < 0x20) {
                    fprintf(out, "\\u%04X", (unsigned int)*p);
                } else {
                    fputc(*p, out);
                }
                break;
        }
    }
}

void liblink_map_print_detailed(
    const liblink_map_t *map,
    const liblink_symbol_table_t *symbols,
    FILE *out
) {
    if (!map || !out) return;

    liblink_map_print(map, out);

    if (symbols && symbols->count > 0) {
        fprintf(out, "=== Symbols ===\n\n");

        for (size_t i = 0; i < map->count; i++) {
            const liblink_placement_t *p = &map->placements[i];
            const char *segname = p->segment->seg_name;

            fprintf(out, "Segment: %s (base: 0x%08X)\n", segname, p->base_address);

            /* Iterate symbols in this segment */
            for (size_t j = 0; j < symbols->count; j++) {
                liblink_symbol_entry_t *sym = &symbols->entries[j];
                if (sym->segment == p->segment->seg_num) {
                    fprintf(out, "  0x%08X  %-8s  %s\n",
                           sym->value,
                           symbol_type_str(sym->type),
                           sym->name);
                }
            }
            fprintf(out, "\n");
        }
    }
}

void liblink_map_print_stats(const liblink_map_t *map, FILE *out) {
    if (!map || !out) return;

    fprintf(out, "Link Map Statistics:\n");
    fprintf(out, "  Segments:        %zu\n", map->count);
    fprintf(out, "  Total size:      %u bytes\n", map->total_size);
    fprintf(out, "  Lowest address:  0x%08X\n", map->lowest_address);
    fprintf(out, "  Highest address: 0x%08X\n", map->highest_address);
    fprintf(out, "  Banks used:      %u\n", map->banks_used);

    size_t code_count = 0, data_count = 0, other_count = 0;
    uint32_t code_size = 0, data_size = 0, other_size = 0;

    for (size_t i = 0; i < map->count; i++) {
        uint16_t kind = map->placements[i].segment->kind & 0x00FF;
        uint32_t size = map->placements[i].size;

        if (kind == LIBLINK_KIND_CODE) {
            code_count++;
            code_size += size;
        } else if (kind == LIBLINK_KIND_DATA) {
            data_count++;
            data_size += size;
        } else {
            other_count++;
            other_size += size;
        }
    }

    fprintf(out, "\nBy Type:\n");
    fprintf(out, "  CODE: %zu segments, %u bytes\n", code_count, code_size);
    fprintf(out, "  DATA: %zu segments, %u bytes\n", data_count, data_size);
    fprintf(out, "  Other: %zu segments, %u bytes\n", other_count, other_size);
}

bool liblink_map_export_json(
    const liblink_map_t *map,
    const liblink_symbol_table_t *symbols,
    const char *filename
) {
    if (!map || !filename) return false;

    FILE *f = fopen(filename, "w");
    if (!f) return false;

    fprintf(f, "{\n");
    fprintf(f, "  \"version\": \"1.0\",\n");
    fprintf(f, "  \"total_size\": %u,\n", map->total_size);
    fprintf(f, "  \"lowest_address\": \"0x%08X\",\n", map->lowest_address);
    fprintf(f, "  \"highest_address\": \"0x%08X\",\n", map->highest_address);
    fprintf(f, "  \"banks_used\": %u,\n", map->banks_used);
    fprintf(f, "  \"segment_count\": %zu,\n", map->count);

    fprintf(f, "  \"segments\": [\n");
    for (size_t i = 0; i < map->count; i++) {
        const liblink_placement_t *p = &map->placements[i];
        fprintf(f, "    {\n");
        fprintf(f, "      \"name\": \"");
        json_write_string(f, p->segment->seg_name);
        fprintf(f, "\",\n");
        fprintf(f, "      \"base_address\": \"0x%08X\",\n", p->base_address);
        fprintf(f, "      \"end_address\": \"0x%08X\",\n", p->end_address);
        fprintf(f, "      \"size\": %u,\n", p->size);
        fprintf(f, "      \"bank\": %u,\n", p->bank);
        fprintf(f, "      \"kind\": \"%s\",\n", liblink_kind_name(p->segment->kind));
        fprintf(f, "      \"is_absolute\": %s\n", p->is_absolute ? "true" : "false");
        fprintf(f, "    }%s\n", (i < map->count - 1) ? "," : "");
    }
    fprintf(f, "  ]\n");
    if (symbols && symbols->count > 0) {
        fprintf(f, ",\n");
        fprintf(f, "  \"symbols\": [\n");
        for (size_t i = 0; i < symbols->count; i++) {
            const liblink_symbol_entry_t *sym = &symbols->entries[i];
            fprintf(f, "    {\n");
            fprintf(f, "      \"name\": \"");
            json_write_string(f, sym->name);
            fprintf(f, "\",\n");
            fprintf(f, "      \"value\": \"0x%08X\",\n", sym->value);
            fprintf(f, "      \"segment\": %u,\n", sym->segment);
            fprintf(f, "      \"type\": \"%s\",\n", symbol_type_str(sym->type));
            fprintf(f, "      \"weak\": %s\n", sym->is_weak ? "true" : "false");
            fprintf(f, "    }%s\n", (i < symbols->count - 1) ? "," : "");
        }
        fprintf(f, "  ]\n");
    }

    fprintf(f, "}\n");

    fclose(f);
    return true;
}

/*===========================================================================
 * Utilities
 *===========================================================================*/

const char* liblink_kind_name(uint16_t kind) {
    uint16_t type = kind & 0x00FF;
    switch (type) {
        case LIBLINK_KIND_CODE:     return "CODE";
        case LIBLINK_KIND_DATA:     return "DATA";
        case LIBLINK_KIND_JUMP:     return "JUMP";
        case LIBLINK_KIND_PATHNAME: return "PATH";
        case LIBLINK_KIND_LIBRARY:  return "LIB";
        case LIBLINK_KIND_INIT:     return "INIT";
        default:                    return "OTHER";
    }
}

const char* liblink_kind_description(uint16_t kind) {
    uint16_t type = kind & 0x00FF;
    switch (type) {
        case LIBLINK_KIND_CODE:     return "Code segment";
        case LIBLINK_KIND_DATA:     return "Data segment";
        case LIBLINK_KIND_JUMP:     return "Jump table segment";
        case LIBLINK_KIND_PATHNAME: return "Pathname segment";
        case LIBLINK_KIND_LIBRARY:  return "Library dictionary";
        case LIBLINK_KIND_INIT:     return "Initialization segment";
        default:                    return "Unknown segment type";
    }
}
