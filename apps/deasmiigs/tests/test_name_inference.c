/**
 * @file test_name_inference.c
 * @brief Unit tests for pattern-based name inference
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "disasm_internal.h"
#include "lib65816_symbols.h"

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST_ASSERT(cond, msg) do { \
    if (cond) { \
        tests_passed++; \
        printf("  PASS: %s\n", msg); \
    } else { \
        tests_failed++; \
        printf("  FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__); \
    } \
} while (0)

static disasm_context_t *create_test_context(size_t size, uint32_t base_addr) {
    disasm_context_t *ctx = (disasm_context_t *)calloc(1, sizeof(disasm_context_t));
    if (!ctx) return NULL;

    ctx->data = (uint8_t *)malloc(size);
    if (!ctx->data) { free(ctx); return NULL; }
    memset(ctx->data, 0xEA, size);  /* NOP fill */
    ctx->data_size = size;
    ctx->base_address = base_addr;

    ctx->is_code = (uint8_t *)calloc((size + 7) / 8, 1);
    if (!ctx->is_code) { free(ctx->data); free(ctx); return NULL; }
    for (size_t i = 0; i < size; i++) {
        ctx->is_code[i / 8] |= (1 << (i % 8));
    }

    ctx->cpu_state.m_flag = true; /* 8-bit A */
    ctx->cpu_state.x_flag = true; /* 8-bit X/Y */

    ctx->symbols = symtab_create(0, false);
    ctx->disasm_xref_ctx = disasm_xref_create();

    return ctx;
}

static void free_test_context(disasm_context_t *ctx) {
    if (!ctx) return;
    disasm_xref_destroy(ctx->disasm_xref_ctx);
    symtab_free(ctx->symbols);
    free(ctx->is_code);
    free(ctx->data);
    free(ctx);
}

static void test_name_inference_keyboard_loop(void) {
    printf("\nTesting name inference (keyboard loop)...\n");

    disasm_context_t *ctx = create_test_context(0x20, 0x0800);
    TEST_ASSERT(ctx != NULL, "Context created");
    if (!ctx) return;

    symtab_define(ctx->symbols, "sub_0800", 0x0800, SYM_LABEL, 0);

    /* Simulate keyboard read + strobe inside a loop */
    disasm_xref_add(ctx->disasm_xref_ctx, 0x0800, 0xC000,
                    DISASM_XREF_DATA_READ, 0xAD);
    disasm_xref_add(ctx->disasm_xref_ctx, 0x0803, 0xC010,
                    DISASM_XREF_DATA_WRITE, 0x8D);
    disasm_xref_add(ctx->disasm_xref_ctx, 0x0806, 0x0800,
                    DISASM_XREF_BRANCH, 0xD0);

    size_t renamed = name_inference_run(ctx);
    const char *name = symtab_name_for_value(ctx->symbols, 0x0800);

    TEST_ASSERT(renamed >= 1, "Renamed at least one function");
    TEST_ASSERT(name && strcmp(name, "wait_key") == 0, "Renamed to wait_key");

    free_test_context(ctx);
}

int main(void) {
    printf("=== Name Inference Tests ===\n");

    test_name_inference_keyboard_loop();

    printf("\n=== Results ===\n");
    printf("Passed: %d\n", tests_passed);
    printf("Failed: %d\n", tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
