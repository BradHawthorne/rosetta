/**
 * @file liblink_archive.h
 * @brief Apple IIgs Library Archive Support
 *
 * Handles reading and searching Apple IIgs library files (.lib).
 * Libraries are OMF files with a LIBDICT segment that maps symbols
 * to the segments that define them.
 *
 * Library file format:
 * - File type $B2 (LIB)
 * - Contains one LIBDICT segment (kind=0x08) with symbol index
 * - Contains multiple object segments with actual code/data
 */

#ifndef LIBLINK_ARCHIVE_H
#define LIBLINK_ARCHIVE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* Forward declarations for types defined in liblink.h */
struct liblink_omf_file;
typedef struct liblink_omf_file liblink_liblink_omf_file_t;

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Constants
 *===========================================================================*/

#define LIBLINK_ARCHIVE_MAX_SYMBOLS     4096
#define LIBLINK_ARCHIVE_MAX_SEGMENTS    256
#define LIBLINK_ARCHIVE_MAX_NAME        256

/*===========================================================================
 * Data Structures
 *===========================================================================*/

/**
 * Library symbol entry (from LIBDICT segment)
 */
typedef struct {
    char name[LIBLINK_ARCHIVE_MAX_NAME];
    uint16_t file_num;
    uint16_t segment_num;
    bool is_private;
} liblink_archive_symbol_t;

/**
 * Library segment reference
 */
typedef struct {
    uint16_t segment_num;
    uint32_t file_offset;
    uint32_t segment_size;
    char name[LIBLINK_ARCHIVE_MAX_NAME];
    bool is_loaded;
    /* Ledger LNK-04.  An archive is a concatenation of complete member object
     * files, but the index was a FLAT list of segments with no record of which
     * member each came from -- so extraction could only ever pull one segment,
     * and a member's cross-segment references had nothing to resolve against.
     *
     * `member_index` groups them.  Members are delimited by the segment number
     * restarting (each member object numbers its own segments from 1), which is
     * inherent to the format and needs no convention agreed with the producer.
     * LIBDICT segments are not part of any member. */
    uint16_t member_index;
    bool     is_libdict;
} liblink_archive_segment_ref_t;

/**
 * Library archive structure
 */
typedef struct {
    char *filename;
    FILE *fp;

    liblink_archive_symbol_t *symbols;
    size_t symbol_count;
    size_t symbol_capacity;

    liblink_archive_segment_ref_t *segments;
    size_t segment_count;
    size_t segment_capacity;

    /* Ledger LNK-04: member-grouping state, maintained while scanning. */
    uint16_t current_member_index;
    uint16_t last_member_segnum;
    bool     member_seen;

    /* Ledger LNK-13: how this archive's index compares a symbol name.  The
     * default is case-INSENSITIVE, matching asmiigs's own default
     * (apps/asmiigs/src/main.c: `options.case_sensitive = false`), because an
     * object assembled that way can export a name whose case does not match
     * the reference.  ORCA's C library needs the other policy -- it ships
     * `~Format_X` and `~Format_x` as different symbols -- so linkiigs's
     * --case-sensitive sets this, exactly as asmiigs's -c / `CASE ON` does. */
    bool     case_sensitive;

    char *error;
} liblink_archive_t;

/**
 * Library search path list
 */
typedef struct {
    char **paths;
    size_t count;
    size_t capacity;
} liblink_search_paths_t;

/*===========================================================================
 * Archive Management
 *===========================================================================*/

/**
 * @brief Open a library archive file
 * @param filename Path to library file
 * @return Archive handle, or NULL on error
 */
liblink_archive_t* liblink_archive_open(const char *filename);

/** Open with caller-owned error storage; returns NULL on every failure.
 * A successful open clears error[0]. Existing handle and symbol layouts are
 * unchanged. error may be NULL and error_size may be zero. */
liblink_archive_t* liblink_archive_open_with_error(const char *filename,
                                                 char *error, size_t error_size);

/**
 * @brief Close a library archive
 * @param archive Archive to close
 */
void liblink_archive_close(liblink_archive_t *archive);

/**
 * @brief Get last error message
 * @param archive Archive handle
 * @return Error string, or NULL if no error
 */
const char* liblink_archive_get_error(const liblink_archive_t *archive);

/*===========================================================================
 * Symbol Lookup
 *===========================================================================*/

/**
 * @brief Find a symbol in the archive
 * @param archive Archive to search
 * @param name Symbol name to find
 * @return Symbol entry, or NULL if not found
 */
const liblink_archive_symbol_t* liblink_archive_find_symbol(
    liblink_archive_t *archive,
    const char *name
);

/**
 * @brief Check if archive contains a symbol
 * @param archive Archive to search
 * @param name Symbol name to find
 * @return true if found
 */
bool liblink_archive_has_symbol(liblink_archive_t *archive, const char *name);

/*===========================================================================
 * Segment Extraction
 *===========================================================================*/

/**
 * @brief Extract a segment from the archive by number
 * @param archive Archive handle
 * @param segment_num Segment number to extract
 * @return OMF file containing the segment, or NULL on error. Caller must free with omf_file_free().
 */
/**
 * @brief Extract the whole MEMBER containing a segment.  Ledger LNK-04.
 *
 * `liblink_archive_extract_segment()` returns a single segment, so a member with
 * more than one segment could not resolve its own cross-segment references.
 *
 * @param archive     Archive to read from
 * @param file_num    LIBDICT file number, 1-based; 0 means "unknown", in which
 *                    case the first member containing `segment_num` is used
 * @param segment_num Any segment number belonging to the wanted member
 * @return A new OMF file holding every segment of that member, or NULL
 */
liblink_omf_file_t* liblink_archive_extract_member(
    liblink_archive_t *archive,
    uint16_t file_num,
    uint16_t segment_num
);

liblink_omf_file_t* liblink_archive_extract_segment(
    liblink_archive_t *archive,
    uint16_t segment_num
);

/* Ledger LNK-74: ORCA MakeLib dictionaries (segments identified by file
 * offset; SEGNUM 0).  See archive.c. */
bool liblink_archive_is_orca_dict(liblink_archive_t *archive);
liblink_omf_file_t *liblink_archive_extract_orca_entry(liblink_archive_t *archive,
                                                       const char *name, uint16_t from_file,
                                                       uint16_t *entry_file, bool *entry_priv,
                                                       bool *was_loaded);

/**
 * @brief Extract segment containing a symbol
 * @param archive Archive handle
 * @param symbol_name Symbol name
 * @return OMF file containing the segment, or NULL on error. Caller must free with omf_file_free().
 */
liblink_omf_file_t* liblink_archive_extract_for_symbol(
    liblink_archive_t *archive,
    const char *symbol_name
);

/*===========================================================================
 * Search Path Management
 *===========================================================================*/

/**
 * @brief Create search path list
 * @return New search path list
 */
liblink_search_paths_t* liblink_paths_create(void);

/**
 * @brief Free search path list
 * @param paths Search path list
 */
void liblink_paths_free(liblink_search_paths_t *paths);

/**
 * @brief Add a search path
 * @param paths Search path list
 * @param path Directory path to add
 * @return true on success
 */
bool liblink_paths_add(liblink_search_paths_t *paths, const char *path);

/**
 * @brief Find and open a library by name
 * @param paths Search path list
 * @param libname Library name (without path or extension)
 * @return Archive handle, or NULL if not found
 */
liblink_archive_t* liblink_find_library(
    liblink_search_paths_t *paths,
    const char *libname
);

/** Find/open with bounded error storage. A missing candidate leaves error
 * empty; an invalid candidate reports its reason without returning a partial
 * archive. A later valid bare-name search result clears earlier errors. */
liblink_archive_t* liblink_find_library_with_error(
    liblink_search_paths_t *paths, const char *libname,
    char *error, size_t error_size
);

/*===========================================================================
 * Debugging
 *===========================================================================*/

/**
 * @brief Print archive contents summary
 * @param archive Archive handle
 * @param out Output file
 */
/**
 * @brief Select how symbol names are compared in this archive's index
 * @param archive Archive handle
 * @param case_sensitive True to distinguish `~Format_X` from `~Format_x`
 *
 * Ledger LNK-13.  Defaults to false, which is asmiigs's default too.
 */
void liblink_archive_set_case_sensitive(liblink_archive_t *archive,
                                        bool case_sensitive);

void liblink_archive_dump(const liblink_archive_t *archive, FILE *out);

/**
 * @brief Print symbol table
 * @param archive Archive handle
 * @param out Output file
 */
void liblink_archive_dump_symbols(const liblink_archive_t *archive, FILE *out);

#ifdef __cplusplus
}
#endif

#endif /* LIBLINK_ARCHIVE_H */
