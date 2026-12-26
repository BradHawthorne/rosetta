/**
 * @file main.c
 * @brief Rosetta Unified CLI Wrapper
 */

#include "rosetta_version.h"
#include "rosetta_build_commit.h"   /* ROS-3: --version names the commit */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <limits.h>
#include <errno.h>

#ifdef _WIN32
#include <windows.h>
#include <wchar.h>
#define PATH_SEP '\\'
#else
#include <unistd.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <limits.h>
#include <stdint.h>
#endif
#include <sys/stat.h>
#include <dirent.h>
#define PATH_SEP '/'
#endif


/* Windows path I/O uses UTF-8 char* internally and Wide Win32 APIs at the
 * boundary. ACP Get*A / fopen round-trips fail when the install prefix contains
 * characters outside the active code page (e.g. Relocate_テスト under CP1252),
 * which made `rosetta new` report "no such template" even with ROSETTA_HOME set.
 */
#ifdef _WIN32
static bool utf8_to_wide(const char *utf8, wchar_t *wide, size_t wide_count) {
    if (!utf8 || !wide || wide_count == 0) return false;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, wide, (int)wide_count);
    return n > 0;
}

static bool wide_to_utf8(const wchar_t *wide, char *utf8, size_t utf8_count) {
    if (!wide || !utf8 || utf8_count == 0) return false;
    int n = WideCharToMultiByte(CP_UTF8, 0, wide, -1, utf8, (int)utf8_count, NULL, NULL);
    return n > 0;
}

static FILE *fopen_path(const char *path, const char *mode) {
    wchar_t wpath[1024];
    wchar_t wmode[16];
    if (!utf8_to_wide(path, wpath, sizeof(wpath) / sizeof(wpath[0]))) return NULL;
    if (!utf8_to_wide(mode, wmode, sizeof(wmode) / sizeof(wmode[0]))) return NULL;
    return _wfopen(wpath, wmode);
}

static bool env_utf8(const wchar_t *name, char *out, size_t out_size) {
    wchar_t wbuf[1024];
    DWORD n = GetEnvironmentVariableW(name, wbuf, (DWORD)(sizeof(wbuf) / sizeof(wbuf[0])));
    if (n == 0 || n >= sizeof(wbuf) / sizeof(wbuf[0])) return false;
    return wide_to_utf8(wbuf, out, out_size);
}
#else
static FILE *fopen_path(const char *path, const char *mode) {
    return fopen(path, mode);
}
#endif


void print_usage(void) {
    printf("Rosetta Toolchain Wrapper %s\n", ROSETTA_CLI_VERSION_STRING);
    printf("\n");
    printf("Usage: rosetta <command> [args]\n");
    printf("\n");
    printf("Commands:\n");
    printf("  new <template> <name>  Create a new project from template\n");
    printf("  asm <args>             Run asmiigs (Assembler)\n");
    printf("  link <args>            Run linkiigs (Linker)\n");
    printf("  rez <args>             Run reziigs (Resource Compiler)\n");
    printf("  disasm <args>          Run deasmiigs (Decompiler)\n");
    printf("  cc <args>              Run cciigs (C Compiler)\n");
    printf("  pc <args>              Run pciigs (Pascal Compiler)\n");
    printf("  disk <args>            Run diskiigs (Disk Utility)\n");
    printf("  run <args>             Run runiigs (Emulator Launcher)\n");
    printf("  lsp                    Run lspiigs (Language Server)\n");
    printf("\n");
    printf("Config:\n");
    printf("  rosetta.toml supports [toolchain] bin_dir or tool-specific paths\n");
}

/* Get directory containing current executable (UTF-8 on Windows). */
void get_exe_dir(char *dir, size_t size) {
#ifdef _WIN32
    wchar_t wdir[1024];
    DWORD n = GetModuleFileNameW(NULL, wdir, (DWORD)(sizeof(wdir) / sizeof(wdir[0])));
    if (n == 0 || n >= sizeof(wdir) / sizeof(wdir[0]) || !wide_to_utf8(wdir, dir, size)) {
        dir[0] = '\0';
        return;
    }
    char *p = strrchr(dir, '\\');
    if (p) *p = '\0';
#elif defined(__APPLE__)
    /* CI macOS (2026-11-23): macOS has no /proc/self/exe, so the readlink
     * below left dir empty and rosetta new looked for templates/sys16 in
     * the working directory (release_package, rosetta_new_scaffold,
     * rosetta_unicode_prefix). */
    char raw[PATH_MAX];
    char real[PATH_MAX];
    uint32_t n = (uint32_t)sizeof(raw);
    dir[0] = 0;
    if (_NSGetExecutablePath(raw, &n) == 0) {
        const char *full = realpath(raw, real);
        snprintf(dir, size, "%s", full ? full : raw);
    }
    char *pm = strrchr(dir, '/');
    if (pm) *pm = 0;
#else
    ssize_t len = readlink("/proc/self/exe", dir, size - 1);
    if (len > 0) dir[len] = '\0';
    else dir[0] = '\0';
    char *p = strrchr(dir, '/');
    if (p) *p = '\0';
#endif
}

static bool dir_exists(const char *path) {
    if (!path || !*path) return false;
#ifdef _WIN32
    wchar_t wpath[1024];
    if (!utf8_to_wide(path, wpath, sizeof(wpath) / sizeof(wpath[0]))) return false;
    DWORD attrs = GetFileAttributesW(wpath);
    return (attrs != INVALID_FILE_ATTRIBUTES) && (attrs & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return (stat(path, &st) == 0) && S_ISDIR(st.st_mode);
#endif
}

static bool file_exists(const char *path) {
    if (!path || !*path) return false;
#ifdef _WIN32
    wchar_t wpath[1024];
    if (!utf8_to_wide(path, wpath, sizeof(wpath) / sizeof(wpath[0]))) return false;
    DWORD attrs = GetFileAttributesW(wpath);
    return (attrs != INVALID_FILE_ATTRIBUTES) && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
#else
    return access(path, X_OK) == 0;
#endif
}

static void trim_whitespace(char *s) {
    if (!s) return;
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
    size_t start = 0;
    while (s[start] == ' ' || s[start] == '\t') start++;
    if (start > 0) memmove(s, s + start, len - start + 1);
}

static bool read_config_value(const char *path, const char *key, char *out, size_t out_size) {
    if (!path || !key || !out || out_size == 0) return false;
    FILE *fp = fopen_path(path, "r");
    if (!fp) return false;

    char line[1024];
    char section[64] = {0};
    bool found = false;

    while (fgets(line, sizeof(line), fp)) {
        trim_whitespace(line);
        if (line[0] == '\0' || line[0] == '#' || line[0] == ';') continue;
        if (line[0] == '[') {
            char *end = strchr(line, ']');
            if (end) {
                size_t len = (size_t)(end - line - 1);
                if (len >= sizeof(section)) len = sizeof(section) - 1;
                memcpy(section, line + 1, len);
                section[len] = '\0';
            }
            continue;
        }

        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *val = eq + 1;
        trim_whitespace(line);
        trim_whitespace(val);

        if (val[0] == '\"') {
            val++;
            char *q = strchr(val, '\"');
            if (q) *q = '\0';
        }

        char full_key[128];
        size_t pos = 0;
        full_key[0] = '\0';
        if (section[0]) {
            size_t sec_len = strlen(section);
            if (sec_len > sizeof(full_key) - 1) sec_len = sizeof(full_key) - 1;
            memcpy(full_key, section, sec_len);
            pos = sec_len;
            if (pos < sizeof(full_key) - 1) {
                full_key[pos++] = '.';
            }
        }
        {
            size_t avail = sizeof(full_key) - 1 - pos;
            size_t line_len = strlen(line);
            if (line_len > avail) line_len = avail;
            memcpy(full_key + pos, line, line_len);
            pos += line_len;
            full_key[pos] = '\0';
        }

        if (strcmp(full_key, key) == 0) {
            snprintf(out, out_size, "%s", val);
            found = true;
        }
    }

    fclose(fp);
    return found;
}

static void write_cache_value(const char *path, const char *key, const char *value) {
    if (!path || !key || !value) return;
    FILE *fp = fopen_path(path, "a");
    if (!fp) return;
    fprintf(fp, "%s = \"%s\"\n", key, value);
    fclose(fp);
}

static bool find_in_path(const char *exe, char *out, size_t out_size) {
    const char *env = getenv("PATH");
    if (!env) return false;

#ifdef _WIN32
    const char *pathext = getenv("PATHEXT");
    const char *exts = pathext ? pathext : ".EXE;.BAT;.CMD";
    char exts_copy[256];
    snprintf(exts_copy, sizeof(exts_copy), "%s", exts);
#endif

    char path_copy[8192];
    snprintf(path_copy, sizeof(path_copy), "%s", env);

#if defined(_WIN32) && defined(_MSC_VER)
    char *ctx = NULL;
    char *token = strtok_s(path_copy, ";", &ctx);
#else
    char *ctx = NULL;
    char *token = strtok_r(path_copy,
#ifdef _WIN32
        ";",
#else
        ":",
#endif
        &ctx);
#endif
    while (token) {
#ifdef _WIN32
        char *ext_ctx = NULL;
#if defined(_MSC_VER)
        char *ext = strtok_s(exts_copy, ";", &ext_ctx);
#else
        char *ext = strtok_r(exts_copy, ";", &ext_ctx);
#endif
        while (ext) {
            char candidate[1024];
            snprintf(candidate, sizeof(candidate), "%s\\%s%s", token, exe, ext);
            if (file_exists(candidate)) {
                snprintf(out, out_size, "%s", candidate);
                return true;
            }
#if defined(_MSC_VER)
            ext = strtok_s(NULL, ";", &ext_ctx);
#else
            ext = strtok_r(NULL, ";", &ext_ctx);
#endif
        }
        snprintf(exts_copy, sizeof(exts_copy), "%s", exts);
#else
        char candidate[1024];
        snprintf(candidate, sizeof(candidate), "%s/%s", token, exe);
        if (file_exists(candidate)) {
            snprintf(out, out_size, "%s", candidate);
            return true;
        }
#endif
#if defined(_WIN32) && defined(_MSC_VER)
        token = strtok_s(NULL, ";", &ctx);
#else
        token = strtok_r(NULL,
#ifdef _WIN32
            ";",
#else
            ":",
#endif
            &ctx);
#endif
    }
    return false;
}

static bool resolve_tool_path(const char *tool, const char *exe_dir, const char *root, char *out, size_t out_size) {
    char config_path[1024] = {0};
    char cache_path[1024] = {0};
    if (root && root[0]) {
#ifdef _WIN32
        snprintf(config_path, sizeof(config_path), "%s\\rosetta.toml", root);
        snprintf(cache_path, sizeof(cache_path), "%s\\rosetta.cache", root);
#else
        snprintf(config_path, sizeof(config_path), "%s/rosetta.toml", root);
        snprintf(cache_path, sizeof(cache_path), "%s/rosetta.cache", root);
#endif
    }

    char key[128];
    snprintf(key, sizeof(key), "toolchain.%s", tool);
    if (config_path[0]) {
        if (read_config_value(config_path, key, out, out_size) && file_exists(out)) return true;
        char bin_dir[1024];
        if (read_config_value(config_path, "toolchain.bin_dir", bin_dir, sizeof(bin_dir))) {
#ifdef _WIN32
            snprintf(out, out_size, "%s\\%s.exe", bin_dir, tool);
#else
            snprintf(out, out_size, "%s/%s", bin_dir, tool);
#endif
            if (file_exists(out)) return true;
        }
    }

    if (cache_path[0]) {
        if (read_config_value(cache_path, key, out, out_size) && file_exists(out)) return true;
    }

#ifdef _WIN32
    snprintf(out, out_size, "%s\\%s.exe", exe_dir, tool);
    if (file_exists(out)) {
        if (cache_path[0]) write_cache_value(cache_path, key, out);
        return true;
    }

    /* Ledger CLI-01: a multi-config (Visual Studio) tree keeps each
     * configuration in its own directory, apps/<tool>/<Config>/<tool>.exe.
     * Only ..\..\<tool>\Release was tried, so a Debug-only build (CI MSVC
     * Debug) could not find asmiigs, while the same tree passed in Debug once
     * Release had also been built.  Look in this rosetta's own configuration
     * first, then in the other configurations. */
    {
        static const char *const configs[] = { "Debug", "Release", "RelWithDebInfo", "MinSizeRel" };
        const char *leaf = strrchr(exe_dir, '\\');
        const char *slash = strrchr(exe_dir, '/');
        size_t own = 4, i;
        if (slash && (!leaf || slash > leaf)) leaf = slash;
        leaf = leaf ? leaf + 1 : exe_dir;
        for (i = 0; i < 4; i++)
            if (_stricmp(leaf, configs[i]) == 0) own = i;
        if (own < 4) {
            size_t order[4];
            size_t n = 1;
            order[0] = own;
            for (i = 0; i < 4; i++)
                if (i != own) order[n++] = i;
            for (i = 0; i < 4; i++) {
                snprintf(out, out_size, "%s\\..\\..\\%s\\%s\\%s.exe", exe_dir, tool, configs[order[i]], tool);
                if (file_exists(out)) {
                    if (cache_path[0]) write_cache_value(cache_path, key, out);
                    return true;
                }
            }
        }
    }
    snprintf(out, out_size, "%s\\..\\..\\%s\\Release\\%s.exe", exe_dir, tool, tool);
    if (file_exists(out)) {
        if (cache_path[0]) write_cache_value(cache_path, key, out);
        return true;
    }

    /* Ledger CLI-01: the sibling fallback above is hard-coded to the MSVC
     * MULTI-CONFIG layout (`..\\..\\<tool>\\Release\\<tool>.exe`). A Ninja or
     * Makefiles build puts the binary at `..\\..\\<tool>\\<tool>.exe`, so
     * `rosetta asm --help` reported "Unable to locate tool 'asmiigs'" with the
     * binary one directory away. */
    snprintf(out, out_size, "%s\\..\\%s\\%s.exe", exe_dir, tool, tool);
    if (file_exists(out)) {
        if (cache_path[0]) write_cache_value(cache_path, key, out);
        return true;
    }

    snprintf(out, out_size, "%s\\..\\..\\%s\\%s.exe", exe_dir, tool, tool);
    if (file_exists(out)) {
        if (cache_path[0]) write_cache_value(cache_path, key, out);
        return true;
    }

    if (root && root[0]) {
        snprintf(out, out_size, "%s\\bin\\%s.exe", root, tool);
        if (file_exists(out)) {
            if (cache_path[0]) write_cache_value(cache_path, key, out);
            return true;
        }
    }
#else
    snprintf(out, out_size, "%s/%s", exe_dir, tool);
    if (file_exists(out)) {
        if (cache_path[0]) write_cache_value(cache_path, key, out);
        return true;
    }

    /* Ledger CLI-01: the same single-config sibling layout on POSIX --
     * `../../<tool>/<tool>` for a build tree that is not an install prefix. */
    snprintf(out, out_size, "%s/../%s/%s", exe_dir, tool, tool);
    if (file_exists(out)) {
        if (cache_path[0]) write_cache_value(cache_path, key, out);
        return true;
    }

    snprintf(out, out_size, "%s/../../%s/%s", exe_dir, tool, tool);
    if (file_exists(out)) {
        if (cache_path[0]) write_cache_value(cache_path, key, out);
        return true;
    }
    if (root && root[0]) {
        snprintf(out, out_size, "%s/bin/%s", root, tool);
        if (file_exists(out)) {
            if (cache_path[0]) write_cache_value(cache_path, key, out);
            return true;
        }
    }
#endif

    if (find_in_path(tool, out, out_size)) {
        if (cache_path[0]) write_cache_value(cache_path, key, out);
        return true;
    }

    return false;
}

static bool find_rosetta_root(char *out, size_t size, const char *exe_dir) {
#ifdef _WIN32
    char env_home[1024];
    if (env_utf8(L"ROSETTA_HOME", env_home, sizeof(env_home)) && dir_exists(env_home)) {
        snprintf(out, size, "%s", env_home);
        return true;
    }
#else
    const char *env = getenv("ROSETTA_HOME");
    if (env && dir_exists(env)) {
        snprintf(out, size, "%s", env);
        return true;
    }
#endif

    /* Ledger CLI-01: these were forward-slash segments spliced onto a Windows
     * backslash exe directory, producing a mixed-separator path that xcopy then
     * parsed as switches.  Built with the platform separator now, and the
     * install-prefix layout (share/rosetta) is a candidate too, since that is
     * where `cmake --install` puts templates/ (ledger BLD-01). */
#ifdef _WIN32
    const char *candidates[] = { exe_dir, "..", "..\\..", "..\\..\\..",
                                 "..\\share\\rosetta",
                                 "..\\..\\share\\rosetta" };
#else
    const char *candidates[] = { exe_dir, "..", "../..", "../../..",
                                 "../share/rosetta", "../../share/rosetta" };
#endif
    char root[1024];
    char test[1024];

    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        if (i == 0) {
            snprintf(root, sizeof(root), "%s", exe_dir);
        } else {
            snprintf(root, sizeof(root), "%s%c%s", exe_dir, PATH_SEP, candidates[i]);
        }
#ifdef _WIN32
        {
            const char *suffix = "\\templates";
            size_t suffix_len = strlen(suffix);
            size_t max_root = (sizeof(test) > suffix_len + 1) ? (sizeof(test) - suffix_len - 1) : 0;
            size_t root_len = strlen(root);
            if (root_len > max_root) root_len = max_root;
            snprintf(test, sizeof(test), "%.*s%s", (int)root_len, root, suffix);
        }
#else
        {
            const char *suffix = "/templates";
            size_t suffix_len = strlen(suffix);
            size_t max_root = (sizeof(test) > suffix_len + 1) ? (sizeof(test) - suffix_len - 1) : 0;
            size_t root_len = strlen(root);
            if (root_len > max_root) root_len = max_root;
            snprintf(test, sizeof(test), "%.*s%s", (int)root_len, root, suffix);
        }
#endif
        if (dir_exists(test)) {
            snprintf(out, size, "%s", root);
            return true;
        }
    }

    out[0] = '\0';
    return false;
}

#ifdef _WIN32
static bool sb_append(char **buf, size_t *len, size_t *cap, const char *text) {
    size_t add = strlen(text);
    size_t needed = *len + add + 1;
    if (needed > *cap) {
        size_t new_cap = *cap ? *cap * 2 : 256;
        while (new_cap < needed) new_cap *= 2;
        char *new_buf = realloc(*buf, new_cap);
        if (!new_buf) return false;
        *buf = new_buf;
        *cap = new_cap;
    }
    memcpy(*buf + *len, text, add);
    *len += add;
    (*buf)[*len] = '\0';
    return true;
}

static bool sb_append_char(char **buf, size_t *len, size_t *cap, char c) {
    char tmp[2] = { c, '\0' };
    return sb_append(buf, len, cap, tmp);
}

static bool sb_append_backslashes(char **buf, size_t *len, size_t *cap, size_t count) {
    for (size_t i = 0; i < count; i++) {
        if (!sb_append_char(buf, len, cap, '\\')) return false;
    }
    return true;
}

static bool sb_append_quoted_arg(char **buf, size_t *len, size_t *cap, const char *arg) {
    bool needs_quotes = (strpbrk(arg, " \t\"") != NULL);
    if (!needs_quotes) {
        return sb_append(buf, len, cap, arg);
    }

    if (!sb_append_char(buf, len, cap, '\"')) return false;

    size_t backslashes = 0;
    for (const char *p = arg; *p; p++) {
        if (*p == '\\') {
            backslashes++;
            continue;
        }
        if (*p == '\"') {
            if (!sb_append_backslashes(buf, len, cap, backslashes * 2 + 1)) return false;
            backslashes = 0;
            if (!sb_append_char(buf, len, cap, '\"')) return false;
            continue;
        }
        if (backslashes > 0) {
            if (!sb_append_backslashes(buf, len, cap, backslashes)) return false;
            backslashes = 0;
        }
        if (!sb_append_char(buf, len, cap, *p)) return false;
    }

    if (backslashes > 0) {
        if (!sb_append_backslashes(buf, len, cap, backslashes * 2)) return false;
    }

    return sb_append_char(buf, len, cap, '\"');
}
#endif

static int run_process(char *const argv[], bool search_path) {
    if (!argv || !argv[0]) return 1;

#ifdef _WIN32
    char *cmdline = NULL;
    size_t len = 0;
    size_t cap = 0;

    for (int i = 0; argv[i]; i++) {
        if (i > 0) {
            if (!sb_append(&cmdline, &len, &cap, " ")) break;
        }
        if (!sb_append_quoted_arg(&cmdline, &len, &cap, argv[i])) break;
    }

    if (!cmdline) return 1;

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    wchar_t wcmdline[32768];
    wchar_t wapp[1024];
    wchar_t *app_w = NULL;
    if (!utf8_to_wide(cmdline, wcmdline, sizeof(wcmdline) / sizeof(wcmdline[0]))) {
        free(cmdline);
        return 1;
    }
    if (!search_path) {
        if (!utf8_to_wide(argv[0], wapp, sizeof(wapp) / sizeof(wapp[0]))) {
            free(cmdline);
            return 1;
        }
        app_w = wapp;
    }
    free(cmdline);
    BOOL ok = CreateProcessW(
        app_w,
        wcmdline,
        NULL,
        NULL,
        FALSE,
        0,
        NULL,
        NULL,
        &si,
        &pi
    );
    if (!ok) return 1;

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return (int)exit_code;
#else
    pid_t pid = fork();
    if (pid == 0) {
        if (search_path) execvp(argv[0], argv);
        else execv(argv[0], argv);
        _exit(127);
    } else if (pid < 0) {
        return 1;
    }

    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return 1;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return 1;
#endif
}

/* Ledger CLI-01.  `rosetta new <template> <name>` -- the exact command in
 * docs/REFERENCE.md -- created nothing and reported
 * `File not found - sys16 / 0 File(s) copied`.
 *
 * Three separate causes, all here:
 *
 *   1. `find_rosetta_root` spliced FORWARD-SLASH segments ("..", "../..") onto a
 *      Windows backslash exe directory and handed the result to xcopy unquoted,
 *      which parses the `/..` sequences as SWITCHES.  The candidates are built
 *      with the platform separator now, and every path is quoted.
 *   2. The template name was passed through unvalidated.  With ROSETTA_HOME set,
 *      `new '..\scripts' trav` copied the repository's whole scripts/ tree and
 *      exited 0.  A template name is a single directory name; anything else is
 *      refused.
 *   3. `new` into an existing directory made xcopy PROMPT, so the process hung
 *      waiting on a console nobody was watching.  A non-empty destination is
 *      refused up front, and xcopy is given /Y.
 */
static bool template_name_is_safe(const char *name) {
    if (!name || !name[0]) return false;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return false;
    for (const char *p = name; *p; p++) {
        if (*p == '/' || *p == '\\' || *p == ':') return false;
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
              (*p >= '0' && *p <= '9') || *p == '_' || *p == '-' || *p == '.'))
            return false;
    }
    return true;
}

/* True when `path` exists and contains at least one entry. */
static bool dir_is_nonempty(const char *path) {
#ifdef _WIN32
    char pattern[1024];
    if (snprintf(pattern, sizeof(pattern), "%s\\*", path) >= (int)sizeof(pattern))
        return true;                    /* cannot tell: treat as unsafe */
    wchar_t wpattern[1024];
    if (!utf8_to_wide(pattern, wpattern, sizeof(wpattern) / sizeof(wpattern[0])))
        return true;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(wpattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    do {
        if (wcscmp(fd.cFileName, L".") != 0 && wcscmp(fd.cFileName, L"..") != 0) {
            found = true;
            break;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
#else
    DIR *d = opendir(path);
    if (!d) return false;
    bool found = false;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0) {
            found = true;
            break;
        }
    }
    closedir(d);
    return found;
#endif
}

/* Ledger CLI-01.  Scaffolding used to shell out to `xcopy` (Windows) or `cp -R`
 * (POSIX), and every reported symptom came from that:
 *
 *   - `find_rosetta_root` spliced FORWARD-SLASH segments onto a Windows
 *     backslash exe directory and the result reached xcopy unquoted, which
 *     parses `/..` as switches -- `File not found - sys16 / 0 File(s) copied`;
 *   - an unvalidated template name let `new '..\scripts' trav` copy the
 *     repository's whole scripts/ tree with exit 0;
 *   - scaffolding into an existing directory made xcopy PROMPT, on a console
 *     nobody was watching.
 *
 * Copying in-process removes the class rather than the instances: no shell, no
 * switch parsing, no quoting, no prompt, and a real exit status.  A template
 * tree is a handful of small files, so there is nothing to gain from an external
 * program.
 */
static bool copy_file_bytes(const char *src, const char *dst) {
    FILE *in = fopen_path(src, "rb");
    if (!in) return false;
    FILE *out = fopen_path(dst, "wb");
    if (!out) { fclose(in); return false; }
    char buf[8192];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
    }
    if (ferror(in)) ok = false;
    fclose(in);
    if (fclose(out) != 0) ok = false;
    return ok;
}

static bool make_dir(const char *path) {
#ifdef _WIN32
    wchar_t wpath[1024];
    if (!utf8_to_wide(path, wpath, sizeof(wpath) / sizeof(wpath[0]))) return false;
    return CreateDirectoryW(wpath, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
#else
    return mkdir(path, 0777) == 0 || errno == EEXIST;
#endif
}

static bool copy_tree(const char *src, const char *dst) {
    if (!make_dir(dst)) return false;
#ifdef _WIN32
    char pattern[1024];
    if (snprintf(pattern, sizeof(pattern), "%s\\*", src) >= (int)sizeof(pattern))
        return false;
    wchar_t wpattern[1024];
    if (!utf8_to_wide(pattern, wpattern, sizeof(wpattern) / sizeof(wpattern[0])))
        return false;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(wpattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0)
            continue;
        char name_utf8[512];
        if (!wide_to_utf8(fd.cFileName, name_utf8, sizeof(name_utf8))) {
            ok = false; break;
        }
        char s[1024], d[1024];
        if (snprintf(s, sizeof(s), "%s\\%s", src, name_utf8) >= (int)sizeof(s) ||
            snprintf(d, sizeof(d), "%s\\%s", dst, name_utf8) >= (int)sizeof(d)) {
            ok = false; break;
        }
        ok = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                 ? copy_tree(s, d) : copy_file_bytes(s, d);
        if (!ok) break;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
#else
    DIR *dir = opendir(src);
    if (!dir) return false;
    bool ok = true;
    struct dirent *e;
    while ((e = readdir(dir)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        char s[1024], d[1024];
        if (snprintf(s, sizeof(s), "%s/%s", src, e->d_name) >= (int)sizeof(s) ||
            snprintf(d, sizeof(d), "%s/%s", dst, e->d_name) >= (int)sizeof(d)) {
            ok = false; break;
        }
        struct stat st;
        if (stat(s, &st) != 0) { ok = false; break; }
        ok = S_ISDIR(st.st_mode) ? copy_tree(s, d) : copy_file_bytes(s, d);
        if (!ok) break;
    }
    closedir(dir);
    return ok;
#endif
}

static int copy_template(const char *root, const char *template_name, const char *dest) {
    if (!template_name || !dest) return 1;

    /* Ledger CLI-01: refuse a template name that is anything but a single
     * directory name.  With ROSETTA_HOME set, a name containing a separator
     * copied whatever it pointed at and exited 0. */
    if (!template_name_is_safe(template_name)) {
        fprintf(stderr,
                "rosetta: error: '%s' is not a template name (a single "
                "directory name; no separators, no '..')\n", template_name);
        return 1;
    }
    if (!dest[0]) {
        fprintf(stderr, "rosetta: error: no project name given\n");
        return 1;
    }
    /* Ledger CLI-01: scaffolding into a non-empty directory made xcopy prompt
     * on a console nobody was watching, and would have overwritten files. */
    if (dir_is_nonempty(dest)) {
        fprintf(stderr,
                "rosetta: error: '%s' already exists and is not empty; "
                "refusing to scaffold into it\n", dest);
        return 1;
    }

    char src[1024];
    if (root && root[0]) {
        if (snprintf(src, sizeof(src), "%s%ctemplates%c%s",
                     root, PATH_SEP, PATH_SEP, template_name) >= (int)sizeof(src))
            return 1;
    } else {
        if (snprintf(src, sizeof(src), "templates%c%s",
                     PATH_SEP, template_name) >= (int)sizeof(src))
            return 1;
    }
    if (!dir_exists(src)) {
        fprintf(stderr, "rosetta: error: no such template: %s\n", src);
        fprintf(stderr, "  (set ROSETTA_HOME to the install prefix or the "
                        "source tree if the templates are elsewhere)\n");
        return 1;
    }

    if (!copy_tree(src, dest)) {
        fprintf(stderr, "rosetta: error: could not copy %s to %s\n", src, dest);
        return 1;
    }
    printf("Created %s from template '%s'\n", dest, template_name);
    return 0;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        print_usage();
        return 1;
    }
    
    char exe_dir[1024];
    get_exe_dir(exe_dir, sizeof(exe_dir));
    char rosetta_root[1024];
    find_rosetta_root(rosetta_root, sizeof(rosetta_root), exe_dir);
    
    const char *cmd = argv[1];
    
    if (strcmp(cmd, "new") == 0) {
        if (argc < 4) {
            printf("Usage: rosetta new <template> <name>\n");
            return 1;
        }
        return copy_template(rosetta_root, argv[2], argv[3]);
    }
    
    /* Dispatch other commands to sibling executables */
    const char *tool = NULL;
    if (strcmp(cmd, "asm") == 0) tool = "asmiigs";
    else if (strcmp(cmd, "link") == 0) tool = "linkiigs";
    else if (strcmp(cmd, "rez") == 0) tool = "reziigs";
    else if (strcmp(cmd, "disasm") == 0) tool = "deasmiigs";
    else if (strcmp(cmd, "cc") == 0) tool = "cciigs";
    else if (strcmp(cmd, "pc") == 0) tool = "pciigs";
    else if (strcmp(cmd, "disk") == 0) tool = "diskiigs";
    else if (strcmp(cmd, "run") == 0) tool = "runiigs";
    else if (strcmp(cmd, "lsp") == 0) tool = "lspiigs";
    
    if (tool) {
        char tool_path[1024];
        if (!resolve_tool_path(tool, exe_dir, rosetta_root, tool_path, sizeof(tool_path))) {
            fprintf(stderr, "Error: Unable to locate tool '%s'.\n", tool);
            fprintf(stderr, "Hint: set toolchain.bin_dir or toolchain.%s in rosetta.toml\n", tool);
            return 1;
        }

        int arg_count = argc - 1;
        char **child_argv = calloc((size_t)arg_count + 1, sizeof(char *));
        if (!child_argv) return 1;

        child_argv[0] = tool_path;
        for (int i = 2; i < argc; i++) {
            child_argv[i - 1] = argv[i];
        }
        child_argv[arg_count] = NULL;

        int ret = run_process(child_argv, false);
        free(child_argv);
        return ret;
    }
    
    /* Ledger DOC-03: the wrapper hard-coded "v1.0.0" and answered --help
     * with "Unknown command", exit 1. */
    if (strcmp(cmd, "--version") == 0 || strcmp(cmd, "-v") == 0) {
        printf("rosetta %s (Project Rosetta Toolchain)\n",
               ROSETTA_CLI_VERSION_STRING);
        printf("commit %s\n", ROSETTA_GIT_COMMIT);
        return 0;
    }
    if (strcmp(cmd, "--help") == 0 || strcmp(cmd, "-h") == 0) {
        print_usage();
        return 0;
    }
    printf("Unknown command: %s\n", cmd);
    return 1;
}
