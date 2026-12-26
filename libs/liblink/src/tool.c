/**
 * @file tool.c
 * @brief Apple IIgs Tool File Writer
 *
 * Ported from project_rosetta/linker/src/tool_writer.c
 * Adapted to use lib65816 APIs and liblink_ prefix.
 */

#include "liblink.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*===========================================================================
 * Tool Writer Creation and Management
 *===========================================================================*/

liblink_tool_writer_t* liblink_tool_writer_create(
    const liblink_tool_config_t *config,
    liblink_map_t *map,
    liblink_symbol_table_t *symbols
) {
    if (!config || !map || !symbols) {
        fprintf(stderr, "Error: NULL parameters to tool_writer_create\n");
        return NULL;
    }

    if (!liblink_tool_config_validate(config)) {
        return NULL;
    }

    liblink_tool_writer_t *tw = calloc(1, sizeof(liblink_tool_writer_t));
    if (!tw) {
        fprintf(stderr, "Error: Cannot allocate tool writer\n");
        return NULL;
    }

    tw->config = *config;
    tw->map = map;
    tw->symbols = symbols;

    liblink_expressload_config_t el_config = {
        .merge_segments = config->merge_segments,
        .preserve_names = true,
        .base_address = config->base_address,
        .tool_number = config->tool_number
    };

    tw->el = liblink_expressload_from_map(map, symbols, &el_config);
    if (!tw->el) {
        fprintf(stderr, "Error: Failed to generate ExpressLoad structure\n");
        free(tw);
        return NULL;
    }

    tw->total_size = liblink_expressload_calculate_size(tw->el);

    if (config->verbose) {
        printf("Tool writer created:\n");
        printf("  Tool number: %03u\n", config->tool_number);
        printf("  Output file: %s\n", config->output_file);
        printf("  Base address: $%06X\n", config->base_address);
        printf("  Segments: %u\n", tw->el->segment_count);
        printf("  Total size: %u bytes\n", tw->total_size);
    }

    return tw;
}

void liblink_tool_writer_free(liblink_tool_writer_t *tw) {
    if (!tw) return;

    if (tw->el) {
        liblink_expressload_free(tw->el);
    }

    free(tw);
}

/*===========================================================================
 * Tool File Writing
 *===========================================================================*/

bool liblink_tool_writer_write(liblink_tool_writer_t *tw) {
    if (!tw) {
        fprintf(stderr, "Error: NULL tool writer\n");
        return false;
    }

    if (!liblink_expressload_validate(tw->el)) {
        fprintf(stderr, "Error: Invalid ExpressLoad structure\n");
        return false;
    }

    if (tw->config.verbose) {
        printf("Writing Tool file: %s\n", tw->config.output_file);
        liblink_expressload_print(tw->el, true);
    }

    bool success = liblink_expressload_write_file(tw->config.output_file, tw->el);

    if (success) {
        if (tw->config.verbose) {
            printf("Tool file written successfully\n");
            printf("  Size: %u bytes\n", tw->total_size);
        }
    } else {
        fprintf(stderr, "Failed to write Tool file\n");
    }

    return success;
}

bool liblink_tool_write_from_map(
    const liblink_tool_config_t *config,
    liblink_map_t *map,
    liblink_symbol_table_t *symbols
) {
    liblink_tool_writer_t *tw = liblink_tool_writer_create(config, map, symbols);
    if (!tw) {
        return false;
    }

    bool success = liblink_tool_writer_write(tw);

    liblink_tool_writer_free(tw);
    return success;
}

/*===========================================================================
 * Configuration Helpers
 *===========================================================================*/

void liblink_tool_config_init(
    liblink_tool_config_t *config,
    const char *output_file,
    uint16_t tool_number
) {
    if (!config) return;

    memset(config, 0, sizeof(liblink_tool_config_t));

    config->output_file = output_file;
    config->tool_number = tool_number;
    config->base_address = 0x0000;
    config->use_expressload = true;
    config->merge_segments = true;
    config->verbose = false;
}

void liblink_tool_config_init_from_options(
    liblink_tool_config_t *config,
    const char *output_file,
    uint16_t tool_number,
    uint32_t base_address,
    bool merge_segments
) {
    liblink_tool_config_init(config, output_file, tool_number);

    config->base_address = base_address;
    config->merge_segments = merge_segments;
}

/*===========================================================================
 * Validation and Debugging
 *===========================================================================*/

bool liblink_tool_config_validate(const liblink_tool_config_t *config) {
    if (!config) {
        fprintf(stderr, "Error: NULL tool configuration\n");
        return false;
    }

    if (!config->output_file) {
        fprintf(stderr, "Error: No output file specified\n");
        return false;
    }

    if (config->tool_number > 255) {
        fprintf(stderr, "Error: Invalid tool number %u (must be 0-255)\n",
                config->tool_number);
        return false;
    }

    return true;
}

void liblink_tool_writer_print(const liblink_tool_writer_t *tw, bool verbose) {
    if (!tw) {
        printf("NULL tool writer\n");
        return;
    }

    printf("Tool Writer Status:\n");
    printf("  Output: %s\n", tw->config.output_file);
    printf("  Tool number: %03u\n", tw->config.tool_number);
    printf("  Base address: $%06X\n", tw->config.base_address);
    printf("  Merge segments: %s\n", tw->config.merge_segments ? "yes" : "no");
    printf("  Use ExpressLoad: %s\n", tw->config.use_expressload ? "yes" : "no");
    printf("  Total size: %u bytes\n", tw->total_size);

    if (verbose && tw->el) {
        printf("\n");
        liblink_expressload_print(tw->el, verbose);
    }
}

uint32_t liblink_tool_writer_get_size(const liblink_tool_writer_t *tw) {
    if (!tw) return 0;
    return tw->total_size;
}
