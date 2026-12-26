/**
 * @file main.c
 * @brief DeAsmIIgs entry point and CLI handling
 *
 * DeAsmIIgs - 65816 Disassembler/Decompiler for Apple IIgs
 * Part of the Project Rosetta Toolchain v2.0.0
 */

/* Feature test macros for getopt_long on POSIX */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "deasmiigs.h"
#include "platform_compat.h"
#include "rosetta_version.h"
#include "rosetta_build_commit.h"   /* ROS-3: --version names the commit */
#include "lib65816_omf.h"
#include "validate.h"
#include "inspect.h"
#include "compare.h"
#include "ai_assist.h"
#include "ir.h"
#include "prodos8.h"
#include "export_analysis.h"
#include "pcode_format.h"
#include "pcode_analysis.h"
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include "getopt_compat.h"

/*===========================================================================
 * Usage and Help
 *===========================================================================*/

/* Ledger DSM-16.  `--load` and `--entry` used `(uint32_t)strtol(optarg, NULL, 0)`
 * with the end pointer discarded and errno unchecked.  Every one of these was
 * accepted silently and produced a disassembly at the wrong address:
 *
 *     --load $2000        -> 0            ($ is the ORCA/Merlin hex sigil, and
 *                                          the natural spelling for this domain)
 *     --load notanumber   -> 0
 *     --load 2000junk     -> 2000, tail ignored
 *     --load 0xFFFFFFFF   -> LONG_MAX, saturated by strtol, then truncated
 *     --load -1           -> 0xFFFFFFFF after the cast
 *
 * A load address of 0 is not obviously wrong to a reader -- plenty of images do
 * load at 0 -- so the failure surfaced as a disassembly full of wrong operands
 * rather than as an error.  The 65816 address space is 24 bits; anything above
 * $FFFFFF cannot be a load address on this machine.
 *
 * Accepts: decimal, `0x`/`0X` hex, `$` hex (ORCA/Merlin), `%` binary, and a
 * leading `0` for octal via strtoul's base-0 rule.  Rejects: an empty value,
 * trailing text, an out-of-range magnitude, and anything above $FFFFFF.
 */
static bool parse_addr_arg(const char *text, const char *flag, uint32_t *out) {
    if (!text || !*text) {
        fprintf(stderr, "Error: %s requires an address\n", flag);
        return false;
    }

    const char *p = text;
    int base = 0;                       /* let strtoul infer 0x / leading-0 */
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '$') { p++; base = 16; }
    else if (*p == '%') { p++; base = 2; }

    if (!*p) {
        fprintf(stderr, "Error: %s: '%s' has no digits\n", flag, text);
        return false;
    }
    /* strtoul accepts a leading '-' and wraps it; an address is never negative. */
    if (*p == '-' || *p == '+') {
        fprintf(stderr, "Error: %s: '%s' is not an unsigned address\n", flag, text);
        return false;
    }

    errno = 0;
    char *endp = NULL;
    unsigned long v = strtoul(p, &endp, base);

    if (endp == p) {
        fprintf(stderr, "Error: %s: '%s' is not a number\n", flag, text);
        return false;
    }
    while (*endp == ' ' || *endp == '\t') endp++;
    if (*endp) {
        fprintf(stderr, "Error: %s: trailing text '%s' in '%s'\n",
                flag, endp, text);
        return false;
    }
    if (errno == ERANGE || v > 0xFFFFFFUL) {
        fprintf(stderr,
                "Error: %s: '%s' is outside the 65816 address space "
                "($000000-$FFFFFF)\n", flag, text);
        return false;
    }

    *out = (uint32_t)v;
    return true;
}

static void print_version(void) {
    printf("DeAsmIIgs %s - 65816 Disassembler\n", DEASMIIGS_VERSION_STRING);
    printf("Part of Project Rosetta Toolchain v%s\n", ROSETTA_VERSION_STRING);
    printf("lib65816 v%s\n", lib65816_version());
    printf("commit %s\n", ROSETTA_GIT_COMMIT);
    printf("\n");
    printf("Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>\n");
}

static void print_usage(const char *progname) {
    printf("Usage: %s [options] input\n", progname);
    printf("\n");
    printf("Options:\n");
    printf("  -o, --output FILE     Output assembly file (default: stdout)\n");
    printf("  -s, --symbols FILE    Load external symbol file\n");
    printf("  -b, --bytes           Show hex bytes in output\n");
    printf("  -a, --addresses       Show addresses in output\n");
    printf("  -u, --uppercase       Use uppercase mnemonics\n");
    printf("  -v, --verbose         Verbose output (alias for --annotated)\n");
    printf("  -h, --help            Show this help message\n");
    printf("  -V, --version         Show version information\n");
    printf("\n");
    printf("Output Verbosity:\n");
    printf("  --raw                 Minimal output: mechanical disassembly only\n");
    printf("  --clean               Clean output: useful comments only, no analysis noise\n");
    printf("  --annotated           Full output: all analysis annotations\n");
    printf("  --verbosity LEVEL     Set verbosity: 0=raw, 1=basic, 2=normal, 3=annotated\n");
    printf("  --pseudocode          Generate C-like pseudocode comments\n");
    printf("  --structs FILE        Load structure definitions from file\n");
    printf("  --project FILE        Load/create project file for annotations\n");
    printf("\n");
    printf("Analysis Options:\n");
    printf("  --trace               Trace code flow for better analysis\n");
    printf("  --auto-symbols        Auto-generate labels for targets\n");
    printf("  --detect-data         Attempt to detect data regions\n");
    printf("  --coverage FILE       Seed tracing from an execution-coverage bitmap\n");
    printf("                        (A2COV1 raw / A2COV2 bound; unreadable or\n");
    printf("                        unparseable evidence is an error)\n");
    printf("  --coverage-optional   Warn and continue without --coverage evidence\n");
    printf("                        that cannot be read or parsed\n");
    printf("  --coverage-plan FILE  Export a source-bound runtime coverage plan and exit\n");
    printf("  --runtime-segments S  Plan bases: INDEX@HEX,... (raw=0; OMF physical 1-based)\n");
    printf("                        (gssquared A2GSPU_COVERAGE_OUT). Bytes the real\n");
    printf("                        CPU executed are code by observation.\n");
    printf("\n");
    printf("Input Format Options:\n");
    printf("  --format FORMAT       Input format: auto, omf, binary, pascal/pcode\n");
    printf("  --force-pascal        Force p-code mode (non-standard codefiles, e.g., ASCII.KRN)\n");
    printf("  --pcode-project FILE  Load p-code project file (.dproj) for annotations\n");
    printf("  --load ADDR           Load address for binary input\n");
    printf("  --entry ADDR          Entry point for analysis\n");
    printf("\n");
    printf("CPU Target Options:\n");
    printf("  --cpu TYPE            Target CPU: 6502, 65C02, 65816, ext32\n");
    printf("  --native              Assume native mode at entry\n");
    printf("  --longa               Assume 16-bit accumulator\n");
    printf("  --longi               Assume 16-bit index registers\n");
    printf("  --emulation           Enter an OMF object in emulation (8/8); without\n");
    printf("                        any width flag the entry width is chosen from\n");
    printf("                        the object's relocation records\n");
    printf("\n");
    printf("Export Options:\n");
    printf("  --stats               Show input file statistics\n");
    printf("  --xref-json FILE      Export cross-references to JSON file\n");
    printf("  --xref-html FILE      Export cross-references to HTML file\n");
    printf("\n");
    printf("Validation:\n");
    printf("  --validate            Round-trip validation: disassemble, reassemble, compare\n");
    printf("                        Default: require exact byte-for-byte match\n");
    printf("  --validate-keep       Keep intermediate files after validation\n");
    printf("  --validate-exact      Require exact byte match (default since AUDIT D-6)\n");
    printf("  --validate-size-only  Allow size-only pass when content differs (lenient)\n");
    printf("  --validate-json       Output validation result as JSON\n");
    printf("\n");
    printf("OMF Inspection:\n");
    printf("  --inspect             Inspect OMF file structure (no disassembly)\n");
    printf("  --inspect-segments    Show detailed segment information\n");
    printf("  --inspect-relocs      Show relocation records\n");
    printf("  --inspect-symbols     Show symbol table\n");
    printf("  --inspect-hex         Show hex dump of segment data\n");
    printf("  --inspect-all         Show all inspection details\n");
    printf("  --inspect-json        Output inspection as JSON\n");
    printf("\n");
    printf("File Comparison:\n");
    printf("  --compare FILE        Compare input OMF to FILE\n");
    printf("  --compare-hex         Show hex dump of differences\n");
    printf("  --compare-json        Output comparison as JSON\n");
    printf("  --diff-asm FILE       Diff input assembly against FILE\n");
    printf("  --diff-ignore-comments  Ignore comment differences in ASM diff\n");
    printf("  --diff-ignore-whitespace  Ignore whitespace in ASM diff\n");
    printf("\n");
    printf("AI-Assisted Analysis:\n");
    printf("  --ai-name             Enable AI function naming (requires Ollama)\n");
    printf("  --ai-describe         Enable AI function descriptions\n");
    printf("  --ai-model MODEL      Set LLM model (default: codellama:7b)\n");
    printf("  --ai-host URL         Set Ollama server URL (default: localhost:11434)\n");
    printf("  --ai-verbose          Show AI progress messages\n");
    printf("\n");
    printf("Intermediate Representation:\n");
    printf("  --ir                  Output IR instead of assembly\n");
    printf("  --ir-json             Output IR in JSON format\n");
    printf("\n");
    printf("Apple II / ProDOS 8 Support:\n");
    printf("  --prodos8             Enable ProDOS 8 annotations\n");
    printf("  --dos33               Enable DOS 3.3 annotations\n");
    printf("  --apple2-rom          Enable Apple II ROM symbol lookup\n");
    printf("  --6502-strict         Treat CPU-incompatible opcodes as data\n");
    printf("  --export-symbols FILE Export auto-generated symbols to JSON\n");
    printf("  --export-analysis FILE Export complete analysis to JSON\n");
    printf("  --equates             Emit EQU block and substitute equate names\n");
    printf("  --quality-report      Show source recovery quality metrics\n");
    printf("  --inline-string ADDR[:TERM]  Register inline string subroutine\n");
    printf("                        (JSR ADDR followed by string data until TERM byte)\n");
    printf("  --auto-inline-strings Auto-detect inline string subroutines\n");
    printf("  --bload-report        Emit DOS file operations summary (BLOAD/BSAVE/BRUN)\n");
    printf("  --memory-xref ADDR:SIZE[:NAME]  Cross-reference a memory range\n");
    printf("                        (e.g., --memory-xref 0x9900:192:CON@)\n");
    printf("\n");
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(int argc, char *argv[]) {
    disasm_options_t options = {0};
    options.verbose = false;
    options.show_bytes = false;
    options.show_addresses = false;
    options.uppercase = false;
    options.trace_flow = true;      /* Enable analysis pipeline by default */
    options.auto_symbols = true;
    options.detect_data = false;
    options.input_format = DISASM_INPUT_AUTO;
    options.load_address = 0x0000;
    options.entry_point = 0x0000;
    options.start_native = false;
    options.start_long_a = false;
    options.start_long_i = false;
    options.cpu_target = CPU_65816;  /* Default to 65816 */
    options.show_stats = false;
    options.verbosity_level = 2;     /* Default: NORMAL (Sprint 6.1) */
    options.show_pseudocode = false; /* Default: no pseudocode (Sprint 6.2) */
    options.struct_file = NULL;      /* Default: no custom structs (Sprint 6.3) */
    options.show_struct_access = true; /* Default: show struct annotations */
    options.project_file = NULL;     /* Default: no project file (Sprint 6.4) */

    /* Sprint 7.1: Validation mode */
    bool validate_mode = false;
    bool validate_keep = false;
    bool validate_exact = true;
    bool validate_json = false;

    /* Sprint 7.2: Inspection mode */
    bool inspect_mode = false;
    inspect_options_t inspect_opts = INSPECT_OPTIONS_DEFAULT;

    /* Sprint 7.3: Comparison mode */
    const char *compare_file = NULL;
    cmp_options_t cmp_opts = CMP_OPTIONS_DEFAULT;
    const char *diff_asm_file = NULL;
    cmp_asm_options_t asm_opts = CMP_ASM_OPTIONS_DEFAULT;

    /* Sprint 8.1: AI-assisted analysis */
    ai_config_t ai_config;
    ai_default_config(&ai_config);
    bool ai_name_mode = false;
    bool ai_describe_mode = false;

    /* Sprint 8.2: IR output mode */
    bool ir_mode = false;
    bool ir_json = false;

    /* Sprint 8.3: ProDOS 8 / Apple II mode */
    bool prodos8_mode = false;
    bool dos33_mode = false;
    bool apple2_rom_mode = false;
    bool strict_6502_mode = false;
    const char *export_symbols_file = NULL;
    const char *export_analysis_file = NULL;

    /* Iteration 33: P-code analysis */
    const char *pcode_project_file = NULL;
    bool force_pascal = false;

    static struct option long_options[] = {
        {"cpu",          required_argument, 0, 'C'},
        {"output",       required_argument, 0, 'o'},
        {"symbols",      required_argument, 0, 's'},
        {"bytes",        no_argument,       0, 'b'},
        {"addresses",    no_argument,       0, 'a'},
        {"uppercase",    no_argument,       0, 'u'},
        {"verbose",      no_argument,       0, 'v'},
        {"help",         no_argument,       0, 'h'},
        {"version",      no_argument,       0, 'V'},
        {"trace",        no_argument,       0, 't'},
        {"auto-symbols", no_argument,       0, 'y'},
        {"detect-data",  no_argument,       0, 'd'},
        {"format",       required_argument, 0, 'f'},
        {"load",         required_argument, 0, 'l'},
        {"entry",        required_argument, 0, 'e'},
        {"native",       no_argument,       0, 'n'},
        {"longa",        no_argument,       0, 'A'},
        {"longi",        no_argument,       0, 'I'},
        {"stats",        no_argument,       0, 'S'},
        {"xref-json",    required_argument, 0, 'X'},
        {"xref-html",    required_argument, 0, 'H'},
        /* Sprint 6.1: Verbosity options */
        {"raw",          no_argument,       0, 'R'},
        {"annotated",    no_argument,       0, 'N'},
        {"verbosity",    required_argument, 0, 'L'},
        /* Sprint 6.2: Pseudocode option */
        {"pseudocode",   no_argument,       0, 'P'},
        /* Sprint 6.3: Structure option */
        {"structs",      required_argument, 0, 'T'},
        /* Sprint 6.4: Project file option */
        {"project",      required_argument, 0, 'J'},
        /* Execution-coverage bitmap from a gssquared run (A2GSPU_COVERAGE) */
        {"coverage",     required_argument, 0, 290},
        {"coverage-plan",required_argument, 0, 291},
        {"runtime-segments",required_argument, 0, 292},
        {"coverage-optional",no_argument,     0, 293},
        {"emulation",    no_argument,       0, 294},   /* DSM-107 */
        /* Sprint 7.1: Validation options */
        {"validate",           no_argument, 0, 'W'},
        {"validate-keep",      no_argument, 0, 'K'},
        {"validate-exact",     no_argument, 0, 'E'},
        /* AUDIT D-6 (2026-04): size-only lenient mode is now opt-in. */
        {"validate-size-only", no_argument, 0, 1100},
        {"validate-json",      no_argument, 0, 'Q'},
        /* Sprint 7.2: Inspection options */
        {"inspect",          no_argument,       0, 1001},
        {"inspect-segments", no_argument,       0, 1002},
        {"inspect-relocs",   no_argument,       0, 1003},
        {"inspect-symbols",  no_argument,       0, 1004},
        {"inspect-hex",      no_argument,       0, 1005},
        {"inspect-all",      no_argument,       0, 1006},
        {"inspect-json",     no_argument,       0, 1007},
        /* Sprint 7.3: Comparison options */
        {"compare",              required_argument, 0, 1010},
        {"compare-hex",          no_argument,       0, 1011},
        {"compare-json",         no_argument,       0, 1012},
        {"diff-asm",             required_argument, 0, 1013},
        {"diff-ignore-comments", no_argument,       0, 1014},
        {"diff-ignore-whitespace", no_argument,     0, 1015},
        /* Sprint 8.1: AI options */
        {"ai-name",              no_argument,       0, 1020},
        {"ai-describe",          no_argument,       0, 1021},
        {"ai-model",             required_argument, 0, 1022},
        {"ai-host",              required_argument, 0, 1023},
        {"ai-verbose",           no_argument,       0, 1024},
        /* Sprint 8.2: IR options */
        {"ir",                   no_argument,       0, 1030},
        {"ir-json",              no_argument,       0, 1031},
        /* Sprint 8.3: ProDOS 8 / Apple II options */
        {"prodos8",              no_argument,       0, 1040},
        {"dos33",                no_argument,       0, 1041},
        {"apple2-rom",           no_argument,       0, 1042},
        {"6502-strict",          no_argument,       0, 1043},
        {"export-symbols",       required_argument, 0, 1044},
        /* Clean output mode */
        {"clean",                no_argument,       0, 1050},
        /* Equate emission */
        {"equates",              no_argument,       0, 1051},
        /* Quality metrics report */
        {"quality-report",       no_argument,       0, 1052},
        /* Analysis export */
        {"export-analysis",      required_argument, 0, 1060},
        /* iteration 26: Inline string subroutine registry */
        {"inline-string",        required_argument, 0, 1070},
        {"auto-inline-strings",  no_argument,       0, 1071},
        /* iteration 26: BLOAD cross-reference */
        {"bload-report",         no_argument,       0, 1080},
        {"memory-xref",          required_argument, 0, 1081},
        /* Iteration 33: P-code analysis project file */
        {"pcode-project",        required_argument, 0, 1090},
        {"force-pascal",         no_argument,       0, 1091},
        /* Ledger DSM-09.  `output.c` implements five alternate whole-program
         * emitters -- JSON, listing, DOT, markdown and HTML -- and `disasm.c`
         * dispatches on `options.output_format` to reach them.  Nothing ever
         * ASSIGNED that field: it kept its default in every run, so all five
         * were unreachable from the CLI while CLAUDE.md described the module
         * as "Multi-format output (ASM with equates, JSON, DOT, HTML)". */
        {"output-format",        required_argument, 0, 1095},
        {0, 0, 0, 0}
    };

    int opt;
    int option_index = 0;

    while ((opt = getopt_long(argc, argv, "o:s:bauvhVtydf:l:e:nAIC:SX:H:RNL:PT:J:WKEQ", long_options, &option_index)) != -1) {
        switch (opt) {
            case 'o':
                options.output_file = optarg;
                break;
            case 's':
                options.symbol_file = optarg;
                break;
            case 'b':
                options.show_bytes = true;
                break;
            case 'a':
                options.show_addresses = true;
                break;
            case 'u':
                options.uppercase = true;
                break;
            case 'v':
                options.verbose = true;
                options.verbosity_level = 3;  /* --verbose implies ANNOTATED */
                break;
            case 'R':  /* --raw */
                options.verbosity_level = 0;  /* VERBOSITY_RAW */
                break;
            case 'N':  /* --annotated */
                options.verbosity_level = 3;  /* VERBOSITY_ANNOTATED */
                break;
            case 'L':  /* --verbosity */
                {
                    int level = atoi(optarg);
                    if (level < 0 || level > 3) {
                        fprintf(stderr, "Error: Verbosity level must be 0-3\n");
                        return 1;
                    }
                    options.verbosity_level = level;
                }
                break;
            case 'P':  /* --pseudocode */
                options.show_pseudocode = true;
                break;
            case 'T':  /* --structs */
                options.struct_file = optarg;
                break;
            case 'J':  /* --project */
                options.project_file = optarg;
                break;
            case 290:  /* --coverage FILE (gssquared A2GSPU_COVERAGE bitmap) */
                options.coverage_file = optarg;
                break;
            case 291: options.coverage_plan_file = optarg; break;
            case 292: options.coverage_runtime_segments = optarg; break;
            case 293: options.coverage_optional = true; break;  /* LOOPA-14 */
            case 294: options.force_emulation = true; break;    /* DSM-107 */
            case 'h':
                print_usage(argv[0]);
                return 0;
            case 'V':
                print_version();
                return 0;
            case 't':
                options.trace_flow = true;
                break;
            case 'y':
                options.auto_symbols = true;
                break;
            case 'd':
                options.detect_data = true;
                break;
            case 'f':
                if (strcmp(optarg, "auto") == 0) {
                    options.input_format = DISASM_INPUT_AUTO;
                } else if (strcmp(optarg, "omf") == 0) {
                    options.input_format = DISASM_INPUT_OMF;
                } else if (strcmp(optarg, "binary") == 0) {
                    options.input_format = DISASM_INPUT_BINARY;
                } else if (strcmp(optarg, "pascal") == 0 || strcmp(optarg, "pcode") == 0) {
                    options.input_format = DISASM_INPUT_UCSD_PASCAL;
                } else {
                    fprintf(stderr, "Error: Unknown input format '%s'\n", optarg);
                    return 1;
                }
                break;
            case 'l':
                if (!parse_addr_arg(optarg, "--load", &options.load_address)) {
                    return 1;
                }
                break;
            case 'e':
                if (!parse_addr_arg(optarg, "--entry", &options.entry_point)) {
                    return 1;
                }
                break;
            case 'n':
                options.start_native = true;
                break;
            case 'A':
                options.start_long_a = true;
                break;
            case 'I':
                options.start_long_i = true;
                break;
            case 'C': {
                /* Parse CPU target */
                cpu_target_t target = lib65816_parse_cpu(optarg);
                if (target != 0) {
                    options.cpu_target = target;
                } else {
                    fprintf(stderr, "Error: Unknown CPU target '%s'\n", optarg);
                    fprintf(stderr, "Valid targets: 6502, 65C02, 65816\n");
                    return 1;
                }
                break;
            }
            case 'S':
                options.show_stats = true;
                break;
            case 'X':
                options.xref_json_file = optarg;
                break;
            case 'H':
                options.xref_html_file = optarg;
                break;
            case 'W':  /* --validate */
                validate_mode = true;
                break;
            case 'K':  /* --validate-keep */
                validate_keep = true;
                break;
            case 'E':  /* --validate-exact (kept for backwards compat; now the default) */
                validate_exact = true;
                break;
            case 1100:  /* --validate-size-only (AUDIT D-6: opt-in lenient) */
                validate_exact = false;
                break;
            case 'Q':  /* --validate-json */
                validate_json = true;
                break;
            /* Sprint 7.2: Inspection options */
            case 1001:  /* --inspect */
                inspect_mode = true;
                break;
            case 1002:  /* --inspect-segments */
                inspect_mode = true;
                inspect_opts.show_segments = true;
                break;
            case 1003:  /* --inspect-relocs */
                inspect_mode = true;
                inspect_opts.show_relocations = true;
                break;
            case 1004:  /* --inspect-symbols */
                inspect_mode = true;
                inspect_opts.show_symbols = true;
                break;
            case 1005:  /* --inspect-hex */
                inspect_mode = true;
                inspect_opts.show_hex = true;
                break;
            case 1006:  /* --inspect-all */
                inspect_mode = true;
                inspect_opts.show_segments = true;
                inspect_opts.show_relocations = true;
                inspect_opts.show_symbols = true;
                inspect_opts.show_hex = true;
                break;
            case 1007:  /* --inspect-json */
                inspect_mode = true;
                inspect_opts.json_output = true;
                break;
            /* Sprint 7.3: Comparison options */
            case 1010:  /* --compare */
                compare_file = optarg;
                break;
            case 1011:  /* --compare-hex */
                cmp_opts.show_hex = true;
                break;
            case 1012:  /* --compare-json */
                cmp_opts.json_output = true;
                break;
            case 1013:  /* --diff-asm */
                diff_asm_file = optarg;
                break;
            case 1014:  /* --diff-ignore-comments */
                asm_opts.ignore_comments = true;
                break;
            case 1015:  /* --diff-ignore-whitespace */
                asm_opts.ignore_whitespace = true;
                break;
            /* Sprint 8.1: AI options */
            case 1020:  /* --ai-name */
                ai_name_mode = true;
                ai_config.enable_function_naming = true;
                break;
            case 1021:  /* --ai-describe */
                ai_describe_mode = true;
                break;
            case 1022:  /* --ai-model */
                ai_config.model = optarg;
                break;
            case 1023:  /* --ai-host */
                ai_config.host = optarg;
                break;
            case 1024:  /* --ai-verbose */
                ai_config.verbose = true;
                break;
            /* Sprint 8.2: IR options */
            case 1095: {  /* --output-format (ledger DSM-09) */
                static const struct { const char *name; int fmt; } fmts[] = {
                    { "asm",      DISASM_OUTPUT_ASM },
                    { "json",     DISASM_OUTPUT_JSON },
                    { "listing",  DISASM_OUTPUT_LISTING },
                    { "dot",      DISASM_OUTPUT_DOT },
                    { "markdown", DISASM_OUTPUT_MARKDOWN },
                    { "html",     DISASM_OUTPUT_HTML },
                };
                bool matched = false;
                for (size_t fi = 0; fi < sizeof fmts / sizeof fmts[0]; fi++) {
                    if (strcasecmp(optarg, fmts[fi].name) == 0) {
                        options.output_format = fmts[fi].fmt;
                        matched = true;
                        break;
                    }
                }
                if (!matched) {
                    fprintf(stderr, "deasmiigs: unknown --output-format '%s' "
                            "(asm, json, listing, dot, markdown, html)\n", optarg);
                    return 1;
                }
                break;
            }
            case 1030:  /* --ir */
                ir_mode = true;
                break;
            case 1031:  /* --ir-json */
                ir_mode = true;
                ir_json = true;
                break;
            /* Sprint 8.3: ProDOS 8 / Apple II options */
            case 1040:  /* --prodos8 */
                prodos8_mode = true;
                break;
            case 1041:  /* --dos33 */
                dos33_mode = true;
                break;
            case 1042:  /* --apple2-rom */
                apple2_rom_mode = true;
                options.auto_inline_strings = true; /* Apple II commonly uses inline strings */
                options.bload_report = true;        /* Apple II commonly uses BLOAD */
                break;
            case 1043:  /* --6502-strict */
                strict_6502_mode = true;
                options.cpu_strict = true;
                break;
            case 1044:  /* --export-symbols */
                export_symbols_file = optarg;
                break;
            case 1050:  /* --clean */
                options.clean_output = true;
                options.verbosity_level = 2;  /* Force NORMAL so annotations are generated */
                break;
            case 1051:  /* --equates */
                options.emit_equates = true;
                break;
            case 1052:  /* --quality-report */
                options.quality_report = true;
                break;
            case 1060:  /* --export-analysis */
                export_analysis_file = optarg;
                break;
            case 1070: {  /* --inline-string ADDR[:TERM] */
                if (options.inline_string_count >= MAX_INLINE_STRING_FUNCS) {
                    fprintf(stderr, "Error: too many --inline-string entries (max %d)\n",
                            MAX_INLINE_STRING_FUNCS);
                    return 1;
                }
                /* Parse ADDR[:TERM] format */
                char *colon = strchr(optarg, ':');
                uint32_t addr = (uint32_t)strtoul(optarg, NULL, 0);
                uint8_t term = 0x00; /* default null terminator */
                if (colon) {
                    term = (uint8_t)strtoul(colon + 1, NULL, 0);
                }
                int idx = options.inline_string_count++;
                options.inline_string_addrs[idx] = addr;
                options.inline_string_terms[idx] = term;
                break;
            }
            case 1071:  /* --auto-inline-strings */
                options.auto_inline_strings = true;
                break;
            case 1080:  /* --bload-report */
                options.bload_report = true;
                break;
            case 1081: {  /* --memory-xref ADDR:SIZE[:NAME] */
                if (options.memory_xref_count >= MAX_MEMORY_XREF_RANGES) {
                    fprintf(stderr, "Error: too many --memory-xref entries (max %d)\n",
                            MAX_MEMORY_XREF_RANGES);
                    return 1;
                }
                /* Parse ADDR:SIZE[:NAME] */
                char *p1 = strchr(optarg, ':');
                if (!p1) {
                    fprintf(stderr, "Error: --memory-xref requires ADDR:SIZE format\n");
                    return 1;
                }
                uint32_t addr = (uint32_t)strtoul(optarg, NULL, 0);
                uint32_t size = (uint32_t)strtoul(p1 + 1, NULL, 0);
                /* Reject a zero-length range and any range that overflows the
                 * 24-bit IIgs address space; otherwise end = addr + size wraps
                 * or underflows and the report scans a degenerate range. */
                if (size == 0) {
                    fprintf(stderr, "Error: --memory-xref SIZE must be non-zero\n");
                    return 1;
                }
                if ((uint64_t)addr + (uint64_t)size > 0x1000000ULL) {
                    fprintf(stderr, "Error: --memory-xref range 0x%X+0x%X exceeds "
                            "24-bit address space\n", addr, size);
                    return 1;
                }
                char *p2 = strchr(p1 + 1, ':');
                int ri = options.memory_xref_count++;
                options.memory_xref_ranges[ri].start = addr;
                options.memory_xref_ranges[ri].end = addr + size;
                options.memory_xref_ranges[ri].name[0] = '\0';
                if (p2 && *(p2 + 1)) {
                    strncpy(options.memory_xref_ranges[ri].name, p2 + 1,
                            sizeof(options.memory_xref_ranges[ri].name) - 1);
                }
                break;
            }
            case 1090:  /* --pcode-project */
                pcode_project_file = optarg;
                break;
            case 1091:  /* --force-pascal */
                force_pascal = true;
                options.input_format = DISASM_INPUT_UCSD_PASCAL;
                break;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }

    /* --cpu 6502 or --cpu 65C02 implies strict mode (reject 65816-only opcodes) */
    if (options.cpu_target == CPU_6502 || options.cpu_target == CPU_65C02) {
        options.cpu_strict = true;
    }

    /* Strict CPU mode implies 6502 target and data detection */
    if (options.cpu_strict) {
        if (options.cpu_target == CPU_65816) {
            options.cpu_target = CPU_6502;  /* Default to 6502 if no --cpu given */
        }
        options.detect_data = true;
        options.trace_flow = true;
    }

    if (optind >= argc) {
        fprintf(stderr, "Error: No input file specified\n");
        print_usage(argv[0]);
        return 1;
    }

    options.input_file = argv[optind];

    /* Sprint 7.1: Validation mode - run round-trip validation instead of disassembly */
    if (validate_mode) {
        val_options_t val_opts = VAL_OPTIONS_DEFAULT;
        val_opts.verbose = options.verbose;
        val_opts.keep_files = validate_keep;
        val_opts.compare_exact = validate_exact;
        val_opts.output_dir = options.output_file;  /* Use -o as output directory */

        /* Propagate the caller's target description into the round-trip.  These
         * were previously dropped on the floor, so `--validate` always ran as
         * 65816/native/no-load regardless of the flags on the command line. */
        val_opts.cpu_target   = options.cpu_target;
        val_opts.start_native = options.start_native;
        val_opts.start_long_a = options.start_long_a;
        val_opts.start_long_i = options.start_long_i;
        val_opts.load_address = options.load_address;
        val_opts.entry_point  = options.entry_point;
        val_opts.detect_data  = options.detect_data;
        val_opts.binary_input =
            (options.input_format == DISASM_INPUT_BINARY) ||
            (options.input_format == DISASM_INPUT_AUTO && options.load_address != 0);

        val_result_t val_result;
        bool passed = validate_roundtrip(options.input_file, &val_opts, &val_result);

        if (validate_json) {
            val_print_json(&val_result, stdout);
        } else {
            val_print_result(&val_result, stdout);
        }

        return passed ? 0 : 1;
    }

    /* Sprint 7.2: Inspection mode - inspect OMF structure instead of disassembly */
    if (inspect_mode) {
        inspect_opts.verbose = options.verbose;
        bool success = inspect_omf_file(options.input_file, &inspect_opts, stdout);
        return success ? 0 : 1;
    }

    /* Sprint 7.3: Comparison mode - compare two OMF files */
    if (compare_file) {
        cmp_opts.verbose = options.verbose;
        cmp_omf_result_t cmp_result;
        bool success = cmp_omf_files(options.input_file, compare_file, &cmp_opts, &cmp_result);

        if (!success) {
            fprintf(stderr, "Error: %s\n", cmp_result.error);
            return 1;
        }

        if (cmp_opts.json_output) {
            cmp_print_json(&cmp_result, options.input_file, compare_file, stdout);
        } else {
            cmp_print_result(&cmp_result, options.input_file, compare_file, stdout);
            if (cmp_opts.show_hex && !cmp_result.identical) {
                /* Read files for hex diff */
                FILE *fp1 = fopen(options.input_file, "rb");
                FILE *fp2 = fopen(compare_file, "rb");
                if (fp1 && fp2) {
                    fseek(fp1, 0, SEEK_END);
                    fseek(fp2, 0, SEEK_END);
                    size_t size1 = ftell(fp1);
                    size_t size2 = ftell(fp2);
                    fseek(fp1, 0, SEEK_SET);
                    fseek(fp2, 0, SEEK_SET);
                    uint8_t *data1 = (uint8_t *)malloc(size1);
                    uint8_t *data2 = (uint8_t *)malloc(size2);
                    if (data1 && data2) {
                        /* A short read would diff uninitialised bytes. */
                        if (fread(data1, 1, size1, fp1) == size1 &&
                            fread(data2, 1, size2, fp2) == size2)
                            cmp_print_hex_diff(data1, size1, data2, size2, &cmp_result, 3, stdout);
                        else
                            fprintf(stderr, "Warning: could not read the files for the hex diff\n");
                    }
                    free(data1);
                    free(data2);
                    fclose(fp1);
                    fclose(fp2);
                } else {
                    if (fp1) fclose(fp1);
                    if (fp2) fclose(fp2);
                }
            }
        }

        bool identical = cmp_result.identical;
        cmp_omf_result_free(&cmp_result);
        return identical ? 0 : 1;
    }

    /* Sprint 7.3: ASM diff mode - compare two assembly files */
    if (diff_asm_file) {
        cmp_asm_stats_t asm_stats;
        bool identical = cmp_asm_files(options.input_file, diff_asm_file, &asm_opts, &asm_stats,
                                        options.verbose ? stdout : NULL);
        cmp_asm_print_stats(&asm_stats, options.input_file, diff_asm_file, stdout);
        return identical ? 0 : 1;
    }

    /* UCSD Pascal .CODE file mode — uses p-code disassembler, not 65816 engine */
    if (options.input_format == DISASM_INPUT_UCSD_PASCAL) {
        FILE *fp = fopen(options.input_file, "rb");
        if (!fp) {
            fprintf(stderr, "Error: Cannot open '%s'\n", options.input_file);
            return 1;
        }
        fseek(fp, 0, SEEK_END);
        long fsize = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        uint8_t *data = (uint8_t *)malloc(fsize);
        if (!data) {
            fprintf(stderr, "Error: Out of memory (%ld bytes)\n", fsize);
            fclose(fp);
            return 1;
        }
        if (fsize < 0 || fread(data, 1, (size_t)fsize, fp) != (size_t)fsize) {
            fprintf(stderr, "Error: Cannot read '%s'\n", options.input_file);
            free(data);
            fclose(fp);
            return 1;
        }
        fclose(fp);

        pcode_codefile_t cf;
        bool is_standard = pcode_is_codefile(data, (size_t)fsize);

        if (!is_standard && !force_pascal) {
            fprintf(stderr, "Error: '%s' is not a valid UCSD Pascal .CODE file\n",
                    options.input_file);
            fprintf(stderr, "  Use --force-pascal to force p-code analysis "
                    "on non-standard codefiles\n");
            free(data);
            return 1;
        }

        if (is_standard) {
            /* Standard codefile — parse segment dictionary */
            if (pcode_parse_codefile(&cf, data, (size_t)fsize) != 0) {
                fprintf(stderr, "Error: Failed to parse .CODE file\n");
                free(data);
                return 1;
            }

            /* Parse procedure dictionaries for all active segments */
            for (int i = 0; i < PCODE_MAX_SEGMENTS; i++) {
                if (cf.segments[i].active)
                    pcode_parse_proc_dict(&cf, i);
            }
        } else {
            /* Non-standard codefile (--force-pascal) — create synthetic
             * single-segment codefile and scan for JTAB clusters */
            const char *basename = strrchr(options.input_file, '/');
            if (!basename) basename = strrchr(options.input_file, '\\');
            basename = basename ? basename + 1 : options.input_file;

            /* Derive segment name from filename (up to 8 chars, uppercase) */
            char seg_name[9] = {0};
            for (int i = 0; i < 8 && basename[i] && basename[i] != '.'; i++) {
                seg_name[i] = (basename[i] >= 'a' && basename[i] <= 'z')
                            ? basename[i] - 32 : basename[i];
            }

            int nprocs = pcode_create_synthetic(&cf, data, (size_t)fsize,
                                                 seg_name[0] ? seg_name : NULL);
            if (options.verbose) {
                fprintf(stderr, "Force-pascal mode: %d procedures found "
                        "via JTAB scan in '%s'\n", nprocs, options.input_file);
            }
        }

        /* Open output */
        FILE *out = stdout;
        if (options.output_file) {
            out = fopen(options.output_file, "w");
            if (!out) {
                fprintf(stderr, "Error: Cannot create output file '%s'\n",
                        options.output_file);
                free(data);
                return 1;
            }
        }

        /* Run p-code analysis engine (Iteration 33) */
        pcode_analysis_t *analysis = pcode_analysis_create(&cf);
        if (!analysis) {
            fprintf(stderr, "Error: Failed to create p-code analysis context\n");
            if (options.output_file && out != stdout) fclose(out);
            free(data);
            return 1;
        }

        /* Load project file if specified */
        if (pcode_project_file) {
            if (pcode_project_load(analysis, pcode_project_file) == 0) {
                if (options.verbose)
                    fprintf(stderr, "Loaded p-code project: %s\n", pcode_project_file);
            } else {
                fprintf(stderr, "Warning: Could not load p-code project '%s'\n",
                        pcode_project_file);
            }
        }

        /* Run all analysis passes */
        pcode_run_analysis(analysis);
        pcode_compute_quality(analysis);

        /* Output analyzed disassembly */
        int result = pcode_disasm_analyzed(analysis, out);

        /* Quality report */
        if (options.quality_report)
            pcode_print_quality(analysis, options.output_file ? stderr : out);

        pcode_analysis_destroy(analysis);
        if (options.output_file && out != stdout)
            fclose(out);
        free(data);
        return (result >= 0) ? 0 : 1;
    }

    /* Sprint 8.1: AI-assisted analysis context */
    ai_context_t *ai_ctx = NULL;
    if (ai_name_mode || ai_describe_mode) {
        ai_ctx = ai_init(&ai_config);
        if (ai_ctx && ai_is_available(ai_ctx)) {
            if (options.verbose) {
                printf("AI assistance enabled (Ollama backend)\n");
            }
        } else if (ai_ctx) {
            fprintf(stderr, "Warning: AI backend not available - AI features disabled\n");
            fprintf(stderr, "  Ensure Ollama is running: ollama serve\n");
            fprintf(stderr, "  And model is pulled: ollama pull %s\n",
                    ai_config.model ? ai_config.model : "codellama:7b");
        }
    }

    if (options.verbose) {
        print_version();
        printf("Input:  %s\n", options.input_file);
        if (options.output_file) {
            printf("Output: %s\n", options.output_file);
        }
        if (options.symbol_file) {
            printf("Symbols: %s\n", options.symbol_file);
        }
        printf("\n");
    }

    /* Initialize library */
    lib65816_init();

    /* Sprint 8.3: Initialize ProDOS 8 support */
    prodos8_init();

    /* Report ProDOS 8 / Apple II mode if verbose */
    if (options.verbose) {
        if (prodos8_mode) {
            printf("ProDOS 8 annotations enabled\n");
        }
        if (dos33_mode) {
            printf("DOS 3.3 annotations enabled\n");
        }
        if (apple2_rom_mode) {
            printf("Apple II ROM symbol lookup enabled (%zu entries)\n",
                   prodos8_get_rom_count());
        }
        if (strict_6502_mode) {
            printf("6502 strict mode: warnings for 65C02+ instructions\n");
        }
    }

    /* Create disassembler context */
    disasm_context_t *ctx = disasm_create(&options);
    if (!ctx) {
        fprintf(stderr, "Error: Failed to create disassembler context\n");
        lib65816_cleanup();
        return 1;
    }

    /* Set AI enrichment parameters (enrichment runs inside disasm_execute) */
    if (ai_ctx && ai_is_available(ai_ctx) && (ai_name_mode || ai_describe_mode)) {
        disasm_set_ai(ctx, ai_ctx, ai_name_mode, ai_describe_mode);
    }

    /* Disassemble */
    int result = disasm_execute(ctx);

    /* Report results */
    int errors = disasm_get_error_count(ctx);
    if (errors > 0) {
        const char *err = disasm_get_error(ctx);
        if (err) {
            fprintf(stderr, "Error: %s\n", err);
        }
    }

    if (options.verbose) {
        printf("\nDisassembly %s\n", result == 0 ? "complete" : "failed");
    }

    /* Export symbols to JSON if requested */
    if (result == 0 && export_symbols_file) {
        int export_result = disasm_export_symbols_json(ctx, export_symbols_file);
        if (export_result == 0) {
            if (options.verbose) {
                printf("Symbols exported to: %s\n", export_symbols_file);
            }
        } else {
            fprintf(stderr, "Error: Failed to export symbols to %s\n",
                    export_symbols_file);
            result = 1;
        }
    }

    /* Export analysis to JSON if requested */
    if (result == 0 && export_analysis_file) {
        if (export_analysis_json(ctx, export_analysis_file)) {
            if (options.verbose) {
                printf("Analysis exported to: %s\n", export_analysis_file);
            }
        } else {
            fprintf(stderr, "Error: Failed to export analysis to %s\n",
                    export_analysis_file);
            result = 1;
        }
    }

    /* Sprint 8.2: IR output mode */
    if (result == 0 && ir_mode) {
        if (options.verbose) {
            printf("Building IR from disassembly...\n");
        }

        /* Create IR module from disassembly */
        ir_module_t *ir = ir_build_from_disasm(ctx);
        if (ir) {
            FILE *out = stdout;
            if (options.output_file) {
                out = fopen(options.output_file, "w");
                if (!out) {
                    fprintf(stderr, "Error: Cannot open output file '%s'\n",
                            options.output_file);
                    ir_module_free(ir);
                    result = 1;
                } else {
                    if (ir_json) {
                        ir_print_json(ir, out);
                    } else {
                        ir_print(ir, out);
                    }
                    fclose(out);
                }
            } else {
                if (ir_json) {
                    ir_print_json(ir, out);
                } else {
                    ir_print(ir, out);
                }
            }
            ir_module_free(ir);
        } else {
            fprintf(stderr, "Error: IR generation failed\n");
            result = 1;
        }
    }

    /* Sprint 3.3: Show input file statistics */
    if (result == 0 && options.show_stats) {
        omf_file_t *omf = omf_file_read(options.input_file);
        if (omf) {
            printf("\nInput Statistics:\n");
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
            printf("  Input:         %s\n", options.input_file);

            omf_file_free(omf);
        }
    }

    /* Sprint 8.1: AI cleanup */
    if (ai_ctx) {
        if (ai_config.verbose) {
            ai_print_summary(ai_ctx);
        }
        ai_shutdown(ai_ctx);
    }

    /* Ledger DSM-51: how many relocated bytes were emitted inside a
     * `DB` run, and how they break down by site width.  See
     * apps/deasmiigs/src/output.c for what is still uncovered. */
    if (getenv("DEASM_RELOC_DBG")) {
        extern size_t g_dsm51_data_reloc_bytes;
        extern size_t g_dsm51_sites2, g_dsm51_sites3, g_dsm51_sites_other;
        fprintf(stderr, "[DSM51sites] i2=%zu i3=%zu other=%zu\n",
                g_dsm51_sites2, g_dsm51_sites3, g_dsm51_sites_other);
        fprintf(stderr, "[DSM51] relocated bytes emitted inside a DB run: %zu\n",
                g_dsm51_data_reloc_bytes);
    }
    disasm_free(ctx);
    prodos8_shutdown();
    lib65816_cleanup();

    /* `disasm_execute()` returns -1 on failure, and a negative value from
     * main() is implementation-defined -- it reached the shell as 127 here.
     * Normalise to 1 so a caller can test the exit code rather than guess it.
     * Noticed while giving DSM-03's self-check an exit status. */
    return result == 0 ? 0 : 1;
}
