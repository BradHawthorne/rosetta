/* Exercise the bundled Windows parser, including on non-Windows test hosts. */
#include "getopt_compat.h"
#include <stdio.h>
#include <string.h>

static int failures;

static void check(int condition, const char *description) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", description);
        failures++;
    }
}

static void reset_parser(void) {
    optind = 0;
    opterr = 0;
    optarg = NULL;
}

static void test_long_return_in_order(void) {
    char *args[] = {"linkiigs", "main.omf", "--base", "0x8000", "-voout.omf",
                    "helper.omf", "-", "--output=second.omf", NULL};
    const struct option options[] = {
        {"base", required_argument, NULL, 'b'},
        {"output", required_argument, NULL, 'o'},
        {NULL, 0, NULL, 0}
    };
    const int expected[] = {1, 'b', 'v', 'o', 1, 1, 'o', -1};
    const char *values[] = {"main.omf", "0x8000", NULL, "out.omf",
                            "helper.omf", "-", "second.omf", NULL};
    reset_parser();
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        int actual = getopt_long(8, args, "-vo:b:", options, NULL);
        check(actual == expected[i], "getopt_long preserves operand/option order");
        if (expected[i] != -1)
            check(values[i] ? optarg && strcmp(optarg, values[i]) == 0 : !optarg,
                  "getopt_long returns each operand or option argument intact");
    }
    check(optind == 8, "return-in-order consumes all arguments");
}

static void test_short_return_in_order(void) {
    char *args[] = {"tool", "first", "-voout", "last", NULL};
    const int expected[] = {1, 'v', 'o', 1, -1};
    const char *values[] = {"first", NULL, "out", "last", NULL};
    reset_parser();
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        int actual = getopt(4, args, "-vo:");
        check(actual == expected[i], "getopt supports return-in-order");
        if (expected[i] != -1)
            check(values[i] ? optarg && strcmp(optarg, values[i]) == 0 : !optarg,
                  "getopt preserves option arguments and positional values");
    }
    check(optind == 4, "getopt return-in-order consumes all arguments");
}

static void test_default_and_terminator(void) {
    char *args[] = {"tool", "-v", "--output", "out", "first", "last", NULL};
    const struct option options[] = {
        {"output", required_argument, NULL, 'o'},
        {NULL, 0, NULL, 0}
    };
    reset_parser();
    check(getopt_long(6, args, "vo:", options, NULL) == 'v', "default flag");
    check(getopt_long(6, args, "vo:", options, NULL) == 'o' &&
          optarg && strcmp(optarg, "out") == 0, "default required argument");
    check(getopt_long(6, args, "vo:", options, NULL) == -1 && optind == 4,
          "default mode leaves positional tail to caller");

    char *terminated[] = {"tool", "first", "--", "-v", NULL};
    reset_parser();
    check(getopt_long(4, terminated, "-v", options, NULL) == 1,
          "operand before end-of-options marker");
    check(getopt_long(4, terminated, "-v", options, NULL) == -1 && optind == 3,
          "end-of-options marker leaves remaining arguments to caller");

    char *missing[] = {"tool", "-o", NULL};
    reset_parser();
    check(getopt_long(2, missing, "-:o:", options, NULL) == ':',
          "leading colon error mode works after return-in-order prefix");
}

static void test_permutation_and_stop(void) {
    char *args[] = {"tool", "first", "-v", "second", "--output", "out",
                    "-oattached", "last", NULL};
    const struct option options[] = {
        {"output", required_argument, NULL, 'o'}, {NULL, 0, NULL, 0}
    };
    reset_parser();
    check(getopt_long(8, args, "vo:", options, NULL) == 'v', "permute flag");
    check(getopt_long(8, args, "vo:", options, NULL) == 'o' &&
          optarg && strcmp(optarg, "out") == 0, "permute long argument");
    check(getopt_long(8, args, "vo:", options, NULL) == 'o' &&
          optarg && strcmp(optarg, "attached") == 0, "permute attached argument");
    check(getopt_long(8, args, "vo:", options, NULL) == -1 && optind == 5,
          "permutation leaves only operands after optind");
    check(strcmp(args[5], "first") == 0 && strcmp(args[6], "second") == 0 &&
          strcmp(args[7], "last") == 0, "permutation preserves operand order");

    char *terminated[] = {"tool", "first", "-v", "--", "-o", "last", NULL};
    reset_parser();
    check(getopt_long(6, terminated, "vo:", options, NULL) == 'v',
          "permute before terminator");
    check(getopt_long(6, terminated, "vo:", options, NULL) == -1 && optind == 3,
          "permutation preserves tail following terminator");
    check(strcmp(terminated[3], "first") == 0 && strcmp(terminated[4], "-o") == 0,
          "terminated options remain operands");

    char *stopped[] = {"tool", "first", "-v", NULL};
    reset_parser();
    check(getopt_long(3, stopped, "+v", options, NULL) == -1 && optind == 1,
          "plus prefix stops at first operand");
    char *shorts[] = {"tool", "first", "-v", "last", NULL};
    reset_parser();
    check(getopt(4, shorts, "v") == 'v', "short-only default permutes");
    check(getopt(4, shorts, "v") == -1 && optind == 2 &&
          strcmp(shorts[2], "first") == 0 && strcmp(shorts[3], "last") == 0,
          "short-only permutation leaves intact operands");
}

static void test_optional_errors_and_reset(void) {
    int flag = 0, index = -1;
    const struct option options[] = {
        {"verbose", no_argument, &flag, 7},
        {"output", required_argument, NULL, 'o'},
        {"optional", optional_argument, NULL, 'p'},
        {NULL, 0, NULL, 0}
    };
    char *args[] = {"tool", "-p", "operand", "-pattached", "--optional",
                    "--optional=value", "--verbose", NULL};
    reset_parser();
    check(getopt_long(7, args, "-p::", options, NULL) == 'p' && !optarg,
          "optional short argument does not consume following operand");
    check(getopt_long(7, args, "-p::", options, NULL) == 1 &&
          optarg && strcmp(optarg, "operand") == 0, "optional argument leaves operand");
    check(getopt_long(7, args, "-p::", options, NULL) == 'p' &&
          optarg && strcmp(optarg, "attached") == 0, "attached optional short argument");
    check(getopt_long(7, args, "-p::", options, NULL) == 'p' && !optarg,
          "absent optional long argument");
    check(getopt_long(7, args, "-p::", options, NULL) == 'p' &&
          optarg && strcmp(optarg, "value") == 0, "optional long argument");
    check(getopt_long(7, args, "-p::", options, &index) == 0 && flag == 7 && index == 0,
          "long option flag and index");

    char *bad[] = {"tool", "--verbose=bad", "--unknown", "--o", "--output", NULL};
    reset_parser();
    check(getopt_long(5, bad, "-:o:", options, NULL) == '?' && optopt == 0,
          "no-argument option rejects a supplied value");
    check(getopt_long(5, bad, "-:o:", options, NULL) == '?' && optopt == 0,
          "unknown option fails");
    check(getopt_long(5, bad, "-:o:", options, NULL) == '?' && optopt == 0,
          "ambiguous abbreviation fails");
    check(getopt_long(5, bad, "-:o:", options, NULL) == ':' && optopt == 'o',
          "missing long argument respects colon after mode prefix");

    char *cluster[] = {"tool", "-vp", NULL};
    reset_parser();
    check(getopt(2, cluster, "vp") == 'v', "begin short cluster");
    reset_parser();
    char *fresh[] = {"tool", "-p", NULL};
    check(getopt(2, fresh, "p") == 'p' && optind == 2,
          "full reset discards partial short cluster");
}

int main(void) {
    test_long_return_in_order();
    test_short_return_in_order();
    test_default_and_terminator();
    test_permutation_and_stop();
    test_optional_errors_and_reset();
    if (failures) {
        fprintf(stderr, "%d getopt compatibility checks failed\n", failures);
        return 1;
    }
    puts("getopt compatibility checks passed");
    return 0;
}
