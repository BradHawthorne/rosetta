/**
 * @file mli_check.h
 * @brief ProDOS MLI Compatibility Checker
 */

#ifndef ASMIIGS_MLI_CHECK_H
#define ASMIIGS_MLI_CHECK_H

#include <stdint.h>
#include <stdbool.h>

/* Compatibility levels */
typedef enum {
    MLI_SAFE = 0,       /* Safe to use */
    MLI_WARNING = 1,    /* Works but discouraged (e.g., direct disk access) */
    MLI_DANGEROUS = 2,  /* Likely to cause issues in GS/OS */
    MLI_UNSUPPORTED = 3 /* Not supported by ProDOS 8 / GS/OS */
} mli_status_t;

/**
 * @brief Check an MLI command code
 * @param cmd The MLI command byte (e.g. 0x65 for QUIT)
 * @param name Output: Command name
 * @param warning Output: Warning message (if any)
 * @return Compatibility status
 */
mli_status_t mli_check_command(uint8_t cmd, const char **name, const char **warning);

#endif /* ASMIIGS_MLI_CHECK_H */
