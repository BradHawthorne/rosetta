#ifndef ASMIIGS_LISTING_H
#define ASMIIGS_LISTING_H

#include "lib65816_symbols.h"
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct listing_s listing_t;

/* CREF reference record */
typedef struct {
    char    sym_name[64];
    char    file[64];
    int     line;
} listing_cref_ref_t;

listing_t* listing_create(const char *filename);
void listing_free(listing_t *lst);
void listing_set_title(listing_t *lst, const char *title);
void listing_set_source(listing_t *lst, const char *source);
void listing_enable(listing_t *lst, bool enable);
void listing_set_cycles(listing_t *lst, bool enable);
void listing_new_page(listing_t *lst);
void listing_line(listing_t *lst, int line_num, uint32_t addr,
                  const uint8_t *bytes, int byte_count,
                  int cycles, const char *source);
/* A label alone on a line emits nothing, so listing_line's byte_count==0 path
 * suppresses its address and the listing never says where the label IS. That
 * makes a listing unable to answer "what address is PERMVEC", which is the
 * question a caller has when data has been split into its own assembly unit.
 * Prints the address with an empty byte field. */
void listing_label(listing_t *lst, int line_num, uint32_t addr,
                   const char *source);
void listing_block_total(listing_t *lst, const char *label);
void listing_proc_total(listing_t *lst, const char *proc_name);
void listing_macro_begin(listing_t *lst);
void listing_macro_end(listing_t *lst, const char *macro_name);
void listing_error(listing_t *lst, int line_num, const char *message);
void listing_warning(listing_t *lst, int line_num, const char *message);
void listing_symbol_table(listing_t *lst, symbol_table_t *symbols);
void listing_cref(listing_t *lst, symbol_table_t *symbols,
                  const void *refs, int ref_count);
void listing_statistics(listing_t *lst, int lines, int errors, int warnings);

#endif /* ASMIIGS_LISTING_H */
