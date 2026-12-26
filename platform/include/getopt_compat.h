/**
 * @file getopt_compat.h
 * @brief Cross-platform getopt/getopt_long compatibility
 *
 * Provides getopt_long support across all platforms:
 * - Windows/MSVC: Full implementation (no system getopt)
 * - macOS/Linux: Fallback defines if system getopt.h lacks GNU extensions
 */

#ifndef ROSETTA_GETOPT_COMPAT_H
#define ROSETTA_GETOPT_COMPAT_H

#if defined(_MSC_VER) || defined(ROSETTA_BUNDLED_GETOPT)
/*===========================================================================
 * Windows/MSVC: Full getopt implementation
 *===========================================================================*/

#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

struct option {
    const char *name;
    int has_arg;
    int *flag;
    int val;
};

#define no_argument       0
#define required_argument 1
#define optional_argument 2

/* Declarations - definitions in getopt.c */
extern char *optarg;
extern int optind;
extern int opterr;
extern int optopt;

int getopt(int argc, char * const argv[], const char *optstring);
int getopt_long(int argc, char * const argv[], const char *optstring,
                const struct option *longopts, int *longindex);

#ifdef __cplusplus
}
#endif

#else
/*===========================================================================
 * POSIX (macOS/Linux): Use system getopt.h with fallback defines
 *===========================================================================*/

#include <getopt.h>

/* Fallback definitions if system getopt.h doesn't provide GNU extensions */
#ifndef no_argument
#define no_argument       0
#endif
#ifndef required_argument
#define required_argument 1
#endif
#ifndef optional_argument
#define optional_argument 2
#endif

#endif /* _MSC_VER */

#endif /* ROSETTA_GETOPT_COMPAT_H */
