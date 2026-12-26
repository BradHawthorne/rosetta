/**
 * @file listing.c
 * @brief Listing File Generator
 */

#include "listing.h"
#include "lib65816_util.h"
#include "lib65816_symbols.h"
#include "rosetta_version.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/*===========================================================================
 * Listing Generator
 *===========================================================================*/

struct listing_s {
    FILE       *fp;
    const char *source_file;
    const char *title;
    int         page_number;
    int         line_on_page;
    int         lines_per_page;
    bool        show_bytes;
    bool        show_cycles;
    bool        enabled;
    int         block_cycles;
    int         proc_cycles;
    int         macro_cycles;
    int         macro_depth;
};

/*===========================================================================
 * Listing Functions
 *===========================================================================*/

listing_t* listing_create(const char *filename) {
    listing_t *lst = (listing_t*)alloc_zero(sizeof(listing_t));
    if (!lst) return NULL;

    if (filename) {
        lst->fp = fopen(filename, "w");
        if (!lst->fp) {
            free(lst);
            return NULL;
        }
    }

    lst->page_number = 1;
    lst->line_on_page = 0;
    lst->lines_per_page = 60;
    lst->show_bytes = true;
    lst->enabled = true;

    return lst;
}

void listing_free(listing_t *lst) {
    if (!lst) return;

    if (lst->fp) {
        fclose(lst->fp);
    }
    free(lst);
}

void listing_set_title(listing_t *lst, const char *title) {
    if (lst) lst->title = title;
}

void listing_set_source(listing_t *lst, const char *source) {
    if (lst) lst->source_file = source;
}

void listing_enable(listing_t *lst, bool enable) {
    if (lst) lst->enabled = enable;
}

void listing_set_cycles(listing_t *lst, bool enable) {
    if (lst) lst->show_cycles = enable;
}

static void listing_header(listing_t *lst) {
    if (!lst || !lst->fp) return;

    time_t now = time(NULL);
    struct tm *tm = localtime(&now);

    fprintf(lst->fp, "\n");
    fprintf(lst->fp, "AsmIIgs v%s                      ", ASMIIGS_VERSION_STRING);

    if (lst->title) {
        fprintf(lst->fp, "%s", lst->title);
    } else if (lst->source_file) {
        fprintf(lst->fp, "%s", lst->source_file);
    }

    fprintf(lst->fp, "        Page %d\n", lst->page_number);
    fprintf(lst->fp, "%04d-%02d-%02d %02d:%02d:%02d\n\n",
            tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
            tm->tm_hour, tm->tm_min, tm->tm_sec);

    lst->line_on_page = 4;
}

void listing_new_page(listing_t *lst) {
    if (!lst || !lst->fp || !lst->enabled) return;

    fprintf(lst->fp, "\f");  /* Form feed */
    lst->page_number++;
    lst->line_on_page = 0;
    listing_header(lst);
}

static void check_page_break(listing_t *lst) {
    if (!lst || !lst->fp) return;

    if (lst->line_on_page == 0) {
        listing_header(lst);
    } else if (lst->line_on_page >= lst->lines_per_page) {
        listing_new_page(lst);
    }
}

void listing_label(listing_t *lst, int line_num, uint32_t addr,
                   const char *source) {
    if (!lst || !lst->fp || !lst->enabled) return;
    check_page_break(lst);
    fprintf(lst->fp, "%5d  ", line_num);
    fprintf(lst->fp, "%06X ", addr);
    if (lst->show_bytes) fprintf(lst->fp, "            ");
    if (lst->show_cycles) fprintf(lst->fp, "     ");
    fprintf(lst->fp, " %s\n", source ? source : "");
    lst->line_on_page++;
}

void listing_line(listing_t *lst, int line_num, uint32_t addr,
                  const uint8_t *bytes, int byte_count,
                  int cycles, const char *source) {
    if (!lst || !lst->fp || !lst->enabled) return;

    check_page_break(lst);

    /* Line number */
    fprintf(lst->fp, "%5d  ", line_num);

    /* Address and bytes */
    if (byte_count > 0) {
        fprintf(lst->fp, "%06X ", addr);

        if (lst->show_bytes) {
            for (int i = 0; i < 4; i++) {
                if (i < byte_count) {
                    fprintf(lst->fp, "%02X ", bytes[i]);
                } else {
                    fprintf(lst->fp, "   ");
                }
            }
        }
    } else {
        fprintf(lst->fp, "       ");
        if (lst->show_bytes) {
            fprintf(lst->fp, "            ");
        }
    }

    /* Cycle count column */
    if (lst->show_cycles) {
        if (cycles > 0) {
            fprintf(lst->fp, "%3d  ", cycles);
            lst->block_cycles += cycles;
            lst->proc_cycles += cycles;
            if (lst->macro_depth > 0)
                lst->macro_cycles += cycles;
        } else if (byte_count > 0) {
            fprintf(lst->fp, "  -  ");  /* Data directive */
        } else {
            fprintf(lst->fp, "     ");  /* No code */
        }
    }

    /* Source line */
    fprintf(lst->fp, " %s\n", source ? source : "");

    lst->line_on_page++;

    /* Handle long instructions (> 4 bytes) */
    if (byte_count > 4) {
        for (int i = 4; i < byte_count; i += 4) {
            check_page_break(lst);
            fprintf(lst->fp, "       %06X ", addr + i);
            for (int j = 0; j < 4 && i + j < byte_count; j++) {
                fprintf(lst->fp, "%02X ", bytes[i + j]);
            }
            fprintf(lst->fp, "\n");
            lst->line_on_page++;
        }
    }
}

void listing_block_total(listing_t *lst, const char *label) {
    if (!lst || !lst->fp || !lst->enabled || !lst->show_cycles) return;
    if (lst->block_cycles <= 0) return;

    check_page_break(lst);
    /* Align with cycle column: 5(line) + 2 + 7(addr) + 12(bytes) = 26 chars */
    fprintf(lst->fp, "                          ");
    fprintf(lst->fp, "---\n");
    lst->line_on_page++;

    check_page_break(lst);
    fprintf(lst->fp, "                          ");
    fprintf(lst->fp, "%3d  ; %s block total\n", lst->block_cycles,
            label ? label : "");
    lst->line_on_page++;
    lst->block_cycles = 0;
}

void listing_proc_total(listing_t *lst, const char *proc_name) {
    if (!lst || !lst->fp || !lst->enabled || !lst->show_cycles) return;
    if (lst->proc_cycles <= 0) return;

    check_page_break(lst);
    fprintf(lst->fp, "                          ");
    fprintf(lst->fp, "===\n");
    lst->line_on_page++;

    check_page_break(lst);
    fprintf(lst->fp, "                          ");
    fprintf(lst->fp, "%3d  ; %s procedure total\n", lst->proc_cycles,
            proc_name ? proc_name : "");
    lst->line_on_page++;
    lst->proc_cycles = 0;
    lst->block_cycles = 0;
}

void listing_macro_begin(listing_t *lst) {
    if (!lst) return;
    if (lst->macro_depth == 0)
        lst->macro_cycles = 0;
    lst->macro_depth++;
}

void listing_macro_end(listing_t *lst, const char *macro_name) {
    if (!lst) return;
    if (lst->macro_depth > 0)
        lst->macro_depth--;
    if (lst->macro_depth == 0 && lst->show_cycles && lst->macro_cycles > 0 &&
        lst->fp && lst->enabled) {
        check_page_break(lst);
        fprintf(lst->fp, "                          ");
        fprintf(lst->fp, "---\n");
        lst->line_on_page++;

        check_page_break(lst);
        fprintf(lst->fp, "                          ");
        fprintf(lst->fp, "%3d  ; %s macro total\n", lst->macro_cycles,
                macro_name ? macro_name : "");
        lst->line_on_page++;
        lst->macro_cycles = 0;
    }
}

void listing_error(listing_t *lst, int line_num, const char *message) {
    if (!lst || !lst->fp) return;

    check_page_break(lst);
    fprintf(lst->fp, "***** Error at line %d: %s\n", line_num, message);
    lst->line_on_page++;
}

void listing_warning(listing_t *lst, int line_num, const char *message) {
    if (!lst || !lst->fp) return;

    check_page_break(lst);
    fprintf(lst->fp, "***** Warning at line %d: %s\n", line_num, message);
    lst->line_on_page++;
}

void listing_symbol_table(listing_t *lst, symbol_table_t *symbols) {
    if (!lst || !lst->fp || !symbols) return;

    listing_new_page(lst);
    fprintf(lst->fp, "Symbol Table\n");
    fprintf(lst->fp, "============\n\n");
    fprintf(lst->fp, "%-20s  %-10s  %-8s\n", "Symbol", "Value", "Type");
    fprintf(lst->fp, "%-20s  %-10s  %-8s\n", "------", "-----", "----");
    lst->line_on_page += 4;

    /* Iterate through symbols */
    /* Note: In real implementation, would use symtab_iterate */
}

/* Compare CREF entries by symbol name, then file, then line */
static int cref_cmp(const void *a, const void *b) {
    const listing_cref_ref_t *ra = (const listing_cref_ref_t *)a;
    const listing_cref_ref_t *rb = (const listing_cref_ref_t *)b;
    int c = strcmp(ra->sym_name, rb->sym_name);
    if (c != 0) return c;
    c = strcmp(ra->file, rb->file);
    if (c != 0) return c;
    return ra->line - rb->line;
}

void listing_cref(listing_t *lst, symbol_table_t *symbols,
                  const void *refs_ptr, int ref_count) {
    if (!lst || !lst->fp || ref_count <= 0) return;

    const listing_cref_ref_t *refs = (const listing_cref_ref_t *)refs_ptr;

    /* Sort a copy */
    listing_cref_ref_t *sorted = (listing_cref_ref_t *)malloc(
        ref_count * sizeof(listing_cref_ref_t));
    if (!sorted) return;
    memcpy(sorted, refs, ref_count * sizeof(listing_cref_ref_t));
    qsort(sorted, ref_count, sizeof(listing_cref_ref_t), cref_cmp);

    fprintf(lst->fp, "\nCross-Reference\n");
    fprintf(lst->fp, "===============\n\n");
    fprintf(lst->fp, "%-24s  %-12s  %s\n", "Symbol", "Defined", "Referenced at");
    fprintf(lst->fp, "%-24s  %-12s  %s\n", "------", "-------", "-------------");

    int i = 0;
    while (i < ref_count) {
        const char *sym = sorted[i].sym_name;

        /* Print symbol name and definition location */
        symbol_t *s = symbols ? symtab_lookup(symbols, sym) : NULL;
        if (s && s->file) {
            fprintf(lst->fp, "%-24s  %s:%d", sym, s->file, (int)s->line);
        } else {
            fprintf(lst->fp, "%-24s  (unknown)", sym);
        }

        /* Collect and print references (deduplicated, capped at 10) */
        int shown = 0;
        const char *prev_file = NULL;
        int prev_line = -1;
        fprintf(lst->fp, "  ");

        while (i < ref_count && strcmp(sorted[i].sym_name, sym) == 0) {
            /* Deduplicate */
            if (prev_file && strcmp(sorted[i].file, prev_file) == 0 &&
                sorted[i].line == prev_line) {
                i++;
                continue;
            }
            if (shown >= 10) {
                /* Count remaining */
                int remaining = 0;
                const char *s2 = sym;
                int j = i;
                while (j < ref_count && strcmp(sorted[j].sym_name, s2) == 0) {
                    remaining++;
                    j++;
                }
                fprintf(lst->fp, "... (+%d more)", remaining);
                i = j;
                break;
            }
            if (shown > 0) fprintf(lst->fp, ", ");
            /* Just show basename of file */
            const char *base = sorted[i].file;
            const char *slash = strrchr(base, '/');
            if (slash) base = slash + 1;
            const char *bslash = strrchr(base, '\\');
            if (bslash) base = bslash + 1;
            fprintf(lst->fp, "%s:%d", base, sorted[i].line);
            prev_file = sorted[i].file;
            prev_line = sorted[i].line;
            shown++;
            i++;
        }

        if (shown == 0) {
            fprintf(lst->fp, "(unused)");
        }
        fprintf(lst->fp, "\n");
    }

    free(sorted);
}

void listing_statistics(listing_t *lst, int lines, int errors, int warnings) {
    if (!lst || !lst->fp) return;

    fprintf(lst->fp, "\n");
    fprintf(lst->fp, "Assembly complete\n");
    fprintf(lst->fp, "  Lines assembled: %d\n", lines);
    fprintf(lst->fp, "  Errors:          %d\n", errors);
    fprintf(lst->fp, "  Warnings:        %d\n", warnings);
}
