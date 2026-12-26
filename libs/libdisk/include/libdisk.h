/**
 * @file libdisk.h
 * @brief ProDOS Disk Image Library
 *
 * Handles creation and manipulation of Apple II ProDOS disk images.
 * Supports PO (ProDOS Order) and 2IMG formats.
 */

#ifndef LIBDISK_H
#define LIBDISK_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Constants & Types
 *===========================================================================*/

#define PRODOS_BLOCK_SIZE 512
#define LIBDISK_PATH_MAX 255

typedef struct {
    char name[16];
    char path[LIBDISK_PATH_MAX];
    uint8_t storage_type;
    uint8_t file_type;
    uint16_t aux_type;
    uint32_t size;
    uint32_t blocks;
    uint8_t access;
    uint16_t create_date;
    uint16_t create_time;
    uint16_t mod_date;
    uint16_t mod_time;
    bool is_dir;
} libdisk_dirent_t;

typedef int (*libdisk_dirent_cb)(const libdisk_dirent_t *ent, void *ctx);

typedef enum {
    DISK_FMT_PO,    /* ProDOS Order (.po) - raw blocks */
    DISK_FMT_2MG,   /* 2IMG Universal format (.2mg) */
    DISK_FMT_RAW    /* Raw (.dsk) - assume DOS 3.3 order? No, usually linear. */
} disk_format_t;

typedef enum {
    SIZE_140K = 280,
    SIZE_800K = 1600,
    SIZE_32MB = 65535
} disk_size_blocks_t;

typedef struct disk_image_s disk_image_t;

typedef struct {
    bool present;
    char creator[5];
    uint32_t header_len;
    uint32_t format;
    uint32_t flags;
    uint32_t blocks;
    uint32_t data_size;
    uint32_t data_offset;
    uint32_t comment_offset;
    uint32_t comment_length;
    uint32_t creator_offset;
    uint32_t creator_length;
    uint32_t header_crc;
} libdisk_img2_info_t;

/*===========================================================================
 * Lifecycle
 *===========================================================================*/

/**
 * @brief Create a new disk image in memory
 * @param blocks Total number of 512-byte blocks
 * @param volume_name Volume name (max 15 chars)
 * @return Disk image handle, or NULL on error
 */
disk_image_t* libdisk_create(uint32_t blocks, const char *volume_name);

/**
 * @brief Load disk image from file
 * @param path File path
 * @return Disk image handle, or NULL on error
 */
disk_image_t* libdisk_load(const char *path);

/**
 * @brief Save disk image to file
 * @param disk Disk handle
 * @param path Output path
 * @param fmt Output format
 * @return 0 on success, -1 on error
 */
int libdisk_save(disk_image_t *disk, const char *path, disk_format_t fmt);

/** Ledger DSK-06: true if `name` is a legal ProDOS file name -- 1-15 characters,
 *  first a letter, the rest letters, digits or '.'.  Case is not significant.
 *  `libdisk_add_file`, `libdisk_add_forked_file`, `libdisk_rename_file` and
 *  `libdisk_make_dir` all reject a leaf that fails this. */
bool libdisk_name_is_valid(const char *name);

/**
 * @brief Free disk image resources
 */
void libdisk_free(disk_image_t *disk);

/*===========================================================================
 * File Operations
 *===========================================================================*/

/**
 * @brief Add a file to the disk
 * @param disk Disk handle
 * @param filename File name on disk (max 15 chars)
 * @param data File content
 * @param size File size
 * @param type ProDOS file type (e.g. 0xB3 for S16)
 * @param aux_type ProDOS aux type
 * @return 0 on success, -1 on error (e.g. disk full, name exists)
 */
int libdisk_add_file(disk_image_t *disk, const char *filename,
                     const uint8_t *data, size_t size,
                     uint8_t type, uint16_t aux_type);

/**
 * @brief Add a forked file (ProDOS extended file, storage type $5) with both a
 *        data fork and a resource fork.
 *
 * Lays down an extended key block plus per-fork mini-entries exactly as ProDOS /
 * GS/OS does, so the result reads back via libdisk_read_file (which returns the
 * DATA fork) and is accepted by CiderPress and IIgs tooling. Either fork may be
 * empty (size 0, buffer NULL). This is the write-side counterpart to the
 * storage==$5 read path and the basis for deploying resource-forked files.
 *
 * @param disk      Disk handle
 * @param filename  File name/path on disk (max 15 chars per component)
 * @param data_fork Data-fork content (may be NULL iff data_size == 0)
 * @param data_size Data-fork length in bytes
 * @param rsrc_fork Resource-fork content (may be NULL iff rsrc_size == 0)
 * @param rsrc_size Resource-fork length in bytes
 * @param type      ProDOS file type
 * @param aux_type  ProDOS aux type
 * @return 0 on success, -1 on error (disk full, name exists, bad args)
 */
int libdisk_add_forked_file(disk_image_t *disk, const char *filename,
                            const uint8_t *data_fork, size_t data_size,
                            const uint8_t *rsrc_fork, size_t rsrc_size,
                            uint8_t type, uint16_t aux_type);

/**
 * @brief Delete a file from the disk
 * @param disk Disk handle
 * @param filename File name (path) on disk
 * @return 0 on success, -1 on error
 */
int libdisk_delete_file(disk_image_t *disk, const char *filename);

/**
 * @brief Rename a file on the disk
 * @param disk Disk handle
 * @param old_name Existing file name (path)
 * @param new_name New file name (no path change)
 * @return 0 on success, -1 on error
 */
int libdisk_rename_file(disk_image_t *disk, const char *old_name, const char *new_name);

/**
 * @brief Create a directory (supports nested paths)
 * @param disk Disk handle
 * @param path Directory path (e.g. "DIR/SUB")
 * @return 0 on success, -1 on error
 */
int libdisk_make_dir(disk_image_t *disk, const char *path);

/**
 * @brief Delete a file or directory
 * @param disk Disk handle
 * @param path Path to delete
 * @param recursive If true, delete directories recursively
 * @return 0 on success, -1 on error
 */
int libdisk_delete_path(disk_image_t *disk, const char *path, bool recursive);

/**
 * @brief Get volume name
 */
const char* libdisk_get_volume_name(disk_image_t *disk);

/**
 * @brief Get free blocks
 */
uint32_t libdisk_get_free_blocks(disk_image_t *disk);

/**
 * @brief Get total blocks in disk image
 */
uint32_t libdisk_get_total_blocks(disk_image_t *disk);

/**
 * @brief Return true if the image appears to be a ProDOS volume
 */
bool libdisk_is_prodos(disk_image_t *disk);

/**
 * @brief List directory entries in a ProDOS directory
 * @param disk Disk handle
 * @param path Directory path (NULL/empty for root)
 * @param cb Callback invoked per entry
 * @param ctx Callback context
 *        Return nonzero from callback to stop enumeration early.
 * @return 0 on success, -1 on error
 */
int libdisk_list(disk_image_t *disk, const char *path, libdisk_dirent_cb cb, void *ctx);

/**
 * @brief Stat a file or directory entry by path
 * @param disk Disk handle
 * @param path File or directory path
 * @param out Output entry
 * @return 0 on success, -1 on error
 */
int libdisk_stat(disk_image_t *disk, const char *path, libdisk_dirent_t *out);

/**
 * @brief Read a file from disk into a newly allocated buffer
 * @param disk Disk handle
 * @param path File path
 * @param out_data Output buffer (malloc'd, caller frees)
 * @param out_size Output size
 * @param out_type Output ProDOS file type (optional)
 * @param out_aux Output aux type (optional)
 * @return 0 on success, -1 on error
 */
int libdisk_read_file(disk_image_t *disk, const char *path,
                      uint8_t **out_data, size_t *out_size,
                      uint8_t *out_type, uint16_t *out_aux);

/** Fork selector for libdisk_read_fork(). */
typedef enum {
    LIBDISK_FORK_DATA = 0,   /* the data fork (what libdisk_read_file returns) */
    LIBDISK_FORK_RSRC = 1    /* the resource fork of an extended ($5) file     */
} libdisk_fork_t;

/**
 * @brief Read one fork of a file into a newly allocated buffer.
 *
 * For an ordinary file, LIBDISK_FORK_DATA behaves like libdisk_read_file and
 * LIBDISK_FORK_RSRC fails (no resource fork). For a ProDOS extended (storage
 * type $5) file, selects the data ($000) or resource ($100) mini-entry of the
 * extended key block. An empty fork yields a 0-byte buffer and success.
 *
 * @param which_fork LIBDISK_FORK_DATA or LIBDISK_FORK_RSRC
 * @return 0 on success, -1 on error (no such fork, disk error)
 */
int libdisk_read_fork(disk_image_t *disk, const char *path, int which_fork,
                      uint8_t **out_data, size_t *out_size,
                      uint8_t *out_type, uint16_t *out_aux);

/**
 * @brief Read a raw block into caller-provided buffer
 * @return 0 on success, -1 on error
 */
int libdisk_read_block(disk_image_t *disk, uint32_t block, uint8_t *out);

/**
 * @brief Write a raw block from a caller-provided buffer
 *
 * Does NO filesystem bookkeeping -- no bitmap update, no directory entry. It
 * exists for structures that live OUTSIDE the file system, specifically the
 * boot block at block 0, and is not a shortcut around libdisk_add_file().
 *
 * @return 0 on success, -1 on error
 */
int libdisk_write_block(disk_image_t *disk, uint32_t block, const uint8_t *in);

/**
 * @brief Get 2IMG metadata if present
 * @param disk Disk handle
 * @param out Output metadata
 * @return 0 on success, -1 on error or not a 2IMG image
 */
int libdisk_get_img2_info(disk_image_t *disk, libdisk_img2_info_t *out);

/**
 * @brief Get 2IMG comment data (if present)
 * @param disk Disk handle
 * @param out_data Output buffer (malloc'd, caller frees)
 * @param out_size Output size
 * @return 0 on success, -1 on error or no comment
 */
int libdisk_get_img2_comment(disk_image_t *disk, uint8_t **out_data, size_t *out_size);

#ifdef __cplusplus
}
#endif

/* Ledger DSK-04.  `diskiigs` carried its own copy of this predicate reading
 * entry_length@+37, entries_per_block@+38 and bit_map_pointer@+41.  libdisk's
 * copy was corrected to +35/+36/+39 -- the real ProDOS offsets -- and the
 * duplicate was not, so `diskiigs` rejected every genuine ProDOS volume:
 * `img2-info` reported "not detected", `rwts-scan --json` returned
 * `{"valid":false}`, and `smartport-build` classified a real ProDOS partition
 * as Apple_Free.
 *
 * Two copies of one predicate guarantee that class of drift, so there is now
 * one.  This takes the VOLUME DIRECTORY KEY BLOCK (block 2), which is the shape
 * every caller already had; the image-relative form inside libdisk is a wrapper
 * over it.
 *
 * @param vol_hdr  pointer to block 2 of the image
 * @param total_blocks  volume size, used to bound-check bit_map_pointer
 */
bool libdisk_prodos_header_valid(const uint8_t *vol_hdr, uint32_t total_blocks);

#endif /* LIBDISK_H */
