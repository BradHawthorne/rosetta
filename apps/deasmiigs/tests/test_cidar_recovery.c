/**
 * @file test_cidar_recovery.c
 * @brief Recovery regression tests
 *
 * Validates relocation/intersegment-driven heuristic target recovery using
 * synthetic OMF fixtures and the disasm_execute() pipeline.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "deasmiigs.h"
#include "lib65816_omf.h"

static int g_passed = 0;
static int g_failed = 0;

#define TEST_ASSERT(cond, msg) do { \
    if (cond) { \
        g_passed++; \
        printf("  PASS: %s\n", msg); \
    } else { \
        g_failed++; \
        printf("  FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__); \
    } \
} while (0)

static char *dup_string_local(const char *s) {
    if (!s) return NULL;
#ifdef _MSC_VER
    return _strdup(s);
#else
    return strdup(s);
#endif
}

static char *read_text_file(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz < 0) {
        fclose(fp);
        return NULL;
    }
    if (fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return NULL;
    }

    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(fp);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[got] = '\0';
    return buf;
}

static int contains_addr_and_mnemonic(const char *text,
                                      const char *addr6,
                                      const char *mnemonic) {
    if (!text || !addr6 || !mnemonic) return 0;

    char *tmp = dup_string_local(text);
    if (!tmp) return 0;

    int found = 0;
    for (char *line = strtok(tmp, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        if (strstr(line, addr6) == NULL) continue;

        size_t len = strlen(line);
        for (size_t i = 0; i < len; i++) {
            line[i] = (char)tolower((unsigned char)line[i]);
        }
        if (strstr(line, mnemonic) != NULL) {
            found = 1;
            break;
        }
    }

    free(tmp);
    return found;
}

static int run_disasm_omf(const char *input_omf, const char *output_asm) {
    disasm_options_t opt;
    memset(&opt, 0, sizeof(opt));

    opt.input_file = input_omf;
    opt.output_file = output_asm;
    opt.trace_flow = true;
    opt.auto_symbols = true;
    opt.detect_data = false;
    opt.input_format = DISASM_INPUT_OMF;
    opt.output_format = DISASM_OUTPUT_ASM;
    opt.cpu_target = CPU_6502;
    opt.clean_output = true;
    opt.show_addresses = true;
    opt.verbosity_level = 0;  /* raw */

    disasm_context_t *ctx = disasm_create(&opt);
    if (!ctx) return -1;

    int rc = disasm_execute(ctx);
    disasm_free(ctx);
    return rc;
}

static int write_interseg_fixture(const char *path, uint32_t *out_hidden_addr) {
    omf_file_t *omf = omf_file_create();
    if (!omf) return -1;

    omf_segment_t *seg1 = omf_add_segment(omf, "~S1", OMF_KIND_CODE);
    omf_segment_t *seg2 = omf_add_segment(omf, "~S2", OMF_KIND_CODE);
    if (!seg1 || !seg2) {
        omf_file_free(omf);
        return -1;
    }

    uint8_t data1[32];
    uint8_t data2[128];
    memset(data1, 0, sizeof(data1));
    memset(data2, 0, sizeof(data2));

    /* Entry routine: RTS. Keep coverage low so heuristics engage. */
    data1[0] = 0x60;

    /* Intersegment pointer payload at S1:$0008 -> S2:$0040. */
    data1[8] = 0x40;
    data1[9] = 0x00;

    /* Hidden code in second segment (must be discovered heuristically). */
    data2[0x40] = 0xA9;  /* LDA #$33 */
    data2[0x41] = 0x33;
    data2[0x42] = 0x60;  /* RTS */

    if (omf_segment_append(seg1, data1, sizeof(data1)) < 0 ||
        omf_segment_append(seg2, data2, sizeof(data2)) < 0) {
        omf_file_free(omf);
        return -1;
    }

    seg1->entry = 0;

    if (omf_segment_add_interseg(seg1, 8, 2, 0, seg2->seg_num, 0x40) < 0) {
        omf_file_free(omf);
        return -1;
    }

    if (omf_file_write(omf, path) < 0) {
        omf_file_free(omf);
        return -1;
    }

    if (out_hidden_addr) {
        /* load_omf() concatenates non-empty segments sequentially with base=0. */
        *out_hidden_addr = (uint32_t)sizeof(data1) + 0x40;
    }

    omf_file_free(omf);
    return 0;
}

static int write_shifted_reloc_fixture(const char *path, uint32_t *out_hidden_addr) {
    omf_file_t *omf = omf_file_create();
    if (!omf) return -1;

    omf_segment_t *seg = omf_add_segment(omf, "~SHIFT", OMF_KIND_CODE);
    if (!seg) {
        omf_file_free(omf);
        return -1;
    }

    uint8_t data[0x180];
    memset(data, 0, sizeof(data));

    data[0] = 0x60;  /* Entry RTS */

    /* Relocation patch payload at $0020.  A negative-shift (high-byte) reloc:
       the operand holds target>>8 = $0100>>8 = $0001, and the resolver must
       apply the inverse (<<8) to recover the target $0100.  This exercises the
       OMF signed-shift patch path (the finding: positive-only left-shift could
       not represent negative OMF shifts). */
    data[0x20] = 0x01;
    data[0x21] = 0x00;

    /* Hidden code target. */
    data[0x100] = 0xA9;  /* LDA #$7F */
    data[0x101] = 0x7F;
    data[0x102] = 0x60;  /* RTS */

    if (omf_segment_append(seg, data, sizeof(data)) < 0) {
        omf_file_free(omf);
        return -1;
    }

    seg->entry = 0;

    /* offset=$20, size=2, shift=-8 (stored 0xF8, the high-byte case), value=0
       (SUPER/patch-only sentinel → resolver decodes the operand + inverse
       shift). Recovers target = $0001 << 8 = $0100. */
    if (omf_segment_add_reloc(seg, 0x20, 2, (uint8_t)(int8_t)-8, 0) < 0) {
        omf_file_free(omf);
        return -1;
    }

    if (omf_file_write(omf, path) < 0) {
        omf_file_free(omf);
        return -1;
    }

    if (out_hidden_addr) *out_hidden_addr = 0x100;

    omf_file_free(omf);
    return 0;
}

static void format_addr6(uint32_t addr, char out[7]) {
    snprintf(out, 7, "%06X", (unsigned)(addr & 0xFFFFFF));
}

static void test_interseg_recovery(void) {
    printf("\nTesting intersegment heuristic recovery...\n");

    const char *omf_path = "test_recovery_interseg.omf";
    const char *asm_path = "test_recovery_interseg.s";
    uint32_t hidden_addr = 0;
    char addr6[7];

    int rc = write_interseg_fixture(omf_path, &hidden_addr);
    TEST_ASSERT(rc == 0, "Intersegment OMF fixture written");
    if (rc != 0) return;

    rc = run_disasm_omf(omf_path, asm_path);
    TEST_ASSERT(rc == 0, "disasm_execute succeeded for intersegment fixture");
    if (rc != 0) goto cleanup;

    char *asm_text = read_text_file(asm_path);
    TEST_ASSERT(asm_text != NULL, "Intersegment ASM output readable");
    if (!asm_text) goto cleanup;

    format_addr6(hidden_addr, addr6);
    TEST_ASSERT(contains_addr_and_mnemonic(asm_text, addr6, "lda"),
                "Recovered hidden code target from intersegment record");

    free(asm_text);

cleanup:
    remove(omf_path);
    remove(asm_path);
}

static void test_shifted_reloc_recovery(void) {
    printf("\nTesting shifted relocation heuristic recovery...\n");

    const char *omf_path = "test_recovery_shifted.omf";
    const char *asm_path = "test_recovery_shifted.s";
    uint32_t hidden_addr = 0;
    char addr6[7];

    int rc = write_shifted_reloc_fixture(omf_path, &hidden_addr);
    TEST_ASSERT(rc == 0, "Shifted-reloc OMF fixture written");
    if (rc != 0) return;

    rc = run_disasm_omf(omf_path, asm_path);
    TEST_ASSERT(rc == 0, "disasm_execute succeeded for shifted-reloc fixture");
    if (rc != 0) goto cleanup;

    char *asm_text = read_text_file(asm_path);
    TEST_ASSERT(asm_text != NULL, "Shifted-reloc ASM output readable");
    if (!asm_text) goto cleanup;

    format_addr6(hidden_addr, addr6);
    TEST_ASSERT(contains_addr_and_mnemonic(asm_text, addr6, "lda"),
                "Recovered hidden code target from shifted relocation");

    free(asm_text);

cleanup:
    remove(omf_path);
    remove(asm_path);
}

int main(void) {
    printf("Testing recovery mechanics...\n");

    test_interseg_recovery();
    test_shifted_reloc_recovery();

    printf("\nSummary: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
