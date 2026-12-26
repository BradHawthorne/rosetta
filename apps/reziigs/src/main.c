/*
 * main.c - Apple IIgs Resource Compiler Entry Point
 * Part of the Rosetta toolchain
 */

#include "rosetta_version.h"
#include "rosetta_build_commit.h"   /* ROS-3: --version names the commit */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "rez.h"

static void print_version(void) {
    /* Ledger DOC-03: reziigs tracks the Rez LANGUAGE level it implements, not
     * the toolchain release, so the string says so instead of leaving a reader
     * to wonder whether 1.0.0 against a 3.0.0 toolchain is a mistake. */
    printf("reziigs - Apple IIgs Resource Compiler, Rez language level %s\n"
           "  (Project Rosetta Toolchain %s; this component versions independently)\n",
           REZIIGS_VERSION_STRING, ROSETTA_VERSION_STRING);
    printf("Part of the Rosetta toolchain\n");
    printf("commit %s\n", ROSETTA_GIT_COMMIT);
}

static void print_usage(const char *prog) {
    printf("Usage: %s [options] input.r\n\n", prog);
    printf("Options:\n");
    printf("  -o <file>       Output file name\n");
    printf("  -I <path>       Add include search path\n");
    printf("  -f <format>     Output format: resource (default), applesingle, binary\n");
    printf("  -t[ype] <type>  Output file type: four characters, $70TTAAAA (ProDOS type TT,\n"
           "                  aux AAAA) or \"TT  \"; fills rFileMemo with -c (default 'APPL')\n");
    printf("  -c[reator] <creator>  Output file creator: four characters or $XXXXXXXX\n");
    printf("  -v              Verbose output\n");
    printf("  -d[efine] name[=value]  Define a macro, as #define name [value] (repeatable)\n");
    printf("  --debug         Debug mode\n");
    printf("  --strict        Fail loud on an unknown resource attribute name\n");
    printf("  --version       Show version information\n");
    printf("  --help          Show this help message\n");
    printf("\n");
    printf("Supported resource types:\n");
    printf("  rVersion, rComment, rPString, rCString, rIcon, rMenu,\n");
    printf("  rMenuBar, rMenuItem, rWindow, rControl, rControlTemplate,\n");
    printf("  rToolStartup, rAlertString, rStringList, and more.\n");
    printf("\n");
    printf("Example:\n");
    printf("  %s -o myapp.res -I ./includes resources.r\n", prog);
}

/* Apple Rez spells the define option -d, -de, ... -define (any prefix of
 * "define" from -d on). */
static bool is_define_option(const char *arg) {
    static const char full[] = "-define";
    size_t n = strlen(arg);
    return n >= 2 && n <= sizeof(full) - 1 && strncmp(arg, full, n) == 0;
}

int main(int argc, char *argv[]) {
    const char *input_file = NULL;
    const char *output_file = NULL;
    const char *output_format = "resource";
    const char *include_paths[32];
    int include_count = 0;
    bool verbose = false;
    bool debug_mode = false;
    bool strict_mode = false;
    const char *defines[64];
    int define_count = 0;
    const char *type_arg = NULL;      /* Ledger REZ-20: -t / -c */
    const char *creator_arg = NULL;

    /* Parse command line arguments */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0) {
            print_version();
            return 0;
        }
        else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            output_file = argv[++i];
        }
        else if (strcmp(argv[i], "-I") == 0 && i + 1 < argc) {
            if (include_count < 32) {
                include_paths[include_count++] = argv[++i];
            }
        }
        else if (strcmp(argv[i], "-f") == 0 && i + 1 < argc) {
            output_format = argv[++i];
        }
        else if (strcmp(argv[i], "-v") == 0) {
            verbose = true;
        }
        else if (strcmp(argv[i], "--debug") == 0) {
            debug_mode = true;
        }
        else if (is_define_option(argv[i])) {
            /* Ledger REZ-19.  Apple Rez -d[efine] macro[=data].  -d used to
             * mean debug here, so -d SystemSoftware left the name as a second
             * input file ("Multiple input files not supported"). */
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: %s needs a macro name\n", argv[i]);
                return 1;
            }
            if (define_count >= 64) {
                fprintf(stderr, "Error: too many -d defines (limit 64)\n");
                return 1;
            }
            defines[define_count++] = argv[++i];
        }
        else if ((strcmp(argv[i], "-t") == 0 || strcmp(argv[i], "-type") == 0) &&
                 i + 1 < argc) {
            type_arg = argv[++i];
        }
        else if ((strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "-creator") == 0) &&
                 i + 1 < argc) {
            creator_arg = argv[++i];
        }
        else if (strcmp(argv[i], "--strict") == 0) {
            strict_mode = true;
        }
        else if (argv[i][0] != '-') {
            if (!input_file) {
                input_file = argv[i];
            } else {
                fprintf(stderr, "Error: Multiple input files not supported\n");
                return 1;
            }
        }
        else {
            fprintf(stderr, "Error: Unknown option: %s\n", argv[i]);
            return 1;
        }
    }

    /* Check required arguments */
    if (!input_file) {
        fprintf(stderr, "Error: No input file specified\n");
        print_usage(argv[0]);
        return 1;
    }

    /* Default output file */
    if (!output_file) {
        static char default_output[256];
        const char *dot = strrchr(input_file, '.');
        if (dot) {
            size_t base_len = dot - input_file;
            if (base_len > 250) base_len = 250;
            memcpy(default_output, input_file, base_len);
            strcpy(default_output + base_len, ".res");
        } else {
            snprintf(default_output, sizeof(default_output), "%s.res", input_file);
        }
        output_file = default_output;
    }

    /* Ledger REZ-20.  Apple Rez -t[ype] / -c[reator].  Either one asks for the
     * Finder information, so the other falls back to Apple's default. */
    bool want_finder = type_arg || creator_arg;
    uint8_t finder_type[4] = { 'A', 'P', 'P', 'L' };
    uint8_t finder_creator[4] = { '?', '?', '?', '?' };
    if (type_arg && !rez_parse_file_type(type_arg, finder_type)) {
        fprintf(stderr, "Error: bad -t type '%s' (four characters, $70TTAAAA or \"TT  \")\n",
                type_arg);
        return 1;
    }
    if (creator_arg && !rez_parse_file_creator(creator_arg, finder_creator)) {
        fprintf(stderr, "Error: bad -c creator '%s' (four characters or $XXXXXXXX)\n",
                creator_arg);
        return 1;
    }

    if (verbose) {
        print_version();
        printf("Input:  %s\n", input_file);
        printf("Output: %s\n", output_file);
        printf("Format: %s\n", output_format);
        if (include_count > 0) {
            printf("Include paths:\n");
            for (int i = 0; i < include_count; i++) {
                printf("  %s\n", include_paths[i]);
            }
        }
    }

    /* Create resource file context */
    rez_file_t *rf = rez_file_create();
    if (!rf) {
        fprintf(stderr, "Error: Failed to create resource context\n");
        return 1;
    }

    /* Set up options */
    rez_options_t options = {
        .include_paths = include_paths,
        .include_count = include_count,
        .verbose = verbose,
        .debug = debug_mode,
        .defines = defines,
        .define_count = define_count,
        .output_format = output_format,
        .strict = strict_mode
    };

    if (want_finder)
        rez_set_finder_info(rf, finder_type, finder_creator, output_file);

    /* Compile the resource file */
    if (!rez_compile(rf, input_file, &options)) {
        fprintf(stderr, "Error: %s\n", rez_get_error(rf));
        rez_file_free(rf);
        return 1;
    }

    if (verbose) {
        printf("Compiled %zu resource(s)\n", rf->count);
    }
    /* Ledger REZ-01: `warning_count` was incremented and never read, so a
     * duplicate resource -- one of two definitions silently discarded --
     * left no trace at all in a non-verbose run.  Each warning already
     * prints itself; this is the tally, so the count cannot go back to
     * being a number nobody looks at. */
    if (rf->warning_count > 0) {
        fprintf(stderr, "%zu warning(s)\n", rf->warning_count);
    }

    /* Write output */
    bool success = false;
    if (strcmp(output_format, "applesingle") == 0) {
        success = rez_write_applesingle(rf, output_file);
    } else if (strcmp(output_format, "binary") == 0) {
        success = rez_write_binary(rf, output_file);
    } else {
        success = rez_write_resource_fork(rf, output_file);
    }

    if (!success) {
        fprintf(stderr, "Error: %s\n", rez_get_error(rf));
        rez_file_free(rf);
        return 1;
    }

    if (verbose) {
        printf("Wrote %s\n", output_file);
    }

    rez_file_free(rf);
    return 0;
}
