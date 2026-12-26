/**
 * @file gsos_db.c
 * @brief Apple IIgs GS/OS and ProDOS Call Database
 *
 * Contains the database of GS/OS system calls and ProDOS MLI calls
 * for annotation during disassembly.
 *
 * Part of Rosetta v2 Phase 2: State Tracking & Symbol Lookup
 */

#include "symbol_lookup.h"
#include <stddef.h>

/*===========================================================================
 * GS/OS Call Database
 *
 * GS/OS calls are made via JSL $E100A8 with call number in X register
 * and parameter block pointer following the JSL.
 *===========================================================================*/

static const gsos_call_t gsos_db[] = {
    /* GENERATED from data/sigdb.tsv by scripts/generate_toolbox_db.py.
     * Ledger DSM-12: the hand-written table had no entry for
     * OSShutdown at $2003 and shed one from every call after it. */
    {0x2001, "CreateGS",          "Create file or directory", 1, true},
    {0x2002, "DestroyGS",         "Delete file or directory", 1, true},
    {0x2003, "OSShutDownGS",      "System shutdown", 1, true},
    {0x2004, "ChangePathGS",      "ChangePathGS", 1, true},
    {0x2005, "SetFileInfoGS",     "Set file information", 1, true},
    {0x2006, "GetFileInfoGS",     "Get file information", 1, true},
    {0x2007, "JudgeNameGS",       "JudgeNameGS", 1, true},
    {0x2008, "VolumeGS",          "Get volume information", 1, true},
    {0x2009, "SetPrefixGS",       "Set prefix", 1, true},
    {0x200A, "GetPrefixGS",       "Get prefix", 1, true},
    {0x200B, "ClearBackupBitGS",  "Clear backup bit", 1, true},
    {0x200C, "SetSysPrefsGS",     "Set system preferences", 1, true},
    {0x200D, "NullGS",            "Null call", 1, true},
    {0x200E, "ExpandPathGS",      "Expand pathname", 1, true},
    {0x200F, "GetSysPrefsGS",     "Get system preferences", 1, true},
    {0x2010, "OpenGS",            "Open file", 1, true},
    {0x2011, "NewlineGS",         "Set newline mode", 1, true},
    {0x2012, "ReadGS",            "Read from file", 1, true},
    {0x2013, "WriteGS",           "Write to file", 1, true},
    {0x2014, "CloseGS",           "Close file", 1, true},
    {0x2015, "FlushGS",           "Flush file", 1, true},
    {0x2016, "SetMarkGS",         "Set file position", 1, true},
    {0x2017, "GetMarkGS",         "Get file position", 1, true},
    {0x2018, "SetEOFGS",          "Set end of file", 1, true},
    {0x2019, "GetEOFGS",          "Get end of file", 1, true},
    {0x201A, "SetLevelGS",        "Set file level", 1, true},
    {0x201B, "GetLevelGS",        "Get file level", 1, true},
    {0x201C, "GetDirEntryGS",     "Get directory entry", 1, true},
    {0x201D, "BeginSessionGS",    "Begin session", 1, true},
    {0x201E, "EndSessionGS",      "End session", 1, true},
    {0x201F, "SessionStatusGS",   "Get session status", 1, true},
    {0x2020, "GetDevNumberGS",    "GetDevNumberGS", 1, true},
    {0x2024, "FormatGS",          "Format device", 1, true},
    {0x2025, "EraseDiskGS",       "Erase disk", 1, true},
    {0x2026, "ResetCacheGS",      "ResetCacheGS", 1, true},
    {0x2027, "GetNameGS",         "Get boot volume name", 1, true},
    {0x2028, "GetBootVolGS",      "Get boot volume number", 1, true},
    {0x2029, "QuitGS",            "Quit application", 1, true},
    {0x202A, "GetVersionGS",      "Get GS/OS version", 1, true},
    {0x202B, "GetFSTInfoGS",      "GetFSTInfoGS", 1, true},
    {0x202C, "DInfoGS",           "Get device info", 1, true},
    {0x202D, "DStatusGS",         "Get device status", 1, true},
    {0x202E, "DControlGS",        "Device control", 1, true},
    {0x202F, "DReadGS",           "Direct device read", 1, true},
    {0x2030, "DWriteGS",          "Direct device write", 1, true},
    {0x2031, "BindIntGS",         "BindIntGS", 1, true},
    {0x2032, "UnbindIntGS",       "Unbind interrupt", 1, true},
    {0x2033, "FSTSpecificGS",     "FSTSpecificGS", 1, true},
    {0x2034, "AddNotifyProcGS",   "Add notify procedure", 1, true},
    {0x2035, "DelNotifyProcGS",   "Delete notify procedure", 1, true},
    {0x2036, "DRenameGS",         "Rename device", 1, true},
    {0x2037, "GetStdRefNumGS",    "Get standard ref num", 1, true},
    {0x2038, "GetRefNumGS",       "Get reference number", 1, true},
    {0x2039, "GetRefInfoGS",      "Get reference info", 1, true},
    {0x203A, "SetStdRefNumGS",    "Set standard ref num", 1, true},
    /* Sentinel: gsos_db_get_count() walks to a NULL name. */
    {0, NULL, NULL, 0, false}
};

/*===========================================================================
 * ProDOS MLI Call Database
 *
 * ProDOS calls are made via JSR $BF00 with call number and parameter
 * block pointer following.
 *===========================================================================*/

static const prodos_call_t prodos_db[] = {
    /* Housekeeping calls */
    {0x40, "ALLOC_INTERRUPT",   "Allocate interrupt", 2},
    {0x41, "DEALLOC_INTERRUPT", "Deallocate interrupt", 1},

    /* Filing calls */
    {0x80, "READ_BLOCK",        "Read disk block", 3},
    {0x81, "WRITE_BLOCK",       "Write disk block", 3},
    {0x82, "GET_TIME",          "Get date and time", 0},

    /* File operations */
    {0xC0, "CREATE",            "Create file", 7},
    {0xC1, "DESTROY",           "Delete file", 1},
    {0xC2, "RENAME",            "Rename file", 2},
    {0xC3, "SET_FILE_INFO",     "Set file info", 7},
    {0xC4, "GET_FILE_INFO",     "Get file info", 10},
    {0xC5, "ON_LINE",           "Get online volumes", 2},
    {0xC6, "SET_PREFIX",        "Set prefix", 1},
    {0xC7, "GET_PREFIX",        "Get prefix", 1},

    /* File I/O */
    {0xC8, "OPEN",              "Open file", 3},
    {0xC9, "NEWLINE",           "Set newline mode", 3},
    {0xCA, "READ",              "Read from file", 4},
    {0xCB, "WRITE",             "Write to file", 4},
    {0xCC, "CLOSE",             "Close file", 1},
    {0xCD, "FLUSH",             "Flush file", 1},
    {0xCE, "SET_MARK",          "Set file position", 2},
    {0xCF, "GET_MARK",          "Get file position", 2},
    {0xD0, "SET_EOF",           "Set end of file", 2},
    {0xD1, "GET_EOF",           "Get end of file", 2},
    {0xD2, "SET_BUF",           "Set file buffer", 2},
    {0xD3, "GET_BUF",           "Get file buffer", 2},

    /* Terminator */
    {0, NULL, NULL, 0}
};

/*===========================================================================
 * Database Access Functions
 *===========================================================================*/

const gsos_call_t *gsos_db_get_table(void) {
    return gsos_db;
}

size_t gsos_db_get_count(void) {
    size_t count = 0;
    while (gsos_db[count].name != NULL) {
        count++;
    }
    return count;
}

const prodos_call_t *prodos_db_get_table(void) {
    return prodos_db;
}

size_t prodos_db_get_count(void) {
    size_t count = 0;
    while (prodos_db[count].name != NULL) {
        count++;
    }
    return count;
}
