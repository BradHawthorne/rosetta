/*
 * rosdiag.h -- one machine-readable verdict line per tool run.
 *
 * Ledger INT-04.
 *
 * WHY THIS EXISTS
 * ---------------
 * A caller that wants to know whether a Rosetta tool did its job has, today,
 * two options: parse per-tool stderr prose, or read an exit code that is not
 * consistent between tools (asmiigs returns -1 -> 255 for most failures but 1
 * for a strict-emit failure; ledger ASM-27).  An exit code carries one bit of
 * structure.  A verdict line carries the *reason*, and -- the property that
 * actually matters -- a consumer can branch on the fields it understands while
 * ignoring the ones it does not, which is what lets such a line survive being
 * read by a harness in another repository.
 *
 * The shape is deliberately the same as the emulator's `GSDIAG:` line, so one
 * parser can read both halves of the closed loop.
 *
 * WHAT THE EMULATOR'S VERSION GOT WRONG, AND WHAT WE DO INSTEAD
 * ------------------------------------------------------------
 * Auditing `GSDIAG:` produced three rules, each of which cost real debugging
 * time to learn (ledger GSQ-03, GSQ-09, GSQ-23):
 *
 *   1. `status=OK` must mean "the work completed AND was checked".  GSDIAG
 *      reports OK for runs that never mounted an image, executed one frame, or
 *      failed their injection -- because its ladder has no term for "ran to
 *      budget without reaching the goal".  Here, OK requires an output file
 *      that exists and zero errors; anything else gets its own token.
 *
 *   2. Never emit a field whose value is a configuration artifact as though it
 *      were a measurement.  GSDIAG prints `gsos_err=$0000` even when the hook
 *      that would populate it was never armed, so a consumer cannot tell "no
 *      error" from "not measured".  Here, anything not computed prints `n/a`.
 *
 *   3. The verdict line is the contract; the exit code is not.  GSDIAG's `rc`
 *      tracks only its gate, so a crashed run still exits 0.  We print `rc=`
 *      as the process's real exit code and expect consumers to parse `status=`.
 *
 * FIELDS
 * ------
 *   status=      OK | ERRORS | WARNINGS | NO-OUTPUT | FAILED
 *   rc=          the process exit code this run will return
 *   tool=,ver=   which binary produced the line
 *   errors=,warnings=   counts, or n/a when the tool does not track them
 *   in=,in-hash=        input count and a combined FNV-1a-64 over their bytes
 *   out=,out-bytes=,out-hash=   the artifact, its size and its digest
 *   dialect=     FNV-1a-64 over the effective dialect state (ledger INT-01):
 *                two runs whose `dialect=` differs did NOT have the same
 *                assembler behaviour, whatever the source said.  This is the
 *                field that makes a byte-diff gate able to tell "the tool
 *                changed" from "someone had a variable set".
 *
 * The digests are FNV-1a-64.  They answer "did this change?" and nothing else;
 * they are not collision-resistant and nothing security-bearing may rest on
 * them.
 */
#ifndef ROSETTA_ROSDIAG_H
#define ROSETTA_ROSDIAG_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ROSDIAG_FNV64_BASIS 14695981039346656037ULL
#define ROSDIAG_FNV64_PRIME 1099511628211ULL

/* Fold one buffer into a running FNV-1a-64. */
static inline unsigned long long rosdiag_fold(unsigned long long h,
                                              const void *buf, size_t n)
{
    const unsigned char *p = (const unsigned char *)buf;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= ROSDIAG_FNV64_PRIME;
    }
    return h;
}

/* Fold a NUL-terminated string (the NUL is not folded). */
static inline unsigned long long rosdiag_fold_str(unsigned long long h,
                                                  const char *s)
{
    return s ? rosdiag_fold(h, s, strlen(s)) : h;
}

/* Fold a file's contents; returns the size in *out_size, or -1 if unreadable.
 * An unreadable input is NOT silently folded as empty -- the caller reports
 * `n/a`, because "could not read it" and "it was empty" are different facts. */
static inline unsigned long long rosdiag_fold_file(unsigned long long h,
                                                   const char *path,
                                                   long *out_size)
{
    if (out_size) *out_size = -1;
    FILE *fp = path ? fopen(path, "rb") : NULL;
    if (!fp) return h;
    unsigned char buf[4096];
    size_t n;
    long total = 0;
    while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) {
        h = rosdiag_fold(h, buf, n);
        total += (long)n;
    }
    fclose(fp);
    if (out_size) *out_size = total;
    return h;
}

/* Everything one run wants to say.  Zero-initialise, fill what you know, and
 * leave the rest alone: unset counts print as `n/a` rather than as 0. */
typedef struct {
    const char *tool;          /* "asmiigs"                                  */
    const char *version;       /* ASMIIGS_VERSION_STRING                     */
    int         rc;            /* the exit code this run will return         */
    bool        have_counts;   /* false => errors/warnings print as n/a      */
    int         errors;
    int         warnings;
    int         input_count;   /* < 0 => n/a                                 */
    unsigned long long input_hash;
    bool        have_input_hash;
    const char *output_path;   /* NULL => the tool produced no artifact      */
    unsigned long long dialect_hash;
    bool        have_dialect;
} rosdiag_t;

/* Is the verdict line wanted?  Explicitly enabled per run, so no existing
 * consumer of stdout/stderr sees new output it did not ask for. */
static inline bool rosdiag_enabled(bool cli_flag)
{
    if (cli_flag) return true;
    const char *e = getenv("ROSETTA_DIAG");
    return e && *e && strcmp(e, "0") != 0;
}

/* Emit the single verdict line on stderr.  stderr, not stdout, so it never
 * contaminates a tool whose stdout is an artifact. */
static inline void rosdiag_emit(const rosdiag_t *d)
{
    if (!d) return;

    long out_bytes = -1;
    unsigned long long out_hash = ROSDIAG_FNV64_BASIS;
    bool have_out = false;
    if (d->output_path) {
        out_hash = rosdiag_fold_file(out_hash, d->output_path, &out_bytes);
        have_out = (out_bytes >= 0);
    }

    /* Rule 1: OK means the work completed AND was checked.  An error count of
     * zero is not enough on its own -- if the tool was supposed to produce an
     * artifact and there is none, that is NO-OUTPUT, not success. */
    const char *status;
    if (d->rc != 0)                                   status = "FAILED";
    else if (d->have_counts && d->errors > 0)         status = "ERRORS";
    else if (d->output_path && !have_out)             status = "NO-OUTPUT";
    else if (d->have_counts && d->warnings > 0)       status = "WARNINGS";
    else                                              status = "OK";

    fprintf(stderr, "ROSDIAG: status=%s rc=%d tool=%s ver=%s",
            status, d->rc, d->tool ? d->tool : "?",
            d->version ? d->version : "?");

    if (d->have_counts)
        fprintf(stderr, " errors=%d warnings=%d", d->errors, d->warnings);
    else
        fprintf(stderr, " errors=n/a warnings=n/a");

    if (d->input_count >= 0) fprintf(stderr, " in=%d", d->input_count);
    else                     fprintf(stderr, " in=n/a");

    if (d->have_input_hash) fprintf(stderr, " in-hash=%016llX", d->input_hash);
    else                    fprintf(stderr, " in-hash=n/a");

    if (!d->output_path) {
        fprintf(stderr, " out=n/a out-bytes=n/a out-hash=n/a");
    } else if (have_out) {
        fprintf(stderr, " out=%s out-bytes=%ld out-hash=%016llX",
                d->output_path, out_bytes, out_hash);
    } else {
        fprintf(stderr, " out=%s out-bytes=n/a out-hash=n/a", d->output_path);
    }

    if (d->have_dialect) fprintf(stderr, " dialect=%016llX", d->dialect_hash);
    else                 fprintf(stderr, " dialect=n/a");

    fprintf(stderr, "\n");
}

#ifdef __cplusplus
}
#endif

#endif /* ROSETTA_ROSDIAG_H */
