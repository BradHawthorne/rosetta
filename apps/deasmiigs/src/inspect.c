/**
 * @file inspect.c
 * @brief OMF file inspection implementation
 *
 * Part of Sprint 7.2 - Archive Tools
 */

#include "inspect.h"
#include <stdlib.h>
#include <string.h>

#ifdef _MSC_VER
#define strdup _strdup
#endif

/*===========================================================================
 * Segment Kind Names
 *===========================================================================*/

static const struct {
    uint16_t kind;
    const char *name;
} kind_names[] = {
    { 0x0000, "Code" },
    { 0x0001, "Data" },
    { 0x0002, "Jump Table" },
    { 0x0004, "Pathname" },
    { 0x0008, "Library Dictionary" },
    { 0x0010, "Initialization" },
    { 0x0011, "Absolute Bank" },
    { 0x0012, "Direct Page/Stack" },
    { 0, NULL }
};

static const struct {
    uint16_t bit;
    const char *name;
} attr_names[] = {
    { 0x0100, "Bank Relative" },
    { 0x0200, "Skip" },
    { 0x0400, "Reload" },
    { 0x0800, "Absolute Bank" },
    { 0x1000, "No Special Memory" },
    { 0x2000, "Position Independent" },
    { 0x4000, "Private" },
    { 0x8000, "Dynamic" },
    { 0, NULL }
};

static void print_json_string(FILE *fp, const char *str) {
    const unsigned char *p = (const unsigned char *)(str ? str : "");
    fputc('"', fp);
    while (*p) {
        switch (*p) {
            case '\"': fputs("\\\"", fp); break;
            case '\\': fputs("\\\\", fp); break;
            case '\b': fputs("\\b", fp); break;
            case '\f': fputs("\\f", fp); break;
            case '\n': fputs("\\n", fp); break;
            case '\r': fputs("\\r", fp); break;
            case '\t': fputs("\\t", fp); break;
            default:
                if (*p < 0x20) {
                    fprintf(fp, "\\u%04X", (unsigned int)*p);
                } else {
                    fputc((char)*p, fp);
                }
                break;
        }
        p++;
    }
    fputc('"', fp);
}

/*===========================================================================
 * Helper Functions
 *===========================================================================*/

const char *inspect_kind_name(uint16_t kind) {
    uint16_t base_kind = kind & 0x001F;
    for (int i = 0; kind_names[i].name; i++) {
        if (kind_names[i].kind == base_kind) {
            return kind_names[i].name;
        }
    }
    return "Unknown";
}

static void format_attributes(uint16_t kind, char *buf, size_t buf_size) {
    buf[0] = '\0';
    uint16_t attrs = kind & 0xFF00;
    bool first = true;

    for (int i = 0; attr_names[i].name; i++) {
        if (attrs & attr_names[i].bit) {
            if (!first) {
                strncat(buf, ", ", buf_size - strlen(buf) - 1);
            }
            strncat(buf, attr_names[i].name, buf_size - strlen(buf) - 1);
            first = false;
        }
    }

    if (buf[0] == '\0') {
        strncpy(buf, "None", buf_size);
    }
}

const char *inspect_detect_toolchain(const omf_file_t *omf) {
    if (!omf || omf->segment_count == 0) return "unknown";

    /* Check segment data for toolchain signatures */
    static const struct {
        const char *name;
        const char *sig;
    } signatures[] = {
        { "apw", "APW " },
        { "apw", "Apple Programmer" },
        { "orca", "ORCA" },
        { "orca", "ByteWorks" },
        { "orca", "Byte Works" },
        { "merlin", "Merlin" },
        { "merlin", "MERLIN" },
        { "tml_pascal", "TML Pascal" },
        { "tml_pascal", "TML Systems" },
        { "gsos", "Apple Computer" },
        { NULL, NULL }
    };

    for (size_t s = 0; s < omf->segment_count; s++) {
        omf_segment_t *seg = &omf->segments[s];
        if (!seg->data || seg->data_len == 0) continue;

        size_t search_len = seg->data_len < 4096 ? seg->data_len : 4096;

        for (int i = 0; signatures[i].name; i++) {
            const char *sig = signatures[i].sig;
            size_t sig_len = strlen(sig);

            for (size_t j = 0; j + sig_len <= search_len; j++) {
                if (memcmp(&seg->data[j], sig, sig_len) == 0) {
                    return signatures[i].name;
                }
            }
        }
    }

    return "unknown";
}

/*===========================================================================
 * Summary Functions
 *===========================================================================*/

void inspect_get_summary(const omf_file_t *omf, inspect_result_t *result) {
    memset(result, 0, sizeof(*result));

    if (!omf) {
        result->valid = false;
        strncpy(result->error, "NULL OMF file", sizeof(result->error) - 1);
        return;
    }

    result->valid = true;
    result->segment_count = (uint32_t)omf->segment_count;

    if (omf->segment_count > 0) {
        result->omf_version = omf->segments[0].version;
    }

    for (size_t i = 0; i < omf->segment_count; i++) {
        omf_segment_t *seg = &omf->segments[i];
        result->total_code += (uint32_t)seg->data_len;
        result->total_relocs += (uint32_t)seg->reloc_count;
        result->total_intersegs += (uint32_t)seg->interseg_count;
        result->total_symbols += (uint32_t)seg->symbol_count;
        result->file_size += seg->byte_count;
    }

    strncpy(result->toolchain, inspect_detect_toolchain(omf),
            sizeof(result->toolchain) - 1);
}

void inspect_print_summary(const char *file_path,
                           const omf_file_t *omf,
                           FILE *fp) {
    inspect_result_t result;
    inspect_get_summary(omf, &result);

    const char *basename = strrchr(file_path, '/');
    if (!basename) basename = strrchr(file_path, '\\');
    if (basename) basename++;
    else basename = file_path;

    fprintf(fp, "\n");
    fprintf(fp, "============================================================\n");
    fprintf(fp, "  OMF FILE: %s\n", basename);
    fprintf(fp, "============================================================\n");
    fprintf(fp, "File size:      %u bytes\n", result.file_size);
    fprintf(fp, "Valid OMF:      %s\n", result.valid ? "Yes" : "No");

    if (!result.valid) {
        fprintf(fp, "Error:          %s\n", result.error);
        return;
    }

    fprintf(fp, "Segments:       %u\n", result.segment_count);
    fprintf(fp, "Total code:     %u bytes\n", result.total_code);
    fprintf(fp, "Relocations:    %u\n", result.total_relocs);
    fprintf(fp, "Intersegments:  %u\n", result.total_intersegs);
    fprintf(fp, "Symbols:        %u\n", result.total_symbols);
    fprintf(fp, "Toolchain:      %s\n", result.toolchain);

    if (result.omf_version > 0) {
        fprintf(fp, "OMF Version:    %u\n", result.omf_version);
    }

    fprintf(fp, "\n");
    fprintf(fp, "Segments:\n");
    fprintf(fp, "------------------------------------------------------------\n");
    fprintf(fp, "%-3s %-20s %-12s %10s %8s %8s\n",
            "#", "Name", "Kind", "Size", "Relocs", "Symbols");
    fprintf(fp, "------------------------------------------------------------\n");

    for (size_t i = 0; i < omf->segment_count; i++) {
        omf_segment_t *seg = &omf->segments[i];
        fprintf(fp, "%-3zu %-20.20s %-12s %10zu %8zu %8zu\n",
                i, seg->seg_name, inspect_kind_name(seg->kind),
                seg->data_len,
                seg->reloc_count + seg->interseg_count,
                seg->symbol_count);
    }

    fprintf(fp, "============================================================\n");
}

/*===========================================================================
 * Detailed Segment Information
 *===========================================================================*/

void inspect_print_segments(const omf_file_t *omf, FILE *fp) {
    if (!omf) return;

    fprintf(fp, "\n");
    for (size_t i = 0; i < omf->segment_count; i++) {
        omf_segment_t *seg = &omf->segments[i];
        char attr_buf[256];
        format_attributes(seg->kind, attr_buf, sizeof(attr_buf));

        fprintf(fp, "============================================================\n");
        fprintf(fp, "SEGMENT %zu: %s\n", i, seg->seg_name);
        fprintf(fp, "============================================================\n");
        fprintf(fp, "  Byte count:     %u\n", seg->byte_count);
        fprintf(fp, "  Reserved:       %u\n", seg->res_space);
        fprintf(fp, "  Length:         %u\n", seg->length);
        fprintf(fp, "  Kind:           0x%04X (%s)\n", seg->kind, inspect_kind_name(seg->kind));
        fprintf(fp, "  Attributes:     %s\n", attr_buf);
        fprintf(fp, "  Version:        %u\n", seg->version);
        fprintf(fp, "  Segment #:      %u\n", seg->seg_num);
        fprintf(fp, "  Entry:          0x%08X\n", seg->entry);
        fprintf(fp, "  Org:            0x%08X\n", seg->org);
        fprintf(fp, "  Align:          0x%08X\n", seg->align);
        fprintf(fp, "  Bank size:      0x%08X\n", seg->bank_size);
        fprintf(fp, "  LC bank:        %u\n", seg->rev);
        if (seg->load_name[0]) {
            fprintf(fp, "  Load name:      %s\n", seg->load_name);
        }
        fprintf(fp, "  Data bytes:     %zu\n", seg->data_len);
        fprintf(fp, "  Relocations:    %zu\n", seg->reloc_count);
        fprintf(fp, "  Intersegments:  %zu\n", seg->interseg_count);
        fprintf(fp, "  Symbols:        %zu\n", seg->symbol_count);
        fprintf(fp, "\n");
    }
}

/*===========================================================================
 * Relocation Information
 *===========================================================================*/

void inspect_print_relocations(const omf_file_t *omf, FILE *fp) {
    if (!omf) return;

    fprintf(fp, "\n");
    fprintf(fp, "============================================================\n");
    fprintf(fp, "RELOCATIONS\n");
    fprintf(fp, "============================================================\n");

    for (size_t s = 0; s < omf->segment_count; s++) {
        omf_segment_t *seg = &omf->segments[s];
        size_t total = seg->reloc_count + seg->interseg_count;

        if (total == 0) continue;

        fprintf(fp, "\nSegment %zu (%s): %zu relocations\n", s, seg->seg_name, total);
        fprintf(fp, "--------------------------------------------------\n");
        fprintf(fp, "%10s %6s %6s %s\n", "Offset", "Size", "Shift", "Type");
        fprintf(fp, "--------------------------------------------------\n");

        /* Print regular relocations */
        size_t limit = seg->reloc_count > 50 ? 50 : seg->reloc_count;
        for (size_t i = 0; i < limit; i++) {
            omf_reloc_t *rel = &seg->relocs[i];
            fprintf(fp, "0x%08X %6u %6d RELOC\n",
                    rel->offset, rel->size, rel->shift);
        }
        if (seg->reloc_count > 50) {
            fprintf(fp, "  ... and %zu more RELOC records\n",
                    seg->reloc_count - 50);
        }

        /* Print intersegment relocations */
        limit = seg->interseg_count > 50 ? 50 : seg->interseg_count;
        for (size_t i = 0; i < limit; i++) {
            omf_interseg_t *iseg = &seg->intersegs[i];
            fprintf(fp, "0x%08X %6u %6d INTERSEG -> Seg %u\n",
                    iseg->offset, iseg->size, iseg->shift, iseg->seg_num);
        }
        if (seg->interseg_count > 50) {
            fprintf(fp, "  ... and %zu more INTERSEG records\n",
                    seg->interseg_count - 50);
        }
    }
}

/*===========================================================================
 * Symbol Table
 *===========================================================================*/

void inspect_print_symbols(const omf_file_t *omf, FILE *fp) {
    if (!omf) return;

    fprintf(fp, "\n");
    fprintf(fp, "============================================================\n");
    fprintf(fp, "SYMBOLS\n");
    fprintf(fp, "============================================================\n");

    for (size_t s = 0; s < omf->segment_count; s++) {
        omf_segment_t *seg = &omf->segments[s];

        if (seg->symbol_count == 0) continue;

        fprintf(fp, "\nSegment %zu (%s): %zu symbols\n", s, seg->seg_name, seg->symbol_count);
        fprintf(fp, "--------------------------------------------------\n");
        fprintf(fp, "%-30s %10s %s\n", "Name", "Value", "Type");
        fprintf(fp, "--------------------------------------------------\n");

        for (size_t i = 0; i < seg->symbol_count; i++) {
            omf_symbol_t *sym = &seg->symbols[i];
            const char *type_str;
            switch (sym->type) {
                case 0: type_str = "LOCAL"; break;
                case 1: type_str = "GLOBAL"; break;
                case 2: type_str = "EQU"; break;
                case 3: type_str = "GEQU"; break;
                default: type_str = "?"; break;
            }
            fprintf(fp, "%-30.30s 0x%08X %s\n",
                    sym->name, sym->value, type_str);
        }
    }
}

/*===========================================================================
 * Hex Dump
 *===========================================================================*/

void inspect_print_hex(const omf_file_t *omf, int max_bytes, FILE *fp) {
    if (!omf) return;

    fprintf(fp, "\n");
    fprintf(fp, "============================================================\n");
    fprintf(fp, "HEX DUMP\n");
    fprintf(fp, "============================================================\n");

    for (size_t s = 0; s < omf->segment_count; s++) {
        omf_segment_t *seg = &omf->segments[s];

        fprintf(fp, "\nSegment %zu (%s):\n", s, seg->seg_name);
        fprintf(fp, "--------------------------------------------------\n");

        if (!seg->data || seg->data_len == 0) {
            fprintf(fp, "  (no data)\n");
            continue;
        }

        size_t dump_len = seg->data_len;
        if (max_bytes > 0 && dump_len > (size_t)max_bytes) {
            dump_len = (size_t)max_bytes;
        }

        for (size_t i = 0; i < dump_len; i += 16) {
            /* Offset */
            fprintf(fp, "  %04zX: ", i);

            /* Hex bytes */
            for (size_t j = 0; j < 16; j++) {
                if (i + j < dump_len) {
                    fprintf(fp, "%02X ", seg->data[i + j]);
                } else {
                    fprintf(fp, "   ");
                }
            }

            /* ASCII */
            fprintf(fp, " ");
            for (size_t j = 0; j < 16 && i + j < dump_len; j++) {
                uint8_t b = seg->data[i + j];
                fprintf(fp, "%c", (b >= 32 && b < 127) ? b : '.');
            }

            fprintf(fp, "\n");
        }

        if (seg->data_len > dump_len) {
            fprintf(fp, "  ... (%zu more bytes)\n", seg->data_len - dump_len);
        }
    }
}

/*===========================================================================
 * JSON Output
 *===========================================================================*/

void inspect_print_json(const char *file_path,
                        const omf_file_t *omf,
                        const inspect_options_t *options,
                        FILE *fp) {
    inspect_result_t result;
    inspect_get_summary(omf, &result);

    const char *basename = strrchr(file_path, '/');
    if (!basename) basename = strrchr(file_path, '\\');
    if (basename) basename++;
    else basename = file_path;

    fprintf(fp, "{\n");
    fprintf(fp, "  \"path\": ");
    print_json_string(fp, basename);
    fprintf(fp, ",\n");
    fprintf(fp, "  \"file_size\": %u,\n", result.file_size);
    fprintf(fp, "  \"valid\": %s,\n", result.valid ? "true" : "false");
    fprintf(fp, "  \"toolchain\": ");
    print_json_string(fp, result.toolchain);
    fprintf(fp, ",\n");
    fprintf(fp, "  \"omf_version\": %u,\n", result.omf_version);
    fprintf(fp, "  \"total_code_bytes\": %u,\n", result.total_code);
    fprintf(fp, "  \"total_relocations\": %u,\n", result.total_relocs);
    fprintf(fp, "  \"total_symbols\": %u,\n", result.total_symbols);
    fprintf(fp, "  \"segments\": [\n");

    for (size_t i = 0; i < omf->segment_count; i++) {
        omf_segment_t *seg = &omf->segments[i];
        char attr_buf[256];
        format_attributes(seg->kind, attr_buf, sizeof(attr_buf));

        fprintf(fp, "    {\n");
        fprintf(fp, "      \"index\": %zu,\n", i);
        fprintf(fp, "      \"name\": ");
        print_json_string(fp, seg->seg_name);
        fprintf(fp, ",\n");
        fprintf(fp, "      \"kind\": %u,\n", seg->kind);
        fprintf(fp, "      \"kind_name\": ");
        print_json_string(fp, inspect_kind_name(seg->kind));
        fprintf(fp, ",\n");
        fprintf(fp, "      \"version\": %u,\n", seg->version);
        fprintf(fp, "      \"byte_count\": %u,\n", seg->byte_count);
        fprintf(fp, "      \"code_bytes\": %zu,\n", seg->data_len);
        fprintf(fp, "      \"relocations\": %zu,\n", seg->reloc_count + seg->interseg_count);
        fprintf(fp, "      \"symbols\": %zu,\n", seg->symbol_count);
        fprintf(fp, "      \"attributes\": ");
        print_json_string(fp, attr_buf);
        fprintf(fp, "\n");
        fprintf(fp, "    }%s\n", (i < omf->segment_count - 1) ? "," : "");
    }

    fprintf(fp, "  ]\n");
    fprintf(fp, "}\n");

    (void)options;  /* Currently unused, reserved for future options */
}

/*===========================================================================
 * Main Inspection Functions
 *===========================================================================*/

bool inspect_omf_file(const char *file_path,
                      const inspect_options_t *options,
                      FILE *fp) {
    inspect_options_t opts = INSPECT_OPTIONS_DEFAULT;
    if (options) {
        opts = *options;
    }

    omf_file_t *omf = omf_file_read(file_path);
    if (!omf) {
        fprintf(fp, "Error: Cannot read OMF file: %s\n", file_path);
        return false;
    }

    if (opts.json_output) {
        inspect_print_json(file_path, omf, &opts, fp);
    } else {
        inspect_print_summary(file_path, omf, fp);

        if (opts.show_segments) {
            inspect_print_segments(omf, fp);
        }

        if (opts.show_relocations) {
            inspect_print_relocations(omf, fp);
        }

        if (opts.show_symbols) {
            inspect_print_symbols(omf, fp);
        }

        if (opts.show_hex) {
            inspect_print_hex(omf, opts.hex_limit, fp);
        }
    }

    omf_file_free(omf);
    return true;
}

void inspect_omf(const omf_file_t *omf,
                 const inspect_options_t *options,
                 FILE *fp) {
    if (!omf || !fp) return;

    inspect_options_t opts = INSPECT_OPTIONS_DEFAULT;
    if (options) {
        opts = *options;
    }

    if (opts.json_output) {
        inspect_print_json("(loaded)", omf, &opts, fp);
    } else {
        inspect_print_summary("(loaded)", omf, fp);

        if (opts.show_segments) {
            inspect_print_segments(omf, fp);
        }

        if (opts.show_relocations) {
            inspect_print_relocations(omf, fp);
        }

        if (opts.show_symbols) {
            inspect_print_symbols(omf, fp);
        }

        if (opts.show_hex) {
            inspect_print_hex(omf, opts.hex_limit, fp);
        }
    }
}
