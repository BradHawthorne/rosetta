/**
 * @file util.c
 * @brief Common Utility Functions Implementation
 */

#include "lib65816_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>

/*===========================================================================
 * Iteration 57: ASCII Lookup Tables
 * Replaces ctype.h function calls with single array lookups
 *===========================================================================*/

/* Lowercase conversion table - replaces tolower() calls */
static const uint8_t g_ascii_tolower[256] = {
    0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
    32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,
    64,'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o',
    'p','q','r','s','t','u','v','w','x','y','z',91,92,93,94,95,
    96,'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o',
    'p','q','r','s','t','u','v','w','x','y','z',123,124,125,126,127,
    128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,
    144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,
    160,161,162,163,164,165,166,167,168,169,170,171,172,173,174,175,
    176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,
    192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,
    208,209,210,211,212,213,214,215,216,217,218,219,220,221,222,223,
    224,225,226,227,228,229,230,231,232,233,234,235,236,237,238,239,
    240,241,242,243,244,245,246,247,248,249,250,251,252,253,254,255
};

#define UTIL_TOLOWER(c) (g_ascii_tolower[(uint8_t)(c)])

/*===========================================================================
 * Error Handling
 *===========================================================================*/

static char g_error_buf[1024] = {0};
static bool g_has_error = false;

void set_error(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(g_error_buf, sizeof(g_error_buf), fmt, args);
    va_end(args);
    g_has_error = true;
}

const char* get_error(void) {
    return g_has_error ? g_error_buf : NULL;
}

void clear_error(void) {
    g_error_buf[0] = '\0';
    g_has_error = false;
}

bool has_error(void) {
    return g_has_error;
}

/*===========================================================================
 * String Utilities
 *===========================================================================*/

size_t read_pstring(const uint8_t *buf, char *out_str, size_t max_len) {
    if (!buf || !out_str || max_len == 0) {
        return 0;
    }

    size_t len = buf[0];
    size_t copy_len = (len < max_len - 1) ? len : (max_len - 1);

    memcpy(out_str, buf + 1, copy_len);
    out_str[copy_len] = '\0';

    return len + 1;  /* Return bytes consumed (length byte + string) */
}

size_t read_pstring_bounded(const uint8_t *buf, size_t avail,
                            char *out_str, size_t max_len) {
    if (!buf || !out_str || max_len == 0 || avail == 0) {
        if (out_str && max_len) out_str[0] = '\0';
        return 0;
    }

    size_t len = buf[0];
    /* Clamp to what the source region actually holds (avail includes the
     * length byte), then to the output buffer. */
    size_t src_max = avail - 1;
    if (len > src_max) len = src_max;
    size_t copy_len = (len < max_len - 1) ? len : (max_len - 1);

    memcpy(out_str, buf + 1, copy_len);
    out_str[copy_len] = '\0';

    return len + 1;  /* Return bytes consumed (length byte + clamped string) */
}

size_t write_pstring(uint8_t *buf, const char *str, size_t max_len) {
    if (!buf) {
        return 0;
    }

    size_t len = str ? strlen(str) : 0;
    if (len > max_len) {
        len = max_len;
    }
    if (len > 255) {
        len = 255;  /* Pascal string length limit */
    }

    buf[0] = (uint8_t)len;
    if (len > 0) {
        memcpy(buf + 1, str, len);
    }

    return len + 1;  /* Return bytes written */
}

void write_padded_string(uint8_t *buf, const char *str, size_t field_len) {
    if (!buf) {
        return;
    }

    size_t len = str ? strlen(str) : 0;
    if (len > field_len) {
        len = field_len;
    }

    if (len > 0) {
        memcpy(buf, str, len);
    }

    /* Pad with spaces */
    for (size_t i = len; i < field_len; i++) {
        buf[i] = ' ';
    }
}

char* safe_strcpy(char *dst, const char *src, size_t dst_size) {
    if (!dst || dst_size == 0) {
        return dst;
    }

    if (!src) {
        dst[0] = '\0';
        return dst;
    }

    size_t i;
    for (i = 0; i < dst_size - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';

    return dst;
}

int strcasecmp_portable(const char *s1, const char *s2) {
    if (!s1 && !s2) return 0;
    if (!s1) return -1;
    if (!s2) return 1;

    while (*s1 && *s2) {
        int c1 = UTIL_TOLOWER(*s1);  /* Iteration 57 */
        int c2 = UTIL_TOLOWER(*s2);  /* Iteration 57 */
        if (c1 != c2) {
            return c1 - c2;
        }
        s1++;
        s2++;
    }

    return UTIL_TOLOWER(*s1) - UTIL_TOLOWER(*s2);  /* Iteration 57 */
}

char* strdup_safe(const char *str) {
    if (!str) {
        return NULL;
    }

    size_t len = strlen(str) + 1;
    char *copy = (char*)malloc(len);
    if (copy) {
        memcpy(copy, str, len);
    }
    return copy;
}

/*===========================================================================
 * Hash Functions
 *===========================================================================*/

uint32_t hash_djb2(const char *str) {
    uint32_t hash = 5381;

    if (str) {
        int c;
        while ((c = (unsigned char)*str++)) {
            hash = ((hash << 5) + hash) + c;  /* hash * 33 + c */
        }
    }

    return hash;
}

uint32_t hash_djb2_nocase(const char *str) {
    uint32_t hash = 5381;

    if (str) {
        unsigned char c;
        while ((c = (unsigned char)*str++)) {
            hash = ((hash << 5) + hash) + UTIL_TOLOWER(c);  /* Iteration 57 */
        }
    }

    return hash;
}

/*===========================================================================
 * Dynamic Buffer
 *===========================================================================*/

#define BUFFER_INIT_SIZE 256

int buffer_init(buffer_t *buf, size_t initial_capacity) {
    if (!buf) {
        return -1;
    }

    if (initial_capacity == 0) {
        initial_capacity = BUFFER_INIT_SIZE;
    }

    buf->data = (uint8_t*)malloc(initial_capacity);
    if (!buf->data) {
        set_error("Failed to allocate buffer");
        return -1;
    }

    buf->size = 0;
    buf->capacity = initial_capacity;
    return 0;
}

void buffer_free(buffer_t *buf) {
    if (buf) {
        free(buf->data);
        buf->data = NULL;
        buf->size = 0;
        buf->capacity = 0;
    }
}

int buffer_reserve(buffer_t *buf, size_t additional) {
    if (!buf) {
        return -1;
    }

    size_t needed = buf->size + additional;
    if (needed <= buf->capacity) {
        return 0;
    }

    /* Grow by doubling or to needed size, whichever is larger */
    size_t new_capacity = buf->capacity * 2;
    if (new_capacity < needed) {
        new_capacity = needed;
    }

    uint8_t *new_data = (uint8_t*)realloc(buf->data, new_capacity);
    if (!new_data) {
        set_error("Failed to grow buffer");
        return -1;
    }

    buf->data = new_data;
    buf->capacity = new_capacity;
    return 0;
}

int buffer_append(buffer_t *buf, const uint8_t *data, size_t len) {
    if (!buf || (!data && len > 0)) {
        return -1;
    }

    if (len == 0) {
        return 0;
    }

    if (buffer_reserve(buf, len) < 0) {
        return -1;
    }

    memcpy(buf->data + buf->size, data, len);
    buf->size += len;
    return 0;
}

int buffer_append_byte(buffer_t *buf, uint8_t byte) {
    return buffer_append(buf, &byte, 1);
}

/*===========================================================================
 * File Utilities
 *===========================================================================*/

uint8_t* read_file(const char *path, size_t *out_size) {
    if (!path || !out_size) {
        set_error("Invalid parameters");
        return NULL;
    }

    FILE *fp = fopen(path, "rb");
    if (!fp) {
        set_error("Cannot open file: %s", path);
        return NULL;
    }

    /* Get file size */
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (size < 0) {
        set_error("Cannot determine file size: %s", path);
        fclose(fp);
        return NULL;
    }

    /* Allocate buffer */
    uint8_t *data = (uint8_t*)malloc((size_t)size);
    if (!data) {
        set_error("Cannot allocate %ld bytes", size);
        fclose(fp);
        return NULL;
    }

    /* Read file */
    size_t read = fread(data, 1, (size_t)size, fp);
    fclose(fp);

    if (read != (size_t)size) {
        set_error("Read error: expected %ld, got %zu", size, read);
        free(data);
        return NULL;
    }

    *out_size = (size_t)size;
    return data;
}

int write_file(const char *path, const uint8_t *data, size_t size) {
    if (!path || (!data && size > 0)) {
        set_error("Invalid parameters");
        return -1;
    }

    FILE *fp = fopen(path, "wb");
    if (!fp) {
        set_error("Cannot create file: %s", path);
        return -1;
    }

    if (size > 0) {
        size_t written = fwrite(data, 1, size, fp);
        if (written != size) {
            set_error("Write error: expected %zu, wrote %zu", size, written);
            fclose(fp);
            return -1;
        }
    }

    fclose(fp);
    return 0;
}

bool file_exists(const char *path) {
    if (!path) {
        return false;
    }

    FILE *fp = fopen(path, "rb");
    if (fp) {
        fclose(fp);
        return true;
    }
    return false;
}

long file_size(const char *path) {
    if (!path) {
        return -1;
    }

    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return -1;
    }

    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fclose(fp);

    return size;
}

/*===========================================================================
 * Memory Helpers
 *===========================================================================*/

void* alloc_zero(size_t size) {
    void *ptr = calloc(1, size);
    if (!ptr && size > 0) {
        set_error("Failed to allocate %zu bytes", size);
    }
    return ptr;
}

void* realloc_safe(void *ptr, size_t size) {
    void *new_ptr = realloc(ptr, size);
    if (!new_ptr && size > 0) {
        set_error("Failed to reallocate to %zu bytes", size);
    }
    return new_ptr;
}

/*===========================================================================
 * Memory Pool (Iteration 47)
 *
 * Simple arena allocator for small, fixed-size allocations.
 * Reduces malloc overhead and fragmentation.
 *===========================================================================*/

#define POOL_BLOCK_SIZE 4096
#define POOL_MAX_ALLOC  256   /* Max size for pool allocation */

typedef struct pool_block {
    struct pool_block *next;
    size_t used;
    uint8_t data[POOL_BLOCK_SIZE];
} pool_block_t;

/* Over-size (> POOL_MAX_ALLOC) allocations are served by malloc(); track each
 * one so pool_destroy()/pool_reset() can release it. Without this list those
 * blocks leak (they live in neither pool->blocks nor any caller-visible owner). */
typedef struct pool_large {
    struct pool_large *next;
    void *ptr;
} pool_large_t;

typedef struct mem_pool {
    pool_block_t *blocks;
    pool_block_t *current;
    pool_large_t *large_allocs;  /* malloc'd blocks > POOL_MAX_ALLOC, freed on destroy/reset */
    size_t total_allocs;
    size_t total_bytes;
    size_t pool_allocs;    /* Allocations from pool */
    size_t malloc_allocs;  /* Allocations via malloc (too large) */
} mem_pool_t;

/* Free every tracked over-size allocation and its tracking node. */
static void pool_free_large(mem_pool_t *pool) {
    pool_large_t *node = pool->large_allocs;
    while (node) {
        pool_large_t *next = node->next;
        free(node->ptr);
        free(node);
        node = next;
    }
    pool->large_allocs = NULL;
}

mem_pool_t* pool_create(void) {
    mem_pool_t *pool = (mem_pool_t*)calloc(1, sizeof(mem_pool_t));
    if (!pool) return NULL;

    /* Allocate initial block */
    pool->blocks = (pool_block_t*)calloc(1, sizeof(pool_block_t));
    if (!pool->blocks) {
        free(pool);
        return NULL;
    }
    pool->current = pool->blocks;
    return pool;
}

void pool_destroy(mem_pool_t *pool) {
    if (!pool) return;

    /* Free over-size malloc'd allocations first */
    pool_free_large(pool);

    /* Free all blocks */
    pool_block_t *block = pool->blocks;
    while (block) {
        pool_block_t *next = block->next;
        free(block);
        block = next;
    }
    free(pool);
}

void* pool_alloc(mem_pool_t *pool, size_t size) {
    if (!pool || size == 0) return NULL;

    pool->total_allocs++;
    pool->total_bytes += size;

    /* Large allocations go to malloc, tracked so they are not leaked */
    if (size > POOL_MAX_ALLOC) {
        void *big = malloc(size);
        if (!big) return NULL;
        pool_large_t *node = (pool_large_t*)malloc(sizeof(pool_large_t));
        if (!node) { free(big); return NULL; }
        node->ptr = big;
        node->next = pool->large_allocs;
        pool->large_allocs = node;
        pool->malloc_allocs++;
        return big;
    }

    /* Align to 8 bytes */
    size = (size + 7) & ~7;

    /* Check if current block has space */
    if (pool->current->used + size > POOL_BLOCK_SIZE) {
        /* Need new block */
        pool_block_t *new_block = (pool_block_t*)calloc(1, sizeof(pool_block_t));
        if (!new_block) return NULL;

        new_block->next = NULL;
        pool->current->next = new_block;
        pool->current = new_block;
    }

    /* Allocate from current block */
    void *ptr = &pool->current->data[pool->current->used];
    pool->current->used += size;
    pool->pool_allocs++;
    return ptr;
}

void* pool_alloc_zero(mem_pool_t *pool, size_t size) {
    void *ptr = pool_alloc(pool, size);
    if (ptr) memset(ptr, 0, size);
    return ptr;
}

char* pool_strdup(mem_pool_t *pool, const char *str) {
    if (!pool || !str) return NULL;
    size_t len = strlen(str) + 1;
    char *copy = (char*)pool_alloc(pool, len);
    if (copy) memcpy(copy, str, len);
    return copy;
}

void pool_reset(mem_pool_t *pool) {
    if (!pool) return;

    /* Free over-size malloc'd allocations (they are not part of the block list) */
    pool_free_large(pool);

    /* Keep first block, free rest */
    pool_block_t *block = pool->blocks->next;
    while (block) {
        pool_block_t *next = block->next;
        free(block);
        block = next;
    }
    pool->blocks->next = NULL;
    pool->blocks->used = 0;
    pool->current = pool->blocks;

    /* Reset stats */
    pool->total_allocs = 0;
    pool->total_bytes = 0;
    pool->pool_allocs = 0;
    pool->malloc_allocs = 0;
}

void pool_stats(mem_pool_t *pool, size_t *total_allocs, size_t *total_bytes,
                size_t *pool_allocs, size_t *malloc_allocs) {
    if (!pool) return;
    if (total_allocs) *total_allocs = pool->total_allocs;
    if (total_bytes) *total_bytes = pool->total_bytes;
    if (pool_allocs) *pool_allocs = pool->pool_allocs;
    if (malloc_allocs) *malloc_allocs = pool->malloc_allocs;
}

void pool_print_stats(mem_pool_t *pool, FILE *fp) {
    if (!pool || !fp) return;

    /* Count blocks */
    int block_count = 0;
    pool_block_t *b = pool->blocks;
    while (b) { block_count++; b = b->next; }

    fprintf(fp, "; Memory pool: %zu allocs (%zu bytes), %d blocks\n",
            pool->total_allocs, pool->total_bytes, block_count);
    fprintf(fp, ";   Pool: %zu, Malloc: %zu (%.1f%% pooled)\n",
            pool->pool_allocs, pool->malloc_allocs,
            pool->total_allocs > 0 ?
                (100.0 * pool->pool_allocs / pool->total_allocs) : 0.0);
}

/*===========================================================================
 * String Interning (Iteration 47)
 *
 * Stores unique copies of strings, returning same pointer for duplicates.
 * Reduces memory for repeated strings like macro parameter names.
 *===========================================================================*/

#define INTERN_HASH_SIZE 127
#define INTERN_MAX_LEN   64

typedef struct intern_entry {
    struct intern_entry *next;
    uint32_t hash;
#ifdef _MSC_VER
    char str[1];  /* MSVC does not allow flexible array members */
#else
    char str[];  /* Flexible array member */
#endif
} intern_entry_t;

typedef struct string_intern {
    intern_entry_t *buckets[INTERN_HASH_SIZE];
    mem_pool_t *pool;  /* Optional pool for allocations */
    size_t total_strings;
    size_t unique_strings;
    size_t total_bytes;
    size_t saved_bytes;
} string_intern_t;

/* djb2 hash */
static uint32_t intern_hash(const char *str) {
    uint32_t hash = 5381;
    int c;
    while ((c = (unsigned char)*str++)) {
        hash = ((hash << 5) + hash) + c;
    }
    return hash;
}

string_intern_t* intern_create(mem_pool_t *pool) {
    string_intern_t *intern;
    if (pool) {
        intern = (string_intern_t*)pool_alloc_zero(pool, sizeof(string_intern_t));
    } else {
        intern = (string_intern_t*)calloc(1, sizeof(string_intern_t));
    }
    if (!intern) return NULL;
    intern->pool = pool;
    return intern;
}

void intern_destroy(string_intern_t *intern) {
    if (!intern) return;

    /* Only free if not using pool */
    if (!intern->pool) {
        for (int i = 0; i < INTERN_HASH_SIZE; i++) {
            intern_entry_t *entry = intern->buckets[i];
            while (entry) {
                intern_entry_t *next = entry->next;
                free(entry);
                entry = next;
            }
        }
        free(intern);
    }
    /* If using pool, pool_destroy handles cleanup */
}

const char* intern_string(string_intern_t *intern, const char *str) {
    if (!intern || !str) return NULL;

    size_t len = strlen(str);
    if (len >= INTERN_MAX_LEN) {
        /* Too long - don't intern, just strdup */
        intern->total_strings++;
        intern->total_bytes += len + 1;
        if (intern->pool) {
            return pool_strdup(intern->pool, str);
        } else {
            return strdup_safe(str);
        }
    }

    uint32_t hash = intern_hash(str);
    unsigned int bucket = hash % INTERN_HASH_SIZE;

    /* Search for existing entry */
    intern_entry_t *entry = intern->buckets[bucket];
    while (entry) {
        if (entry->hash == hash && strcmp(entry->str, str) == 0) {
            /* Found - return existing string */
            intern->total_strings++;
            intern->saved_bytes += len + 1;
            return entry->str;
        }
        entry = entry->next;
    }

    /* Not found - create new entry */
#ifdef _MSC_VER
    size_t entry_size = sizeof(intern_entry_t) + len;
#else
    size_t entry_size = sizeof(intern_entry_t) + len + 1;
#endif
    intern_entry_t *new_entry;
    if (intern->pool) {
        new_entry = (intern_entry_t*)pool_alloc(intern->pool, entry_size);
    } else {
        new_entry = (intern_entry_t*)malloc(entry_size);
    }
    if (!new_entry) return NULL;

    new_entry->hash = hash;
    memcpy(new_entry->str, str, len + 1);
    new_entry->next = intern->buckets[bucket];
    intern->buckets[bucket] = new_entry;

    intern->total_strings++;
    intern->unique_strings++;
    intern->total_bytes += len + 1;

    return new_entry->str;
}

void intern_stats(string_intern_t *intern, size_t *total, size_t *unique,
                  size_t *bytes, size_t *saved) {
    if (!intern) return;
    if (total) *total = intern->total_strings;
    if (unique) *unique = intern->unique_strings;
    if (bytes) *bytes = intern->total_bytes;
    if (saved) *saved = intern->saved_bytes;
}

void intern_print_stats(string_intern_t *intern, FILE *fp) {
    if (!intern || !fp) return;

    fprintf(fp, "; String intern: %zu strings (%zu unique)\n",
            intern->total_strings, intern->unique_strings);
    fprintf(fp, ";   Bytes: %zu used, %zu saved (%.1f%% dedup)\n",
            intern->total_bytes, intern->saved_bytes,
            (intern->total_bytes + intern->saved_bytes) > 0 ?
                (100.0 * intern->saved_bytes /
                 (intern->total_bytes + intern->saved_bytes)) : 0.0);
}
