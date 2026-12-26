/**
 * @file main.c
 * @brief dumpiigs CLI — record-level OMF object dumper (I-DUMPOBJ).
 *
 * Usage: dumpiigs [--json|--histogram] [--label NAME] FILE...
 *   default mode is human-readable text. --json emits a machine-diffable record
 *   array; --histogram emits one stable JSON {opcode->count} line per file (the
 *   Phase-0 exit (b) baseline artifact). Multiple FILEs may be given.
 *
 * READ-ONLY: emits no objects, links nothing.
 */

#include "rosetta_version.h"
#include "rosetta_build_commit.h"   /* ROS-3: --version names the commit */
#include "dumpiigs.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static const char *basename_of(const char *p) {
    const char *b = p;
    for (const char *s = p; *s; s++)
        if (*s == '/' || *s == '\\') b = s + 1;
    return b;
}

static void usage(const char *argv0) {
    fprintf(stderr,
        "usage: %s [--json|--histogram] [--label NAME] FILE...\n"
        "  --json        machine-diffable JSON record array\n"
        "  --histogram   one stable JSON {opcode->count} line per file\n"
        "  --label NAME   override the file label in JSON/histogram output\n"
        "  (default)     human-readable text dump\n",
        argv0);
}

int main(int argc, char **argv) {
    /* Ledger DOC-03: dumpiigs answered --version with its usage text and exit 2. */
    for (int vi = 1; vi < argc; vi++) {
        if (strcmp(argv[vi], "--version") == 0) {
            printf("dumpiigs %s (Project Rosetta Toolchain)\n",
                   DUMPIIGS_VERSION_STRING);
            printf("commit %s\n", ROSETTA_GIT_COMMIT);
            return 0;
        }
        if (strcmp(argv[vi], "--help") == 0 || strcmp(argv[vi], "-h") == 0) {
            usage(argv[0]);
            return 0;
        }
    }
    dumpiigs_mode_t mode = DUMP_MODE_TEXT;
    const char *label_override = NULL;
    int i = 1;

    for (; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0)            mode = DUMP_MODE_JSON;
        else if (strcmp(argv[i], "--histogram") == 0)  mode = DUMP_MODE_HISTOGRAM;
        else if (strcmp(argv[i], "--label") == 0 && i + 1 < argc) label_override = argv[++i];
        else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) { usage(argv[0]); return 0; }
        else if (argv[i][0] == '-' && argv[i][1] != '\0') { usage(argv[0]); return 2; }
        else break;  /* first positional = first FILE */
    }

    if (i >= argc) { usage(argv[0]); return 2; }

    int worst = 0;
    for (; i < argc; i++) {
        const char *label = label_override ? label_override : basename_of(argv[i]);
        int rc = dumpiigs_dump_file(argv[i], label, mode, stdout);
        if (rc == 2) {
            fprintf(stderr, "dumpiigs: cannot read '%s'\n", argv[i]);
            worst = 2;
        } else if (rc != 0 && worst < 1) {
            worst = 1;  /* a stride finding (truncated/unknown) — reported, exit 1 */
        }
    }
    return worst;
}
