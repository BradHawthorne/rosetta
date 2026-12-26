/**
 * @file test_cfg_backedge.c
 * @brief Regression test for CFG back-edge classification in detect_loops().
 *
 * Guards against a defect (cfg.c:detect_loops) where EVERY backward CFG edge
 * (to_addr <= from_addr) was treated as a loop back-edge, INCLUDING
 * EDGE_CALL / EDGE_RETURN / EDGE_FALL_THROUGH.  A subroutine defined before
 * its caller produces a backward EDGE_CALL, which was then misreported as a
 * spurious loop.  Only intra-routine control-transfer edges
 * (EDGE_BRANCH_TAKEN / EDGE_UNCONDITIONAL / EDGE_JUMP) may form a back-edge.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "disasm_internal.h"

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST_ASSERT(cond, msg) do { \
    if (cond) { \
        tests_passed++; \
        printf("  PASS: %s\n", msg); \
    } else { \
        tests_failed++; \
        printf("  FAIL: %s\n", msg); \
    } \
} while(0)

/* Data buffer must span the highest edge address used below. */
#define DATA_SIZE 0x3030u

static void test_backward_call_is_not_a_loop(void) {
    printf("Testing detect_loops() back-edge classification...\n");

    disasm_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));

    /* Zeroed code image so the loop-type heuristics have bytes to read. */
    uint8_t *data = (uint8_t *)calloc(DATA_SIZE, 1);
    ctx.data = data;
    ctx.data_size = DATA_SIZE;
    ctx.base_address = 0;

    /* No basic blocks needed: detect_loops only counts back-edges here. */
    ctx.blocks = NULL;
    ctx.block_count = 0;

    /* Fixture: a subroutine ($2000) defined BEFORE its caller ($2010), plus a
     * couple of other non-control backward edges that must all be ignored, and
     * exactly ONE genuine conditional-branch back-edge ($3020 -> $3000). */
    cfg_edge_t edges[4];
    memset(edges, 0, sizeof(edges));

    /* Backward CALL: callee precedes caller. MUST NOT be a loop. */
    edges[0].from_addr = 0x2010;
    edges[0].to_addr   = 0x2000;
    edges[0].type      = EDGE_CALL;

    /* Backward RETURN. MUST NOT be a loop. */
    edges[1].from_addr = 0x2500;
    edges[1].to_addr   = 0x2400;
    edges[1].type      = EDGE_RETURN;

    /* Backward FALL_THROUGH. MUST NOT be a loop. */
    edges[2].from_addr = 0x2700;
    edges[2].to_addr   = 0x2600;
    edges[2].type      = EDGE_FALL_THROUGH;

    /* Genuine conditional-branch back-edge. MUST be the only loop. */
    edges[3].from_addr = 0x3020;
    edges[3].to_addr   = 0x3000;
    edges[3].type      = EDGE_BRANCH_TAKEN;

    ctx.edges = edges;
    ctx.edge_count = 4;

    detect_loops(&ctx);

    /* Runtime-value assertions: with the fix, exactly one loop survives and it
     * is the real branch back-edge — not the backward CALL/RETURN/FALL_THROUGH.
     * Before the fix, loop_count would be 4. */
    TEST_ASSERT(ctx.loop_count == 1,
                "exactly one loop detected (spurious call/return/fallthrough back-edges ignored)");

    if (ctx.loop_count >= 1) {
        TEST_ASSERT(ctx.loops[0].header_addr == 0x3000 &&
                    ctx.loops[0].tail_addr == 0x3020,
                    "surviving loop is the genuine branch back-edge $3020->$3000");
    } else {
        tests_failed++;
        printf("  FAIL: surviving loop is the genuine branch back-edge $3020->$3000\n");
    }

    /* Belt-and-suspenders: no loop header should sit at the subroutine entry. */
    bool spurious_call_loop = false;
    for (size_t i = 0; i < ctx.loop_count; i++) {
        if (ctx.loops[i].header_addr == 0x2000) spurious_call_loop = true;
    }
    TEST_ASSERT(!spurious_call_loop,
                "no spurious loop fabricated at subroutine-before-caller entry $2000");

    free(ctx.loops);
    free(data);
}

int main(void) {
    printf("=== CFG Back-Edge Classification Tests ===\n\n");

    test_backward_call_is_not_a_loop();

    printf("\n=== Results ===\n");
    printf("Passed: %d\n", tests_passed);
    printf("Failed: %d\n", tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
