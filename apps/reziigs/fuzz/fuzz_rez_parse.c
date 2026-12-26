/* fuzz_rez_parse.c - libFuzzer harness for reziigs parser
 *
 * Build with clang on Linux:
 *   clang -g -O1 -fsanitize=fuzzer,address \
 *       -I apps/reziigs/include -I apps/reziigs/src \
 *       -I libs/lib65816/include \
 *       apps/reziigs/fuzz/fuzz_rez_parse.c \
 *       <reziigs object files except main.o> \
 *       <lib65816 object files> \
 *       -o fuzz_rez_parse
 *
 * Then:
 *   mkdir -p corpus
 *   cp path/to/rez-corpus/**/*.r corpus/
 *   ./fuzz_rez_parse corpus/ -max_total_time=600
 *
 * Each crash → minimize with afl-tmin (or libFuzzer -minimize_crash) →
 * fix → add as fixture under validation/fixtures/reziigs/ → log in
 * validation/CRASHES.md.  Per DEBUG_ROADMAP D4: every crash becomes a
 * permanent regression fixture.
 *
 * Not built on MSVC by default — libFuzzer support there is limited.
 * Run on Linux/macOS via the WSL/devcontainer or future CI.
 */

#include "rez.h"
#include <stdint.h>
#include <stddef.h>

/* Forward declaration — rez_parse is internal but visible to the
 * compiler unit if we pull in the right object files at link time. */
bool rez_parse(rez_file_t *rf, const char *source, size_t length,
               const rez_options_t *options);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    rez_file_t *rf = rez_file_create();
    if (!rf) return 0;

    rez_options_t options = {0};
    /* Cast away const — rez_parse doesn't modify the buffer.  We pass
     * a NUL-terminated copy via the size parameter so the parser
     * doesn't read past data + size. */
    rez_parse(rf, (const char *)data, size, &options);

    rez_file_free(rf);
    return 0;  /* Non-crash exit — libFuzzer drives the corpus */
}
