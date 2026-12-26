/**
 * @file symbols.c
 * @brief Symbol Table Implementation - Unified for All Tools
 */

#include "lib65816_symbols.h"
#include "lib65816_util.h"
#include <stdio.h>   /* MULTIDEF stderr diagnostics */
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/*===========================================================================
 * Constants
 *===========================================================================*/

#define DEFAULT_BUCKET_COUNT 1024

/*===========================================================================
 * Hash Function
 *===========================================================================*/

static uint32_t hash_name(const char *name, bool case_sensitive) {
    if (case_sensitive) {
        return hash_djb2(name);
    } else {
        return hash_djb2_nocase(name);
    }
}

/*===========================================================================
 * Symbol Table Creation/Destruction
 *===========================================================================*/

void symtab_set_redef_hook(symbol_table_t *table,
                           void (*hook)(void *user, const symbol_t *first, const char *name,
                                        const char *file, uint32_t line, uint32_t value,
                                        int kind),
                           void *user) {
    if (!table) return;
    table->redef_hook = hook;
    table->redef_user = user;
}

symbol_table_t* symtab_create(size_t bucket_count, bool case_sensitive) {
    if (bucket_count == 0) {
        bucket_count = DEFAULT_BUCKET_COUNT;
    }

    symbol_table_t *table = (symbol_table_t*)alloc_zero(sizeof(symbol_table_t));
    if (!table) {
        return NULL;
    }

    table->buckets = (symbol_t**)alloc_zero(bucket_count * sizeof(symbol_t*));
    if (!table->buckets) {
        free(table);
        return NULL;
    }

    table->bucket_count = bucket_count;
    /* Clear L1 cache (pointers now invalid after freeing symbols) */
    memset(table->l1_cache, 0, sizeof(table->l1_cache));
    memset(table->l1_hash, 0, sizeof(table->l1_hash));

    table->symbol_count = 0;
    table->case_sensitive = case_sensitive;
    table->current_scope = NULL;
    table->scope_id = 0;

    return table;
}

static void free_symbol(symbol_t *sym) {
    if (sym) {
        free(sym->name);
        free((void *)sym->file);
        free(sym->ext_base);
        free(sym);
    }
}

void symtab_free(symbol_table_t *table) {
    if (!table) {
        return;
    }

    /* Free all symbols in all buckets */
    for (size_t i = 0; i < table->bucket_count; i++) {
        symbol_t *sym = table->buckets[i];
        while (sym) {
            symbol_t *next = sym->next;
            free_symbol(sym);
            sym = next;
        }
    }

    free(table->buckets);
    free(table->current_scope);
    free(table);
}

/* Remove every symbol of one type.  Ledger ASM-28.
 *
 * `&name SETA expr` outside a macro body is handled by the assembler and lands
 * here as a SYM_SET, and the table survives every source walk -- pass 1, the
 * layout-settle walks, pass 2.  A SET variable that a macro ADVANCES therefore
 * carried its final value into the next walk and kept counting: GSFirmware's
 * `EQUDS` moved `RDADDRHOOK` by exactly $42 per walk ($44, $86, $C8, $10A...),
 * so the layout checksum could never reach a fixpoint and the assembler
 * correctly refused to emit bytes it did not trust.
 *
 * A SET variable is assembly-time state whose lifetime is one pass.  Removing
 * rather than zeroing matters: ORCA's own macros guard their declarations with
 * `IF &FINDSYM(&SYSGLOBAL,'EQUSECTPC') = 0 THEN GBLA ...`, which asks whether
 * the symbol EXISTS. */
size_t symtab_remove_by_type(symbol_table_t *table, symbol_type_t type) {
    if (!table) return 0;
    size_t removed = 0;
    for (size_t i = 0; i < table->bucket_count; i++) {
        symbol_t **prev = &table->buckets[i];
        symbol_t *sym = table->buckets[i];
        while (sym) {
            symbol_t *next = sym->next;
            if (sym->type == type) {
                *prev = next;
                free_symbol(sym);
                removed++;
                if (table->symbol_count) table->symbol_count--;
            } else {
                prev = &sym->next;
            }
            sym = next;
        }
    }
    /* The L1 cache holds raw pointers into what was just freed. */
    memset(table->l1_cache, 0, sizeof(table->l1_cache));
    memset(table->l1_hash, 0, sizeof(table->l1_hash));
    return removed;
}

void symtab_clear(symbol_table_t *table) {
    if (!table) {
        return;
    }

    /* Free all symbols */
    for (size_t i = 0; i < table->bucket_count; i++) {
        symbol_t *sym = table->buckets[i];
        while (sym) {
            symbol_t *next = sym->next;
            free_symbol(sym);
            sym = next;
        }
        table->buckets[i] = NULL;
    }

    /* Clear L1 cache (pointers now invalid after freeing symbols) */
    memset(table->l1_cache, 0, sizeof(table->l1_cache));
    memset(table->l1_hash, 0, sizeof(table->l1_hash));

    table->symbol_count = 0;
}

void symtab_set_case_sensitive(symbol_table_t *table, bool case_sensitive) {
    if (table && table->case_sensitive != case_sensitive) {
        table->case_sensitive = case_sensitive;
        /* Invalidate L1 cache — hash values change with case mode */
        memset(table->l1_cache, 0, sizeof(table->l1_cache));
        memset(table->l1_hash, 0, sizeof(table->l1_hash));

        /* Rehash every existing symbol into its bucket under the new case
         * mode.  Without this, symbols defined before the CASE directive
         * fired live in buckets computed with the old hash, but subsequent
         * lookups compute the new hash and land in different buckets —
         * leading to "can't find a symbol that's clearly in the table"
         * bugs (e.g. MacRez.asm's case-on halfway through, pass 1 defines
         * @ErrDone in the case-insensitive bucket, pass 2 lookups use the
         * case-sensitive bucket and fail). */
        size_t bc = table->bucket_count;
        symbol_t **old = (symbol_t**)calloc(bc, sizeof(symbol_t*));
        if (old) {
            /* Detach existing chains so we can re-link from scratch. */
            for (size_t i = 0; i < bc; i++) {
                old[i] = table->buckets[i];
                table->buckets[i] = NULL;
            }
            for (size_t i = 0; i < bc; i++) {
                symbol_t *s = old[i];
                while (s) {
                    symbol_t *next = s->next;
                    uint32_t h = hash_name(s->name, case_sensitive) % bc;
                    s->next = table->buckets[h];
                    table->buckets[h] = s;
                    s = next;
                }
            }
            free(old);
        }
    }
}

/*===========================================================================
 * Symbol Definition
 *===========================================================================*/

symbol_t* symtab_define(symbol_table_t *table, const char *name,
                        uint32_t value, symbol_type_t type, symbol_flags_t flags) {
    return symtab_define_at(table, name, value, type, flags, NULL, 0);
}

symbol_t* symtab_define_at(symbol_table_t *table, const char *name,
                           uint32_t value, symbol_type_t type, symbol_flags_t flags,
                           const char *file, uint32_t line) {
    if (!table || !name) {
        return NULL;
    }

    /* Check for existing symbol */
    symbol_t *existing = symtab_lookup(table, name);
    if (existing) {
        /* Handle SET (redefinable) */
        if (type == SYM_SET) {
            existing->value = value;
            existing->flags |= SYMF_DEFINED;
            return existing;
        }

        /* WEAK definitions (MPW record-field bare equates): a real definition
         * of the same name REPLACES the weak one silently (Loader.Equates
         * `LoadName ds.b 10` record field vs Functions.a `LoadName PROC` -- the
         * code label must win or the CallTable emits an un-relocated constant).
         * A weak redefinition of a weak symbol just updates it (per-pass
         * re-walks re-define record fields each pass). */
        /* Ledger ASM-72.  A weak LABEL is a data record's member: storage this
         * assembly defines.  An IMPORT of that name is a declaration the
         * definition satisfies, as for any label (the ASM-58 rule below), so
         * it must not turn the member back into an import.  A weak EQUATE (a
         * template field offset) is still replaced: an IMPORT of that name
         * means a different, external object. */
        if ((existing->flags & SYMF_WEAK) && type == SYM_EXTERNAL &&
            existing->type == SYM_LABEL && (existing->flags & SYMF_DEFINED))
            return existing;
        if (existing->flags & SYMF_WEAK) {
            if (flags & SYMF_WEAK) {
                existing->value = value;      /* weak -> weak: refresh */
                existing->flags |= SYMF_DEFINED;
                return existing;
            }
            existing->value = value;          /* real def OVERRIDES weak */
            existing->type = type;
            existing->flags = SYMF_DEFINED | flags;
            free((void *)existing->file);
            existing->file = file ? strdup_safe(file) : NULL;
            existing->line = line;
            return existing;
        }
        if (flags & SYMF_WEAK) {
            /* weak def arriving AFTER a real one: keep the real definition */
            return existing;
        }

        /* ORCA/M DSECT declarations are intentional structure-layout
         * overlays.  Apple's GS/OS sources first include generic EQU offsets
         * and then replace selected names with FST-specific DSECT members.
         * Treat only EQUATE -> DSECT-EQUATE as an overlay: DSECT vs DSECT and
         * label vs DSECT remain genuine collisions and retain MULTIDEF
         * diagnostics.  Keep provenance on the winning definition so debug
         * sidecars expose where the specialized layout came from. */
        if ((flags & SYMF_DSECT) && type == SYM_EQUATE &&
            existing->type == SYM_EQUATE &&
            !(existing->flags & SYMF_DSECT)) {
            symbol_flags_t retained = existing->flags &
                (SYMF_REFERENCED | SYMF_EXPORTED | SYMF_IMPORTED);
            existing->value = value;
            existing->type = type;
            existing->flags = retained | SYMF_DEFINED | flags | SYMF_OVERLAY;
            free((void *)existing->file);
            existing->file = file ? strdup_safe(file) : NULL;
            existing->line = line;
            return existing;
        }
        /* On the next assembler pass the earlier generic EQU is visited before
         * its later DSECT overlay.  The overlay remains the authoritative
         * definition; do not turn that ordinary pass replay into a MULTIDEF or
         * temporarily regress the value to the generic layout. */
        if ((existing->flags & SYMF_DSECT) &&
            !(flags & SYMF_DSECT) && type == SYM_EQUATE) {
            return existing;
        }

        /* An ORCA `Record Export` body is real storage.  GS/OS masters may
         * intentionally reuse a generic structure-offset EQU name for one of
         * those exported data cells (HighSierra file_name).  Only a DATA-tagged
         * real label may replace the EQUATE; ordinary labels still diagnose a
         * collision. */
        if ((flags & SYMF_DATA) && type == SYM_LABEL &&
            existing->type == SYM_EQUATE) {
            symbol_flags_t retained = existing->flags &
                (SYMF_REFERENCED | SYMF_EXPORTED | SYMF_IMPORTED);
            existing->value = value;
            existing->type = type;
            existing->flags = retained | SYMF_DEFINED | flags | SYMF_OVERLAY;
            free((void *)existing->file);
            existing->file = file ? strdup_safe(file) : NULL;
            existing->line = line;
            return existing;
        }
        /* Replay of the earlier generic EQU on a later assembler pass.  Ignore
         * it only when this DATA symbol demonstrably won an overlay before;
         * an unrelated DATA/EQU collision still reaches MULTIDEF below. */
        if ((existing->flags & (SYMF_DATA | SYMF_OVERLAY)) ==
                (SYMF_DATA | SYMF_OVERLAY) &&
            type == SYM_EQUATE && !(flags & SYMF_DATA)) {
            return existing;
        }

        /* A later ENTRY definition claims the global spelling from an earlier
         * PROC-local compatibility fallback.  The local's authoritative scoped
         * key remains in the table.  Restrict this to explicitly tagged
         * PROC_LOCAL -> EXPORTED labels so true global/global collisions still
         * diagnose. */
        if (type == SYM_LABEL && (flags & SYMF_EXPORTED) &&
            existing->type == SYM_LABEL &&
            (existing->flags & SYMF_PROC_LOCAL) &&
            !(existing->flags & SYMF_EXPORTED)) {
            symbol_flags_t retained = existing->flags & SYMF_REFERENCED;
            existing->value = value;
            existing->type = type;
            existing->flags = retained | SYMF_DEFINED | flags | SYMF_OVERLAY;
            free((void *)existing->file);
            existing->file = file ? strdup_safe(file) : NULL;
            existing->line = line;
            return existing;
        }
        /* On a later pass the earlier local fallback is encountered before the
         * exported winner.  Its PROC key is re-evaluated separately; do not
         * dethrone or MULTIDEF the proven exported overlay. */
        if (type == SYM_LABEL && (flags & SYMF_PROC_LOCAL) &&
            (existing->flags & (SYMF_EXPORTED | SYMF_OVERLAY)) ==
                (SYMF_EXPORTED | SYMF_OVERLAY)) {
            return existing;
        }

        /* A multi-pass assembler necessarily visits the same definition site
         * more than once.  If layout settling changed its value, that is a
         * convergence update, not a duplicate definition.  Freezing the pass-1
         * value here made the warning itself describe a real misassembly while
         * simultaneously causing it.  Refresh the symbol and preserve usage /
         * export flags; genuine duplicates still fall through when their source
         * site differs. */
        bool same_site = ((existing->file && file &&
                           strcmp(existing->file, file) == 0) ||
                          (!existing->file && !file)) &&
                         existing->line == line;
        if (same_site) {
            symbol_flags_t retained = existing->flags &
                (SYMF_REFERENCED | SYMF_EXPORTED | SYMF_IMPORTED);
            existing->value = value;
            existing->type = type;
            existing->flags = retained | SYMF_DEFINED | flags;
            return existing;
        }

        /* A second EQU of the same absolute value is merged into the first.
         * This is MPW IIGS behaviour: MPW 3.0 p. 68, "an EQU with the same
         * value generates a warning" (NetBoot, built by AsmIIGS, repeats its
         * MLI/RomIn tables verbatim).  It is NOT ORCA/M's: ORCA/M 2.0 p. 472
         * rates any duplicate label "Duplicate Label [4]".  The caller's
         * redefinition hook applies the dialect's rule (ledger ASM-194).  A
         * changed value, relocation class, or structure-layout declaration
         * remains a genuine MULTIDEF below. */
        if (type == SYM_EQUATE && existing->type == SYM_EQUATE &&
            value == existing->value &&
            !(flags & SYMF_DSECT) && !(existing->flags & SYMF_DSECT) &&
            ((flags & SYMF_ABSOLUTE) ==
             (existing->flags & SYMF_ABSOLUTE))) {
            existing->flags |= flags &
                (SYMF_REFERENCED | SYMF_EXPORTED | SYMF_IMPORTED);
            if (table->redef_hook && name[0] != '@')
                table->redef_hook(table->redef_user, existing, name, file, line,
                                  value, SYMTAB_REDEF_SAME_EQU);
            return existing;
        }

        /* Ledger ASM-192: an EQU names one value in its scope.  ORCA/M 2.0
         * p. 472 "Duplicate Label [4]": "Any use of the label will result in
         * the first definition being used" (CPW p. E-2 says the same for APW);
         * MPW 3.0 p. 68: an EQU "may not be redefined in another EQU directive
         * within its scope".  So a second EQU of a different value keeps the
         * first one and is reported (MULTIDEF below).  Re-processing the SAME
         * line on a later pass is a convergence update (same_site below), and
         * a name reused in another PROC is another PROC-scoped symbol.  The
         * ROSETTA_EQU_REDEF switch, under which the last definition won, is
         * gone. */

        /* Handle forward reference resolution */
        if (existing->flags & SYMF_FORWARD) {
            existing->value = value;
            existing->type = type;
            existing->flags = (existing->flags & ~SYMF_FORWARD) | SYMF_DEFINED | flags;
            free((void *)existing->file);
            existing->file = file ? strdup_safe(file) : NULL;
            existing->line = line;
            return existing;
        }

        /* Handle EXTERNAL symbol resolution - real definition replaces external ref */
        if (existing->type == SYM_EXTERNAL && type != SYM_EXTERNAL) {
            existing->value = value;
            existing->type = type;
            /* Keep EXPORTED flag if set, add DEFINED and new flags */
            existing->flags = (existing->flags & SYMF_EXPORTED) | SYMF_DEFINED | flags;
            free((void *)existing->file);
            existing->file = file ? strdup_safe(file) : NULL;
            existing->line = line;
            return existing;
        }

        /* A re-declaration as SYM_EXTERNAL of
         * a symbol that is ALREADY locally defined is a redundant IMPORT — the local
         * definition satisfies it, so keep the real definition and do NOT MULTIDEF.
         * This fires when an `IMPORT sym` directive is re-processed in pass 2 / the
         * layout-settle walk after the defining PROC ran in pass 1 (GS.OS Loader:
         * `IMPORT startup` in Functions.a vs `startup proc` in ExpressLoad.a, same
         * object). The spurious MULTIDEF would otherwise FREEZE the label's value at
         * its stale pass-1 (all-long-branch) PC — the layout-settle update skips
         * MULTIDEF symbols — so a forward `jsr startup` targets the routine +N bytes
         * past its relaxed position (jsr startup -> $1493, real startup $1366 -> BRK).
         * A genuine double DEFINITION (both non-external) still MULTIDEFs below.
         *
         * Ledger ASM-58.  That fix moved the freeze rather than removing it: it
         * marked the symbol SYMF_IMPORTED, and `codegen_shift_symbol_cb` and the
         * layout-settle update skip SYMF_IMPORTED symbols exactly as they skip
         * MULTIDEF ones.  Apple's `ControlMgr.asm` defines `CMDieHorribly` after
         * two forward `bcs` in `LoadResource PROC` and `import`s it from
         * `ReleaseResource PROC`; the per-PROC alias was shifted to $51 and the
         * in-segment branches reach it, while the raw symbol -- the one the
         * `$E7 GEQU` export and the cross-segment `jmp` resolve through -- stayed
         * at its pass-1 value of $57, six bytes past the label and inside an
         * operand.  A symbol DEFINED in this assembly is not imported, whatever
         * a later PROC declares; the redundant IMPORT is satisfied locally and
         * must leave the symbol untouched.  `asmiigs_entry_import_relax` pins it. */
        if (type == SYM_EXTERNAL && existing->type != SYM_EXTERNAL &&
            (existing->flags & SYMF_DEFINED)) {
            return existing;
        }

        /* IMPORT is a declaration, not a definition.  Repeating it in several
         * PROC shells is normal ORCA/M source organization (the DOS 3.3 FST
         * imports match_vcr from multiple callers before defining it later).
         * Coalesce repeated declarations while retaining the first provenance;
         * a later concrete definition still resolves the external above. */
        if (type == SYM_EXTERNAL && existing->type == SYM_EXTERNAL) {
            existing->flags |= flags | SYMF_IMPORTED;
            return existing;
        }

        /* Surface the duplicate definition. This is DEFAULT-ON: set_error's
         * message has no reader in any app, and the SYMF_MULTIDEF flag FREEZES
         * the symbol out of relax/settle updates, so a reference resolves to
         * the stale pass-1 address -- "+N bytes past its relaxed position".
         * That mechanism is invisible at the command line and has repeatedly
         * cost days (gquit loop/done, Loader `startup`), and it silently
         * mis-assembled Ultima III's EXOD/ULT3: every wrong byte in those
         * images was a JMP/JSR operand pointing at a frozen label.
         *
         * Always on (ledger ASM-194 removed the ASM_WARN_MULTIDEF=0 opt-out:
         * nothing set it, and a diagnostic has no environment switch). */
        {
            /* Only a genuine CONFLICT is worth reporting. Re-processing the
             * same source line in a later pass re-defines every EQU with an
             * identical value from an identical site -- warning on that buries
             * the real conflicts in noise (a 6-line file emitted 6 warnings).
             * Suppress the benign re-evaluation; keep the case where the value
             * or the definition site actually differs. */
            /* @ labels are explicitly outer-label scoped by asmiigs.  Their
             * bare entries are compatibility fallbacks; reuse at another
             * outer label is expected and the scoped aliases remain
             * authoritative. */
            bool conflict = name[0] != '@'; /* same-site updates returned above */
            /* Record the distinction the warning already makes, so a caller can
             * act on a REAL collision without parsing stderr. Deliberately a
             * separate flag: SYMF_MULTIDEF below is load-bearing (it freezes the
             * symbol out of relax/settle) and must keep being set for the benign
             * re-evaluations too. */
            bool first_real_conflict = conflict &&
                                       !(existing->flags & SYMF_MULTIDEF_REAL);
            if (conflict) existing->flags |= SYMF_MULTIDEF_REAL;
            /* Ledger ASM-194: an EQU redefined by an EQU goes to the caller's
             * hook, which applies its dialect's rule (asmiigs: ORCA/M's
             * Duplicate Label, MPW's EQU rule).  Every other redefinition (a
             * code label on either side) keeps this warning until that rule
             * lands (staged in the ledger). */
            bool equ_pair = type == SYM_EQUATE && existing->type == SYM_EQUATE &&
                            !(flags & SYMF_DSECT) && !(existing->flags & SYMF_DSECT);
            if (conflict && equ_pair && table->redef_hook) {
                table->redef_hook(table->redef_user, existing, name, file, line,
                                  value, SYMTAB_REDEF_EQU_CONFLICT);
                first_real_conflict = false;
            }
            if (first_real_conflict) {
                fprintf(stderr,
                        "warning: MULTIDEF '%s' first-def %s:%u val=$%06X ; "
                        "redef %s:%u val=$%06X type=%d flags=$%X "
                        "(first-flags=$%X; value FROZEN at first-def)\n",
                        name, existing->file ? existing->file : "?", existing->line,
                        (unsigned)existing->value, file ? file : "?", line,
                        (unsigned)value, (int)type, (unsigned)flags,
                        (unsigned)existing->flags);
            }
        }

        /* Duplicate definition error */
        existing->flags |= SYMF_MULTIDEF;
        set_error("Symbol '%s' already defined", name);
        return existing;
    }

    /* Create new symbol */
    symbol_t *sym = (symbol_t*)alloc_zero(sizeof(symbol_t));
    if (!sym) {
        return NULL;
    }

    sym->name = strdup_safe(name);
    if (!sym->name) {
        free(sym);
        return NULL;
    }

    sym->value = value;
    sym->type = type;
    sym->flags = flags | SYMF_DEFINED;
    sym->segment = 0;
    sym->line = line;
    /* Own the file string: callers pass transient pointers (e.g. filestack
     * buffers freed on pop), so a borrowed pointer can dangle by the time the
     * sidecar writer reads it. strdup here; free_symbol releases it. */
    sym->file = file ? strdup_safe(file) : NULL;
    sym->user_data = NULL;

    /* Insert into hash table */
    uint32_t h = hash_name(name, table->case_sensitive) % table->bucket_count;
    sym->next = table->buckets[h];
    table->buckets[h] = sym;
    table->symbol_count++;

    return sym;
}

symbol_t* symtab_forward_ref(symbol_table_t *table, const char *name) {
    if (!table || !name) {
        return NULL;
    }

    /* Check for existing symbol */
    symbol_t *existing = symtab_lookup(table, name);
    if (existing) {
        existing->flags |= SYMF_REFERENCED;
        return existing;
    }

    /* Create forward reference */
    symbol_t *sym = (symbol_t*)alloc_zero(sizeof(symbol_t));
    if (!sym) {
        return NULL;
    }

    sym->name = strdup_safe(name);
    if (!sym->name) {
        free(sym);
        return NULL;
    }

    sym->value = 0;
    sym->type = SYM_UNDEFINED;
    sym->flags = SYMF_FORWARD | SYMF_REFERENCED;

    /* Insert into hash table */
    uint32_t h = hash_name(name, table->case_sensitive) % table->bucket_count;
    sym->next = table->buckets[h];
    table->buckets[h] = sym;
    table->symbol_count++;

    return sym;
}

/*===========================================================================
 * Symbol Lookup
 *===========================================================================*/

symbol_t* symtab_lookup(symbol_table_t *table, const char *name) {
    if (!table || !name) {
        return NULL;
    }

    uint32_t full_hash = hash_name(name, table->case_sensitive);

    /* Iteration 53: Check L1 cache first for hot symbols */
    uint32_t cache_idx = full_hash & (SYMTAB_L1_CACHE_SIZE - 1);
    if (table->l1_cache[cache_idx] && table->l1_hash[cache_idx] == full_hash) {
        symbol_t *cached = table->l1_cache[cache_idx];
        /* Verify name matches (hash collision check) */
        int cmp = table->case_sensitive ? strcmp(cached->name, name)
                                        : strcasecmp_portable(cached->name, name);
        if (cmp == 0) {
            return cached;  /* L1 cache hit */
        }
    }

    /* L1 cache miss - do full hash table lookup */
    uint32_t bucket = full_hash % table->bucket_count;

    for (symbol_t *sym = table->buckets[bucket]; sym; sym = sym->next) {
        int cmp;
        if (table->case_sensitive) {
            cmp = strcmp(sym->name, name);
        } else {
            cmp = strcasecmp_portable(sym->name, name);
        }
        if (cmp == 0) {
            /* Populate L1 cache on successful lookup */
            table->l1_cache[cache_idx] = sym;
            table->l1_hash[cache_idx] = full_hash;
            return sym;
        }
    }

    return NULL;
}

bool symtab_is_defined(symbol_table_t *table, const char *name) {
    symbol_t *sym = symtab_lookup(table, name);
    return sym && (sym->flags & SYMF_DEFINED);
}

bool symtab_get_value(symbol_table_t *table, const char *name, uint32_t *out_value) {
    symbol_t *sym = symtab_lookup(table, name);
    if (!sym || !(sym->flags & SYMF_DEFINED)) {
        return false;
    }
    if (out_value) {
        *out_value = sym->value;
    }
    return true;
}

/*===========================================================================
 * Reverse Lookup (by value/address)
 *===========================================================================*/

symbol_t* symtab_find_by_value(symbol_table_t *table, uint32_t value) {
    if (!table) return NULL;

    /* O(n) scan through all buckets */
    for (size_t i = 0; i < table->bucket_count; i++) {
        for (symbol_t *sym = table->buckets[i]; sym; sym = sym->next) {
            if ((sym->flags & SYMF_DEFINED) && sym->value == value) {
                return sym;
            }
        }
    }
    return NULL;
}

const char* symtab_name_for_value(symbol_table_t *table, uint32_t value) {
    symbol_t *sym = symtab_find_by_value(table, value);
    return sym ? sym->name : NULL;
}

/*===========================================================================
 * Iteration and Export
 *===========================================================================*/

void symtab_iterate(symbol_table_t *table, symtab_callback_t callback, void *user_data) {
    if (!table || !callback) {
        return;
    }

    for (size_t i = 0; i < table->bucket_count; i++) {
        for (symbol_t *sym = table->buckets[i]; sym; sym = sym->next) {
            if (!callback(sym, user_data)) {
                return;
            }
        }
    }
}

size_t symtab_get_undefined(symbol_table_t *table, symbol_t **out_symbols, size_t max_count) {
    if (!table || !out_symbols || max_count == 0) {
        return 0;
    }

    size_t count = 0;
    for (size_t i = 0; i < table->bucket_count && count < max_count; i++) {
        for (symbol_t *sym = table->buckets[i]; sym && count < max_count; sym = sym->next) {
            if (sym->flags & SYMF_FORWARD) {
                out_symbols[count++] = sym;
            }
        }
    }

    return count;
}

size_t symtab_get_exports(symbol_table_t *table, symbol_t **out_symbols, size_t max_count) {
    if (!table || !out_symbols || max_count == 0) {
        return 0;
    }

    size_t count = 0;
    for (size_t i = 0; i < table->bucket_count && count < max_count; i++) {
        for (symbol_t *sym = table->buckets[i]; sym && count < max_count; sym = sym->next) {
            if (sym->flags & SYMF_EXPORTED) {
                out_symbols[count++] = sym;
            }
        }
    }

    return count;
}

