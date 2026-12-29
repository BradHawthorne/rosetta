/**
 * @file ir.c
 * @brief P-code IR builder and management
 *
 * Manages the intermediate code record stream. The front-end calls
 * cg_emit_*() functions which create IR nodes and append them to
 * the current function's instruction list.
 */

#include "libcg.h"
#include "libcg_ir.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>

/*===========================================================================
 * Internal: String Pool
 *===========================================================================*/

#define STRING_POOL_CHUNK 4096

typedef struct string_pool_block {
    char *data;
    size_t used;
    size_t capacity;
    struct string_pool_block *next;
} string_pool_block_t;

typedef struct {
    string_pool_block_t *head;
} string_pool_t;

static void pool_init(string_pool_t *pool) {
    pool->head = NULL;
}

static void pool_free(string_pool_t *pool) {
    string_pool_block_t *b = pool->head;
    while (b) {
        string_pool_block_t *next = b->next;
        free(b->data);
        free(b);
        b = next;
    }
    pool->head = NULL;
}

/* Ledger CC-04.  asmiigs stores a label in a 64-byte buffer and, since ASM-03,
 * REFUSES anything longer rather than truncating it -- so a legitimate C
 * identifier of 64 characters or more could not be compiled at all, and before
 * ASM-03 two such identifiers sharing a 63-character prefix silently became one
 * symbol (a global initialised to 42 read back as 0).
 *
 * Mangle to a bounded unique form: the first 54 characters, an underscore, and
 * eight hex digits of an FNV-1a hash of the WHOLE name -- 63 characters exactly.
 * Two names sharing any prefix differ in the hash.
 *
 * This lives in pool_strdup() on purpose.  Every name that reaches the emitter
 * -- definitions, references, IMPORT/EXPORT lines -- is interned here first, so
 * a definition and its references cannot disagree.  Mangling at the ~20 emitter
 * sites instead would make a single missed site a WORSE bug than the one being
 * fixed: a reference that no longer matches its definition. */
#define CG_MAX_ASM_NAME 63

static void cg_mangle_long_name(const char *s, char *out, size_t outsz) {
    uint32_t h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        h ^= (uint32_t)*p;
        h *= 16777619u;
    }
    snprintf(out, outsz, "%.54s_%08X", s, (unsigned)h);
}

static const char *pool_strdup(string_pool_t *pool, const char *s) {
    if (!s) return NULL;
    char mangled[CG_MAX_ASM_NAME + 1];
    if (strlen(s) > CG_MAX_ASM_NAME) {
        cg_mangle_long_name(s, mangled, sizeof(mangled));
        s = mangled;
    }
    size_t len = strlen(s) + 1;

    /* Check if current block has space */
    if (pool->head && pool->head->used + len <= pool->head->capacity) {
        char *dst = pool->head->data + pool->head->used;
        memcpy(dst, s, len);
        pool->head->used += len;
        return dst;
    }

    /* Allocate new block */
    size_t cap = len > STRING_POOL_CHUNK ? len : STRING_POOL_CHUNK;
    string_pool_block_t *blk = calloc(1, sizeof(*blk));
    if (!blk) return NULL;
    blk->data = malloc(cap);
    if (!blk->data) { free(blk); return NULL; }
    blk->capacity = cap;
    blk->used = len;
    blk->next = pool->head;
    pool->head = blk;

    memcpy(blk->data, s, len);
    return blk->data;
}

static const char *pool_strndup(string_pool_t *pool, const char *s, int len) {
    if (!s || len <= 0) return NULL;

    /* Ensure space for null terminator */
    size_t need = (size_t)len + 1;

    if (pool->head && pool->head->used + need <= pool->head->capacity) {
        char *dst = pool->head->data + pool->head->used;
        memcpy(dst, s, (size_t)len);
        dst[len] = '\0';
        pool->head->used += need;
        return dst;
    }

    size_t cap = need > STRING_POOL_CHUNK ? need : STRING_POOL_CHUNK;
    string_pool_block_t *blk = calloc(1, sizeof(*blk));
    if (!blk) return NULL;
    blk->data = malloc(cap);
    if (!blk->data) { free(blk); return NULL; }
    blk->capacity = cap;
    blk->used = need;
    blk->next = pool->head;
    pool->head = blk;

    memcpy(blk->data, s, (size_t)len);
    blk->data[len] = '\0';
    return blk->data;
}

/*===========================================================================
 * Internal: IR Node Pool
 *===========================================================================*/

#define NODE_POOL_CHUNK 256

typedef struct node_pool_block {
    cg_ir_node_t *nodes;
    size_t used;
    size_t capacity;
    struct node_pool_block *next;
} node_pool_block_t;

typedef struct {
    node_pool_block_t *head;
} node_pool_t;

static void npool_init(node_pool_t *pool) {
    pool->head = NULL;
}

static void npool_free(node_pool_t *pool) {
    node_pool_block_t *b = pool->head;
    while (b) {
        node_pool_block_t *next = b->next;
        free(b->nodes);
        free(b);
        b = next;
    }
    pool->head = NULL;
}

static cg_ir_node_t *npool_alloc(node_pool_t *pool) {
    if (pool->head && pool->head->used < pool->head->capacity) {
        cg_ir_node_t *n = &pool->head->nodes[pool->head->used++];
        memset(n, 0, sizeof(*n));
        return n;
    }

    node_pool_block_t *blk = calloc(1, sizeof(*blk));
    if (!blk) return NULL;
    blk->nodes = calloc(NODE_POOL_CHUNK, sizeof(cg_ir_node_t));
    if (!blk->nodes) { free(blk); return NULL; }
    blk->capacity = NODE_POOL_CHUNK;
    blk->used = 1;
    blk->next = pool->head;
    pool->head = blk;

    return &blk->nodes[0];
}

/*===========================================================================
 * Internal: String Table
 *===========================================================================*/

#define MAX_STRINGS CG_MAX_STRINGS

typedef struct {
    const char *data;
    int length;
    int after_global;       /* globals declared before it (CG-mpw-data) */
} string_entry_t;

/*===========================================================================
 * Internal: Global Declaration
 *===========================================================================*/

#define MAX_GLOBALS CG_MAX_GLOBALS

typedef struct {
    const char *name;
    cg_type_t type;
    int size;
    bool has_init;
    int32_t init_value;     /* For scalar initializers */
    int32_t *init_values;   /* For aggregate initializers (heap-allocated) */
    int init_count;         /* Number of elements in init_values */
    bool init_is_string_ref; /* True if init_value is a string table ID */
    cg_data_reloc_t *relocs; /* Address constants in the initializer (heap) */
    int reloc_count;
    int align;              /* Required start alignment (0/1 = none) */
    bool aggregate;         /* an array, struct or union (CG-mpw-data) */
} global_entry_t;

/*===========================================================================
 * Internal: Function Record
 *===========================================================================*/

#define MAX_FUNCTIONS CG_MAX_FUNCTIONS

typedef struct {
    const char *name;
    const char *entry_alias;
    int local_size;
    int param_size;
    cg_ir_node_t *ir_head;
    cg_ir_node_t *ir_tail;
    int node_count;
    cg_volatile_set_t vol;  /* volatile objects it accesses (CG-05, TST-21) */
    bool is_private;        /* PC-private: PROC without EXPORT (mirrors gen.c) */
    cg_local_set_t locals;  /* declared automatic objects (CG-acc-2; mirrors gen.c) */
} func_record_t;

/*===========================================================================
 * Builder Structure
 *===========================================================================*/

struct cg_builder {
    cg_config_t config;

    /* Memory pools */
    string_pool_t strings;
    node_pool_t nodes;

    /* String table */
    string_entry_t string_table[MAX_STRINGS];
    int string_count;

    /* Global declarations */
    global_entry_t globals[MAX_GLOBALS];
    int global_count;

    /* Extern declarations */
    const char *externs[CG_MAX_EXTERNS];
    int extern_count;

    /* Functions */
    func_record_t functions[MAX_FUNCTIONS];
    int func_count;

    /* Current function being built (-1 = none) */
    int current_func;

    /* Label counter */
    int next_label;

    /* Total IR node count */
    int total_nodes;

    /* Ledger CC-07.  Every capacity check below used to be a bare `return;` or
     * `return -1;` with no diagnostic, so exceeding 1024 globals, 1024 strings,
     * 512 functions, 256 externs or 128 runtime externs silently dropped the
     * declaration and the compiler exited 0.  Record the first one that
     * overflowed so the front end can refuse to emit. */
    const char *overflow_what;
    /* Appended: the generator's prefix view must retain its existing layout. */
    const char *debug_source_file;
    int debug_source_line;
};

static void cg_note_overflow(cg_builder_t *b, const char *what) {
    if (b && !b->overflow_what) {
        b->overflow_what = what;
        fprintf(stderr, "libcg: error: too many %s (compiler limit reached) -- "
                        "the declaration was dropped\n", what);
    }
}

const char *cg_builder_overflow(const cg_builder_t *b) {
    return b ? b->overflow_what : NULL;
}

/*===========================================================================
 * Internal Helpers
 *===========================================================================*/

static cg_ir_node_t *emit_node(cg_builder_t *b, pcode_t op, cg_type_t type) {
    if (b->current_func < 0) return NULL;

    cg_ir_node_t *n = npool_alloc(&b->nodes);
    if (!n) return NULL;

    n->opcode = op;
    n->optype = type;
    if(b->config.debug_info){n->source_file=b->debug_source_file;n->line_number=b->debug_source_line;}

    func_record_t *f = &b->functions[b->current_func];
    if (f->ir_tail) {
        f->ir_tail->next = n;
    } else {
        f->ir_head = n;
    }
    f->ir_tail = n;
    f->node_count++;
    b->total_nodes++;

    return n;
}

/*===========================================================================
 * Public API: Lifecycle
 *===========================================================================*/

bool cg_builder_fixed_point(const cg_builder_t *b) {
    return b && b->config.fixed_point;
}

cg_builder_t *cg_builder_create(const cg_config_t *config) {
    cg_inline_const_mul_mode = config ? config->inline_const_mul : 0;
    cg_builder_t *b = calloc(1, sizeof(*b));
    if (!b) return NULL;

    if (config) {
        b->config = *config;
    } else {
        cg_config_t defaults = CG_CONFIG_DEFAULT;
        b->config = defaults;
    }

    pool_init(&b->strings);
    npool_init(&b->nodes);
    b->current_func = -1;
    b->next_label = 1;

    return b;
}

/* CI sanitizers (LeakSanitizer): cg_emit_asm keeps its own strdup of the
 * mini-assembler text (other node strings live in b->strings). */
static void free_asm_texts(cg_builder_t *b) {
    for (node_pool_block_t *blk = b->nodes.head; blk; blk = blk->next)
        for (size_t i = 0; i < blk->used; i++)
            if (blk->nodes[i].opcode == PC_ASM) {
                free((void *)blk->nodes[i].str);
                blk->nodes[i].str = NULL;
            }
}

void cg_builder_free(cg_builder_t *b) {
    free_asm_texts(b);
    if (!b) return;
    for (int i = 0; i < b->global_count; i++) {
        free(b->globals[i].init_values);
        free(b->globals[i].relocs);
    }
    pool_free(&b->strings);
    npool_free(&b->nodes);
    free(b);
}

void cg_builder_reset(cg_builder_t *b) {
    if (!b) return;
    free_asm_texts(b);
    for (int i = 0; i < b->global_count; i++) {
        free(b->globals[i].init_values);
        free(b->globals[i].relocs);
    }
    pool_free(&b->strings);
    npool_free(&b->nodes);
    pool_init(&b->strings);
    npool_init(&b->nodes);
    b->string_count = 0;
    b->global_count = 0;
    b->func_count = 0;
    b->current_func = -1;
    b->next_label = 1;
    b->total_nodes = 0;
}

/*===========================================================================
 * Public API: Global Declarations
 *===========================================================================*/

bool cg_builder_mpw_shape(const cg_builder_t *b) {
    return b && b->config.mpw_shape;
}

void cg_decl_extern(cg_builder_t *b, const char *name) {
    if (!b || !name) return;
    for (int i = 0; i < b->extern_count; i++)   /* once per name */
        if (strcmp(b->externs[i], name) == 0) return;
    if (b->extern_count >= CG_MAX_EXTERNS) { cg_note_overflow(b, "externs"); return; }
    b->externs[b->extern_count++] = pool_strdup(&b->strings, name);
}

/* Take the next global slot, zeroed (so no field -- init_is_string_ref, the
 * relocation list -- survives from an earlier use of the slot). */
static global_entry_t *new_global(cg_builder_t *b, const char *name) {
    if (b->global_count >= MAX_GLOBALS) { cg_note_overflow(b, "globals"); return NULL; }
    global_entry_t *g = &b->globals[b->global_count++];
    memset(g, 0, sizeof(*g));
    g->name = pool_strdup(&b->strings, name);
    return g;
}

void cg_decl_global(cg_builder_t *b, const char *name, cg_type_t type, int size) {
    if (!b) return;
    global_entry_t *g = new_global(b, name);
    if (!g) return;
    g->type = type;
    g->size = size;
}

void cg_decl_global_init(cg_builder_t *b, const char *name, cg_type_t type,
                          int size, int32_t value) {
    if (!b) return;
    global_entry_t *g = new_global(b, name);
    if (!g) return;
    g->type = type;
    g->size = size;
    g->has_init = true;
    g->init_value = value;
}

void cg_decl_global_array_init(cg_builder_t *b, const char *name, cg_type_t elem_type,
                                int elem_size, const int32_t *values, int count) {
    if (!b || !values || count <= 0) return;
    global_entry_t *g = new_global(b, name);
    if (!g) return;
    g->type = elem_type;
    g->size = elem_size;
    g->has_init = true;
    g->init_value = values[0];
    g->init_values = malloc(count * sizeof(int32_t));
    if (g->init_values) {
        memcpy(g->init_values, values, count * sizeof(int32_t));
    }
    g->init_count = count;
}

void cg_decl_global_string_ref(cg_builder_t *b, const char *name, int string_id) {
    if (!b) return;
    global_entry_t *g = new_global(b, name);
    if (!g) return;
    g->type = CG_TYPE_POINTER;
    g->size = 2;
    g->has_init = true;
    g->init_value = string_id;
    g->init_is_string_ref = true;
}

/* Ledger CG-mpw-data: the global just named is an array, struct or union.
 * Under the MPW shape its storage goes in `~arrays`, reached long; a scalar's
 * goes in `~globals`, reached through the data bank. */
void cg_decl_global_aggregate(cg_builder_t *b, const char *name) {
    if (!b || !name) return;
    for (int i = b->global_count - 1; i >= 0; i--) {
        if (b->globals[i].name && strcmp(b->globals[i].name, name) == 0) {
            b->globals[i].aggregate = true;
            return;
        }
    }
}

void cg_decl_global_align(cg_builder_t *b, const char *name, int align) {
    if (!b || !name || align <= 1) return;
    for (int i = b->global_count - 1; i >= 0; i--) {
        if (b->globals[i].name && strcmp(b->globals[i].name, name) == 0) {
            if (align > b->globals[i].align) b->globals[i].align = align;
            return;
        }
    }
}

void cg_decl_global_reloc(cg_builder_t *b, int offset, int size,
                          const char *sym, int32_t addend) {
    if (!b || !sym || b->global_count <= 0) return;
    global_entry_t *g = &b->globals[b->global_count - 1];
    cg_data_reloc_t *grown = realloc(g->relocs,
                                     (size_t)(g->reloc_count + 1) * sizeof(*grown));
    if (!grown) return;
    g->relocs = grown;
    g->relocs[g->reloc_count].offset = offset;
    g->relocs[g->reloc_count].size = size;
    g->relocs[g->reloc_count].sym = pool_strdup(&b->strings, sym);
    g->relocs[g->reloc_count].addend = addend;
    g->reloc_count++;
}

int cg_decl_string(cg_builder_t *b, const char *data, int length) {
    if (!b) return -1;
    if (b->string_count >= MAX_STRINGS) { cg_note_overflow(b, "string literals"); return -1; }
    int id = b->string_count;
    string_entry_t *s = &b->string_table[id];
    s->data = pool_strndup(&b->strings, data, length);
    s->length = length;
    s->after_global = b->global_count;
    b->string_count++;
    return id;
}

void cg_decl_const(cg_builder_t *b, const char *name, int32_t value) {
    /* Constants are emitted as EQU directives during code generation */
    (void)b; (void)name; (void)value;
}

/*===========================================================================
 * Public API: Function Boundaries
 *===========================================================================*/

void cg_begin_function(cg_builder_t *b, const char *name,
                       int local_size, int param_size) {
    if (!b) return;
    /* The -g location is NOT cleared here: a front end states the function's
     * own line before this call so PC_ENT (the prologue) carries it.
     * cg_end_function clears it, so nothing leaks into the next function. */
    if (b->func_count >= MAX_FUNCTIONS) { cg_note_overflow(b, "functions"); return; }

    b->current_func = b->func_count;
    func_record_t *f = &b->functions[b->func_count++];
    memset(f, 0, sizeof(*f));
    f->name = pool_strdup(&b->strings, name);
    f->local_size = local_size;
    f->param_size = param_size;

    /* Emit PC_ENT as first node */
    cg_ir_node_t *n = emit_node(b, PC_ENT, CG_TYPE_VOID);
    if (n) {
        n->q = local_size;
        n->r = param_size;
        n->str = f->name;
    }
}

void cg_function_set_private(cg_builder_t *b) {
    if (!b || b->current_func < 0) return;
    b->functions[b->current_func].is_private = true;
}

void cg_function_set_entry_alias(cg_builder_t *b, const char *alias) {
    if (!b || b->current_func < 0 || !alias || !*alias) return;
    b->functions[b->current_func].entry_alias = pool_strdup(&b->strings, alias);
}

/* Mark the function currently being built as __saveds: stamp its PC_ENT
 * (the function's first IR node) so the code generator emits the callback
 * prologue (save caller DP+DBR, establish DBR=$00 + own DP).  Additive: a
 * non-__saveds function never calls this, so its PC_ENT->s stays 0 and the
 * generated bytes are unchanged. */
void cg_function_set_saveds(cg_builder_t *b) {
    if (!b || b->current_func < 0) return;
    func_record_t *f = &b->functions[b->current_func];
    if (f->ir_head && f->ir_head->opcode == PC_ENT) {
        f->ir_head->s = 1;
    }
}

/* Ledger CC-78: the PC_ENT carries the result-pointer slot of a long long
 * function (operand.long_val, nonzero). */
void cg_function_set_quad_return(cg_builder_t *b, int slot) {
    if (!b || b->current_func < 0) return;
    func_record_t *f = &b->functions[b->current_func];
    if (f->ir_head && f->ir_head->opcode == PC_ENT) {
        f->ir_head->operand.long_val = slot;
    }
}

/* The function accesses a volatile object, so the optimisers keep every
 * load in it: no reload is deleted, no discarded read dropped, no read
 * replaced by a known value (ledger CG-05). ORCA/C 2.2 does the same once
 * a volatile qualifier is seen (CGI.pas `volatile`). */
void cg_function_set_volatile(cg_builder_t *b) {
    if (!b || b->current_func < 0) return;
    b->functions[b->current_func].vol.all = true;
}

void cg_function_note_volatile_qualified(cg_builder_t *b) {
    if (!b || b->current_func < 0) return;
    b->functions[b->current_func].vol.qualified = true;
}

/* Naming the objects instead (TST-21) keeps every other load optimisable:
 * a function that touches a soft switch still has its other reloads
 * dropped.  A set that fills up falls back to `all`. */
void cg_function_note_volatile_global(cg_builder_t *b, const char *name) {
    if (!b || b->current_func < 0 || !name) return;
    cg_volatile_set_t *vs = &b->functions[b->current_func].vol;
    if (vs->all || cg_volatile_global(vs, name)) return;
    if (vs->nglobals >= CG_VOLATILE_MAX) { vs->all = true; return; }
    vs->globals[vs->nglobals++] = pool_strdup(&b->strings, name);
}

void cg_function_note_volatile_local(cg_builder_t *b, int32_t offset, int32_t size) {
    if (!b || b->current_func < 0) return;
    cg_volatile_set_t *vs = &b->functions[b->current_func].vol;
    if (vs->nlocals >= CG_VOLATILE_MAX) { vs->all = true; return; }
    vs->local_off[vs->nlocals] = offset;
    vs->local_size[vs->nlocals++] = size > 0 ? size : 2;
}

void cg_function_note_volatile_param(cg_builder_t *b, int32_t offset, int32_t size) {
    if (!b || b->current_func < 0) return;
    cg_volatile_set_t *vs = &b->functions[b->current_func].vol;
    if (vs->nparams >= CG_VOLATILE_MAX) { vs->all = true; return; }
    vs->param_off[vs->nparams] = offset;
    vs->param_size[vs->nparams++] = size > 0 ? size : 2;
}

bool cg_volatile_any(const cg_volatile_set_t *vs) {
    return vs && (vs->all || vs->nglobals || vs->nlocals || vs->nparams);
}

bool cg_volatile_local(const cg_volatile_set_t *vs, int32_t off, int32_t size) {
    if (!vs) return false;
    if (vs->all) return true;
    if (size <= 0) size = 2;
    for (int i = 0; i < vs->nlocals; i++)
        if (off < vs->local_off[i] + vs->local_size[i] &&
            vs->local_off[i] < off + size)
            return true;
    return false;
}

bool cg_volatile_global(const cg_volatile_set_t *vs, const char *name) {
    if (!vs || !name) return false;
    if (vs->all) return true;
    for (int i = 0; i < vs->nglobals; i++)
        if (strcmp(vs->globals[i], name) == 0)
            return true;
    return false;
}

void cg_function_note_local(cg_builder_t *b, int32_t offset, int32_t size) {
    if (!b || b->current_func < 0) return;
    cg_local_set_t *ls = &b->functions[b->current_func].locals;
    if (ls->n >= CG_LOCAL_NOTE_MAX || size <= 0) { ls->overflow = true; return; }
    ls->off[ls->n] = offset;
    ls->size[ls->n++] = size;
}

void cg_function_set_local_size(cg_builder_t *b, int local_size) {
    if (!b || b->current_func < 0) return;
    func_record_t *f = &b->functions[b->current_func];
    f->local_size = local_size;
    if (f->ir_head && f->ir_head->opcode == PC_ENT)   /* the function's first node */
        f->ir_head->q = local_size;
}

void cg_end_function(cg_builder_t *b) {
    if (!b) return;
    if (b->current_func >= 0) {
        /* Emit DC_ENP to mark end */
        emit_node(b, DC_ENP, CG_TYPE_VOID);
        b->current_func = -1;
    }
    b->debug_source_file = NULL;
    b->debug_source_line = 0;
}

/*===========================================================================
 * Public API: Loads
 *===========================================================================*/

void cg_emit_ldc_word(cg_builder_t *b, int16_t value) {
    cg_ir_node_t *n = emit_node(b, PC_LDC, CG_TYPE_WORD);
    if (n) n->operand.word_val = value;
}

void cg_emit_ldc_long(cg_builder_t *b, int32_t value) {
    cg_ir_node_t *n = emit_node(b, PC_LDC, CG_TYPE_LONG);
    if (n) n->operand.long_val = value;
}

void cg_emit_ldc_quad(cg_builder_t *b, int64_t value) {
    cg_ir_node_t *n = emit_node(b, PC_LDC, CG_TYPE_LLONG);
    if (n) n->operand.quad_val = value;
}

void cg_emit_ldc_real(cg_builder_t *b, double value) {
    cg_ir_node_t *n = emit_node(b, PC_LDC, CG_TYPE_EXTENDED);
    if (n) n->operand.real_val = value;
}

void cg_emit_load_local(cg_builder_t *b, int offset, cg_type_t type) {
    cg_ir_node_t *n = emit_node(b, PC_LOD, type);
    if (n) n->q = offset;
}

void cg_emit_load_param(cg_builder_t *b, int offset, cg_type_t type) {
    cg_ir_node_t *n = emit_node(b, PC_LOP, type);
    if (n) n->q = offset;
}

void cg_emit_addr_param(cg_builder_t *b, int offset) {
    cg_ir_node_t *n = emit_node(b, PC_LAP, CG_TYPE_POINTER);
    if (n) n->q = offset;
}

void cg_emit_load_global(cg_builder_t *b, const char *name, cg_type_t type) {
    cg_ir_node_t *n = emit_node(b, PC_LDO, type);
    if (n) n->str = pool_strdup(&b->strings, name);
}

/* FAR variant: marks the node (n->s = 1) so codegen emits forced-LONG
 * addressing (LDAL, $AF) instead of DBR-relative absolute.  Additive: the
 * near variant above is byte-identical (n->s defaults to 0). */
void cg_emit_load_global_far(cg_builder_t *b, const char *name, cg_type_t type) {
    cg_ir_node_t *n = emit_node(b, PC_LDO, type);
    if (n) { n->str = pool_strdup(&b->strings, name); n->s = 1; }
}

void cg_emit_addr_local(cg_builder_t *b, int offset) {
    cg_ir_node_t *n = emit_node(b, PC_LLA, CG_TYPE_POINTER);
    if (n) n->q = offset;
}

void cg_emit_addr_global(cg_builder_t *b, const char *name) {
    cg_ir_node_t *n = emit_node(b, PC_LAO, CG_TYPE_POINTER);
    if (n) n->str = pool_strdup(&b->strings, name);
}

/* FAR variant: marks the node so PC_LAO pushes the real load bank (via the
 * label's bank byte `^label`) instead of an assumed bank 0. */
void cg_emit_addr_global_far(cg_builder_t *b, const char *name) {
    cg_ir_node_t *n = emit_node(b, PC_LAO, CG_TYPE_POINTER);
    if (n) { n->str = pool_strdup(&b->strings, name); n->s = 1; }
}

void cg_emit_load_string(cg_builder_t *b, int string_id) {
    cg_ir_node_t *n = emit_node(b, PC_LCA, CG_TYPE_POINTER);
    if (n) n->q = string_id;
}

void cg_emit_load_indirect(cg_builder_t *b, int offset, cg_type_t type) {
    cg_ir_node_t *n = emit_node(b, PC_IND, type);
    if (n) n->q = offset;
}

/*===========================================================================
 * Public API: Stores
 *===========================================================================*/

void cg_emit_store_local(cg_builder_t *b, int offset, cg_type_t type) {
    cg_ir_node_t *n = emit_node(b, PC_STR, type);
    if (n) n->q = offset;
}

void cg_emit_store_global(cg_builder_t *b, const char *name, cg_type_t type) {
    cg_ir_node_t *n = emit_node(b, PC_SRO, type);
    if (n) n->str = pool_strdup(&b->strings, name);
}

/* FAR variant: marks the node so codegen emits forced-LONG addressing
 * (STAL, $8F) instead of DBR-relative absolute. */
void cg_emit_store_global_far(cg_builder_t *b, const char *name, cg_type_t type) {
    cg_ir_node_t *n = emit_node(b, PC_SRO, type);
    if (n) { n->str = pool_strdup(&b->strings, name); n->s = 1; }
}

void cg_emit_store_indirect(cg_builder_t *b, cg_type_t type) {
    emit_node(b, PC_STO, type);
}

void cg_emit_copy_block(cg_builder_t *b, int size) {
    cg_ir_node_t *n = emit_node(b, PC_COP, CG_TYPE_VOID);
    if (n) n->q = size;
}

/*===========================================================================
 * Public API: Arithmetic & Logic
 *===========================================================================*/

void cg_emit_binop(cg_builder_t *b, pcode_t op, cg_type_t type) {
    emit_node(b, op, type);
}

void cg_emit_unop(cg_builder_t *b, pcode_t op, cg_type_t type) {
    emit_node(b, op, type);
}

void cg_emit_inc(cg_builder_t *b, int amount, cg_type_t type) {
    cg_ir_node_t *n = emit_node(b, PC_INC, type);
    if (n) n->q = amount;
}

void cg_emit_dec(cg_builder_t *b, int amount, cg_type_t type) {
    cg_ir_node_t *n = emit_node(b, PC_DEC, type);
    if (n) n->q = amount;
}

/*===========================================================================
 * Public API: Comparisons
 *===========================================================================*/

void cg_emit_compare(cg_builder_t *b, pcode_t op, cg_type_t type) {
    emit_node(b, op, type);
}

/*===========================================================================
 * Public API: Conversions
 *===========================================================================*/

void cg_emit_convert(cg_builder_t *b, cg_type_t from, cg_type_t to) {
    cg_ir_node_t *n = emit_node(b, PC_CNV, to);
    if (n) {
        n->q = (int32_t)from;
        n->r = (int32_t)to;
    }
}

/*===========================================================================
 * Public API: Control Flow
 *===========================================================================*/

int cg_new_label(cg_builder_t *b) {
    if (!b) return 0;
    return b->next_label++;
}

void cg_emit_label(cg_builder_t *b, int label_id) {
    cg_ir_node_t *n = emit_node(b, DC_LAB, CG_TYPE_VOID);
    if (n) n->q = label_id;
}

void cg_emit_fjp(cg_builder_t *b, int label_id) {
    cg_ir_node_t *n = emit_node(b, PC_FJP, CG_TYPE_VOID);
    if (n) n->q = label_id;
}

void cg_emit_tjp(cg_builder_t *b, int label_id) {
    cg_ir_node_t *n = emit_node(b, PC_TJP, CG_TYPE_VOID);
    if (n) n->q = label_id;
}

void cg_emit_ujp(cg_builder_t *b, int label_id) {
    cg_ir_node_t *n = emit_node(b, PC_UJP, CG_TYPE_VOID);
    if (n) n->q = label_id;
}

void cg_emit_xjp(cg_builder_t *b, int min_val, int max_val, int default_label) {
    cg_ir_node_t *n = emit_node(b, PC_XJP, CG_TYPE_VOID);
    if (n) { n->q = min_val; n->r = max_val; n->s = default_label; }
}

/* Ledger CG-mpw-switch: the end label rides in operand.long_val, plus one
 * (0: not given). */
void cg_emit_xjp_end(cg_builder_t *b, int min_val, int max_val, int default_label,
                     int end_label) {
    cg_ir_node_t *n = emit_node(b, PC_XJP, CG_TYPE_VOID);
    if (n) {
        n->q = min_val; n->r = max_val; n->s = default_label;
        n->operand.long_val = end_label + 1;
    }
}

void cg_emit_call(cg_builder_t *b, const char *name,
                  int arg_bytes, cg_type_t return_type) {
    cg_ir_node_t *n = emit_node(b, PC_CUP, return_type);
    if (n) {
        n->str = pool_strdup(&b->strings, name);
        n->q = arg_bytes;
    }
}

void cg_emit_call_conv(cg_builder_t *b, const char *name,
                       int arg_bytes, cg_type_t return_type, bool use_pascal) {
    cg_ir_node_t *n = emit_node(b, PC_CUP, return_type);
    if (n) {
        n->str = pool_strdup(&b->strings, name);
        n->q = arg_bytes;
        n->r = use_pascal ? 1 : 0;   /* r != 0 => Pascal: caller does NOT clean up */
    }
}

void cg_emit_call_stackret(cg_builder_t *b, const char *name,
                           int arg_bytes, cg_type_t return_type) {
    cg_ir_node_t *n = emit_node(b, PC_CUP, return_type);
    if (n) {
        n->str = pool_strdup(&b->strings, name);
        n->q = arg_bytes;
        n->r = 2;   /* Ledger RT-03: callee cleans AND leaves the result on the stack */
    }
}

void cg_emit_call_indirect(cg_builder_t *b,
                           int arg_bytes, cg_type_t return_type) {
    cg_ir_node_t *n = emit_node(b, PC_CUI, return_type);
    if (n) n->q = arg_bytes;
}

void cg_emit_call_indirect_conv(cg_builder_t *b,
                                int arg_bytes, cg_type_t return_type,
                                bool use_pascal) {
    cg_ir_node_t *n = emit_node(b, PC_CUI, return_type);
    if (n) {
        n->q = arg_bytes;
        n->r = use_pascal ? 1 : 0;   /* r != 0 => Pascal: caller does NOT clean up */
    }
}

void cg_emit_return(cg_builder_t *b, cg_type_t type) {
    emit_node(b, PC_RET, type);
}

void cg_emit_return_conv(cg_builder_t *b, cg_type_t type,
                         bool use_pascal, int param_bytes) {
    cg_emit_return_conv_ex(b, type, use_pascal, param_bytes, false);
}

void cg_emit_return_conv_ex(cg_builder_t *b, cg_type_t type,
                            bool use_pascal, int param_bytes,
                            bool use_saveds) {
    cg_ir_node_t *n = emit_node(b, PC_RET, type);
    if (n) {
        n->s = use_pascal ? 1 : 0;          /* s != 0 => callee strips its args  */
        n->q = use_pascal ? param_bytes : 0; /* bytes to strip on the way out    */
        n->r = use_saveds ? 1 : 0;          /* r != 0 => __saveds: restore DP+DBR */
    }
}

void cg_emit_stack_cleanup(cg_builder_t *b, int bytes) {
    cg_ir_node_t *n = emit_node(b, PC_STK, CG_TYPE_VOID);
    if (n) n->q = bytes;
}

/*===========================================================================
 * Public API: Memory & Arrays
 *===========================================================================*/

/* IXA q,r: base + index * q.  r = 1 carries the add into the base's
 * high word, for a base that may lie anywhere (PC-21). */
void cg_emit_index_array(cg_builder_t *b, int element_size) {
    cg_ir_node_t *n = emit_node(b, PC_IXA, CG_TYPE_POINTER);
    if (n) { n->q = element_size; n->r = 1; }
}

void cg_emit_index_array_near(cg_builder_t *b, int element_size) {
    cg_ir_node_t *n = emit_node(b, PC_IXA, CG_TYPE_POINTER);
    if (n) { n->q = element_size; n->r = 0; }
}

void cg_emit_ptr_offset(cg_builder_t *b, int scale, bool subtract) {
    cg_ir_node_t *n = emit_node(b, PC_PXA, CG_TYPE_POINTER);
    if (n) {
        n->q = scale;
        n->r = subtract ? 1 : 0;
    }
}

void cg_emit_block_move(cg_builder_t *b, int size) {
    cg_ir_node_t *n = emit_node(b, PC_MOV, CG_TYPE_VOID);
    if (n) n->q = size;
}

/*===========================================================================
 * Public API: Stack & Misc
 *===========================================================================*/

void cg_emit_pop(cg_builder_t *b, int bytes) {
    cg_ir_node_t *n = emit_node(b, PC_POP, CG_TYPE_VOID);
    if (n) n->q = bytes;
}

void cg_emit_dup(cg_builder_t *b, cg_type_t type) {
    emit_node(b, PC_DUP, type);
}

void cg_emit_line(cg_builder_t *b, int line_number) {
    cg_ir_node_t *n = emit_node(b, PC_LNM, CG_TYPE_VOID);
    if (n) n->q = line_number;
}
void cg_set_source_location(cg_builder_t *b,const char *file,int line_number) {
    if(!b || !b->config.debug_info)return;
    b->debug_source_file=file;b->debug_source_line=line_number;
}

void cg_emit_tool_call(cg_builder_t *b, int tool_number, bool has_return) {
    cg_ir_node_t *n = emit_node(b, has_return ? PC_TL2 : PC_TL1, CG_TYPE_VOID);
    if (n) n->q = tool_number;
}

void cg_emit_toolbox_call(cg_builder_t *b, int callnum, int ret_words,
                          cg_type_t ret_type, const int *param_kind_words,
                          int nparams, int c_arg_bytes) {
    cg_ir_node_t *n = emit_node(b, PC_TBOX, ret_type);
    if (!n) return;
    n->q = callnum;
    n->r = ret_words;
    n->s = c_arg_bytes;
    /* Pack the per-param widths into a tiny owned string: 'w' = 1 word (2B),
     * 'l' = 2 words (4B). One char per param, source (L->R) order. */
    char kinds[64];
    int k = 0;
    for (int i = 0; i < nparams && k < (int)sizeof(kinds) - 1; i++) {
        kinds[k++] = (param_kind_words && param_kind_words[i] >= 2) ? 'l' : 'w';
    }
    kinds[k] = '\0';
    n->str = pool_strdup(&b->strings, kinds);
    /* Ledger CG-acc-7: MPW's form stores the error in _toolErr after every
     * toolbox call, as after a GS/OS call (CC-shape-gsos). */
    if (b->config.mpw_shape) {
        bool have = false;
        n->operand.long_val = 1;
        for (int i = 0; i < b->extern_count && !have; i++)
            have = strcmp(b->externs[i], "_toolErr") == 0;
        if (!have) cg_decl_extern(b, "_toolErr");
    }
}

void cg_emit_gsos_call(cg_builder_t *b, int callnum, int c_arg_bytes,
                       cg_type_t ret_type) {
    cg_ir_node_t *n = emit_node(b, PC_GSOS, ret_type);
    if (!n) return;
    n->q = callnum;       /* class-1 selector 0x20NN */
    n->r = c_arg_bytes;   /* C arg bytes pushed (the 4-byte block ptr) */
    /* Ledger CC-shape-gsos: MPW's form stores the error in _toolErr, which
     * the unit may not have declared. */
    n->s = b->config.mpw_shape ? 1 : 0;
    if (n->s) {
        bool have = false;
        for (int i = 0; i < b->extern_count && !have; i++)
            have = strcmp(b->externs[i], "_toolErr") == 0;
        if (!have) cg_decl_extern(b, "_toolErr");
    }
}

void cg_emit_result_space(cg_builder_t *b, int words) {
    cg_ir_node_t *n = emit_node(b, PC_TRSV, CG_TYPE_VOID);
    if (n) n->q = words;
}

void cg_emit_inline_call(cg_builder_t *b, int code, long addr,
                         int arg_bytes, cg_type_t return_type) {
    cg_ir_node_t *n = emit_node(b, PC_CUP, return_type);
    if (n) {
        n->str = NULL;
        n->q = arg_bytes;
        n->r = 3;               /* 3 => ORCA inline toolbox call, callee pops */
        n->s = code;
        n->operand.long_val = (int32_t)addr;
        /* Ledger CG-acc-15: MPW's form stores the error in _toolErr after
         * every inline call, which the unit may not have declared. */
        if (b->config.mpw_shape) {
            bool have = false;
            for (int i = 0; i < b->extern_count && !have; i++)
                have = strcmp(b->externs[i], "_toolErr") == 0;
            if (!have) cg_decl_extern(b, "_toolErr");
        }
    }
}

void cg_emit_asm(cg_builder_t *b, const char *text) {
    cg_ir_node_t *n = emit_node(b, PC_ASM, CG_TYPE_VOID);
    if (n) n->str = text ? strdup(text) : NULL;
}

void cg_emit_nop(cg_builder_t *b) {
    emit_node(b, PC_NOP, CG_TYPE_VOID);
}

/*===========================================================================
 * Public API: IR Inspection
 *===========================================================================*/

static const char *pcode_names[] = {
    [DC_GLB] = "DC_GLB", [DC_LOC] = "DC_LOC", [DC_LAB] = "DC_LAB",
    [DC_STR] = "DC_STR", [DC_CNS] = "DC_CNS", [DC_PIN] = "DC_PIN",
    [DC_ENP] = "DC_ENP", [DC_SYM] = "DC_SYM", [DC_PRM] = "DC_PRM",
    [PC_ENT] = "PC_ENT", [PC_RET] = "PC_RET", [PC_NAM] = "PC_NAM",
    [PC_LNM] = "PC_LNM",
    [PC_LDC] = "PC_LDC", [PC_LDO] = "PC_LDO", [PC_LOD] = "PC_LOD",
    [PC_LAO] = "PC_LAO", [PC_LLA] = "PC_LLA", [PC_LDA] = "PC_LDA",
    [PC_IND] = "PC_IND", [PC_LCA] = "PC_LCA",
    [PC_LOP] = "PC_LOP", [PC_LAP] = "PC_LAP",
    [PC_SRO] = "PC_SRO", [PC_STR] = "PC_STR", [PC_STO] = "PC_STO",
    [PC_COP] = "PC_COP", [PC_CPO] = "PC_CPO",
    [PC_ADI] = "PC_ADI", [PC_SBI] = "PC_SBI", [PC_MPI] = "PC_MPI",
    [PC_DVI] = "PC_DVI", [PC_MOD] = "PC_MOD", [PC_NGI] = "PC_NGI",
    [PC_INC] = "PC_INC", [PC_DEC] = "PC_DEC", [PC_ABI] = "PC_ABI",
    [PC_UMI] = "PC_UMI", [PC_UDI] = "PC_UDI", [PC_UIM] = "PC_UIM",
    [PC_ADL] = "PC_ADL", [PC_SBL] = "PC_SBL", [PC_MPL] = "PC_MPL",
    [PC_DVL] = "PC_DVL", [PC_MDL] = "PC_MDL", [PC_NGL] = "PC_NGL",
    [PC_ABL] = "PC_ABL",
    [PC_UML] = "PC_UML", [PC_UDL] = "PC_UDL", [PC_ULM] = "PC_ULM",
    [PC_ADQ] = "PC_ADQ", [PC_SBQ] = "PC_SBQ", [PC_MPQ] = "PC_MPQ",
    [PC_DVQ] = "PC_DVQ", [PC_MDQ] = "PC_MDQ", [PC_NGQ] = "PC_NGQ",
    [PC_UMQ] = "PC_UMQ", [PC_UDQ] = "PC_UDQ", [PC_UQM] = "PC_UQM",
    [PC_BNQ] = "PC_BNQ", [PC_BOQ] = "PC_BOQ", [PC_BXQ] = "PC_BXQ",
    [PC_BTQ] = "PC_BTQ", [PC_SLQ] = "PC_SLQ", [PC_SRQ] = "PC_SRQ",
    [PC_SAQ] = "PC_SAQ",
    [PC_ADR] = "PC_ADR", [PC_SBR] = "PC_SBR", [PC_MPR] = "PC_MPR",
    [PC_DVR] = "PC_DVR", [PC_NGR] = "PC_NGR", [PC_ABR] = "PC_ABR",
    [PC_BAD] = "PC_BAD", [PC_BIO] = "PC_BIO", [PC_BXR] = "PC_BXR",
    [PC_BNT] = "PC_BNT", [PC_SHL] = "PC_SHL", [PC_SHR] = "PC_SHR",
    [PC_ASR] = "PC_ASR",
    [PC_BNL] = "PC_BNL", [PC_BOL] = "PC_BOL", [PC_BXL] = "PC_BXL",
    [PC_BTL] = "PC_BTL", [PC_SLL] = "PC_SLL", [PC_SLR] = "PC_SLR",
    [PC_SAR] = "PC_SAR",
    [PC_LND] = "PC_LND", [PC_LOR] = "PC_LOR", [PC_NOT] = "PC_NOT",
    [PC_EQU] = "PC_EQU", [PC_NEQ] = "PC_NEQ", [PC_GRT] = "PC_GRT",
    [PC_GEQ] = "PC_GEQ", [PC_LES] = "PC_LES", [PC_LEQ] = "PC_LEQ",
    [PC_CNV] = "PC_CNV",
    [PC_FJP] = "PC_FJP", [PC_TJP] = "PC_TJP", [PC_UJP] = "PC_UJP",
    [PC_XJP] = "PC_XJP", [PC_CUP] = "PC_CUP", [PC_CUI] = "PC_CUI",
    [PC_STK] = "PC_STK",
    [PC_MOV] = "PC_MOV", [PC_IXA] = "PC_IXA", [PC_PXA] = "PC_PXA",
    [PC_POP] = "PC_POP", [PC_DUP] = "PC_DUP", [PC_SWP] = "PC_SWP",
    [PC_PSH] = "PC_PSH",
    [PC_TL1] = "PC_TL1", [PC_TL2] = "PC_TL2", [PC_TBOX] = "PC_TBOX",
    [PC_GSOS] = "PC_GSOS", [PC_TRSV] = "PC_TRSV", [PC_ASM] = "PC_ASM",
    [PC_NOP] = "PC_NOP", [PC_BNO] = "PC_BNO", [PC_CSP] = "PC_CSP",
};

const char *cg_pcode_name(pcode_t op) {
    if (op >= 0 && op < PC_COUNT && pcode_names[op])
        return pcode_names[op];
    return "???";
}

/* ---------------------------------------------------------------------------
 * Machine-readable p-code IR.  Ledger INT-06.
 *
 * cg_dump_ir() is written for a person: it switches on the opcode and prints a
 * different operand shape for each family.  That is the right call for reading,
 * and the wrong one for asserting -- a consumer would need to re-implement the
 * switch to parse it, and would drift.
 *
 * This emitter is the mirror image: ONE uniform node shape, every field always
 * present, so a golden IR file can be diffed and a test can assert on a single
 * key without knowing which opcode family it belongs to.
 *
 * Why it is worth having: CG-01 (signed 32/64-bit comparisons inverted) and
 * CG-02 (-O1/-O2 miscompile universally) are both lowering defects that no
 * oracle in this tree observed.  A golden IR for a fixture is far cheaper to
 * diff than emitted bytes, and it localises a defect to a pass -- which is
 * exactly what those two items lacked.
 *
 * `str` operands are emitted escaped; `operand` is rendered according to the
 * node's own type rather than guessed, and is null where the union carries
 * nothing meaningful for that opcode.
 * ------------------------------------------------------------------------- */
static void cg_json_escape(FILE *out, const char *s, int len)
{
    if (!s) return;
    for (int i = 0; (len < 0 ? s[i] != '\0' : i < len); i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
            case '"':  fputs("\\\"", out); break;
            case '\\': fputs("\\\\", out); break;
            case '\n': fputs("\\n", out);  break;
            case '\r': fputs("\\r", out);  break;
            case '\t': fputs("\\t", out);  break;
            default:
                if (c < 0x20) fprintf(out, "\\u%04X", c);
                else          fputc((int)c, out);
        }
    }
}

void cg_dump_ir_json(const cg_builder_t *b, FILE *out)
{
    if (!b || !out) return;

    fprintf(out, "{\n");
    fprintf(out, "  \"schema\": \"rosetta-pcode-ir-v1\",\n");
    fprintf(out, "  \"totals\": { \"functions\": %d, \"globals\": %d, "
                 "\"strings\": %d, \"nodes\": %d },\n",
            b->func_count, b->global_count, b->string_count, b->total_nodes);

    fprintf(out, "  \"globals\": [");
    for (int i = 0; i < b->global_count; i++) {
        fprintf(out, "%s\n    {\"name\": \"", i ? "," : "");
        cg_json_escape(out, b->globals[i].name, -1);
        fprintf(out, "\", \"bytes\": %d}", b->globals[i].size);
    }
    fprintf(out, "%s],\n", b->global_count ? "\n  " : "");

    fprintf(out, "  \"strings\": [");
    for (int i = 0; i < b->string_count; i++) {
        fprintf(out, "%s\n    {\"index\": %d, \"bytes\": %d, \"text\": \"",
                i ? "," : "", i, b->string_table[i].length);
        cg_json_escape(out, b->string_table[i].data, b->string_table[i].length);
        fprintf(out, "\"}");
    }
    fprintf(out, "%s],\n", b->string_count ? "\n  " : "");

    fprintf(out, "  \"functions\": [");
    for (int fi = 0; fi < b->func_count; fi++) {
        const func_record_t *f = &b->functions[fi];
        fprintf(out, "%s\n    {\n      \"name\": \"", fi ? "," : "");
        cg_json_escape(out, f->name, -1);
        fprintf(out, "\",\n      \"locals\": %d,\n      \"params\": %d,\n"
                     "      \"node_count\": %d,\n      \"nodes\": [",
                f->local_size, f->param_size, f->node_count);

        int ni = 0;
        for (const cg_ir_node_t *n = f->ir_head; n; n = n->next, ni++) {
            fprintf(out, "%s\n        {\"i\": %d, \"op\": \"%s\", \"type\": %d, "
                         "\"q\": %d, \"r\": %d, \"s\": %d, \"str\": ",
                    ni ? "," : "", ni, cg_pcode_name(n->opcode),
                    (int)n->optype, n->q, n->r, n->s);
            if (n->str) {
                fputc('"', out);
                cg_json_escape(out, n->str, -1);
                fputc('"', out);
            } else {
                fputs("null", out);
            }
            /* Render the union by the node's declared type, never by guess. */
            fputs(", \"operand\": ", out);
            if (n->opcode == PC_LDC) {
                if (cg_type_is_word_sized(n->optype))
                    fprintf(out, "%d", (int)n->operand.word_val);
                else if (cg_type_is_quad_sized(n->optype))
                    fprintf(out, "%lld", (long long)n->operand.quad_val);
                else if (cg_type_is_long_sized(n->optype))
                    fprintf(out, "%d", n->operand.long_val);
                else if (cg_type_is_float(n->optype))
                    fprintf(out, "%.17g", n->operand.real_val);
                else
                    fputs("null", out);
            } else {
                fputs("null", out);
            }
            fprintf(out, ", \"line\": %d}", n->line_number);
        }
        fprintf(out, "%s\n    }", ni ? "\n      ]" : "]");
    }
    fprintf(out, "%s]\n}\n", b->func_count ? "\n  " : "");
}

void cg_dump_ir(const cg_builder_t *b, FILE *out) {
    if (!b || !out) return;

    fprintf(out, "; === libcg IR dump ===\n");
    fprintf(out, "; %d functions, %d globals, %d strings, %d total nodes\n\n",
            b->func_count, b->global_count, b->string_count, b->total_nodes);

    /* Dump globals */
    for (int i = 0; i < b->global_count; i++) {
        fprintf(out, "; GLOBAL %s : %d bytes\n",
                b->globals[i].name, b->globals[i].size);
    }
    if (b->global_count) fprintf(out, "\n");

    /* Dump strings */
    for (int i = 0; i < b->string_count; i++) {
        fprintf(out, "; STRING #%d : \"%.*s\" (%d bytes)\n",
                i, b->string_table[i].length, b->string_table[i].data,
                b->string_table[i].length);
    }
    if (b->string_count) fprintf(out, "\n");

    /* Dump each function's IR */
    for (int fi = 0; fi < b->func_count; fi++) {
        const func_record_t *f = &b->functions[fi];
        fprintf(out, "; FUNCTION %s (locals=%d, params=%d, %d nodes)\n",
                f->name, f->local_size, f->param_size, f->node_count);

        for (const cg_ir_node_t *n = f->ir_head; n; n = n->next) {
            fprintf(out, ";   %-8s", cg_pcode_name(n->opcode));

            /* Print operands based on opcode */
            switch (n->opcode) {
                case PC_LDC:
                    if (cg_type_is_word_sized(n->optype))
                        fprintf(out, " #%d", n->operand.word_val);
                    else if (cg_type_is_quad_sized(n->optype))
                        fprintf(out, " #%lld", (long long)n->operand.quad_val);
                    else if (cg_type_is_long_sized(n->optype))
                        fprintf(out, " #%d", n->operand.long_val);
                    else if (cg_type_is_float(n->optype))
                        fprintf(out, " #%g", n->operand.real_val);
                    break;

                case PC_LOD: case PC_STR: case PC_LLA:
                    fprintf(out, " [local+%d]", n->q);
                    break;

                case PC_LOP: case PC_LAP:
                    fprintf(out, " [param+%d]", n->q);
                    break;

                case PC_LDO: case PC_SRO: case PC_LAO:
                    fprintf(out, " %s", n->str ? n->str : "?");
                    break;

                case PC_IND: case PC_LDA:
                    fprintf(out, " offset=%d", n->q);
                    break;

                case DC_LAB:
                    fprintf(out, " L%d", n->q);
                    break;

                case PC_FJP: case PC_TJP: case PC_UJP:
                    fprintf(out, " -> L%d", n->q);
                    break;

                case PC_CUP:
                    fprintf(out, " %s (%d bytes)", n->str ? n->str : "?", n->q);
                    break;

                case PC_ENT:
                    fprintf(out, " locals=%d params=%d", n->q, n->r);
                    break;

                case PC_INC: case PC_DEC:
                    fprintf(out, " %d", n->q);
                    break;

                case PC_IXA:
                    fprintf(out, " elem=%d%s", n->q, n->r ? " carry" : "");
                    break;

                case PC_LCA:
                    fprintf(out, " string#%d", n->q);
                    break;

                default:
                    if (n->q || n->r || n->s)
                        fprintf(out, " q=%d r=%d s=%d", n->q, n->r, n->s);
                    break;
            }

            fprintf(out, "\n");
        }
        fprintf(out, "\n");
    }
}

int cg_ir_count(const cg_builder_t *b) {
    return b ? b->total_nodes : 0;
}

/*===========================================================================
 * Public API: Version
 *===========================================================================*/

const char *libcg_version(void) {
    return "0.1.0";
}

uint32_t libcg_version_num(void) {
    return (LIBCG_VERSION_MAJOR << 16) | (LIBCG_VERSION_MINOR << 8) | LIBCG_VERSION_PATCH;
}

int cg_inline_const_mul_mode = 0;

/* speed: always inline. size/auto: inline only when the inline sequence is
 * no larger than the call it replaces. */
int cg_const_inline_allowed(int inline_bytes, int call_bytes) {
    if (cg_inline_const_mul_mode == 0) return 1;
    return inline_bytes <= call_bytes;
}

/* Specialized 32-bit constant div/mod helpers are smaller at the call site
 * but their bodies are larger than the generic divide they replace once
 * linked. size/auto therefore use the generic helper. */
int cg_const_special32_allowed(void) {
    return cg_inline_const_mul_mode == 0;
}
