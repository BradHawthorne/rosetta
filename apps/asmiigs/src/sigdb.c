/**
 * @file sigdb.c
 * @brief C-SIGDB lookup implementation (the ONE TU that includes sigdb_gen.h).
 *
 * sigdb_gen.h declares its tables `static`, so they are file-local to this
 * translation unit. The lookups are linear scans over the generated arrays —
 * simple and correct; the tables are small enough (1275 tools) that a _TOOL
 * desugar resolving a handful of names per assembly is negligible. If lookup
 * ever shows up in a profile, swap to a build-time perfect hash here without
 * touching any caller (the sigdb.h surface stays fixed).
 *
 * Master plan: m0/ROSETTA_MASTER_PLAN.md (C-SIGDB / C-TOOL).
 */
#include "sigdb.h"
#include <string.h>

const sig_tool_t *sigdb_find_tool(const char *name) {
    if (!name || !*name) return NULL;
    for (int i = 0; i < SIG_NTOOLS; i++) {
        if (strcmp(sig_tools[i].name, name) == 0) {
            return &sig_tools[i];
        }
    }
    return NULL;
}

const sig_gsos_t *sigdb_find_gsos(const char *name) {
    if (!name || !*name) return NULL;
    for (int i = 0; i < SIG_NGSOS; i++) {
        if (strcmp(sig_gsos[i].name, name) == 0) {
            return &sig_gsos[i];
        }
    }
    return NULL;
}

const sig_struct_t *sigdb_find_struct(const char *name) {
    if (!name || !*name) return NULL;
    for (int i = 0; i < SIG_NSTRUCTS; i++) {
        if (strcmp(sig_structs[i].name, name) == 0) {
            return &sig_structs[i];
        }
    }
    return NULL;
}

int sigdb_kind_words(sig_kind_t k) {
    switch (k) {
        case SIG_VOID:  return 0;
        case SIG_W2:    return 1;
        case SIG_BOOL2: return 1;
        case SIG_L4:    return 2;
        case SIG_PTR4:  return 2;
        case SIG_REC4:  return 2;
        default:        return 0;
    }
}
