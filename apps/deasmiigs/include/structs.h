/**
 * @file structs.h
 * @brief User Structure Definition Support for Disassembly
 *
 * Allows loading custom structure definitions and annotating data accesses
 * with field names, types, and offsets. Includes built-in IIgs structures
 * for QuickDraw II, Window Manager, Control Manager, Menu Manager, and GS/OS.
 *
 * Note: Uses "udef_" prefix to avoid conflicts with other type systems.
 *
 * Part of Sprint 6.3 - Structure Output
 */

#ifndef STRUCTS_H
#define STRUCTS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Field Types
 *===========================================================================*/

typedef enum {
    UDEF_FIELD_BYTE = 0,    /* 1 byte */
    UDEF_FIELD_WORD,        /* 2 bytes */
    UDEF_FIELD_LONG,        /* 4 bytes */
    UDEF_FIELD_PTR,         /* 4 bytes (pointer) */
    UDEF_FIELD_HANDLE,      /* 4 bytes (handle) */
    UDEF_FIELD_RECT,        /* 8 bytes (4 words) */
    UDEF_FIELD_POINT,       /* 4 bytes (2 words) */
    UDEF_FIELD_STRING,      /* Pascal string (length + chars) */
    UDEF_FIELD_CSTRING,     /* C string (null-terminated) */
    UDEF_FIELD_ARRAY,       /* Array of base type */
    UDEF_FIELD_STRUCT,      /* Nested structure */
    UDEF_FIELD_UNION,       /* Union type */
    UDEF_FIELD_BITFIELD     /* Bit field */
} udef_field_type_t;

/*===========================================================================
 * Structure Field
 *===========================================================================*/

typedef struct udef_field {
    const char *name;           /* Field name */
    udef_field_type_t type;     /* Field type */
    uint16_t offset;            /* Offset from structure start */
    uint16_t size;              /* Size in bytes */

    /* Array info (if UDEF_FIELD_ARRAY) */
    uint16_t array_count;       /* Number of elements (0 = variable) */
    udef_field_type_t base_type;/* Base type for arrays */

    /* Nested struct (if UDEF_FIELD_STRUCT) */
    const char *struct_name;    /* Referenced structure name */

    /* Bitfield info (if UDEF_FIELD_BITFIELD) */
    uint8_t bit_offset;         /* Starting bit */
    uint8_t bit_width;          /* Number of bits */

    /* Documentation */
    const char *comment;        /* Field description */
} udef_field_t;

/*===========================================================================
 * Structure Definition
 *===========================================================================*/

typedef struct udef_struct {
    const char *name;           /* Structure name */
    const char *description;    /* Structure description */
    uint16_t total_size;        /* Total size in bytes */

    const udef_field_t *fields; /* Field array (const for built-in) */
    size_t field_count;
    size_t field_capacity;      /* Only used for dynamic structs */

    /* Source info */
    const char *source;         /* Where this came from (file, toolbox, etc.) */
} udef_struct_t;

/*===========================================================================
 * Structure Database
 *===========================================================================*/

typedef struct udef_db {
    udef_struct_t *structs;
    size_t count;
    size_t capacity;

    const char *name;           /* Database name (e.g., "custom") */
    const char *version;        /* Database version */
} udef_db_t;

/*===========================================================================
 * API Functions
 *===========================================================================*/

/**
 * Create empty structure database
 * @param name Database name
 * @return New database or NULL
 */
udef_db_t *udef_db_create(const char *name);

/**
 * Destroy structure database
 * @param db Database to destroy
 */
void udef_db_destroy(udef_db_t *db);

/**
 * Get built-in IIgs structures database
 * Contains Point, Rect, EventRecord, WindowRecord, ControlRecord, MenuRecord,
 * and GS/OS parameter blocks
 * @return Static built-in database (do not destroy)
 */
udef_db_t *udef_db_builtin(void);

/**
 * Load structures from definition file
 * @param path Path to .def file
 * @return Database or NULL on error
 */
udef_db_t *udef_db_load(const char *path);

/**
 * Add a structure to database
 * @param db Target database
 * @param def Structure to add
 * @return true on success
 */
bool udef_db_add(udef_db_t *db, const udef_struct_t *def);

/**
 * Find structure by name
 * @param db Database to search
 * @param name Structure name
 * @return Structure definition or NULL
 */
const udef_struct_t *udef_db_find(const udef_db_t *db, const char *name);

/**
 * Find field at offset within structure
 * @param def Structure definition
 * @param offset Byte offset
 * @return Field at offset or NULL
 */
const udef_field_t *udef_find_field(const udef_struct_t *def, uint16_t offset);

/**
 * Get field access string for data annotation
 * Example: udef_format_access(windowRec, 16) -> ".portRect"
 * @param def Structure definition
 * @param offset Byte offset
 * @return Static buffer with access string like ".fieldName" or NULL
 */
const char *udef_format_access(const udef_struct_t *def, uint16_t offset);

/**
 * Get type name string
 * @param type Field type
 * @return Type name like "Word", "Pointer", etc.
 */
const char *udef_field_type_name(udef_field_type_t type);

/**
 * Get default size for a field type
 * @param type Field type
 * @return Size in bytes (0 for variable-size types)
 */
uint16_t udef_field_type_size(udef_field_type_t type);

/**
 * Print structure definition
 * @param out Output file
 * @param def Structure to print
 */
void udef_struct_print(FILE *out, const udef_struct_t *def);

/**
 * Print all structures in database
 * @param out Output file
 * @param db Database to print
 */
void udef_db_print(FILE *out, const udef_db_t *db);

/**
 * Get statistics about structure database
 * @param db Database
 * @param struct_count Output: number of structures
 * @param field_count Output: total number of fields
 */
void udef_db_stats(const udef_db_t *db, size_t *struct_count, size_t *field_count);

#ifdef __cplusplus
}
#endif

#endif /* STRUCTS_H */
