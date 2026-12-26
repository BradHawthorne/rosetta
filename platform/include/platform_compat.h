/**
 * @file platform_compat.h
 * @brief Cross-Platform Compatibility Layer
 *
 * Provides compatibility between POSIX (Linux/macOS) and Windows.
 * Include this header in any source file that uses platform-specific functions.
 *
 * Provides:
 * - strcasecmp / _stricmp mapping
 * - strdup / _strdup mapping
 * - strncasecmp / _strnicmp mapping
 * - dirent.h for Windows (using Windows API)
 * - unistd.h replacements for Windows
 * - Path separator handling
 */

#ifndef PLATFORM_COMPAT_H
#define PLATFORM_COMPAT_H

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Platform Detection
 *===========================================================================*/

#if defined(_WIN32) || defined(_WIN64) || defined(__MINGW32__) || defined(__MINGW64__)
    #define PLATFORM_WINDOWS 1
    #define PATH_SEPARATOR '\\'
    #define PATH_SEPARATOR_STR "\\"
#else
    #define PLATFORM_POSIX 1
    #define PATH_SEPARATOR '/'
    #define PATH_SEPARATOR_STR "/"
#endif

/*===========================================================================
 * Windows Compatibility
 *===========================================================================*/

#ifdef PLATFORM_WINDOWS

/* Prevent min/max macros from windows.h */
#ifndef NOMINMAX
    #define NOMINMAX
#endif

/* Lean Windows headers */
#ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <direct.h>
#include <io.h>
#include <stdlib.h>  /* for malloc/free in inline functions */
#include <stdio.h>   /* for snprintf in inline functions */
#include <sys/stat.h>
#include <sys/types.h>

/*---------------------------------------------------------------------------
 * String Functions
 *---------------------------------------------------------------------------*/

#ifdef _MSC_VER
    /* MSVC-specific mappings */
    #define strcasecmp  _stricmp
    #define strncasecmp _strnicmp

    /* Only define strdup if not already defined */
    #ifndef strdup
        #define strdup _strdup
    #endif
#endif

/*---------------------------------------------------------------------------
 * File Access
 *---------------------------------------------------------------------------*/

#ifndef F_OK
    #define F_OK 0
#endif
#ifndef R_OK
    #define R_OK 4
#endif
#ifndef W_OK
    #define W_OK 2
#endif

/* access() - use _access on Windows */
#ifdef _MSC_VER
    #define access _access
#endif

/* mkdir() - Windows uses _mkdir with one argument (MSVC) or mkdir with one arg (MinGW) */
#ifdef _MSC_VER
    #define mkdir(path, mode) _mkdir(path)
#elif defined(__MINGW32__) || defined(__MINGW64__)
    /* MinGW's mkdir only takes one argument */
    #define mkdir(path, mode) mkdir(path)
#endif

/* getcwd() */
#ifdef _MSC_VER
    #define getcwd _getcwd
#endif

/* fileno() */
#ifdef _MSC_VER
    #define fileno _fileno
#endif

/* isatty() */
#ifdef _MSC_VER
    #define isatty _isatty
#endif

/*---------------------------------------------------------------------------
 * dirent.h Implementation for Windows
 *---------------------------------------------------------------------------*/

#ifndef HAVE_DIRENT_H

struct dirent {
    char d_name[260];  /* MAX_PATH */
};

typedef struct {
    HANDLE hFind;
    WIN32_FIND_DATAA findData;
    struct dirent entry;
    int first;
} DIR;

static inline DIR* opendir(const char *path) {
    DIR *dir = (DIR*)malloc(sizeof(DIR));
    if (!dir) return NULL;

    char search_path[MAX_PATH];
    snprintf(search_path, MAX_PATH, "%s\\*", path);

    dir->hFind = FindFirstFileA(search_path, &dir->findData);
    if (dir->hFind == INVALID_HANDLE_VALUE) {
        free(dir);
        return NULL;
    }

    dir->first = 1;
    return dir;
}

static inline struct dirent* readdir(DIR *dir) {
    if (!dir) return NULL;

    if (dir->first) {
        dir->first = 0;
    } else {
        if (!FindNextFileA(dir->hFind, &dir->findData)) {
            return NULL;
        }
    }

#ifdef _MSC_VER
    strncpy_s(dir->entry.d_name, sizeof(dir->entry.d_name), dir->findData.cFileName, _TRUNCATE);
#else
    strncpy(dir->entry.d_name, dir->findData.cFileName, 259);
    dir->entry.d_name[259] = '\0';
#endif
    return &dir->entry;
}

static inline int closedir(DIR *dir) {
    if (!dir) return -1;
    FindClose(dir->hFind);
    free(dir);
    return 0;
}

#endif /* HAVE_DIRENT_H */

/*---------------------------------------------------------------------------
 * Process Functions
 *---------------------------------------------------------------------------*/

/* popen/pclose - use _popen/_pclose on Windows */
#ifdef _MSC_VER
    #define popen _popen
    #define pclose _pclose
#endif

/* WEXITSTATUS not available on Windows */
#ifndef WEXITSTATUS
    #define WEXITSTATUS(status) (status)
#endif

/*---------------------------------------------------------------------------
 * snprintf for old MSVC
 *---------------------------------------------------------------------------*/

#if defined(_MSC_VER) && _MSC_VER < 1900
    #define snprintf _snprintf
#endif

#else /* PLATFORM_POSIX */

/*===========================================================================
 * POSIX (Linux/macOS)
 *===========================================================================*/

#include <unistd.h>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#endif /* PLATFORM_WINDOWS / PLATFORM_POSIX */

/*===========================================================================
 * Common Path Utilities
 *===========================================================================*/

/**
 * @brief Check if character is a path separator
 */
static inline int is_path_separator(char c) {
#ifdef PLATFORM_WINDOWS
    return c == '\\' || c == '/';
#else
    return c == '/';
#endif
}

/**
 * @brief Normalize path separators to platform-native
 * @param path Path to normalize (modified in-place)
 */
static inline void normalize_path_separators(char *path) {
    if (!path) return;
    while (*path) {
#ifdef PLATFORM_WINDOWS
        if (*path == '/') *path = '\\';
#else
        if (*path == '\\') *path = '/';
#endif
        path++;
    }
}

/**
 * @brief Get basename from path (last component)
 * @param path Full path
 * @return Pointer to basename within path
 */
static inline const char* path_basename(const char *path) {
    if (!path) return NULL;

    const char *base = path;
    while (*path) {
        if (is_path_separator(*path)) {
            base = path + 1;
        }
        path++;
    }
    return base;
}

#ifdef __cplusplus
}
#endif

#endif /* PLATFORM_COMPAT_H */
