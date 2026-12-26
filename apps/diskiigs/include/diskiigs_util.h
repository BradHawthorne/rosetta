/**
 * @file diskiigs_util.h
 * @brief Utility functions for diskiigs
 *
 * Pure utility functions with no diskiigs-specific type dependencies.
 * Extracted from the monolithic main.c for modularity.
 */

#ifndef DISKIIGS_UTIL_H
#define DISKIIGS_UTIL_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Binary data reading */
uint16_t diskutil_read_u16_le(const uint8_t *p);
uint16_t diskutil_read_u16_be(const uint8_t *p);
uint32_t diskutil_read_u32_le(const uint8_t *p);
uint32_t diskutil_read_u32_be(const uint8_t *p);

/* String/path utilities */
void diskutil_upper_ascii(char *s);
void diskutil_sanitize_filename(const char *name, char *out, size_t out_size);
const char *diskutil_basename(const char *path);
char *diskutil_trim_ws(char *s);

/* Parsing */
bool diskutil_parse_hex_u8(const char *s, uint8_t *out);
bool diskutil_parse_hex_u16(const char *s, uint16_t *out);
bool diskutil_parse_u32(const char *s, uint32_t *out);

/* Path comparison */
bool diskutil_path_equal(const char *a, const char *b);
bool diskutil_path_canonical(const char *path, char *out, size_t out_size);
bool diskutil_ext_matches(const char *ext, const char *suffix);
bool diskutil_path_has_ext(const char *path, const char *ext);

/* Output escaping */
void diskutil_json_escape(FILE *f, const char *s);
void diskutil_csv_escape(FILE *f, const char *s);

/* Directory creation */
int diskutil_ensure_dir(const char *path);
int diskutil_ensure_dir_recursive(const char *path);

/* File I/O */
int diskutil_read_file(const char *path, uint8_t **out_data, size_t *out_size);
int diskutil_write_file(const char *path, const uint8_t *data, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* DISKIIGS_UTIL_H */
