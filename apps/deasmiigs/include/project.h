/**
 * @file project.h
 * @brief Project file management for persistent annotations
 *
 * Supports saving and loading disassembly projects with:
 * - User-defined label renames
 * - Comments and annotations
 * - Type hints and data region markers
 * - Multi-file project tracking
 * - Symbol persistence across sessions
 *
 * Ported from original project_rosetta/decompiler/include/project.h
 *
 * Part of Sprint 6.4 - Project File Support
 */

#ifndef PROJECT_H
#define PROJECT_H

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Project Metadata
 *===========================================================================*/

typedef struct {
    char *name;             /* Project name */
    char *version;          /* Project version (e.g., "1.0") */
    char *author;           /* Author/contributor name */
    time_t created;         /* Creation timestamp */
    time_t modified;        /* Last modified timestamp */
} project_meta_t;

/*===========================================================================
 * File Entry
 *===========================================================================*/

typedef struct {
    char *input_path;       /* Original OMF file path */
    char *output_path;      /* Last output .asm path */
    char *checksum;         /* MD5/SHA of input file */
    time_t last_analyzed;   /* When last processed */
    bool needs_update;      /* True if input changed */
} project_file_t;

/*===========================================================================
 * Annotation Entry
 *===========================================================================*/

typedef struct {
    char *filename;         /* Which file this belongs to (NULL for global) */
    uint32_t address;       /* Target address */
    char *original_name;    /* Auto-generated name */
    char *user_name;        /* User-defined name (NULL if not renamed) */
    char *comment;          /* User comment (NULL if none) */
    char *type_hint;        /* Type hint like "string", "ptr", etc. */
} project_annotation_t;

/*===========================================================================
 * Project Structure
 *===========================================================================*/

/*===========================================================================
 * Call Graph Edge (TUNE-006)
 *===========================================================================*/

typedef struct {
    uint32_t from_addr;     /* Caller address */
    uint32_t to_addr;       /* Callee address */
    bool is_long_call;      /* true = JSL (24-bit), false = JSR (16-bit) */
} project_call_edge_t;

/* TUNE-006: Data-access edge.  Emitted only for targets that
 * have a symbol (auto-label or user annotation), so the edge list
 * focuses on "interesting" accesses without drowning Pass 2 in every
 * raw LDA/STA. */
typedef struct {
    uint32_t from_addr;     /* Instruction address performing the access */
    uint32_t to_addr;       /* Target data address */
    bool is_write;          /* true = STA/STX/STY/STZ, false = LDA/LDX/LDY/etc. */
} project_data_edge_t;

typedef struct {
    char *project_path;     /* Path to .dproj file or project directory */
    bool is_directory;      /* True if directory-based project */

    project_meta_t meta;

    project_file_t *files;
    size_t file_count;
    size_t file_capacity;

    project_annotation_t *annotations;
    size_t annotation_count;
    size_t annotation_capacity;

    /* TUNE-006: Call graph edges exported for Pass 2 consumers
     * that want structured caller→callee info without re-parsing the
     * .s disassembly.  Populated via project_set_call_graph. */
    project_call_edge_t *call_edges;
    size_t call_edge_count;

    /* TUNE-006: Data-access edges to named targets.  Populated
     * via project_set_data_edges. */
    project_data_edge_t *data_edges;
    size_t data_edge_count;

    bool modified;          /* True if unsaved changes */
} project_t;

/*===========================================================================
 * Project Lifecycle
 *===========================================================================*/

/**
 * Create a new empty project
 * @param name Project name
 * @return New project or NULL
 */
project_t *project_create(const char *name);

/**
 * Load project from file
 * @param path Path to .dproj file or project directory
 * @return Loaded project, or NULL on error
 */
project_t *project_load(const char *path);

/**
 * Save project to file
 * @param proj Project to save
 * @param path Path to save to (NULL to use proj->project_path)
 * @return true on success
 */
bool project_save(project_t *proj, const char *path);

/**
 * Destroy project and free resources
 * @param proj Project to destroy
 */
void project_destroy(project_t *proj);

/*===========================================================================
 * File Management
 *===========================================================================*/

/**
 * Add a file to the project
 * @param proj Project
 * @param input_path Path to OMF file
 * @return true on success
 */
bool project_add_file(project_t *proj, const char *input_path);

/**
 * Find file entry by path
 * @param proj Project
 * @param input_path Path to find
 * @return File entry or NULL if not found
 */
project_file_t *project_find_file(project_t *proj, const char *input_path);

/**
 * Mark a file as needing update
 * @param proj Project
 * @param input_path Path to file
 */
void project_mark_file_updated(project_t *proj, const char *input_path);

/*===========================================================================
 * Annotation Management
 *===========================================================================*/

/**
 * Add or update annotation
 * @param proj Project
 * @param filename Source file (NULL for global)
 * @param address Target address
 * @param user_name New label name (NULL to keep original)
 * @param comment Comment text (NULL for none)
 * @return true on success
 */
bool project_set_annotation(project_t *proj,
                            const char *filename,
                            uint32_t address,
                            const char *user_name,
                            const char *comment);

/**
 * Get annotation for an address
 * @param proj Project
 * @param filename Source file (NULL for global)
 * @param address Target address
 * @return Annotation or NULL if not found
 */
const project_annotation_t *project_get_annotation(const project_t *proj,
                                                   const char *filename,
                                                   uint32_t address);

/**
 * Set type hint for an address
 * @param proj Project
 * @param filename Source file (NULL for global)
 * @param address Target address
 * @param type_hint Type hint string (e.g., "string", "ptr", "byte")
 * @return true on success
 */
bool project_set_type_hint(project_t *proj,
                           const char *filename,
                           uint32_t address,
                           const char *type_hint);

/*===========================================================================
 * Import/Export
 *===========================================================================*/

/**
 * Export annotations to JSON format
 * @param proj Project
 * @param filename Filter by filename (NULL for all)
 * @param output Output file path
 * @return true on success
 */
bool project_export_json(const project_t *proj,
                         const char *filename,
                         const char *output);

/**
 * Import annotations from JSON format
 * @param proj Project
 * @param filename Associate with this file (NULL for global)
 * @param json_path Path to JSON file
 * @return Number of annotations imported, or -1 on error
 */
int project_import_json(project_t *proj,
                        const char *filename,
                        const char *json_path);

/*===========================================================================
 * Directory Projects
 *===========================================================================*/

/**
 * Initialize a new project directory
 * Creates subdirectories for annotations, symbols, types, cache
 * @param path Directory path to create
 * @param name Project name
 * @return true on success
 */
bool project_init_directory(const char *path, const char *name);

/*===========================================================================
 * Statistics
 *===========================================================================*/

/**
 * Get project statistics
 * @param proj Project
 * @param file_count Output: number of files
 * @param annotation_count Output: number of annotations
 * @param renamed_count Output: number of renamed labels
 * @param comment_count Output: number of comments
 */
void project_get_stats(const project_t *proj,
                       size_t *file_count,
                       size_t *annotation_count,
                       size_t *renamed_count,
                       size_t *comment_count);

/*===========================================================================
 * Call Graph (TUNE-006)
 *===========================================================================*/

/**
 * Replace the project's call-graph section with a fresh snapshot.
 * Any prior edges are freed.  Pass (NULL, 0) to clear.
 *
 * @param proj   Project (must be non-NULL)
 * @param edges  Source array of edges (may be NULL if count == 0)
 * @param count  Number of edges
 * @return true on success, false if allocation failed
 */
bool project_set_call_graph(project_t *proj,
                            const project_call_edge_t *edges,
                            size_t count);

/**
 * Replace the project's data-access edge section with a fresh snapshot.
 * Any prior edges are freed.  Pass (NULL, 0) to clear.
 *
 * @param proj   Project (must be non-NULL)
 * @param edges  Source array of edges (may be NULL if count == 0)
 * @param count  Number of edges
 * @return true on success, false if allocation failed
 */
bool project_set_data_edges(project_t *proj,
                            const project_data_edge_t *edges,
                            size_t count);

#ifdef __cplusplus
}
#endif

#endif /* PROJECT_H */
