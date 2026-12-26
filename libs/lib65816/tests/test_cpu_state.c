/**
 * @file test_cpu_state.c
 * @brief CPU state tracking tests for XCE/carry behavior
 */

#include "lib65816_cpu.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAILED: %s (line %d)\n", msg, __LINE__); \
        exit(1); \
    } \
} while(0)

static void test_xce_native_stays_native_when_c_clear(void) {
    cpu_state_t state;
    cpu_state_init_native(&state, false, false);
    state.c_flag = false;
    state.c_known = true;

    cpu_state_update(&state, 0xFB, NULL); /* XCE */

    CHECK(!state.e_flag, "CLC/XCE should stay native");
    CHECK(!state.m_flag, "M should stay 16-bit in native");
    CHECK(!state.x_flag, "X should stay 16-bit in native");
    CHECK(state.c_known && !state.c_flag, "Carry should become old E=0");
}

static void test_xce_native_enters_emulation_when_c_set(void) {
    cpu_state_t state;
    cpu_state_init_native(&state, false, false);
    state.c_flag = true;
    state.c_known = true;

    cpu_state_update(&state, 0xFB, NULL); /* XCE */

    CHECK(state.e_flag, "SEC/XCE should enter emulation");
    CHECK(state.m_flag, "Emulation should force 8-bit A");
    CHECK(state.x_flag, "Emulation should force 8-bit X/Y");
    CHECK(state.c_known && !state.c_flag, "Carry should become old E=0");
}

static void test_xce_emulation_enters_native_when_c_clear(void) {
    cpu_state_t state;
    cpu_state_init(&state);
    state.c_flag = false;
    state.c_known = true;

    cpu_state_update(&state, 0xFB, NULL); /* XCE */

    CHECK(!state.e_flag, "Emulation with CLC/XCE should enter native");
    CHECK(state.m_flag, "M should retain emulation value on native entry");
    CHECK(state.x_flag, "X should retain emulation value on native entry");
    CHECK(state.c_known && state.c_flag, "Carry should become old E=1");
}

static void test_php_plp_restores_carry(void) {
    cpu_state_t state;
    cpu_state_init_native(&state, false, false);

    cpu_state_update(&state, 0x18, NULL); /* CLC */
    cpu_state_update(&state, 0x08, NULL); /* PHP */
    cpu_state_update(&state, 0x38, NULL); /* SEC */
    cpu_state_update(&state, 0x28, NULL); /* PLP */

    CHECK(state.c_known && !state.c_flag, "PLP should restore saved carry");
}

int main(void) {
    printf("=== lib65816 CPU State Tests ===\n");
    test_xce_native_stays_native_when_c_clear();
    test_xce_native_enters_emulation_when_c_set();
    test_xce_emulation_enters_native_when_c_clear();
    test_php_plp_restores_carry();
    printf("All CPU state tests passed.\n");
    return 0;
}
