/**
 * @file getopt.c
 * @brief Minimal getopt/getopt_long implementation for Windows/MSVC
 *
 * Minimal, self-contained implementation of the standard getopt/getopt_long
 * interface.  Supports GNU-style argument permutation (options can appear after
 * non-options), and return-in-order mode for order-sensitive linker inputs.
 * MSVC tools use this implementation; MinGW and POSIX tools use system
 * <getopt.h>. ROSETTA_BUNDLED_GETOPT also enables it for tests on any host.
 *
 * PROVENANCE (ledger DOC-12).  See NOTICE.md at the repository root, which records
 * what a 2026-08-29 audit could and could not establish about this file.  In short:
 * it carries no third-party copyright notice, its structure matches neither glibc's
 * nor BSD's getopt_long, and its diagnostic strings match glibc's *wording* only --
 * a deliberate CLI-compatibility choice.  It is original Rosetta work, written
 * during the project's agent-assisted development (owner statement, 2026-12-25).
 *
 * A byte-identical duplicate at apps/asmiigs/src/getopt.c claimed a DIFFERENT origin
 * ("Based on public domain implementations") and was never compiled.  It is deleted.
 * Two provenance stories for the same bytes are worse than none: each lends the other
 * unearned credibility.
 */

#if defined(_MSC_VER) || defined(ROSETTA_BUNDLED_GETOPT)

#include "getopt_compat.h"
#include <stdio.h>
#include <stdlib.h>

char *optarg = NULL;
int optind = 1;
int opterr = 1;
int optopt = '?';

static int optpos = 1;
static int first_nonopt = 1;
static int last_nonopt = 1;

/* Move consumed options before skipped operands, preserving both groups'
 * order and keeping required option arguments with their option. */
static void exchange(char * const argv[]) {
    char **args = (char **)argv;
    int options = optind - last_nonopt;
    for (int i = 0; i < options; i++) {
        char *arg = args[last_nonopt + i];
        memmove(args + first_nonopt + i + 1, args + first_nonopt + i,
                (size_t)(last_nonopt - first_nonopt) * sizeof(*args));
        args[first_nonopt + i] = arg;
    }
    first_nonopt += options;
    last_nonopt = optind;
}

static int is_option(const char *arg) {
    return arg && arg[0] == '-' && arg[1] != '\0';
}

static int parse_option(int argc, char * const argv[], const char *optstring,
                        const struct option *longopts, int *longindex) {
    /* optind=0 is the GNU full-reset convention. Setting it back to 1
     * between complete scans also starts a fresh argument list. */
    if (optind <= 0 || (optind == 1 && optpos == 1)) {
        optind = 1;
        optpos = 1;
        first_nonopt = last_nonopt = 1;
    }
    optarg = NULL;
    int in_order = optstring[0] == '-';
    int stop_at_operand = optstring[0] == '+' ||
                          (!in_order && getenv("POSIXLY_CORRECT") != NULL);
    if (optstring[0] == '-' || optstring[0] == '+') optstring++;
    int silent = optstring[0] == ':';
    if (silent) optstring++;

    if (optpos == 1) {
        /* Callers may consume an extra operand themselves, or rewind optind. */
        if (first_nonopt > optind) first_nonopt = optind;
        if (last_nonopt > optind) last_nonopt = optind;
        if (!in_order && !stop_at_operand) {
            if (first_nonopt < last_nonopt && last_nonopt < optind)
                exchange(argv);
            else if (last_nonopt != optind)
                first_nonopt = optind;
            while (optind < argc && argv[optind] && !is_option(argv[optind]))
                optind++;
            last_nonopt = optind;
        }
        if (optind >= argc || !argv[optind]) {
            if (!in_order && !stop_at_operand && first_nonopt < last_nonopt)
                optind = first_nonopt;
            return -1;
        }
        if (strcmp(argv[optind], "--") == 0) {
            optind++;
            if (!in_order && !stop_at_operand) {
                if (first_nonopt < last_nonopt && last_nonopt < optind)
                    exchange(argv);
                else if (first_nonopt == last_nonopt)
                    first_nonopt = optind;
                optind = first_nonopt;
                last_nonopt = argc;
            }
            return -1;
        }
        if (!is_option(argv[optind])) {
            if (in_order) {
                optarg = argv[optind++];
                return 1;
            }
            return -1;
        }
    }

    if (longopts && optpos == 1 && argv[optind][1] == '-') {
        const char *arg = argv[optind] + 2;
        const char *eq = strchr(arg, '=');
        size_t len = eq ? (size_t)(eq - arg) : strlen(arg);
        int found = -1, ambiguous = 0;
        for (int i = 0; longopts[i].name; i++) {
            if (strncmp(arg, longopts[i].name, len) != 0) continue;
            if (strlen(longopts[i].name) == len) {
                found = i;
                ambiguous = 0;
                break;
            }
            if (found >= 0) ambiguous = 1;
            else found = i;
        }
        optind++;
        if (found < 0 || ambiguous) {
            optopt = 0;
            if (opterr && !silent)
                fprintf(stderr, "%s: %s option '--%.*s'\n", argv[0],
                        ambiguous ? "ambiguous" : "unrecognized", (int)len, arg);
            return '?';
        }
        const struct option *option = &longopts[found];
        if (eq && option->has_arg == no_argument) {
            optopt = option->flag ? 0 : option->val;
            if (opterr && !silent)
                fprintf(stderr, "%s: option '--%s' doesn't allow an argument\n",
                        argv[0], option->name);
            return '?';
        }
        if (eq) optarg = (char *)(eq + 1);
        else if (option->has_arg == required_argument) {
            if (optind < argc) optarg = argv[optind++];
            else {
                optopt = option->flag ? 0 : option->val;
                if (opterr && !silent)
                    fprintf(stderr, "%s: option '--%s' requires an argument\n",
                            argv[0], option->name);
                return silent ? ':' : '?';
            }
        }
        if (longindex) *longindex = found;
        if (option->flag) {
            *option->flag = option->val;
            return 0;
        }
        return option->val;
    }

    char c = argv[optind][optpos++];
    const char *match = c == ':' ? NULL : strchr(optstring, c);
    if (!match) {
        optopt = (unsigned char)c;
        if (opterr && !silent)
            fprintf(stderr, "%s: invalid option -- '%c'\n", argv[0], c);
        if (!argv[optind][optpos]) {
            optind++;
            optpos = 1;
        }
        return '?';
    }
    if (match[1] == ':') {
        int optional = match[2] == ':';
        if (argv[optind][optpos]) optarg = argv[optind] + optpos;
        else if (!optional && optind + 1 < argc) optarg = argv[++optind];
        else if (!optional) {
            optopt = (unsigned char)c;
            if (opterr && !silent)
                fprintf(stderr, "%s: option requires an argument -- '%c'\n", argv[0], c);
            optind++;
            optpos = 1;
            return silent ? ':' : '?';
        }
        optind++;
        optpos = 1;
    } else if (!argv[optind][optpos]) {
        optind++;
        optpos = 1;
    }
    return (unsigned char)c;
}

int getopt(int argc, char * const argv[], const char *optstring) {
    return parse_option(argc, argv, optstring, NULL, NULL);
}

int getopt_long(int argc, char * const argv[], const char *optstring,
                const struct option *longopts, int *longindex) {
    return parse_option(argc, argv, optstring, longopts, longindex);
}

#endif /* _MSC_VER || ROSETTA_BUNDLED_GETOPT */
