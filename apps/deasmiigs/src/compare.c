/**
 * @file compare.c
 * @brief OMF and assembly file comparison tools
 *
 * Part of Sprint 7.3 - Comparison Tools
 */

#include "compare.h"
#include "platform_compat.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/*===========================================================================
 * Helper Functions
 *===========================================================================*/

static const char *basename_path(const char *path) {
    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    const char *last = slash > backslash ? slash : backslash;
    return last ? last + 1 : path;
}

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

static uint8_t *read_file_bytes(const char *path, size_t *size_out) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        *size_out = 0;
        return NULL;
    }

    fseek(fp, 0, SEEK_END);
    size_t size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    uint8_t *data = (uint8_t *)malloc(size);
    if (!data) {
        fclose(fp);
        *size_out = 0;
        return NULL;
    }

    size_t read = fread(data, 1, size, fp);
    fclose(fp);

    if (read != size) {
        free(data);
        *size_out = 0;
        return NULL;
    }

    *size_out = size;
    return data;
}

/*===========================================================================
 * Segment Comparison
 *===========================================================================*/

static void compare_segments(const omf_segment_t *seg1, const omf_segment_t *seg2,
                             const cmp_options_t *options,
                             cmp_segment_result_t *result) {
    result->identical = true;
    result->header_diffs = NULL;
    result->header_diff_count = 0;
    result->byte_diffs = NULL;
    result->byte_diff_count = 0;
    result->byte_diff_total = 0;

    /* Allocate space for potential header diffs */
    cmp_header_diff_t temp_hdiffs[10];
    size_t hcount = 0;

    /* Compare header fields */
    #define CHECK_FIELD(name, v1, v2) do { \
        if ((v1) != (v2)) { \
            temp_hdiffs[hcount].field_name = name; \
            temp_hdiffs[hcount].value1 = (uint32_t)(v1); \
            temp_hdiffs[hcount].value2 = (uint32_t)(v2); \
            hcount++; \
            result->identical = false; \
        } \
    } while(0)

    CHECK_FIELD("byte_count", seg1->byte_count, seg2->byte_count);
    CHECK_FIELD("res_space", seg1->res_space, seg2->res_space);
    CHECK_FIELD("length", seg1->length, seg2->length);
    CHECK_FIELD("kind", seg1->kind, seg2->kind);
    CHECK_FIELD("version", seg1->version, seg2->version);
    CHECK_FIELD("seg_num", seg1->seg_num, seg2->seg_num);
    CHECK_FIELD("entry", seg1->entry, seg2->entry);

    #undef CHECK_FIELD

    /* Check name difference */
    if (strcmp(seg1->load_name, seg2->load_name) != 0) {
        temp_hdiffs[hcount].field_name = "name";
        temp_hdiffs[hcount].value1 = 0;  /* Names stored separately */
        temp_hdiffs[hcount].value2 = 0;
        hcount++;
        result->identical = false;
    }

    /* Copy header diffs */
    if (hcount > 0) {
        result->header_diffs = (cmp_header_diff_t *)malloc(hcount * sizeof(cmp_header_diff_t));
        if (result->header_diffs) {
            memcpy(result->header_diffs, temp_hdiffs, hcount * sizeof(cmp_header_diff_t));
            result->header_diff_count = hcount;
        }
    }

    /* Compare data bytes.
     *
     * Ledger DSM-04: these read `data_size` -- the realloc CAPACITY, which
     * `omf_segment_append` doubles and never zero-fills -- instead of `data_len`,
     * the number of bytes actually in the segment. The comparison therefore ran
     * over uninitialised heap past the end of the content.
     *
     * The symptom was not a wrong answer but a NON-DETERMINISTIC one: two
     * 140-byte OMFs with 0- and 7-byte segments reported 20 and 33 differing
     * bytes at $0178 and $0FE8, and two identical consecutive runs disagreed.
     * `result->data_size1/2` keep their names -- they are the report's fields --
     * but now carry the content length, which is what a reader of
     * "Data size: N vs M bytes" has always assumed they meant. */
    result->data_size1 = seg1->data_len > UINT32_MAX ? UINT32_MAX : (uint32_t)seg1->data_len;
    result->data_size2 = seg2->data_len > UINT32_MAX ? UINT32_MAX : (uint32_t)seg2->data_len;

    if (seg1->data && seg2->data) {
        size_t min_size = seg1->data_len < seg2->data_len ? seg1->data_len : seg2->data_len;

        /* Count differences */
        size_t diff_count = 0;
        for (size_t i = 0; i < min_size; i++) {
            if (seg1->data[i] != seg2->data[i]) {
                diff_count++;
            }
        }

        /* Add size difference */
        if (seg1->data_len != seg2->data_len) {
            diff_count += (seg1->data_len > seg2->data_len ?
                          seg1->data_len - seg2->data_len :
                          seg2->data_len - seg1->data_len);
            result->identical = false;
        }

        result->byte_diff_total = diff_count;

        if (diff_count > 0) {
            result->identical = false;

            /* Allocate byte diffs (limited by max_byte_diffs) */
            int max_diffs = options->max_byte_diffs > 0 ? options->max_byte_diffs : (int)diff_count;
            if ((int)diff_count < max_diffs) max_diffs = (int)diff_count;

            result->byte_diffs = (cmp_byte_diff_t *)malloc(max_diffs * sizeof(cmp_byte_diff_t));
            if (result->byte_diffs) {
                size_t bcount = 0;
                for (size_t i = 0; i < min_size && (int)bcount < max_diffs; i++) {
                    if (seg1->data[i] != seg2->data[i]) {
                        result->byte_diffs[bcount].offset = (uint32_t)i;
                        result->byte_diffs[bcount].byte1 = seg1->data[i];
                        result->byte_diffs[bcount].byte2 = seg2->data[i];
                        bcount++;
                    }
                }
                result->byte_diff_count = bcount;
            }
        }
    } else if (seg1->data || seg2->data) {
        /* One has data, one doesn't */
        result->identical = false;
        result->byte_diff_total = seg1->data ? seg1->data_len : seg2->data_len;
    }
}

/*===========================================================================
 * OMF Comparison API
 *===========================================================================*/

bool cmp_omf_files(const char *file1, const char *file2,
                   const cmp_options_t *options,
                   cmp_omf_result_t *result) {
    memset(result, 0, sizeof(*result));

    /* Read raw file bytes for size comparison */
    size_t size1, size2;
    uint8_t *data1 = read_file_bytes(file1, &size1);
    uint8_t *data2 = read_file_bytes(file2, &size2);

    if (!data1) {
        snprintf(result->error, sizeof(result->error), "Cannot read file: %s", file1);
        free(data2);
        return false;
    }
    if (!data2) {
        snprintf(result->error, sizeof(result->error), "Cannot read file: %s", file2);
        free(data1);
        return false;
    }

    result->file_size1 = (uint32_t)size1;
    result->file_size2 = (uint32_t)size2;
    result->size_diff = (int32_t)(size2 - size1);

    /* Quick check: are files byte-identical? */
    if (size1 == size2 && memcmp(data1, data2, size1) == 0) {
        result->identical = true;
        snprintf(result->summary, sizeof(result->summary), "Files are identical");
        free(data1);
        free(data2);
        return true;
    }

    result->identical = false;

    /* Parse OMF files */
    omf_file_t *omf1 = omf_file_read(file1);
    omf_file_t *omf2 = omf_file_read(file2);

    if (!omf1 || !omf2) {
        snprintf(result->error, sizeof(result->error), "Cannot parse OMF files");
        free(data1);
        free(data2);
        if (omf1) omf_file_free(omf1);
        if (omf2) omf_file_free(omf2);
        return false;
    }

    /* Compare */
    cmp_omf(omf1, omf2, data1, size1, data2, size2, options, result);

    free(data1);
    free(data2);
    omf_file_free(omf1);
    omf_file_free(omf2);

    return true;
}

void cmp_omf(const omf_file_t *omf1, const omf_file_t *omf2,
             const uint8_t *data1, size_t size1,
             const uint8_t *data2, size_t size2,
             const cmp_options_t *options,
             cmp_omf_result_t *result) {

    result->file_size1 = (uint32_t)size1;
    result->file_size2 = (uint32_t)size2;
    result->size_diff = (int32_t)(size2 - size1);
    result->segment_count1 = (uint32_t)omf1->segment_count;
    result->segment_count2 = (uint32_t)omf2->segment_count;

    /* Quick byte comparison */
    if (size1 == size2 && memcmp(data1, data2, size1) == 0) {
        result->identical = true;
        snprintf(result->summary, sizeof(result->summary), "Files are identical");
        return;
    }

    result->identical = false;

    /* Allocate segment results */
    size_t max_segs = omf1->segment_count > omf2->segment_count ?
                      omf1->segment_count : omf2->segment_count;
    result->segments = (cmp_segment_result_t *)calloc(max_segs, sizeof(cmp_segment_result_t));
    result->segment_count = max_segs;

    /* Compare corresponding segments */
    for (size_t i = 0; i < max_segs; i++) {
        cmp_segment_result_t *seg_result = &result->segments[i];
        seg_result->seg_index = (int)i;

        if (i >= omf1->segment_count) {
            /* Segment only in file 2 */
            seg_result->only_in_file2 = true;
            seg_result->identical = false;
            strncpy(seg_result->seg_name, omf2->segments[i].load_name, sizeof(seg_result->seg_name) - 1);
            result->segments_only_file2++;
        } else if (i >= omf2->segment_count) {
            /* Segment only in file 1 */
            seg_result->only_in_file1 = true;
            seg_result->identical = false;
            strncpy(seg_result->seg_name, omf1->segments[i].load_name, sizeof(seg_result->seg_name) - 1);
            result->segments_only_file1++;
        } else {
            /* Compare segments */
            strncpy(seg_result->seg_name, omf1->segments[i].load_name, sizeof(seg_result->seg_name) - 1);
            compare_segments(&omf1->segments[i], &omf2->segments[i], options, seg_result);

            if (seg_result->identical) {
                result->segments_identical++;
            } else {
                result->segments_different++;
            }
        }
    }

    /* Generate summary */
    if (result->segments_different == 0 && result->segments_only_file1 == 0 && result->segments_only_file2 == 0) {
        snprintf(result->summary, sizeof(result->summary),
                 "Files differ but all segments match (size diff: %+d bytes)",
                 result->size_diff);
    } else {
        snprintf(result->summary, sizeof(result->summary),
                 "%u segment(s) differ, size diff: %+d bytes",
                 result->segments_different + result->segments_only_file1 + result->segments_only_file2,
                 result->size_diff);
    }
}

void cmp_omf_result_free(cmp_omf_result_t *result) {
    if (result->segments) {
        for (size_t i = 0; i < result->segment_count; i++) {
            free(result->segments[i].header_diffs);
            free(result->segments[i].byte_diffs);
        }
        free(result->segments);
    }
    memset(result, 0, sizeof(*result));
}

/*===========================================================================
 * Output Functions
 *===========================================================================*/

void cmp_print_result(const cmp_omf_result_t *result,
                      const char *file1, const char *file2,
                      FILE *fp) {
    fprintf(fp, "\n");
    fprintf(fp, "======================================================================\n");
    fprintf(fp, "              OMF FILE COMPARISON\n");
    fprintf(fp, "======================================================================\n");
    fprintf(fp, "File 1: %s (%u bytes)\n", basename_path(file1), result->file_size1);
    fprintf(fp, "File 2: %s (%u bytes)\n", basename_path(file2), result->file_size2);
    fprintf(fp, "\n");

    if (result->identical) {
        fprintf(fp, "IDENTICAL: Files are byte-for-byte identical\n");
        fprintf(fp, "======================================================================\n");
        return;
    }

    /* Size difference */
    if (result->size_diff != 0) {
        fprintf(fp, "Size difference: %+d bytes\n", result->size_diff);
    }
    fprintf(fp, "Segments: %u vs %u\n", result->segment_count1, result->segment_count2);
    fprintf(fp, "\n");

    /* Segment summary */
    fprintf(fp, "SEGMENT SUMMARY\n");
    fprintf(fp, "----------------------------------------------------------------------\n");
    fprintf(fp, "  Identical:      %u\n", result->segments_identical);
    fprintf(fp, "  Different:      %u\n", result->segments_different);
    fprintf(fp, "  Only in file 1: %u\n", result->segments_only_file1);
    fprintf(fp, "  Only in file 2: %u\n", result->segments_only_file2);
    fprintf(fp, "\n");

    /* Segment details */
    bool has_diffs = false;
    for (size_t i = 0; i < result->segment_count; i++) {
        const cmp_segment_result_t *seg = &result->segments[i];
        if (seg->identical) continue;

        if (!has_diffs) {
            fprintf(fp, "SEGMENT DIFFERENCES\n");
            fprintf(fp, "----------------------------------------------------------------------\n");
            has_diffs = true;
        }

        fprintf(fp, "\n  Segment %d: %s\n", seg->seg_index, seg->seg_name);

        if (seg->only_in_file1) {
            fprintf(fp, "    [Only in file 1]\n");
            continue;
        }
        if (seg->only_in_file2) {
            fprintf(fp, "    [Only in file 2]\n");
            continue;
        }

        /* Header differences */
        if (seg->header_diff_count > 0) {
            fprintf(fp, "    Header differences:\n");
            for (size_t j = 0; j < seg->header_diff_count; j++) {
                const cmp_header_diff_t *hd = &seg->header_diffs[j];
                if (strcmp(hd->field_name, "name") == 0) {
                    fprintf(fp, "      %s: different names\n", hd->field_name);
                } else {
                    fprintf(fp, "      %s: %u -> %u\n", hd->field_name, hd->value1, hd->value2);
                }
            }
        }

        /* Data differences */
        if (seg->byte_diff_total > 0) {
            fprintf(fp, "    Data differences: %zu byte(s) differ\n", seg->byte_diff_total);
            if (seg->byte_diff_count > 0) {
                for (size_t j = 0; j < seg->byte_diff_count && j < 10; j++) {
                    const cmp_byte_diff_t *bd = &seg->byte_diffs[j];
                    fprintf(fp, "      +0x%04X: $%02X -> $%02X\n",
                            bd->offset, bd->byte1, bd->byte2);
                }
                if (seg->byte_diff_count > 10) {
                    fprintf(fp, "      ... and %zu more differences\n",
                            seg->byte_diff_total - 10);
                }
            }
        }

        /* Size info */
        if (seg->data_size1 != seg->data_size2) {
            fprintf(fp, "    Data size: %u vs %u bytes\n", seg->data_size1, seg->data_size2);
        }
    }

    fprintf(fp, "\n");
    fprintf(fp, "======================================================================\n");
    fprintf(fp, "Summary: %s\n", result->summary);
    fprintf(fp, "======================================================================\n");
}

void cmp_print_json(const cmp_omf_result_t *result,
                    const char *file1, const char *file2,
                    FILE *fp) {
    fprintf(fp, "{\n");
    fprintf(fp, "  \"identical\": %s,\n", result->identical ? "true" : "false");
    fprintf(fp, "  \"file1\": ");
    print_json_string(fp, file1);
    fprintf(fp, ",\n");
    fprintf(fp, "  \"file2\": ");
    print_json_string(fp, file2);
    fprintf(fp, ",\n");
    fprintf(fp, "  \"file1_size\": %u,\n", result->file_size1);
    fprintf(fp, "  \"file2_size\": %u,\n", result->file_size2);
    fprintf(fp, "  \"size_diff\": %d,\n", result->size_diff);
    fprintf(fp, "  \"segment_count1\": %u,\n", result->segment_count1);
    fprintf(fp, "  \"segment_count2\": %u,\n", result->segment_count2);
    fprintf(fp, "  \"segments_identical\": %u,\n", result->segments_identical);
    fprintf(fp, "  \"segments_different\": %u,\n", result->segments_different);
    fprintf(fp, "  \"summary\": ");
    print_json_string(fp, result->summary);
    fprintf(fp, ",\n");

    /* Segment details */
    fprintf(fp, "  \"segment_diffs\": [\n");
    bool first = true;
    for (size_t i = 0; i < result->segment_count; i++) {
        const cmp_segment_result_t *seg = &result->segments[i];
        if (seg->identical) continue;

        if (!first) fprintf(fp, ",\n");
        first = false;

        fprintf(fp, "    {\n");
        fprintf(fp, "      \"index\": %d,\n", seg->seg_index);
        fprintf(fp, "      \"name\": ");
        print_json_string(fp, seg->seg_name);
        fprintf(fp, ",\n");

        if (seg->only_in_file1) {
            fprintf(fp, "      \"issue\": \"Only in file 1\"\n");
        } else if (seg->only_in_file2) {
            fprintf(fp, "      \"issue\": \"Only in file 2\"\n");
        } else {
            fprintf(fp, "      \"header_diffs\": %zu,\n", seg->header_diff_count);
            fprintf(fp, "      \"byte_diffs\": %zu,\n", seg->byte_diff_total);
            fprintf(fp, "      \"data_size1\": %u,\n", seg->data_size1);
            fprintf(fp, "      \"data_size2\": %u\n", seg->data_size2);
        }

        fprintf(fp, "    }");
    }
    fprintf(fp, "\n  ]\n");
    fprintf(fp, "}\n");
}

void cmp_print_hex_diff(const uint8_t *data1, size_t size1,
                        const uint8_t *data2, size_t size2,
                        const cmp_omf_result_t *result,
                        int context, FILE *fp) {
    (void)result;  /* May use for segment-aware display later */

    fprintf(fp, "\nHEX DUMP DIFF\n");
    fprintf(fp, "----------------------------------------------------------------------\n");

    size_t max_size = size1 > size2 ? size1 : size2;

    /* Find diff regions */
    typedef struct { size_t start; size_t end; } region_t;
    region_t regions[64];
    size_t region_count = 0;
    bool in_diff = false;
    size_t diff_start = 0;

    for (size_t i = 0; i < max_size && region_count < 64; i++) {
        uint8_t b1 = i < size1 ? data1[i] : 0xFF;
        uint8_t b2 = i < size2 ? data2[i] : 0xFF;
        bool diff = (b1 != b2) || (i >= size1) || (i >= size2);

        if (diff && !in_diff) {
            diff_start = i;
            in_diff = true;
        } else if (!diff && in_diff) {
            regions[region_count].start = diff_start;
            regions[region_count].end = i;
            region_count++;
            in_diff = false;
        }
    }
    if (in_diff && region_count < 64) {
        regions[region_count].start = diff_start;
        regions[region_count].end = max_size;
        region_count++;
    }

    /* Print diff regions with context */
    size_t max_regions = region_count < 5 ? region_count : 5;
    for (size_t r = 0; r < max_regions; r++) {
        size_t start = regions[r].start;
        size_t end = regions[r].end;

        size_t ctx_start = start >= (size_t)(context * 16) ? start - context * 16 : 0;
        size_t ctx_end = end + context * 16 < max_size ? end + context * 16 : max_size;

        /* Align to 16-byte boundary */
        ctx_start = (ctx_start / 16) * 16;

        fprintf(fp, "\nDifference at 0x%04zX - 0x%04zX (%zu bytes):\n", start, end, end - start);
        fprintf(fp, "         File 1                              File 2\n");
        fprintf(fp, "         ------------------------             ------------------------\n");

        for (size_t row = ctx_start; row < ctx_end; row += 16) {
            /* File 1 */
            fprintf(fp, "0x%04zX:  ", row);
            for (int i = 0; i < 16; i++) {
                size_t offset = row + i;
                if (offset < size1) {
                    bool is_diff = (offset >= start && offset < end);
                    if (is_diff) {
                        fprintf(fp, "*%02X ", data1[offset]);
                    } else {
                        fprintf(fp, " %02X ", data1[offset]);
                    }
                } else {
                    fprintf(fp, " -- ");
                }
            }

            fprintf(fp, "  ");

            /* File 2 */
            for (int i = 0; i < 16; i++) {
                size_t offset = row + i;
                if (offset < size2) {
                    bool is_diff = (offset >= start && offset < end);
                    if (is_diff) {
                        fprintf(fp, "*%02X ", data2[offset]);
                    } else {
                        fprintf(fp, " %02X ", data2[offset]);
                    }
                } else {
                    fprintf(fp, " -- ");
                }
            }
            fprintf(fp, "\n");
        }
    }

    if (region_count > 5) {
        fprintf(fp, "\n... and %zu more difference regions\n", region_count - 5);
    }
}

/*===========================================================================
 * Assembly File Comparison
 *===========================================================================*/

/* Simple line-based diff for assembly files */

static char *normalize_asm_line(const char *line, const cmp_asm_options_t *options) {
    char *result = strdup(line);
    if (!result) return NULL;

    /* Remove trailing whitespace */
    size_t len = strlen(result);
    while (len > 0 && (result[len-1] == '\n' || result[len-1] == '\r' ||
                       result[len-1] == ' ' || result[len-1] == '\t')) {
        result[--len] = '\0';
    }

    if (options->ignore_comments) {
        /* Remove comments (starting with ;) */
        char *comment = strchr(result, ';');
        if (comment) *comment = '\0';
    }

    if (options->ignore_whitespace) {
        /* Normalize whitespace to single spaces */
        char *src = result;
        char *dst = result;
        bool in_space = false;
        while (*src) {
            if (*src == ' ' || *src == '\t') {
                if (!in_space) {
                    *dst++ = ' ';
                    in_space = true;
                }
            } else {
                *dst++ = *src;
                in_space = false;
            }
            src++;
        }
        *dst = '\0';
    }

    if (options->ignore_case) {
        for (char *p = result; *p; p++) {
            *p = (char)tolower(*p);
        }
    }

    if (options->ignore_addresses) {
        /* Replace $XXXX patterns with $ADDR */
        /* Simplified: just leave as-is for now */
    }

    return result;
}

static char **read_lines(const char *path, size_t *count_out) {
    FILE *fp = fopen(path, "r");
    if (!fp) {
        *count_out = 0;
        return NULL;
    }

    /* Count lines */
    size_t capacity = 1024;
    size_t count = 0;
    char **lines = (char **)malloc(capacity * sizeof(char *));
    if (!lines) {
        fclose(fp);
        *count_out = 0;
        return NULL;
    }

    char buf[4096];
    while (fgets(buf, sizeof(buf), fp)) {
        if (count >= capacity) {
            capacity *= 2;
            char **new_lines = (char **)realloc(lines, capacity * sizeof(char *));
            if (!new_lines) break;
            lines = new_lines;
        }
        lines[count++] = strdup(buf);
    }

    fclose(fp);
    *count_out = count;
    return lines;
}

static void free_lines(char **lines, size_t count) {
    for (size_t i = 0; i < count; i++) {
        free(lines[i]);
    }
    free(lines);
}

bool cmp_asm_files(const char *file1, const char *file2,
                   const cmp_asm_options_t *options,
                   cmp_asm_stats_t *stats,
                   FILE *fp) {
    memset(stats, 0, sizeof(*stats));

    /* Read files */
    size_t count1, count2;
    char **lines1 = read_lines(file1, &count1);
    char **lines2 = read_lines(file2, &count2);

    if (!lines1 || !lines2) {
        free_lines(lines1, count1);
        free_lines(lines2, count2);
        return false;
    }

    stats->lines_file1 = (uint32_t)count1;
    stats->lines_file2 = (uint32_t)count2;

    /* Normalize lines */
    char **norm1 = (char **)malloc(count1 * sizeof(char *));
    char **norm2 = (char **)malloc(count2 * sizeof(char *));

    for (size_t i = 0; i < count1; i++) {
        norm1[i] = normalize_asm_line(lines1[i], options);
    }
    for (size_t i = 0; i < count2; i++) {
        norm2[i] = normalize_asm_line(lines2[i], options);
    }

    /* Simple LCS-based diff */
    /* For simplicity, just compare line by line */
    size_t i = 0, j = 0;
    uint32_t equal = 0, inserted = 0, deleted = 0, changed = 0;
    uint32_t blocks = 0;
    bool in_change = false;

    while (i < count1 || j < count2) {
        if (i >= count1) {
            /* Remaining lines only in file 2 */
            if (fp && !in_change) {
                fprintf(fp, "@@ -%zu,0 +%zu,%zu @@\n", i+1, j+1, count2-j);
            }
            while (j < count2) {
                if (fp) fprintf(fp, "+ %s", lines2[j]);
                inserted++;
                j++;
            }
            if (!in_change) { blocks++; in_change = true; }
        } else if (j >= count2) {
            /* Remaining lines only in file 1 */
            if (fp && !in_change) {
                fprintf(fp, "@@ -%zu,%zu +%zu,0 @@\n", i+1, count1-i, j+1);
            }
            while (i < count1) {
                if (fp) fprintf(fp, "- %s", lines1[i]);
                deleted++;
                i++;
            }
            if (!in_change) { blocks++; in_change = true; }
        } else if (strcmp(norm1[i], norm2[j]) == 0) {
            /* Lines match */
            equal++;
            in_change = false;
            i++;
            j++;
        } else {
            /* Lines differ */
            if (!in_change) {
                if (fp) fprintf(fp, "@@ -%zu +%zu @@\n", i+1, j+1);
                blocks++;
                in_change = true;
            }
            if (fp) fprintf(fp, "- %s", lines1[i]);
            if (fp) fprintf(fp, "+ %s", lines2[j]);
            changed++;
            i++;
            j++;
        }
    }

    stats->lines_equal = equal;
    stats->lines_inserted = inserted;
    stats->lines_deleted = deleted;
    stats->lines_changed = changed;
    stats->blocks_changed = blocks;

    uint32_t total = equal + inserted + deleted + changed;
    stats->similarity = total > 0 ? (float)equal / (float)total : 1.0f;

    /* Cleanup */
    for (size_t k = 0; k < count1; k++) free(norm1[k]);
    for (size_t k = 0; k < count2; k++) free(norm2[k]);
    free(norm1);
    free(norm2);
    free_lines(lines1, count1);
    free_lines(lines2, count2);

    return stats->lines_inserted == 0 && stats->lines_deleted == 0 && stats->lines_changed == 0;
}

void cmp_asm_print_stats(const cmp_asm_stats_t *stats,
                         const char *file1, const char *file2,
                         FILE *fp) {
    fprintf(fp, "\n");
    fprintf(fp, "==================================================\n");
    fprintf(fp, "       ASM DIFF STATISTICS\n");
    fprintf(fp, "==================================================\n");
    fprintf(fp, "\n");
    fprintf(fp, "  %s: %u lines\n", basename_path(file1), stats->lines_file1);
    fprintf(fp, "  %s: %u lines\n", basename_path(file2), stats->lines_file2);
    fprintf(fp, "\n");
    fprintf(fp, "  Equal lines:    %u\n", stats->lines_equal);
    fprintf(fp, "  Inserted lines: %u\n", stats->lines_inserted);
    fprintf(fp, "  Deleted lines:  %u\n", stats->lines_deleted);
    fprintf(fp, "  Changed lines:  %u\n", stats->lines_changed);
    fprintf(fp, "\n");
    fprintf(fp, "  Changed blocks: %u\n", stats->blocks_changed);
    fprintf(fp, "  Similarity:     %.1f%%\n", stats->similarity * 100.0f);
    fprintf(fp, "==================================================\n");
}
