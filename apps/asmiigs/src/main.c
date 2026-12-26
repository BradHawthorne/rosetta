/**
 * @file main.c
 * @brief AsmIIgs entry point and CLI handling
 *
 * AsmIIgs - 65816 Cross-Assembler for Apple IIgs
 * Part of the Project Rosetta Toolchain v2.0.0
 */

/* Feature test macros for getopt_long on POSIX */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "asmiigs.h"
#include "codegen.h"
#include "expression.h"
#include "rosetta_version.h"
#include "rosetta_build_commit.h"   /* ROS-3: --version names the commit */
#include "rosdiag.h"          /* ledger INT-04: one verdict line per run */
#include "lib65816_opcodes.h"
#include "lib65816_omf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "getopt_compat.h"

/* I-FLAGSCAFFOLD: the central master-plan feature-flag registry. This TU owns
 * the (single-header) implementation for the asmiigs target. Every flag is
 * default-OFF and INERT here — parsed into the registry, consumed by NO
 * emit/codegen path, so byte output is identical to the flag-absent build. */
#define DIALECT_FLAGS_IMPL
#include "dialect_flags.h"

/*===========================================================================
 * Usage and Help
 *===========================================================================*/

static void print_version(void) {
    printf("AsmIIgs %s - 65816 Cross-Assembler\n", ASMIIGS_VERSION_STRING);
    printf("Part of Project Rosetta Toolchain v%s\n", ROSETTA_VERSION_STRING);
    printf("lib65816 v%s\n", lib65816_version());
    printf("commit %s\n", ROSETTA_GIT_COMMIT);
    printf("\n");
    printf("Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>\n");
}

static void print_usage(const char *progname) {
    printf("Usage: %s [options] input.s\n", progname);
    printf("\n");
    printf("Options:\n");
    printf("  -o, --output FILE     Output OMF file (default: input.omf)\n");
    printf("  -l, --listing FILE    Generate listing file\n");
    printf("  -I, --include PATH    Add include search path\n");
    printf("  -c, --case-sensitive  Enable case-sensitive symbols\n");
    printf("  -v, --verbose         Verbose output\n");
    printf("  -h, --help            Show this help message\n");
    printf("  -V, --version         Show version information\n");
    printf("\n");
    printf("Expression Dialect:\n");
    printf("  --dialect-orca        Enable ORCA syntax compatible features and pipe shifts\n");
    printf("  --super-interseg      Compact INTERSEG relocations into SUPER ($F7) records\n");
    printf("  --bind-pipe MODE      Bind | as mpw (MPW IIGS OR) or orca (ORCA syntax shift)\n");
    printf("                               Macro-time pipe shifts are unsupported\n");
    printf("                        An explicit binding overrides the dialect selection.\n");
    printf("\n");
    printf("Preprocessor Options:\n");
    printf("  --macro-args MODE:FILE Seed macro args (ORCA or MPW IIGS syntax compatible)\n");
    printf("  -D NAME[=VALUE]       Pre-define symbol (default VALUE=1)\n");
    printf("  -g                    Emit Rosetta debug sidecar (.dbg)\n");
    printf("  --debug-file FILE     Override debug sidecar filename\n");
    printf("\n");
    printf("CPU Target Options:\n");
    printf("  --cpu TYPE            Target CPU: 6502, 65C02, 65816 (default), EXT32\n");
    printf("  --native              Start in native mode (default for 65816/EXT32)\n");
    printf("  --longa               Start with 16-bit accumulator\n");
    printf("  --longi               Start with 16-bit index registers\n");
    printf("\n");
    printf("Output Options:\n");
    printf("  --format TYPE         Output container: omf (default) or bin\n");
    printf("                        bin = flat binary at ORG, for Apple II BLOAD\n");
    printf("  --filetype TYPE       ProDOS file type ($B3=S16, $B5=EXE)\n");
    printf("  --auxtype ADDR        ProDOS aux type (load address)\n");
    printf("  --stats               Show output file statistics\n");
    printf("  -O, --optimize        Enable peephole optimizer\n");
    printf("\n");
    printf("Listing Enhancements:\n");
    printf("  --cycles              Show cycle counts in listing output\n");
    printf("  --warn-mode           Warn on mode lints: redundant SEP/REP switches\n");
    printf("                        and 16-bit immediates truncated in 8-bit mode\n");
    printf("  --cref                Show symbol cross-reference in listing\n");
    printf("\n");
    printf("Diagnostics and Build Records:\n");
    printf("  --build-json FILE     Write a JSON build record: segments, symbols with\n");
    printf("                        addresses, sizes, diagnostics, input digests and the\n");
    printf("                        effective dialect.  Same shape as linkiigs --map-json.\n");
    printf("  --rosdiag             Emit one machine-readable ROSDIAG: verdict line on\n");
    printf("                        stderr: status, exit code, error/warning counts,\n");
    printf("                        input and output digests, and a hash of the effective\n");
    printf("                        dialect -- so a gate can tell 'the tool changed' from\n");
    printf("                        'someone had an environment variable set'.\n");
    printf("                        Also honours $ROSETTA_DIAG.\n");
    printf("  --ingest-report FILE  Write a JSON manifest recording, per input file, the\n");
    printf("                        detected syntax dialect (MPW IIGS/ORCA compatible),\n");
    printf("                        the evidence scores behind that call, and the\n");
    printf("                        disposition counts.  Also honours $ROSETTA_INGEST_REPORT\n");
    printf("                        when that names a path.\n");
    printf("\n");
    printf("Dependency File Generation:\n");
    printf("  -MD                   Emit Make dependency file (.d)\n");
    printf("  -MF FILE              Override dependency output filename\n");
    printf("  -MT TARGET            Override dependency target name\n");
    printf("\n");
    printf("Strict Mode (for ROM validation):\n");
    printf("  --no-branch-expand    Error on out-of-range branches (don't auto-expand)\n");
    printf("  --ds-words            A size-less DS counts words (MPW IIGS syntax compatible)\n");
    printf("  -w, --nowarn          Do not print warnings (MPW IIGS syntax compatible -w)\n");
    printf("  --mv-long-banks       MVN/MVP operands are addresses (bank = bits 16-23)\n");
    printf("  --strict-symbols      Error (not warn) on unresolved expressions and on\n");
    printf("                        duplicate definitions; both otherwise ship wrong code\n");
    printf("\n");
    printf("Optimization:\n");
    printf("  --relax-branches      Tighten forward-reference BRA/BEQ/BNE/... back to\n");
    printf("                        short form when the target is in range (matches\n");
    printf("                        Merlin/ORCA/MPW encoding).  ON by default.\n");
    printf("  --no-relax-branches   Disable branch relaxation (preserves the older\n");
    printf("                        Rosetta pessimized encoding for backwards\n");
    printf("                        compatibility).\n");
    printf("\n");
}

/*===========================================================================
 * Main
 *===========================================================================*/

/* Ledger ASM-84: write S to the --build-json record as a quoted JSON string.
 * `"` and `\` (Windows paths) are escaped, and so is every byte below 0x20 or
 * at or above 0x7F, as \u00XX: a Mac Roman byte in a name stays valid UTF-8
 * JSON, and the code point equals the original byte. */
static void bj_str(FILE *f, const char *s) {
    fputc('"', f);
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"' || *p == '\\') { fputc('\\', f); fputc(*p, f); }
        else if (*p < 0x20 || *p >= 0x7F) fprintf(f, "\\u%04X", *p);
        else fputc(*p, f);
    }
    fputc('"', f);
}

int main(int argc, char *argv[]) {
    asm_options_t options = {0};
    options.case_sensitive = false;
    options.generate_listing = false;
    options.verbose = false;
    options.max_errors = 100;
    options.start_native = false;
    options.start_long_a = false;
    options.start_long_i = false;
    options.cpu_target = CPU_65816;  /* Default to 65816 for IIgs */
    options.file_type = 0xB3;  /* S16 by default */
    options.relax_branches = true;  /* ASM-FIX-001: on by default (2026-04-23) */
    options.aux_type = 0x0000;
    options.show_stats = false;
    options.optimize = false;

    /* Include path storage */
    const char *include_paths[64];
    int include_count = 0;
    const char *pre_includes[16];
    int pre_include_count = 0;

    static struct option long_options[] = {
        {"output",         required_argument, 0, 'o'},
        {"listing",        required_argument, 0, 'l'},
        {"include",        required_argument, 0, 'I'},
        {"case-sensitive", no_argument,       0, 'c'},
        {"verbose",        no_argument,       0, 'v'},
        {"help",           no_argument,       0, 'h'},
        {"version",        no_argument,       0, 'V'},
        {"cpu",            required_argument, 0, 'C'},
        {"native",         no_argument,       0, 'n'},
        {"longa",          no_argument,       0, 'a'},
        {"longi",          no_argument,       0, 'i'},
        {"filetype",       required_argument, 0, 't'},
        {"auxtype",        required_argument, 0, 'x'},
        {"stats",          no_argument,       0, 'S'},
        {"optimize",       no_argument,       0, 'O'},
        {"no-branch-expand", no_argument,     0, 'B'},
        {"ds-words",         no_argument,     0, 274},
        {"mv-long-banks",    no_argument,     0, 275},
        {"define",         required_argument, 0, 'D'},
        {"debug-file",     required_argument, 0, 259},
        {"cycles",         no_argument,       0, 256},
        {"warn-mode",      no_argument,       0, 257},
        {"strict-symbols", no_argument,      0, 264},
        {"cref",           no_argument,       0, 258},
        {"pre-include",    required_argument, 0, 260},
        {"macro-args",     required_argument, 0, 281},
        {"nowarn",         no_argument,       0, 282},   /* ASM-245: MPW -w */
        {"relax-branches", no_argument,       0, 261},
        {"no-relax-branches", no_argument,    0, 262},
        {"format",            required_argument, 0, 263},
        /* Central registry options. Code270 dispatches by long name; supported
         * consumers are wired below. Registry presence alone is not support. */
        {"dialect-orca",      no_argument,       0, 270},
        {"super-interseg",    no_argument,       0, 270},
        {"wide-reloc",        no_argument,       0, 270},
        {"strict-emit",       no_argument,       0, 270},
        /* E-INGEST: --ingest-report takes a FILE path (the JSON manifest dest).
         * Code 271 wires it into asm_options + the flag registry. */
        {"ingest-report",     required_argument, 0, 271},
        {"rosdiag",           no_argument,       0, 272},
        {"build-json",        required_argument, 0, 273},
        {"tool-emit",         no_argument,       0, 270},
        {"lint",              no_argument,       0, 270},
        /* §5 collision sub-bindings: =orca|mpw, default inherit (DIALECT_THREEWAY §5). */
        {"bind-pipe",         required_argument, 0, 270},
        {"bind-bang",         required_argument, 0, 270},
        {"bind-colon",        required_argument, 0, 270},
        {0, 0, 0, 0}
    };

    /* Registry defaults and environment values, followed by explicit CLI
     * overrides. The manifest records configuration and its source. */
    bool want_rosdiag = false;     /* ledger INT-04 */
    const char *build_json_path = NULL;  /* ledger INT-05 */
    dialect_flags_t dflags;
    bool flag_from_cli[FLAG__COUNT] = {false};
    dialect_flags_init(&dflags);
    dialect_flags_apply_env(&dflags);

    int opt;
    int option_index = 0;

    /* Pre-scan for GCC-style -MD, -MF, -MT flags (multi-char single-dash options
     * that getopt_long can't handle). Remove matched entries from argv. */
    for (int i = 1; i < argc; i++) {
        /* Ledger ASM-245.  MPW Asm `-w`: "Suppress warning messages (same as
         * PRINT NOWARN)" (MPW 3.0 Reference vol. 2 p. 24).  GS.OS/MakeFiles/
         * make.atrom, Make.DOS3.3.FST and GSToolbox/StdFile pass it to AsmIIGS. */
        if (strcmp(argv[i], "-w") == 0) { argv[i] = (char *)"--nowarn"; continue; }
        if (strcmp(argv[i], "-MD") == 0) {
            options.emit_deps = true;
            /* Remove this arg */
            for (int j = i; j < argc - 1; j++) argv[j] = argv[j + 1];
            argc--; i--;
        } else if (strcmp(argv[i], "-MF") == 0 && i + 1 < argc) {
            options.dep_file = argv[i + 1];
            /* Remove both args */
            for (int j = i; j < argc - 2; j++) argv[j] = argv[j + 2];
            argc -= 2; i--;
        } else if (strcmp(argv[i], "-MT") == 0 && i + 1 < argc) {
            options.dep_target = argv[i + 1];
            /* Remove both args */
            for (int j = i; j < argc - 2; j++) argv[j] = argv[j + 2];
            argc -= 2; i--;
        }
    }

    /* Note: getopt.c has built-in permutation support for MSVC - no need for manual permutation here */

    while ((opt = getopt_long(argc, argv, "o:l:I:D:gcvhVC:nait:x:SO", long_options, &option_index)) != -1) {
        switch (opt) {
            case 'o':
                options.output_file = optarg;
                break;
            case 'l':
                options.listing_file = optarg;
                options.generate_listing = true;
                break;
            case 'I':
                if (include_count < 64) {
                    include_paths[include_count++] = optarg;
                }
                break;
            case 'c':
                options.case_sensitive = true;
                break;
            case 'v':
                options.verbose = true;
                break;
            case 'h':
                print_usage(argv[0]);
                return 0;
            case 'V':
                print_version();
                return 0;
            case 'C': {
                /* Parse CPU target */
                cpu_target_t target = lib65816_parse_cpu(optarg);
                if (target == 0) {
                    fprintf(stderr, "Error: Unknown CPU target '%s'\n", optarg);
                    fprintf(stderr, "Valid targets: 6502, 65C02, 65816, EXT32\n");
                    return 1;
                }
                options.cpu_target = target;
                break;
            }
            case 'n':
                options.start_native = true;
                break;
            case 'a':
                options.start_long_a = true;
                break;
            case 'i':
                options.start_long_i = true;
                break;
            case 't':
                options.file_type = (uint16_t)strtol(optarg, NULL, 0);
                break;
            case 'x':
                options.aux_type = (uint32_t)strtol(optarg, NULL, 0);
                break;
            case 'S':
                options.show_stats = true;
                break;
            case 'O':
                options.optimize = true;
                break;
            case 'B':
                options.no_branch_expand = true;
                break;
            case 282:   /* ASM-245 */
                options.print_nowarn = true;
                break;
            case 'D':
                if (options.define_count < 64) {
                    options.defines[options.define_count++] = optarg;
                }
                break;
            case 'g':
                options.emit_debug_info = true;
                break;
            case 256:  /* --cycles */
                options.show_cycles = true;
                break;
            case 264:  /* --strict-symbols */
                options.strict_symbols = true;
                break;
            case 257:  /* --warn-mode */
                options.warn_mode = true;
                break;
            case 258:  /* --cref */
                options.show_cref = true;
                break;
            case 259:  /* --debug-file */
                options.emit_debug_info = true;
                options.debug_info_file = optarg;
                break;
            case 281:
                if (options.macro_args_count >= 64) {
                    fprintf(stderr, "Error: too many --macro-args mappings (max 64)\n");
                    return 1;
                }
                options.macro_args_specs[options.macro_args_count++] = optarg;
                break;
            case 260:  /* --pre-include FILE */
                if (pre_include_count < 16) {
                    pre_includes[pre_include_count++] = optarg;
                }
                break;
            case 261:  /* --relax-branches (ASM-FIX-001) — explicit on */
                options.relax_branches = true;
                break;
            case 262:  /* --no-relax-branches (ASM-FIX-001) — opt out */
                options.relax_branches = false;
                break;
            case 263:  /* --format omf|bin */
                if (!strcmp(optarg, "bin") || !strcmp(optarg, "binary")) {
                    options.output_flat_bin = true;
                } else if (!strcmp(optarg, "omf")) {
                    options.output_flat_bin = false;
                } else {
                    fprintf(stderr, "Error: unknown --format '%s' "
                                    "(expected 'omf' or 'bin')\n", optarg);
                    return 1;
                }
                break;
            case 270: {
                const char *name = long_options[option_index].name;
                if (!dialect_flags_set(&dflags, name, optarg)) {
                    fprintf(stderr, "Error: invalid value '%s' for --%s; expected orca or mpw\n",
                            optarg ? optarg : "", name);
                    return 1;
                }
                /* These advertised overrides have no parser consumer yet. */
                if (strcmp(name, "bind-bang") == 0 || strcmp(name, "bind-colon") == 0) {
                    fprintf(stderr, "Error: --%s is not implemented; no output written\n", name);
                    return 1;
                }
                for (int fi = 0; fi < FLAG__COUNT; fi++) {
                    if (strcmp(name, dialect_flags_table[fi].long_opt) == 0)
                        flag_from_cli[fi] = true;
                }
                break;
            }
            case 274:  /* ASM-112: --ds-words */
                options.ds_words = true;
                break;
            case 275:  /* ASM-113: --mv-long-banks */
                options.mv_long_banks = true;
                break;
            case 272:  /* INT-04: --rosdiag */
                want_rosdiag = true;
                break;

            case 273:  /* INT-05: --build-json FILE */
                build_json_path = optarg;
                break;

            case 271:  /* E-INGEST: --ingest-report FILE */
                options.ingest_report = optarg;
                dialect_flags_set(&dflags, "ingest-report", NULL);
                flag_from_cli[FLAG_INGEST_REPORT] = true;
                break;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }

    /* Ledger INT-02.  ROSETTA_INGEST_REPORT was registered in dialect_flags.h
     * as though it were a boolean gate, but the manifest writer needs a
     * destination path -- so setting the variable produced nothing at all,
     * silently.  Treat the variable as what it has to be to work: the output
     * path.  An explicit --ingest-report still wins, so a build script can
     * override an inherited environment. */
    if (!options.ingest_report) {
        const char *env_ingest = getenv("ROSETTA_INGEST_REPORT");
        if (env_ingest && *env_ingest
            && strcmp(env_ingest, "0") != 0 && strcmp(env_ingest, "1") != 0) {
            options.ingest_report = env_ingest;
            dialect_flags_set(&dflags, "ingest-report", NULL);
        } else if (env_ingest && strcmp(env_ingest, "1") == 0) {
            fprintf(stderr,
                    "Warning: ROSETTA_INGEST_REPORT=1 does nothing -- the ingest "
                    "manifest needs a destination. Set it to a file path, or use "
                    "--ingest-report FILE.\n");
        }
    }

    if (optind >= argc) {
        fprintf(stderr, "Error: No input file specified\n");
        print_usage(argv[0]);
        return 1;
    }

    /* I-FLAGSCAFFOLD: the registry is parsed via env value-gates + the CLI loop.
     * F-FAILLOUD is the FIRST consumer — it reads FLAG_STRICT_EMIT (set by
     * --strict-emit OR a truthy ROSETTA_STRICT_EMIT) to escalate silent-lossy
     * emit paths to located diagnostics + non-zero exit. This is byte-safe: the
     * flagged sites are dead on the 20 owned boot files, so neither OFF nor ON
     * changes emitted bytes (only stderr + exit code). The remaining flags stay
     * unconsumed in Phase 0 (downstream items wire them). */
    options.strict_emit = dflags.flag[FLAG_STRICT_EMIT];
    options.dialect_orca = dflags.flag[FLAG_DIALECT_ORCA];
    bool pipe_shift = dflags.bind_pipe == BIND_ORCA ||
                      (dflags.bind_pipe == BIND_DEFAULT && options.dialect_orca);
    /* Ledger ASM-178: with neither --bind-pipe nor --dialect-orca, `|` follows each source file's own dialect
     * (ORCA/APW shift, MPW IIGS OR); see docs/reference/ASM_DIALECTS.md. */
    options.expr_dialect_auto = !options.dialect_orca;
    /* Ledger ASM-180: --bind-pipe fixes `|` only; the per-file dialect still chooses `++`/`--`. */
    options.pipe_fixed = dflags.bind_pipe != BIND_DEFAULT;
    const char *pipe_from = dflags.bind_pipe != BIND_DEFAULT ? "cli" :
                           options.dialect_orca ?
                           (flag_from_cli[FLAG_DIALECT_ORCA] ? "master-cli" : "master-env") : "default";


    /* C-TOOL: the _TOOL self-numbering toolbox-call statement EMITS code only
     * under its emit gate (--tool-emit / ROSETTA_TOOL_EMIT) OR the --dialect-orca
     * master group. DEFAULT OFF: _TOOL is a new keyword absent from both
     * dialects, so no owned boot file reaches it and the 20-file byte-identity +
     * boot golden 8F4CD989 hold by construction. */
    options.tool_emit = dflags.flag[FLAG_TOOL_EMIT] || dflags.flag[FLAG_DIALECT_ORCA];

    /* F-BYTEID (F-SUPER): emit SUPER ($F7) interseg compaction. DEFAULT OFF.
     * OFF => one cINTERSEG per interseg (byte-identical golden by construction).
     * Gated by --super-interseg only (ledger ASM-187 removed the
     * ROSETTA_SUPER_INTERSEG alias); threaded into the OMF writer via
     * omf_file_write_opts(). */
    options.super_interseg = dflags.flag[FLAG_SUPER_INTERSEG];

    /* F-BYTEID (F-WIDERELOC), ledger ASM-61: a relocation whose offset does not
     * fit the compact record is written as RELOC ($E2) / INTERSEG ($E3).  The
     * off state truncated it (a `dc.l Proc-1` linked 64K high); ledger ASM-184
     * removed it, and asmiigs no longer reads ROSETTA_WIDE_RELOC.  The shared
     * registry row stays for the other tools. */
    options.wide_reloc = true;

    /* Ledger ASM-193: an exceeded CheckSize is always a located error
     * (directives.c); --checksize-fatal and ROSETTA_CHECKSIZE_FATAL are gone. */

    /* L-LONGTAIL: --lint enables the opt-in MLI->GS/OS migration lint pass
     * (flags direct ProDOS block I/O that bypasses the GS/OS FST drivers).
     * DEFAULT OFF and additive — OFF preserves the existing soft MLI warnings
     * and emits no different bytes. */
    options.lint = dflags.flag[FLAG_LINT];

    /* ASM_BRANCH_NARROW (L-RELAX) was an environment override of the relax
     * pass; ledger ASM-184 removed it.  --no-relax-branches is the CLI choice. */

    options.input_file = argv[optind];
    options.include_paths = include_paths;
    options.include_path_count = include_count;
    options.pre_includes = pre_includes;
    options.pre_include_count = pre_include_count;

    /* Generate default output filename if not specified */
    char default_output[1024];
    if (!options.output_file) {
        const char *dot = strrchr(options.input_file, '.');
        if (dot) {
            size_t base_len = dot - options.input_file;
            if (base_len >= sizeof(default_output) - 5) {
                base_len = sizeof(default_output) - 5;
            }
            memcpy(default_output, options.input_file, base_len);
            strcpy(default_output + base_len, ".omf");
        } else {
            snprintf(default_output, sizeof(default_output), "%s.omf", options.input_file);
        }
        options.output_file = default_output;
    }

    char default_debug[1024];
    if (options.emit_debug_info && !options.debug_info_file) {
        const char *dot = strrchr(options.output_file, '.');
        if (dot) {
            size_t base_len = (size_t)(dot - options.output_file);
            if (base_len >= sizeof(default_debug) - 5) {
                base_len = sizeof(default_debug) - 5;
            }
            memcpy(default_debug, options.output_file, base_len);
            strcpy(default_debug + base_len, ".dbg");
        } else {
            snprintf(default_debug, sizeof(default_debug), "%s.dbg", options.output_file);
        }
        options.debug_info_file = default_debug;
    }

    if (options.verbose) {
        print_version();
        printf("Input:  %s\n", options.input_file);
        printf("Output: %s\n", options.output_file);
        if (options.listing_file) {
            printf("Listing: %s\n", options.listing_file);
        }
        if (options.emit_debug_info && options.debug_info_file) {
            printf("Debug: %s\n", options.debug_info_file);
        }
        printf("\n");
    }

    /* Initialize library */
    lib65816_init();

    /* Create assembler context */
    asm_context_t *ctx = asm_create(&options);

    /* Ledger INT-01: render the tool's dialect into the manifest here, where
     * dialect_flags_table is actually defined (this TU owns DIALECT_FLAGS_IMPL).
     * Every registry row is reported with its effective value AND where that
     * value came from, so a build record distinguishes "off because that is the
     * default" from "off because someone set it". */
    if (ctx) {
        char dj[8192];
        char *p = dj;
        size_t cap = sizeof(dj);
        int n = snprintf(p, cap,
            "  \"toolchain_dialect\": {\n"
            "    \"note\": \"effective flag state; 'env' means an environment "
            "variable overrode the built-in default\",\n"
            "    \"flags\": {");
        for (int fi = 0; fi < FLAG__COUNT && n > 0 && (size_t)n < cap; fi++) {
            const dialect_flag_desc_t *row = &dialect_flags_table[fi];
            if (!row->long_opt) continue;
            const char *env = row->env_name ? getenv(row->env_name) : NULL;
            bool from_env = (env && *env);
            bool on = dflags.flag[fi];
            n += snprintf(p + n, cap - (size_t)n,
                          "%s\n      \"%s\": { \"on\": %s, \"from\": \"%s\" }",
                          fi ? "," : "", row->long_opt,
                          on ? "true" : "false", flag_from_cli[fi] ? "cli" : from_env ? "env" : "default");
        }
        if (n > 0 && (size_t)n < cap)
            n += snprintf(p + n, cap - (size_t)n,
                "\n    },\n    \"bindings\": {\n"
                "      \"pipe\": { \"effective\": \"%s\", \"from\": \"%s\", \"override_consumed\": true },\n"
                "      \"plus_minus_pairs\": { \"effective\": \"%s\" },\n"
                "      \"bang\": { \"override_consumed\": false },\n"
                "      \"colon\": { \"override_consumed\": false }\n"
                "    },\n    \"other_env\": {",
                (options.expr_dialect_auto && !options.pipe_fixed) ? "per_file" : pipe_shift ? "orca_shift" : "mpw_or",
                (options.expr_dialect_auto && !options.pipe_fixed) ? "source" : pipe_from,
                /* ASM-180: `++`/`--` -- MPW OR/XOR, or ORCA/APW signs */
                options.expr_dialect_auto ? "per_file" : options.dialect_orca ? "orca_signs" : "mpw_or_xor");
        /* Ledger LNK-67: ROSETTA_EVAL_EXPR, the last variable listed here, is
         * gone; the key stays, empty, so the record's shape does not change. */
        if (n > 0 && (size_t)n < cap)
            snprintf(p + n, cap - (size_t)n, "    }\n  },\n");
        asm_set_dialect_json(ctx, dj);
    }
    if (!ctx) {
        fprintf(stderr, "Error: Failed to create assembler context\n");
        lib65816_cleanup();
        return 1;
    }

    /* Assemble */
    expr_pipe_binding_t previous_pipe = expr_set_pipe_binding(
        pipe_shift ? EXPR_PIPE_SHIFT : EXPR_PIPE_OR);
    bool previous_orca_ops = expr_set_orca_ops(options.dialect_orca);   /* ASM-180 */
    int result = asm_assemble(ctx);
    expr_set_orca_ops(previous_orca_ops);
    expr_set_pipe_binding(previous_pipe);

    /* Report results */
    int errors = asm_get_error_count(ctx);
    int warnings = asm_get_warning_count(ctx);

    if (errors > 0 || warnings > 0 || options.verbose) {
        printf("\n");
        printf("Assembly %s: %d error(s), %d warning(s)\n",
               result == 0 ? "complete" : "failed",
               errors, warnings);
    }

    /* Print peephole stats if optimizer was enabled */
    if (options.optimize && peephole_get_count() > 0) {
        printf("Peephole optimizer: %d optimization(s) applied\n",
               peephole_get_count());
    }

    /* Sprint 3.3: Show output file statistics */
    if (result == 0 && options.show_stats) {
        omf_file_t *omf = omf_file_read(options.output_file);
        if (omf) {
            printf("\nOutput Statistics:\n");
            printf("  Segments:      %zu\n", omf->segment_count);

            /* Calculate totals */
            size_t total_bytes = 0;
            size_t total_relocs = 0;
            size_t total_symbols = 0;
            for (size_t i = 0; i < omf->segment_count; i++) {
                omf_segment_t *seg = &omf->segments[i];
                total_bytes += seg->byte_count;
                total_relocs += seg->reloc_count + seg->interseg_count;
                total_symbols += seg->symbol_count;
            }
            printf("  Code/Data:     %zu bytes\n", total_bytes);
            printf("  Relocations:   %zu\n", total_relocs);
            printf("  Symbols:       %zu\n", total_symbols);
            printf("  Output:        %s\n", options.output_file);

            omf_file_free(omf);
        }
    }

    /* Ledger INT-01/INT-04/INT-05: fold the effective dialect ONCE, so the
     * build record and the verdict line cannot disagree about the ambient
     * state a run happened in.  Folds each registry row's value AND whether an
     * environment variable supplied it, plus the non-registry variables that
     * used to be read outside the registry (ledger ASM-190 removed
     * ROSETTA_ATLOCAL_RELOC and ASM_EXPR_STRICT, LNK-67 ROSETTA_EVAL_EXPR). */
    unsigned long long dialect_hash = ROSDIAG_FNV64_BASIS;
    {
        for (int fi = 0; fi < FLAG__COUNT; fi++) {
            const dialect_flag_desc_t *row = &dialect_flags_table[fi];
            const char *env = row->env_name ? getenv(row->env_name) : NULL;
            dialect_hash = rosdiag_fold_str(dialect_hash,
                                            row->long_opt ? row->long_opt : "?");
            dialect_hash = rosdiag_fold(dialect_hash, &dflags.flag[fi],
                                        sizeof(dflags.flag[fi]));
            dialect_hash = rosdiag_fold_str(dialect_hash, env ? env : "");
        }
        dialect_hash = rosdiag_fold(dialect_hash, &dflags.bind_pipe,
                                    sizeof(dflags.bind_pipe));
        dialect_hash = rosdiag_fold(dialect_hash, &dflags.bind_bang,
                                    sizeof(dflags.bind_bang));
        dialect_hash = rosdiag_fold(dialect_hash, &dflags.bind_colon,
                                    sizeof(dflags.bind_colon));
    }

    /* Ledger INT-05: a structured record of the BUILD, not just of dialect
     * detection.  Before this, the tool at the centre of the loop emitted a
     * text listing, a text `.debug_info` sidecar (which `--debug-file x.json`
     * writes in text format regardless of extension -- DOC-06), and one JSON
     * file describing only source-dialect detection.  There was no
     * machine-readable answer to "what was assembled, at what addresses, with
     * what result", while linkiigs next door has had --map-json all along.
     *
     * The schema deliberately mirrors linkiigs --map-json (segments[], symbols[]
     * with the same key names and 0x-prefixed addresses) so one parser reads
     * both stages.  Segments and symbols are read back out of the emitted OMF
     * rather than from assembler internals: that way the record describes the
     * artifact that actually exists on disk, which is the thing a consumer
     * cares about, and it cannot drift from it. */
    if (build_json_path) {
        FILE *bj = fopen(build_json_path, "wb");
        if (!bj) {
            fprintf(stderr, "Warning: cannot write build record: %s\n",
                    build_json_path);
        } else {
            unsigned long long ih = ROSDIAG_FNV64_BASIS;
            int nin = 0;
            fprintf(bj, "{\n");
            fprintf(bj, "  \"schema\": \"rosetta-build-record-v1\",\n");
            fprintf(bj, "  \"assembler\": \"AsmIIgs v%s\",\n", ASMIIGS_VERSION_STRING);
            fprintf(bj, "  \"output\": ");
            bj_str(bj, options.output_file);
            fprintf(bj, ",\n");
            fprintf(bj, "  \"cpu_target\": \"%s\",\n",
                    lib65816_cpu_name(options.cpu_target));
            fprintf(bj, "  \"status\": \"%s\",\n",
                    result != 0 ? "FAILED" : (errors > 0 ? "ERRORS"
                                : (warnings > 0 ? "WARNINGS" : "OK")));
            fprintf(bj, "  \"diagnostics\": { \"errors\": %d, \"warnings\": %d },\n",
                    errors, warnings);

            fprintf(bj, "  \"inputs\": [\n");
            for (int ai = optind; ai < argc; ai++) {
                long sz = -1;
                unsigned long long fh = rosdiag_fold_file(ROSDIAG_FNV64_BASIS,
                                                          argv[ai], &sz);
                ih = rosdiag_fold_file(ih, argv[ai], NULL);
                fprintf(bj, "    {\"file\": ");
                bj_str(bj, argv[ai]);
                fprintf(bj, ", \"bytes\": %ld, \"fnv1a64\": \"%016llX\"}%s\n",
                        sz, fh, (ai + 1 < argc) ? "," : "");
                nin++;
            }
            fprintf(bj, "  ],\n");

            /* Read the artifact back: the record describes what exists. */
            omf_file_t *bomf = options.output_file
                             ? omf_file_read(options.output_file) : NULL;
            if (!bomf) {
                /* Not a silent empty array: no artifact is a different fact
                 * from an artifact with no segments (cf. INT-04 rule 2). */
                fprintf(bj, "  \"segments\": null,\n");
                fprintf(bj, "  \"symbols\": null,\n");
                fprintf(bj, "  \"artifact_read\": false,\n");
            } else {
                fprintf(bj, "  \"segments\": [\n");
                for (size_t si = 0; si < bomf->segment_count; si++) {
                    const omf_segment_t *sg = &bomf->segments[si];
                    fprintf(bj, "    {\"name\": ");
                    bj_str(bj, sg->seg_name);
                    fprintf(bj, ", \"number\": %u, "
                                "\"org\": \"0x%08X\", \"size\": %u, "
                                "\"kind\": \"0x%04X\", \"relocs\": %zu, "
                                "\"symbols\": %zu}%s\n",
                            (unsigned)sg->seg_num,
                            sg->org, sg->byte_count, sg->kind,
                            sg->reloc_count + sg->interseg_count,
                            sg->symbol_count,
                            (si + 1 < bomf->segment_count) ? "," : "");
                }
                fprintf(bj, "  ],\n");

                fprintf(bj, "  \"symbols\": [\n");
                {
                    int first = 1;
                    for (size_t si = 0; si < bomf->segment_count; si++) {
                        const omf_segment_t *sg = &bomf->segments[si];
                        for (size_t yi = 0; yi < sg->symbol_count; yi++) {
                            const omf_symbol_t *sy = &sg->symbols[yi];
                            fprintf(bj, "%s    {\"name\": ", first ? "" : ",\n");
                            bj_str(bj, sy->name);
                            fprintf(bj, ", \"value\": \"0x%08X\", \"type\": \"%s\", "
                                        "\"segment\": ",
                                    sy->value, sy->exported ? "export" : "local");
                            bj_str(bj, sg->seg_name);
                            fprintf(bj, "}");
                            first = 0;
                        }
                    }
                    fprintf(bj, "%s  ],\n", first ? "" : "\n");
                }
                fprintf(bj, "  \"artifact_read\": true,\n");
                omf_file_free(bomf);
            }

            fprintf(bj, "  \"input_count\": %d,\n", nin);
            fprintf(bj, "  \"input_hash\": \"%016llX\",\n", ih);
            /* The dialect fragment INT-01 renders, so a build record and an
             * ingest manifest agree about the ambient state they were made in. */
            fprintf(bj, "  \"dialect\": \"%016llX\",\n", dialect_hash);
            fprintf(bj, "  \"dialect_note\": \"FNV-1a-64 over the effective dialect "
                        "state; --ingest-report gives the per-flag breakdown\",\n");
            fprintf(bj, "  \"rc\": %d\n", result);
            fprintf(bj, "}\n");
            fclose(bj);
        }
    }

    /* Ledger INT-04: one machine-readable verdict per run.
     *
     * `dialect=` is the load-bearing field.  It folds the effective state of
     * every dialect_flags row -- value AND whether an environment variable
     * overrode the default -- into one token, so two runs that disagree on it
     * did NOT have the same assembler behaviour whatever their source said.
     * That is what lets a byte-diff gate distinguish a real regression from an
     * inherited environment (the failure mode ledger INT-01 describes). */
    if (rosdiag_enabled(want_rosdiag)) {
        rosdiag_t d;
        memset(&d, 0, sizeof(d));
        d.tool = "asmiigs";
        d.version = ASMIIGS_VERSION_STRING;
        d.rc = result;
        d.have_counts = true;
        d.errors = errors;
        d.warnings = warnings;
        d.output_path = options.output_file;

        d.dialect_hash = dialect_hash;
        d.have_dialect = true;

        unsigned long long ih = ROSDIAG_FNV64_BASIS;
        int nin = 0;
        bool all_read = true;
        for (int ai = optind; ai < argc; ai++) {
            long sz = -1;
            ih = rosdiag_fold_file(ih, argv[ai], &sz);
            if (sz < 0) all_read = false;
            nin++;
        }
        d.input_count = nin;
        d.input_hash = ih;
        d.have_input_hash = all_read && nin > 0;

        rosdiag_emit(&d);
    }

    asm_free(ctx);
    lib65816_cleanup();

    /* `asm_assemble()` returns -1 on failure, and a negative value from main()
     * is implementation-defined -- it reached the shell as 127.  Normalise so a
     * caller can test the exit code rather than guess it. Same correction as
     * deasmiigs (ledger DSM-03). */
    return result == 0 ? 0 : 1;
}
