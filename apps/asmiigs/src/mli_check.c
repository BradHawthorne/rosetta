/**
 * @file mli_check.c
 * @brief ProDOS MLI Compatibility Checker Implementation
 */

#include "mli_check.h"
#include <stddef.h>

typedef struct {
    uint8_t cmd;
    const char *name;
    mli_status_t status;
    const char *warning;
} mli_entry_t;

/* MLI Command Database */
static const mli_entry_t g_mli_table[] = {
    /* Housekeeping */
    {0x65, "QUIT", MLI_WARNING, "QUIT call: In GS/OS, use OSShutdown or QuitGS instead."},
    {0x80, "READ_BLOCK", MLI_DANGEROUS, "Direct block access bypasses GS/OS file system drivers."},
    {0x81, "WRITE_BLOCK", MLI_DANGEROUS, "Direct block access bypasses GS/OS file system drivers."},
    {0x40, "GET_BUF", MLI_SAFE, NULL},
    {0x41, "SET_BUF", MLI_SAFE, NULL},
    {0x42, "GET_FILE_BUF", MLI_SAFE, NULL},
    {0x43, "SET_FILE_BUF", MLI_SAFE, NULL},
    
    /* File Management */
    {0xC0, "CREATE", MLI_SAFE, NULL},
    {0xC1, "DESTROY", MLI_SAFE, NULL},
    {0xC2, "RENAME", MLI_SAFE, NULL},
    {0xC3, "SET_FILE_INFO", MLI_SAFE, NULL},
    {0xC4, "GET_FILE_INFO", MLI_SAFE, NULL},
    {0xC5, "ON_LINE", MLI_SAFE, NULL},
    {0xC6, "SET_PREFIX", MLI_SAFE, NULL},
    {0xC7, "GET_PREFIX", MLI_SAFE, NULL},
    
    /* File I/O */
    {0xC8, "OPEN", MLI_SAFE, NULL},
    {0xC9, "NEWLINE", MLI_SAFE, NULL},
    {0xCA, "READ", MLI_SAFE, NULL},
    {0xCB, "WRITE", MLI_SAFE, NULL},
    {0xCC, "CLOSE", MLI_SAFE, NULL},
    {0xCD, "FLUSH", MLI_SAFE, NULL},
    {0xCE, "SET_MARK", MLI_SAFE, NULL},
    {0xCF, "GET_MARK", MLI_SAFE, NULL},
    {0xD0, "SET_EOF", MLI_SAFE, NULL},
    {0xD1, "GET_EOF", MLI_SAFE, NULL},
    {0xD2, "SET_BUF", MLI_SAFE, NULL},
    {0xD3, "GET_BUF", MLI_SAFE, NULL},
    
    /* System */
    {0x40, "ALLOC_INTERRUPT", MLI_DANGEROUS, "Interrupt handlers should be installed via GS/OS Interrupt Manager."},
    {0x41, "DEALLOC_INTERRUPT", MLI_DANGEROUS, "Interrupt handlers should be installed via GS/OS Interrupt Manager."},
    
    {0, NULL, MLI_SAFE, NULL}
};

mli_status_t mli_check_command(uint8_t cmd, const char **name, const char **warning) {
    for (int i = 0; g_mli_table[i].name; i++) {
        if (g_mli_table[i].cmd == cmd) {
            if (name) *name = g_mli_table[i].name;
            if (warning) *warning = g_mli_table[i].warning;
            return g_mli_table[i].status;
        }
    }
    
    if (name) *name = "UNKNOWN";
    if (warning) *warning = "Unknown MLI command code";
    return MLI_UNSUPPORTED;
}
