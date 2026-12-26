/**
 * @file symbols.c
 * @brief Scoped Symbol Table for cciigs
 *
 * Manages symbols across nested scopes: file scope, function scope,
 * block scope (compound statements), function prototype scope.
 * Separate namespace for struct/union/enum tags.
 */

#include "cc_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*===========================================================================
 * Symbol Table Structure
 *===========================================================================*/

struct cc_symtab {
    cc_symbol_t symbols[CC_MAX_SYMBOLS];
    int sym_count;
    int scope_level;

    /* Scope stack: marks where each scope starts in the symbol array */
    int scope_start[CC_MAX_SCOPES];
};

/*===========================================================================
 * Lifecycle
 *===========================================================================*/

cc_symtab_t *cc_symtab_create(void) {
    cc_symtab_t *tab = calloc(1, sizeof(*tab));
    if (!tab) return NULL;
    tab->scope_level = 0;
    tab->scope_start[0] = 0;
    return tab;
}

void cc_symtab_free(cc_symtab_t *tab) {
    if (!tab) return;
    for (int i = 0; i < tab->sym_count; i++) {
        free((void*)tab->symbols[i].name);
        free((void *)tab->symbols[i].static_name);   /* mangled name of a static local */
    }
    free(tab);
}

/*===========================================================================
 * Scope Management
 *===========================================================================*/

void cc_symtab_push_scope(cc_symtab_t *tab) {
    if (tab->scope_level + 1 >= CC_MAX_SCOPES) return;
    tab->scope_level++;
    tab->scope_start[tab->scope_level] = tab->sym_count;
}

void cc_symtab_pop_scope(cc_symtab_t *tab) {
    if (tab->scope_level <= 0) return;
    /* Mark symbols as invisible by clearing names so lookup won't find them.
     * Do NOT reclaim slots (reset sym_count) because the AST retains pointers
     * into the symbol array that must remain valid through semantic analysis. */
    int start = tab->scope_start[tab->scope_level];
    for (int i = start; i < tab->sym_count; i++) {
        free((void*)tab->symbols[i].name);
        tab->symbols[i].name = NULL;
    }
    tab->scope_level--;
}

int cc_symtab_scope_depth(cc_symtab_t *tab) {
    return tab->scope_level;
}

/*===========================================================================
 * Symbol Operations
 *===========================================================================*/

cc_symbol_t *cc_symtab_add(cc_symtab_t *tab, const char *name,
                           cc_sym_kind_t kind, cc_type_t *type) {
    if (tab->sym_count >= CC_MAX_SYMBOLS) {
        /* Silent NULL-return previously.  Iteration 1 of the debug
           roadmap converted sibling pciigs code to a loud fatal exit
           since silent loss of symbols produces subtly-wrong output.
           Same applies here — a cciigs compile that silently drops
           symbols past the 1024th would generate broken .s. */
        fprintf(stderr, "cciigs: fatal: symbol table full (%d entries). "
                "Re-run with larger CC_MAX_SYMBOLS.\n", CC_MAX_SYMBOLS);
        exit(2);
    }

    cc_symbol_t *sym = &tab->symbols[tab->sym_count++];
    memset(sym, 0, sizeof(*sym));
    sym->name = strdup(name);
    sym->kind = kind;
    sym->type = type;
    sym->scope_level = tab->scope_level;
    return sym;
}

cc_symbol_t *cc_symtab_lookup(cc_symtab_t *tab, const char *name) {
    /* Search from most recent to oldest (inner scopes first) */
    for (int i = tab->sym_count - 1; i >= 0; i--) {
        if (tab->symbols[i].name &&
            tab->symbols[i].kind != SYM_STRUCT_TAG &&
            tab->symbols[i].kind != SYM_UNION_TAG &&
            tab->symbols[i].kind != SYM_ENUM_TAG &&
            strcmp(tab->symbols[i].name, name) == 0) {
            return &tab->symbols[i];
        }
    }
    return NULL;
}

cc_symbol_t *cc_symtab_lookup_local(cc_symtab_t *tab, const char *name) {
    int start = tab->scope_start[tab->scope_level];
    for (int i = tab->sym_count - 1; i >= start; i--) {
        if (tab->symbols[i].name &&
            tab->symbols[i].kind != SYM_STRUCT_TAG &&
            tab->symbols[i].kind != SYM_UNION_TAG &&
            tab->symbols[i].kind != SYM_ENUM_TAG &&
            strcmp(tab->symbols[i].name, name) == 0) {
            return &tab->symbols[i];
        }
    }
    return NULL;
}

cc_symbol_t *cc_symtab_lookup_tag(cc_symtab_t *tab, const char *name) {
    for (int i = tab->sym_count - 1; i >= 0; i--) {
        if (tab->symbols[i].name &&
            (tab->symbols[i].kind == SYM_STRUCT_TAG ||
             tab->symbols[i].kind == SYM_UNION_TAG ||
             tab->symbols[i].kind == SYM_ENUM_TAG) &&
            strcmp(tab->symbols[i].name, name) == 0) {
            return &tab->symbols[i];
        }
    }
    return NULL;
}
