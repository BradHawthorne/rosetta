/**
 * @file lib65816_util.h
 * @brief Common Utility Functions - Shared Across All Tools
 *
 * This consolidates utility functions that were previously duplicated
 * across the assembler, linker, and decompiler:
 * - Endian conversion (little-endian read/write)
 * - String utilities (Pascal strings, safe copy)
 * - Error handling
 * - Memory management helpers
 * - File utilities
 */

#ifndef LIB65816_UTIL_H
#define LIB65816_UTIL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Endian Conversion - Little Endian (Apple IIgs native)
 *===========================================================================*/

/**
 * @brief Read 16-bit little-endian value from buffer
 */
static inline uint16_t read_u16_le(const uint8_t *buf) {
    return (uint16_t)(buf[0] | (buf[1] << 8));
}

/**
 * @brief Read 24-bit little-endian value from buffer
 */
static inline uint32_t read_u24_le(const uint8_t *buf) {
    return (uint32_t)(buf[0] | (buf[1] << 8) | (buf[2] << 16));
}

/**
 * @brief Read 32-bit little-endian value from buffer
 */
static inline uint32_t read_u32_le(const uint8_t *buf) {
    /* Cast each byte to uint32_t before shifting: buf[3] << 24 would otherwise
     * promote to signed int and overflow (UB) whenever buf[3] >= 0x80. */
    return (uint32_t)buf[0]
         | ((uint32_t)buf[1] << 8)
         | ((uint32_t)buf[2] << 16)
         | ((uint32_t)buf[3] << 24);
}

/**
 * @brief Write 16-bit little-endian value to buffer
 */
static inline void write_u16_le(uint8_t *buf, uint16_t value) {
    buf[0] = (uint8_t)(value & 0xFF);
    buf[1] = (uint8_t)((value >> 8) & 0xFF);
}

/**
 * @brief Write 24-bit little-endian value to buffer
 */
static inline void write_u24_le(uint8_t *buf, uint32_t value) {
    buf[0] = (uint8_t)(value & 0xFF);
    buf[1] = (uint8_t)((value >> 8) & 0xFF);
    buf[2] = (uint8_t)((value >> 16) & 0xFF);
}

/**
 * @brief Write 32-bit little-endian value to buffer
 */
static inline void write_u32_le(uint8_t *buf, uint32_t value) {
    buf[0] = (uint8_t)(value & 0xFF);
    buf[1] = (uint8_t)((value >> 8) & 0xFF);
    buf[2] = (uint8_t)((value >> 16) & 0xFF);
    buf[3] = (uint8_t)((value >> 24) & 0xFF);
}

/*===========================================================================
 * String Utilities
 *===========================================================================*/

/**
 * @brief Read a Pascal string from buffer
 * @param buf Source buffer (length byte + characters)
 * @param out_str Output buffer
 * @param max_len Maximum output length (including null terminator)
 * @return Number of bytes consumed from buffer
 */
size_t read_pstring(const uint8_t *buf, char *out_str, size_t max_len);

/**
 * @brief Read a Pascal string, refusing to read past the source region.
 * @param buf Source buffer (length byte + characters)
 * @param avail Bytes available from buf (>=1 to read the length byte)
 * @param out_str Output buffer
 * @param max_len Maximum output length (including null terminator)
 * @return Number of bytes consumed from buffer
 *
 * Unlike read_pstring, the declared Pascal length is clamped to (avail-1) so a
 * corrupt length byte in a crafted OMF cannot drive an out-of-bounds read.
 */
size_t read_pstring_bounded(const uint8_t *buf, size_t avail,
                            char *out_str, size_t max_len);

/**
 * @brief Write a Pascal string to buffer
 * @param buf Destination buffer
 * @param str Source C string
 * @param max_len Maximum string length (not including length byte)
 * @return Number of bytes written
 */
size_t write_pstring(uint8_t *buf, const char *str, size_t max_len);

/**
 * @brief Write a space-padded string (for OMF load names)
 * @param buf Destination buffer
 * @param str Source C string
 * @param field_len Total field length
 */
void write_padded_string(uint8_t *buf, const char *str, size_t field_len);

/**
 * @brief Safe string copy with null termination
 * @param dst Destination buffer
 * @param src Source string
 * @param dst_size Size of destination buffer
 * @return dst
 */
char* safe_strcpy(char *dst, const char *src, size_t dst_size);

/**
 * @brief Case-insensitive string comparison
 * @param s1 First string
 * @param s2 Second string
 * @return 0 if equal, non-zero otherwise
 */
int strcasecmp_portable(const char *s1, const char *s2);

/**
 * @brief Duplicate a string
 * @param str String to duplicate
 * @return Newly allocated copy, or NULL on error
 */
char* strdup_safe(const char *str);

/*===========================================================================
 * Hash Functions
 *===========================================================================*/

/**
 * @brief DJB2 hash function
 * @param str String to hash
 * @return Hash value
 */
uint32_t hash_djb2(const char *str);

/**
 * @brief DJB2 hash function (case-insensitive)
 * @param str String to hash
 * @return Hash value
 */
uint32_t hash_djb2_nocase(const char *str);

/*===========================================================================
 * Dynamic Buffer
 *===========================================================================*/

typedef struct {
    uint8_t *data;
    size_t   size;      /* Bytes used */
    size_t   capacity;  /* Bytes allocated */
} buffer_t;

/**
 * @brief Initialize a buffer
 * @param buf Buffer to initialize
 * @param initial_capacity Initial capacity (0 for default)
 * @return 0 on success, -1 on error
 */
int buffer_init(buffer_t *buf, size_t initial_capacity);

/**
 * @brief Free buffer memory
 * @param buf Buffer to free
 */
void buffer_free(buffer_t *buf);

/**
 * @brief Ensure buffer has capacity for additional bytes
 * @param buf The buffer
 * @param additional Bytes to reserve
 * @return 0 on success, -1 on error
 */
int buffer_reserve(buffer_t *buf, size_t additional);

/**
 * @brief Append bytes to buffer
 * @param buf The buffer
 * @param data Bytes to append
 * @param len Number of bytes
 * @return 0 on success, -1 on error
 */
int buffer_append(buffer_t *buf, const uint8_t *data, size_t len);

/**
 * @brief Append a single byte to buffer
 * @param buf The buffer
 * @param byte Byte to append
 * @return 0 on success, -1 on error
 */
int buffer_append_byte(buffer_t *buf, uint8_t byte);

/*===========================================================================
 * Error Handling
 *===========================================================================*/

/**
 * @brief Set the last error message
 * @param fmt Format string
 * @param ... Format arguments
 */
void set_error(const char *fmt, ...);

/**
 * @brief Get the last error message
 * @return Error message, or NULL if no error
 */
const char* get_error(void);

/**
 * @brief Clear the last error
 */
void clear_error(void);

/**
 * @brief Check if there's an error
 * @return true if error is set
 */
bool has_error(void);

/*===========================================================================
 * File Utilities
 *===========================================================================*/

/**
 * @brief Read entire file into memory
 * @param path File path
 * @param out_size Receives file size
 * @return File contents (caller must free), or NULL on error
 */
uint8_t* read_file(const char *path, size_t *out_size);

/**
 * @brief Write buffer to file
 * @param path File path
 * @param data Data to write
 * @param size Size of data
 * @return 0 on success, -1 on error
 */
int write_file(const char *path, const uint8_t *data, size_t size);

/**
 * @brief Check if file exists
 * @param path File path
 * @return true if file exists
 */
bool file_exists(const char *path);

/**
 * @brief Get file size
 * @param path File path
 * @return File size, or -1 on error
 */
long file_size(const char *path);

/*===========================================================================
 * Memory Helpers
 *===========================================================================*/

/**
 * @brief Allocate zeroed memory with error handling
 * @param size Bytes to allocate
 * @return Allocated memory, or NULL on error (sets error message)
 */
void* alloc_zero(size_t size);

/**
 * @brief Reallocate memory with error handling
 * @param ptr Existing pointer (or NULL)
 * @param size New size
 * @return Reallocated memory, or NULL on error
 */
void* realloc_safe(void *ptr, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* LIB65816_UTIL_H */
