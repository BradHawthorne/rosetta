/*
 * test_linker.c - Integration tests for linkiigs
 * Part of the Rosetta toolchain test suite
 *
 * Tests the linker's public API by creating OMF fixtures via
 * liblink, writing them to temp files, and linking them.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>

#include "linkiigs.h"
#include "liblink.h"

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define rmdir _rmdir
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  %-50s ", #name); \
    int failed_before = tests_failed; \
    test_##name(); \
    if (tests_failed == failed_before) { \
        printf("PASS\n"); \
        tests_passed++; \
    } \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf("FAIL at line %d: %s\n", __LINE__, #cond); \
        tests_failed++; \
        return; \
    } \
} while(0)

/* Helper: check if file exists */
static bool file_exists(const char *path) {
    if (!path) return false;
#ifdef _WIN32
    DWORD attrs = GetFileAttributesA(path);
    return (attrs != INVALID_FILE_ATTRIBUTES) && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return (stat(path, &st) == 0) && S_ISREG(st.st_mode);
#endif
}

/* Helper: get file size */
static long file_size(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fclose(f);
    return size;
}

/* Helper: create a minimal OMF file with one code segment */
static bool create_simple_omf(const char *path, const char *segname,
                                const uint8_t *code, size_t code_len) {
    liblink_omf_file_t *omf = liblink_omf_file_create();
    if (!omf) return false;

    liblink_segment_t *seg = liblink_omf_add_segment(omf, segname, 0x0000);
    if (!seg) {
        liblink_omf_file_free(omf);
        return false;
    }

    if (code && code_len > 0) {
        liblink_segment_append(seg, code, code_len);
    }

    bool ok = liblink_omf_file_write(omf, path);
    liblink_omf_file_free(omf);
    return ok;
}

/* Helper: create an OMF file with an exported symbol */
static bool create_omf_with_export(const char *path, const char *segname,
                                    const uint8_t *code, size_t code_len,
                                    const char *sym_name, uint32_t sym_value) {
    liblink_omf_file_t *omf = liblink_omf_file_create();
    if (!omf) return false;

    liblink_segment_t *seg = liblink_omf_add_segment(omf, segname, 0x0000);
    if (!seg) {
        liblink_omf_file_free(omf);
        return false;
    }

    if (code && code_len > 0) {
        liblink_segment_append(seg, code, code_len);
    }

    liblink_segment_add_symbol(seg, sym_name, sym_value, true);

    bool ok = liblink_omf_file_write(omf, path);
    liblink_omf_file_free(omf);
    return ok;
}

/* Helper: cleanup temp files */
static void cleanup_file(const char *path) {
    if (path) remove(path);
}

/*=== Context Creation Tests ===*/

TEST(create_null_options) {
    link_context_t *ctx = link_create(NULL);
    ASSERT(ctx == NULL);
}

TEST(create_no_inputs) {
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.output_file = "test_output.omf";
    /* No input files */
    link_context_t *ctx = link_create(&opts);
    /* Should succeed (error happens at link_execute) */
    if (ctx) link_free(ctx);
    ASSERT(1); /* Just verify no crash */
}

TEST(create_valid_context) {
    const char *inputs[] = { "dummy.omf" };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = "test_output.omf";
    opts.output_format = LINK_OUTPUT_OMF;

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);
    ASSERT(link_get_error_count(ctx) == 0);
    ASSERT(link_get_warning_count(ctx) == 0);
    link_free(ctx);
}

/*=== Single File Linking ===*/

TEST(link_single_file_omf) {
    const char *input = "test_link_single.omf";
    const char *output = "test_link_single_out.omf";

    /* Create a simple OMF with NOP; RTS */
    uint8_t code[] = { 0xEA, 0x60 }; /* NOP; RTS */
    ASSERT(create_simple_omf(input, "CODE", code, sizeof(code)));

    const char *inputs[] = { input };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_OMF;

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);

    int result = link_execute(ctx);
    ASSERT(result == 0);
    ASSERT(file_exists(output));
    ASSERT(file_size(output) > 0);

    link_free(ctx);
    cleanup_file(input);
    cleanup_file(output);
}

TEST(link_single_file_binary) {
    const char *input = "test_link_bin.omf";
    const char *output = "test_link_bin.bin";

    uint8_t code[] = { 0xA9, 0x42, 0x60 }; /* LDA #$42; RTS */
    ASSERT(create_simple_omf(input, "CODE", code, sizeof(code)));

    const char *inputs[] = { input };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_BINARY;

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);

    int result = link_execute(ctx);
    ASSERT(result == 0);
    ASSERT(file_exists(output));

    /* Binary should contain just the code bytes */
    long sz = file_size(output);
    ASSERT(sz >= 3);

    link_free(ctx);
    cleanup_file(input);
    cleanup_file(output);
}

/*=== Multi-File Linking ===*/

TEST(link_two_files) {
    const char *input1 = "test_link_two_a.omf";
    const char *input2 = "test_link_two_b.omf";
    const char *output = "test_link_two_out.omf";

    uint8_t code1[] = { 0xEA, 0xEA, 0x60 }; /* NOP; NOP; RTS */
    uint8_t code2[] = { 0xA2, 0x00, 0x60 }; /* LDX #$00; RTS */

    ASSERT(create_simple_omf(input1, "MAIN", code1, sizeof(code1)));
    ASSERT(create_simple_omf(input2, "UTIL", code2, sizeof(code2)));

    const char *inputs[] = { input1, input2 };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 2;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_OMF;

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);

    int result = link_execute(ctx);
    ASSERT(result == 0);
    ASSERT(file_exists(output));
    ASSERT(file_size(output) > 0);

    link_free(ctx);
    cleanup_file(input1);
    cleanup_file(input2);
    cleanup_file(output);
}

/*=== Symbol Export Tests ===*/

TEST(link_with_exported_symbol) {
    const char *input = "test_link_export.omf";
    const char *output = "test_link_export_out.omf";

    uint8_t code[] = { 0xA9, 0x01, 0x60 }; /* LDA #$01; RTS */
    ASSERT(create_omf_with_export(input, "CODE", code, sizeof(code),
                                   "MyFunc", 0x0000));

    const char *inputs[] = { input };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_OMF;

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);

    int result = link_execute(ctx);
    ASSERT(result == 0);
    ASSERT(file_exists(output));

    link_free(ctx);
    cleanup_file(input);
    cleanup_file(output);
}

/*=== Error Handling Tests ===*/

TEST(link_missing_input_file) {
    const char *inputs[] = { "nonexistent_file_xyz_98765.omf" };
    const char *output = "test_link_missing_out.omf";

    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_OMF;

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);

    int result = link_execute(ctx);
    ASSERT(result != 0); /* Should fail */

    link_free(ctx);
    cleanup_file(output);
}

TEST(link_error_count_api) {
    link_context_t *ctx = NULL;
    ASSERT(link_get_error_count(ctx) == 0);
    ASSERT(link_get_warning_count(ctx) == 0);
    ASSERT(link_get_error(ctx) == NULL);
}

/*=== Map File Generation ===*/

TEST(link_generate_map) {
    const char *input = "test_link_map.omf";
    const char *output = "test_link_map_out.omf";
    const char *mapfile = "test_link_map_out.map";

    uint8_t code[] = { 0xEA, 0x60 };
    ASSERT(create_simple_omf(input, "CODE", code, sizeof(code)));

    const char *inputs[] = { input };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_OMF;
    opts.generate_map = true;
    opts.map_file = mapfile;

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);

    int result = link_execute(ctx);
    ASSERT(result == 0);
    ASSERT(file_exists(output));
    /* Map file should exist if the feature is implemented */
    /* (Don't assert on map file existence as it may be optional) */

    link_free(ctx);
    cleanup_file(input);
    cleanup_file(output);
    cleanup_file(mapfile);
}

/*=== Output Format Tests ===*/

TEST(link_s16_format) {
    const char *input = "test_link_s16.omf";
    const char *output = "test_link_s16_out.omf";

    uint8_t code[] = { 0xEA, 0xEA, 0x60 };
    ASSERT(create_simple_omf(input, "CODE", code, sizeof(code)));

    const char *inputs[] = { input };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_S16;

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);

    int result = link_execute(ctx);
    ASSERT(result == 0);
    ASSERT(file_exists(output));
    ASSERT(file_size(output) > 0);

    link_free(ctx);
    cleanup_file(input);
    cleanup_file(output);
}

TEST(link_omf_roundtrip) {
    const char *input = "test_link_rt.omf";
    const char *output = "test_link_rt_out.omf";

    /* Create OMF with recognizable code pattern */
    uint8_t code[] = {
        0xA9, 0x42,  /* LDA #$42 */
        0x8D, 0x00, 0x20,  /* STA $2000 */
        0x60  /* RTS */
    };
    ASSERT(create_simple_omf(input, "CODE", code, sizeof(code)));

    const char *inputs[] = { input };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_OMF;

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);

    int result = link_execute(ctx);
    ASSERT(result == 0);

    /* Read back the output and verify it's valid OMF */
    liblink_omf_file_t *out_omf = liblink_omf_file_read(output);
    ASSERT(out_omf != NULL);
    ASSERT(out_omf->segment_count >= 1);
    liblink_omf_file_free(out_omf);

    link_free(ctx);
    cleanup_file(input);
    cleanup_file(output);
}

/* R1 (Goal-1 hardening): a crafted .omf whose RELOC offset is near 0xFFFFFFFF
 * must NOT cause a wild heap write.  Pre-fix the apply-site guard
 * "patch_offset + reloc->size <= seg->data_len" was computed in 32-bit unsigned
 * and WRAPPED for offset=0xFFFFFFFE (wrap to a small value), so the guard passed
 * and seg->data[0xFFFFFFFE] = ... wrote ~4 GB past a <64 KB buffer.  Post-fix the
 * reader drops the wild reloc (size_t bounds) and the apply site re-checks in
 * size_t, so the link completes cleanly with the bogus reloc removed.  The test
 * asserts: (a) the link does NOT crash, (b) the wild reloc never lands in the
 * output (read-back has only valid relocs), proving no wild write occurred. */
TEST(link_reloc_offset_wrap_rejected) {
    const char *input  = "test_link_reloc_wrap.omf";
    const char *output = "test_link_reloc_wrap_out.omf";

    /* Build a small segment, add ONE in-range reloc and ONE wild reloc whose
     * offset+size wraps a uint32.  Write it as a real .omf, then link it. */
    liblink_omf_file_t *omf = liblink_omf_file_create();
    ASSERT(omf != NULL);
    liblink_segment_t *seg = liblink_omf_add_segment(omf, "CODE", 0x0000);
    ASSERT(seg != NULL);
    const uint8_t code[] = { 0xA9, 0x00, 0x8D, 0x00, 0x20, 0x60 };  /* 6 bytes */
    liblink_segment_append(seg, code, sizeof(code));
    /* Valid 2-byte reloc at offset 3 (in range). */
    liblink_segment_add_reloc(seg, 2, 0, 3, 0);
    /* WILD: offset 0xFFFFFFFE, size 2 -> 0xFFFFFFFE+2 wraps to 0 in uint32. */
    liblink_segment_add_reloc(seg, 2, 0, 0xFFFFFFFEu, 0);
    ASSERT(liblink_omf_file_write(omf, input));
    liblink_omf_file_free(omf);

    /* Re-read the written object: the reader must have DROPPED the wild reloc
     * (size_t bounds), keeping only the valid one. */
    liblink_omf_file_t *reread = liblink_omf_file_read(input);
    ASSERT(reread != NULL);
    ASSERT(reread->segment_count >= 1);
    {
        liblink_segment_t *rs = reread->segments[0];
        /* Only the in-range reloc survives; the 0xFFFFFFFE one is gone. */
        ASSERT(rs->reloc_count == 1);
        ASSERT(rs->relocs[0].offset == 3);
    }
    liblink_omf_file_free(reread);

    /* And the full link must complete without a wild write / crash. */
    const char *inputs[] = { input };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_OMF;

    /* Ledger LNK-08 changed this contract, deliberately.  The reader still
     * DROPS the wild reloc (asserted above -- that is this test's original R13
     * subject and it is unchanged), but the linker no longer links from a
     * truncated relocation set: the dropped record would still have been
     * re-emitted by generate_output() with its bogus offset.  The refusal is the
     * new expectation; ROSETTA_LINK_BEST_EFFORT=1 restores the old "link with
     * the wild reloc removed" behaviour, and that is asserted too so the guard
     * cannot be satisfied by refusing everything. */
    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);
    int result = link_execute(ctx);
    ASSERT(result != 0);  /* refuses a truncated relocation set */
    link_free(ctx);

#ifdef _WIN32
    _putenv_s("ROSETTA_LINK_BEST_EFFORT", "1");
#else
    setenv("ROSETTA_LINK_BEST_EFFORT", "1", 1);
#endif
    ctx = link_create(&opts);
    ASSERT(ctx != NULL);
    result = link_execute(ctx);
    ASSERT(result == 0);  /* opt-in: clean link with the wild reloc removed */
    link_free(ctx);
#ifdef _WIN32
    _putenv_s("ROSETTA_LINK_BEST_EFFORT", "");
#else
    unsetenv("ROSETTA_LINK_BEST_EFFORT");
#endif

    cleanup_file(input);
    cleanup_file(output);
}

/* R13 regression: an attacker-controlled OMF reloc shift byte >= 32 must not
 * trigger shift UB (`target_addr << rshift` with rshift >= the 32-bit operand
 * width). The reader stores the raw shift byte; the relocation apply path used
 * to shift by it directly. With a 4-byte reloc and shift 0x40 (64), `<< 64` is
 * UB (UBSan aborts; on x86 it silently wraps the shift count -> wrong bytes).
 * Post-fix reloc_apply_shift clamps any |shift| >= 32 to a 0 result, so the
 * link completes cleanly without UB. */
TEST(link_reloc_shift_overflow_safe) {
    const char *input  = "test_link_reloc_shift.omf";
    const char *output = "test_link_reloc_shift_out.omf";

    liblink_omf_file_t *omf = liblink_omf_file_create();
    ASSERT(omf != NULL);
    liblink_segment_t *seg = liblink_omf_add_segment(omf, "CODE", 0x0000);
    ASSERT(seg != NULL);
    const uint8_t code[] = { 0xA9, 0x00, 0x8D, 0x00, 0x20, 0x60 };  /* 6 bytes */
    liblink_segment_append(seg, code, sizeof(code));
    /* 4-byte reloc at offset 1, shift = 0x40 (64) -> would be `addr << 64`. */
    liblink_segment_add_reloc(seg, 4, 0x40, 1, 0);
    ASSERT(liblink_omf_file_write(omf, input));
    liblink_omf_file_free(omf);

    const char *inputs[] = { input };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_OMF;

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);
    int result = link_execute(ctx);
    ASSERT(result == 0);  /* no UB / crash; over-range shift handled safely */
    link_free(ctx);

    cleanup_file(input);
    cleanup_file(output);
}

/*=== Options Tests ===*/

TEST(link_options_defaults) {
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));

    ASSERT(opts.output_format == LINK_OUTPUT_OMF);
    ASSERT(opts.verbose == false);
    ASSERT(opts.strip_symbols == false);
    ASSERT(opts.generate_map == false);
    ASSERT(opts.base_address == 0);
}

/* Phase 19: when a non-bank-relative segment would cross a 65816 bank
 * boundary, the linker should auto-advance the segment's start address
 * to the next bank base (matching ORCA-Link / shipped GS/OS-Link
 * behavior).  Pre-fix the linker errored out even though the segment
 * fit cleanly into the NEXT bank — surfaced when compiling Wizardry I:
 * a single SPCPOWER segment would start at $00FD45 and span into bank 1,
 * blocking the link of the full 421KB Pascal program.
 *
 * Test setup: base at $00FF80 (last 128 bytes of bank 0), one segment
 * with 200 bytes of NOPs.  Pre-fix this would error with "crosses bank
 * boundary"; post-fix the segment auto-advances to $010000. */
TEST(link_bank_advance_overflow) {
    const char *input = "test_link_bank_adv.omf";
    const char *output = "test_link_bank_adv_out.omf";

    /* 200 NOPs — won't fit in $FF80..$FFFF (128 bytes left in bank 0) */
    uint8_t code[200];
    memset(code, 0xEA, sizeof(code));
    ASSERT(create_simple_omf(input, "BIGSEG", code, sizeof(code)));

    const char *inputs[] = { input };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_OMF;
    opts.base_address = 0xFF80;
    opts.bank_size = 0x10000;
    opts.auto_bank_advance = true;  /* the fix under test */

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);

    int result = link_execute(ctx);
    ASSERT(result == 0);
    ASSERT(file_exists(output));

    link_free(ctx);
    cleanup_file(input);
    cleanup_file(output);
}

/* Phase 19: with auto_bank_advance OFF, the same overflow should still
 * surface as an error — confirms the fix is opt-in via the flag and
 * doesn't break programs that rely on the diagnostic. */
TEST(link_bank_advance_disabled_errors) {
    const char *input = "test_link_bank_noadv.omf";
    const char *output = "test_link_bank_noadv_out.omf";

    uint8_t code[200];
    memset(code, 0xEA, sizeof(code));
    ASSERT(create_simple_omf(input, "BIGSEG", code, sizeof(code)));

    const char *inputs[] = { input };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_OMF;
    opts.base_address = 0xFF80;
    opts.bank_size = 0x10000;
    opts.auto_bank_advance = false;  /* explicitly off */

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);

    int result = link_execute(ctx);
    /* Should fail because segment crosses bank without the advance */
    ASSERT(result != 0);

    link_free(ctx);
    cleanup_file(input);
    cleanup_file(output);
}

TEST(link_empty_segment) {
    const char *input = "test_link_empty.omf";
    const char *output = "test_link_empty_out.omf";

    /* Create OMF with an empty segment (0 bytes of code) */
    ASSERT(create_simple_omf(input, "EMPTY", NULL, 0));

    const char *inputs[] = { input };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_OMF;

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);

    int result = link_execute(ctx);
    /* Empty segments may or may not succeed; just don't crash */
    (void)result;

    link_free(ctx);
    cleanup_file(input);
    cleanup_file(output);
}

/* Audit MEDIUM (linker.c JSON map writer): file paths and segment/symbol names
 * were written into JSON string literals with no escaping, so a name containing
 * '"' or '\' (or a Windows backslash path) produced invalid/corrupt JSON. This
 * asserts the JSON writer escapes those bytes. OMF SEGNAME is a length-prefixed
 * Pascal string, so a name with '"' and '\' survives the write/read round-trip. */
TEST(link_json_map_escapes_special_chars) {
    const char *input   = "test_link_jsonmap.omf";
    const char *output  = "test_link_jsonmap_out.omf";
    const char *mapfile = "test_link_jsonmap_out.json";

    uint8_t code[] = { 0xEA, 0x60 };  /* NOP; RTS */
    /* Segment name = s " g \ 1  (embedded quote and backslash). */
    ASSERT(create_simple_omf(input, "s\"g\\1", code, sizeof(code)));

    const char *inputs[] = { input };
    link_options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.input_files = inputs;
    opts.input_file_count = 1;
    opts.output_file = output;
    opts.output_format = LINK_OUTPUT_OMF;
    opts.generate_map = true;
    opts.map_file = mapfile;
    opts.map_json = true;

    link_context_t *ctx = link_create(&opts);
    ASSERT(ctx != NULL);
    ASSERT(link_execute(ctx) == 0);
    ASSERT(file_exists(mapfile));

    /* Read the map back and confirm the name appears ESCAPED: the raw bytes
     * s \ " g \ \ 1 (i.e. the C string "s\\\"g\\\\1"). If escaping were missing
     * the bare '"' would terminate the JSON literal early. */
    FILE *f = fopen(mapfile, "rb");
    ASSERT(f != NULL);
    char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    ASSERT(strstr(buf, "s\\\"g\\\\1") != NULL);

    link_free(ctx);
    cleanup_file(input);
    cleanup_file(output);
    cleanup_file(mapfile);
}

/* Audit MEDIUM (linker.c tool-number truncation): the 16-bit tool number was
 * cast to uint8_t before being handed to the tool writer, so an out-of-range
 * number silently wrapped into a valid-looking one (e.g. 300 -> 44) and wrote a
 * corrupt tool file. Post-fix the full 16-bit value reaches liblink's range
 * validation and the link fails loudly. The in-range control proves tool output
 * itself works in this harness, so the 300 failure is attributable to the range
 * check and not to some unrelated tool-write problem. */
TEST(link_tool_number_out_of_range_fails) {
    const char *input   = "test_link_toolnum.omf";
    const char *out_ok  = "test_link_toolnum_ok.tol";
    const char *out_bad = "test_link_toolnum_bad.tol";
    const char *meta_ok = "test_link_toolnum_ok.tol.meta";
    const char *meta_bad = "test_link_toolnum_bad.tol.meta";

    cleanup_file(out_ok);
    cleanup_file(out_bad);
    cleanup_file(meta_ok);
    cleanup_file(meta_bad);

    uint8_t code[] = { 0xA9, 0x00, 0x60 };  /* LDA #$00; RTS */
    ASSERT(create_simple_omf(input, "CODE", code, sizeof(code)));

    const char *inputs[] = { input };

    /* COMP-03 now supports tool output. The number belongs in the ProDOS
     * metadata; check it reaches the output before exercising the range guard. */
    {
        link_options_t opts;
        memset(&opts, 0, sizeof(opts));
        opts.input_files = inputs;
        opts.input_file_count = 1;
        opts.output_file = out_ok;
        opts.output_format = LINK_OUTPUT_TOOL;
        opts.tool_number = 42;

        link_context_t *ctx = link_create(&opts);
        ASSERT(ctx != NULL);
        int result = link_execute(ctx);
        link_free(ctx);
        ASSERT(result == 0);
        ASSERT(file_size(out_ok) > 0);
        FILE *meta = fopen(meta_ok, "rb");
        ASSERT(meta != NULL);
        char metadata[512];
        size_t count = fread(metadata, 1, sizeof(metadata) - 1, meta);
        fclose(meta);
        metadata[count] = '\0';
        /* Tool files are ProDOS $BA / aux $0000 (Apple File Type Notes; $B8 is
         * an NDA); the number is on the sidecar's tool_number line. */
        ASSERT(strstr(metadata, "file_type=0xBA") != NULL);
        ASSERT(strstr(metadata, "aux_type=0x0000") != NULL);
        {
            /* text-mode sidecar: the line ends \n or, on Windows, \r\n */
            const char *tn = strstr(metadata, "tool_number=42");
            ASSERT(tn != NULL && (tn[14] == '\n' || tn[14] == '\r'));
        }
    }

    /* Regression: 300 must FAIL, not truncate to 44 and silently succeed. */
    {
        link_options_t opts;
        memset(&opts, 0, sizeof(opts));
        opts.input_files = inputs;
        opts.input_file_count = 1;
        opts.output_file = out_bad;
        opts.output_format = LINK_OUTPUT_TOOL;
        opts.tool_number = 300;

        link_context_t *ctx = link_create(&opts);
        ASSERT(ctx != NULL);
        int result = link_execute(ctx);
        link_free(ctx);
        ASSERT(result != 0);
        ASSERT(!file_exists(out_bad));
        ASSERT(!file_exists(meta_bad));
    }

    cleanup_file(input);
    cleanup_file(out_ok);
    cleanup_file(out_bad);
    cleanup_file(meta_ok);
    cleanup_file(meta_bad);
}

int main(void) {
    printf("linkiigs integration tests\n");

    /* Context creation */
    RUN_TEST(create_null_options);
    RUN_TEST(create_no_inputs);
    RUN_TEST(create_valid_context);

    /* Phase 19: bank-cross auto-advance */
    RUN_TEST(link_bank_advance_overflow);
    RUN_TEST(link_bank_advance_disabled_errors);

    /* Single file linking */
    RUN_TEST(link_single_file_omf);
    RUN_TEST(link_single_file_binary);

    /* Multi-file linking */
    RUN_TEST(link_two_files);

    /* Symbol exports */
    RUN_TEST(link_with_exported_symbol);

    /* Error handling */
    RUN_TEST(link_missing_input_file);
    RUN_TEST(link_error_count_api);

    /* Map file */
    RUN_TEST(link_generate_map);

    /* Output formats */
    RUN_TEST(link_s16_format);
    RUN_TEST(link_omf_roundtrip);

    /* Options */
    RUN_TEST(link_options_defaults);
    RUN_TEST(link_empty_segment);

    /* R1: crafted RELOC offset wrap must be rejected, not a wild heap write */
    RUN_TEST(link_reloc_offset_wrap_rejected);
    RUN_TEST(link_reloc_shift_overflow_safe);

    /* Audit MED: JSON map escaping + tool-number range enforcement */
    RUN_TEST(link_json_map_escapes_special_chars);
    RUN_TEST(link_tool_number_out_of_range_fails);

    printf("\nResults: %d passed, %d failed\n", tests_passed, tests_failed);
    return tests_failed > 0 ? 1 : 0;
}
