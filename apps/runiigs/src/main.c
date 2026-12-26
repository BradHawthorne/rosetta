/**
 * @file main.c
 * @brief Rosetta Emulator Launcher
 *
 * Launches Apple IIgs executables in an emulator by automatically
 * packaging them into a disk image.
 */

#include "rosetta_version.h"
#include "rosetta_build_commit.h"   /* ROS-3: --version names the commit */
#include "libdisk.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef _WIN32
#include <windows.h>
#define PATH_SEP '\\'
#else
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>
#define PATH_SEP '/'
#endif

/* Default configuration */
#define DEFAULT_DISK_SIZE 1600 /* 800KB */
#define DEFAULT_VOLUME "ROSETTA"

typedef struct {
    const char *executable;
    const char *emulator;
    const char *disk_image;
    const char *boot_image;
    bool keep_disk;
    bool verbose;
    bool dry_run;
} run_options_t;

void print_usage(void) {
    printf("Usage: runiigs [options] <executable>\n");
    printf("\n");
    printf("Options:\n");
    printf("  -e, --emulator <path>   Path to emulator executable (default: GSplus)\n");
    printf("  -d, --disk <path>       Output disk image path (default: temp.2mg)\n");
    printf("  -b, --boot <path>       Bootable disk image template to copy\n");
    printf("  -k, --keep              Keep disk image after run\n");
    printf("  -v, --verbose           Verbose output\n");
    printf("  -n, --dry-run           Prepare disk but do not launch emulator\n");
    printf("  -h, --help              Show this help\n");
    printf("\n");
    printf("Env:\n");
    printf("  ROSETTA_EMULATOR         Default emulator path\n");
    printf("  RUNIIGS_BOOT_IMAGE       Default boot image path\n");
}

/* Check if file exists */
bool file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f) {
        fclose(f);
        return true;
    }
    return false;
}

static bool dir_exists(const char *path) {
    if (!path || !*path) return false;
#ifdef _WIN32
    DWORD attrs = GetFileAttributesA(path);
    return (attrs != INVALID_FILE_ATTRIBUTES) && (attrs & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return (stat(path, &st) == 0) && S_ISDIR(st.st_mode);
#endif
}

static void get_exe_dir(char *dir, size_t size) {
#ifdef _WIN32
    GetModuleFileNameA(NULL, dir, (DWORD)size);
    char *p = strrchr(dir, '\\');
    if (p) *p = '\0';
#else
    dir[0] = '\0';
    if (size > 1) {
        ssize_t len = readlink("/proc/self/exe", dir, size - 1);
        if (len > 0 && (size_t)len < size) dir[len] = '\0';
        else dir[0] = '\0';
    }
    char *p = strrchr(dir, '/');
    if (p) *p = '\0';
#endif
}

static bool find_rosetta_root(char *out, size_t size, const char *exe_dir) {
    const char *env = getenv("ROSETTA_HOME");
    if (env && dir_exists(env)) {
        snprintf(out, size, "%s", env);
        return true;
    }

    const char *candidates[] = { exe_dir, "..", "../..", "../../.." };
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

static bool copy_file(const char *src, const char *dst) {
    if (!src || !dst) return false;

    FILE *in = fopen(src, "rb");
    if (!in) return false;

    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return false;
    }

    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            fclose(in);
            fclose(out);
            return false;
        }
    }

    fclose(in);
    fclose(out);
    return true;
}
/* Find emulator in PATH (simplified) */
/* Ideally we check specific paths or ask `where`/`which` */
static bool find_in_path(const char *exe, char *out, size_t out_size) {
    const char *env = getenv("PATH");
    if (!env || strlen(env) >= 8192) return false;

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
        const char *exts = ".exe";
        char candidate[1024];
        snprintf(candidate, sizeof(candidate), "%s\\%s%s", token, exe, exts);
        if (file_exists(candidate)) {
            snprintf(out, out_size, "%s", candidate);
            return true;
        }
#else
        char candidate[1024];
        snprintf(candidate, sizeof(candidate), "%s/%s", token, exe);
        if (access(candidate, X_OK) == 0) {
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

static bool resolve_emulator(const char *requested, char *out, size_t out_size) {
    if (requested && file_exists(requested)) {
        snprintf(out, out_size, "%s", requested);
        return true;
    }

    const char *env = getenv("ROSETTA_EMULATOR");
    if (env) {
        if (file_exists(env)) {
            snprintf(out, out_size, "%s", env);
            return true;
        }
        if (find_in_path(env, out, out_size)) return true;
    }

    if (requested && find_in_path(requested, out, out_size)) return true;

    const char *candidates[] = { "GSplus", "gsplus", "mame", "MAME", "kegs32", "KEGS32", NULL };
    for (int i = 0; candidates[i]; i++) {
        if (find_in_path(candidates[i], out, out_size)) return true;
    }

    return false;
}

static int run_emulator(const char *emulator, const char *disk_image) {
    if (!emulator || !disk_image) return 1;

#ifdef _WIN32
    /* Build command line for CreateProcess */
    char cmdline[2048];
    if (strstr(emulator, "GSplus") || strstr(emulator, "gsplus")) {
        snprintf(cmdline, sizeof(cmdline), "\"%s\" -s7d1 \"%s\"", emulator, disk_image);
    } else {
        snprintf(cmdline, sizeof(cmdline), "\"%s\" \"%s\"", emulator, disk_image);
    }

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    BOOL ok = CreateProcessA(
        NULL,
        cmdline,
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
        if (strstr(emulator, "GSplus") || strstr(emulator, "gsplus")) {
            char *const argv[] = { (char *)emulator, (char *)"-s7d1", (char *)disk_image, NULL };
            execvp(emulator, argv);
        } else {
            char *const argv[] = { (char *)emulator, (char *)disk_image, NULL };
            execvp(emulator, argv);
        }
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

int main(int argc, char *argv[]) {
    run_options_t opts = {0};
    opts.emulator = "GSplus"; /* Default */
    opts.disk_image = "rosetta_temp.2mg";
    
    int arg_idx = 1;
    bool boot_override = false;
    while (arg_idx < argc) {
        const char *arg = argv[arg_idx];
        if (arg[0] == '-') {
            if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
                print_usage();
                return 0;
            } else if (strcmp(arg, "-v") == 0 || strcmp(arg, "--verbose") == 0) {
                opts.verbose = true;
            } else if (strcmp(arg, "-n") == 0 || strcmp(arg, "--dry-run") == 0) {
                opts.dry_run = true;
            } else if (strcmp(arg, "-k") == 0 || strcmp(arg, "--keep") == 0) {
                opts.keep_disk = true;
            } else if (strcmp(arg, "-e") == 0 || strcmp(arg, "--emulator") == 0) {
                if (arg_idx + 1 < argc) opts.emulator = argv[++arg_idx];
            } else if (strcmp(arg, "-d") == 0 || strcmp(arg, "--disk") == 0) {
                if (arg_idx + 1 < argc) opts.disk_image = argv[++arg_idx];
            } else if (strcmp(arg, "-b") == 0 || strcmp(arg, "--boot") == 0) {
                if (arg_idx + 1 < argc) {
                    opts.boot_image = argv[++arg_idx];
                    boot_override = true;
                }
            } else {
                if (strcmp(arg, "--version") == 0) {
                    /* Ledger DOC-03 */
                    printf("runiigs %s (Project Rosetta Toolchain)\n",
                           RUNIIGS_VERSION_STRING);
                    printf("commit %s\n", ROSETTA_GIT_COMMIT);
                    return 0;
                }
                fprintf(stderr, "Unknown option: %s\n", arg);
                return 1;
            }
        } else {
            opts.executable = arg;
        }
        arg_idx++;
    }
    
    if (!opts.executable) {
        fprintf(stderr, "Error: No executable specified\n");
        print_usage();
        return 1;
    }

    if (opts.dry_run) {
        opts.keep_disk = true;
    }
    
    if (!file_exists(opts.executable)) {
        fprintf(stderr, "Error: File not found: %s\n", opts.executable);
        return 1;
    }

    if (!opts.boot_image) {
        const char *boot_env = getenv("RUNIIGS_BOOT_IMAGE");
        if (boot_env && file_exists(boot_env)) {
            opts.boot_image = boot_env;
        } else {
            char exe_dir[1024];
            char rosetta_root[1024];
            get_exe_dir(exe_dir, sizeof(exe_dir));
            if (find_rosetta_root(rosetta_root, sizeof(rosetta_root), exe_dir)) {
                static char boot_path[1024];
#ifdef _WIN32
                {
                    const char *suffix = "\\templates\\boot\\boot.2mg";
                    size_t suffix_len = strlen(suffix);
                    size_t max_root = (sizeof(boot_path) > suffix_len + 1)
                        ? (sizeof(boot_path) - suffix_len - 1)
                        : 0;
                    size_t root_len = strlen(rosetta_root);
                    if (root_len > max_root) root_len = max_root;
                    snprintf(boot_path, sizeof(boot_path), "%.*s%s",
                             (int)root_len, rosetta_root, suffix);
                }
#else
                {
                    const char *suffix = "/templates/boot/boot.2mg";
                    size_t suffix_len = strlen(suffix);
                    size_t max_root = (sizeof(boot_path) > suffix_len + 1)
                        ? (sizeof(boot_path) - suffix_len - 1)
                        : 0;
                    size_t root_len = strlen(rosetta_root);
                    if (root_len > max_root) root_len = max_root;
                    snprintf(boot_path, sizeof(boot_path), "%.*s%s",
                             (int)root_len, rosetta_root, suffix);
                }
#endif
                if (file_exists(boot_path)) {
                    opts.boot_image = boot_path;
                }
            }
        }
    }

    if (boot_override && !file_exists(opts.boot_image)) {
        fprintf(stderr, "Error: Boot image not found: %s\n", opts.boot_image);
        return 1;
    }

    if (!opts.boot_image) {
        fprintf(stderr,
                "Error: No boot image found.\n\n"
                "A bootable ProDOS disk image is required to run executables.\n"
                "Options:\n"
                "  1. Set RUNIIGS_BOOT_IMAGE environment variable to a bootable .2mg file\n"
                "  2. Run scripts/fetch_boot_image.sh (or .ps1) to download a boot image\n"
                "  3. Use --boot <path> to specify a boot image\n"
                "  4. Place a boot.2mg file in templates/boot/\n\n"
                "Without a boot image, the emulator cannot start ProDOS.\n");
        return 1;
    }
    
    bool disk_preexisting = file_exists(opts.disk_image);
    bool created_new = false;

    /* 1. Create or load Disk Image */
    if (opts.boot_image) {
        if (opts.verbose) {
            printf("Using boot image: %s\n", opts.boot_image);
        }
        /* Warn if overwriting an existing disk image */
        if (disk_preexisting && !opts.keep_disk) {
            fprintf(stderr, "Warning: Overwriting existing disk image: %s\n", opts.disk_image);
            fprintf(stderr, "         Use --keep to preserve the disk, or specify a different path with --disk\n");
        }
        if (!copy_file(opts.boot_image, opts.disk_image)) {
            fprintf(stderr, "Error: Failed to copy boot image\n");
            return 1;
        }
        created_new = true;  /* Treat as new since we copied from boot template */
    }

    disk_image_t *disk = NULL;
    if (file_exists(opts.disk_image)) {
        disk = libdisk_load(opts.disk_image);
    } else {
        if (opts.verbose) printf("Creating disk image: %s\n", opts.disk_image);
        disk = libdisk_create(DEFAULT_DISK_SIZE, DEFAULT_VOLUME);
        created_new = true;
    }

    if (!disk) {
        fprintf(stderr, "Error: Failed to initialize disk image context\n");
        return 1;
    }
    
    /* Read executable */
    FILE *f = fopen(opts.executable, "rb");
    if (!f) {
        fprintf(stderr, "Error: Unable to open: %s\n", opts.executable);
        libdisk_free(disk);
        return 1;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        libdisk_free(disk);
        return 1;
    }
    long fsize = ftell(f);
    if (fsize <= 0 || (unsigned long long)fsize > SIZE_MAX) {
        fclose(f);
        libdisk_free(disk);
        return 1;
    }
    size_t size = (size_t)fsize;
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        libdisk_free(disk);
        return 1;
    }
    uint8_t *data = malloc(size);
    if (!data) {
        fclose(f);
        libdisk_free(disk);
        return 1;
    }
    if (fread(data, 1, size, f) != size) {
        fclose(f);
        free(data);
        libdisk_free(disk);
        return 1;
    }
    fclose(f);
    
    /* Determine filename on disk */
    const char *name = opts.executable;
    const char *p = strrchr(opts.executable, PATH_SEP);
    if (p) name = p + 1;
    
    /* Determine file type (simple heuristic) */
    uint8_t type = 0x06; /* BIN */
    uint16_t aux = 0x0000;
    
    /* Check extension */
    const char *ext = strrchr(name, '.');
    if (ext) {
        if (strcmp(ext, ".sys16") == 0) { type = 0xB3; } /* S16 */
        else if (strcmp(ext, ".s16") == 0) { type = 0xB3; }
        else if (strcmp(ext, ".sys") == 0) { type = 0xFF; aux = 0x2000; } /* SYS */
    }
    
    /* Add file */
    if (libdisk_add_file(disk, name, data, size, type, aux) < 0) {
        fprintf(stderr, "Error: Failed to add file to disk\n");
        free(data);
        libdisk_free(disk);
        return 1;
    }
    free(data);
    
    /* Add a startup script? */
    /* Most emulators boot ProDOS. If we don't have ProDOS on this disk, it won't boot! */
    /* We need a bootable disk template or require user to provide one. */
    /* Wait, creating a blank disk with just the app won't boot. */
    /* For "runiigs", we likely need a "system disk" template. */
    /* Or we assume the user provides a boot disk via -d and we add to it? */
    /* libdisk currently only supports creating new disks. */
    
    /* For MVP: We create a non-bootable data disk with the file. */
    /* The user must mount a boot disk in slot 1, and this disk in slot 2? */
    /* Or we assume the emulator can run a file directly? (Some can). */
    /* GSplus can't directly run a file without a boot disk. */
    
    /* Ideally: Rosetta should ship with a minimal ProDOS image. */
    /* Since I can't easily download ProDOS here, I'll warn about bootability. */
    
    if (created_new && opts.verbose) {
        printf("Warning: Created disk is not bootable (ProDOS missing)\n");
    }
    
    /* Save disk */
    if (libdisk_save(disk, opts.disk_image, DISK_FMT_2MG) < 0) {
        fprintf(stderr, "Error: Failed to save disk image\n");
        libdisk_free(disk);
        return 1;
    }
    libdisk_free(disk);
    
    /* 2. Launch Emulator */
    int ret = 0;
    if (!opts.dry_run) {
        char emu_path[1024];
        if (!resolve_emulator(opts.emulator, emu_path, sizeof(emu_path))) {
            fprintf(stderr, "Error: Emulator not found.\n");
            fprintf(stderr, "Hint: install GSplus or set --emulator / ROSETTA_EMULATOR\n");
            if (!opts.keep_disk && !disk_preexisting) {
                remove(opts.disk_image);
            }
            return 1;
        }
        if (opts.verbose) printf("Launching emulator: %s\n", emu_path);
        ret = run_emulator(emu_path, opts.disk_image);
    } else if (opts.verbose) {
        printf("Dry run: disk prepared at %s\n", opts.disk_image);
    }
    
    /* 3. Cleanup */
    if (!opts.keep_disk && !disk_preexisting) {
        remove(opts.disk_image);
    }
    
    return ret;
}
