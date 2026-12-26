/**
 * @file lib65816.c
 * @brief Library initialization and core functions
 */

#include "lib65816.h"
#include <stdio.h>

/*===========================================================================
 * Version Information
 *===========================================================================*/

static const char version_string[] = "2.0.0";

const char* lib65816_version(void) {
    return version_string;
}

/*===========================================================================
 * Library Initialization
 *===========================================================================*/

static bool g_initialized = false;

int lib65816_init(void) {
    if (g_initialized) {
        return 0;  /* Already initialized */
    }

    /* Clear any previous errors */
    clear_error();

    /* Future: Initialize LUMA database, etc. */

    g_initialized = true;
    return 0;
}

void lib65816_cleanup(void) {
    if (!g_initialized) {
        return;
    }

    /* Future: Clean up LUMA database, etc. */

    g_initialized = false;
}

/*===========================================================================
 * Error Handling (wraps util.c functions)
 *===========================================================================*/

const char* lib65816_get_error(void) {
    return get_error();
}

void lib65816_clear_error(void) {
    clear_error();
}
