/* pv_scheme_check.c — conformance harness for the theme-deploy rail.
 *
 * Compiled (by test_theme_deploy.py, when the picovu source is available) against
 * the REAL card parser picovu/drawing/pv_scheme.c, so the rail can assert that the
 * card's own pv_scheme_parse() accepts a bundle the theme tool authored — catching
 * any drift between scheme_format.py (the Python author) and pv_scheme.c (the C
 * card consumer). Prints the parsed params for the gate to diff against read_scheme.
 *
 * The two stubs satisfy references pv_scheme_apply() makes into pv_chrome.c; the
 * PARSER (the only thing called here) never invokes them.
 */
#include "pv_scheme.h"
#include <stdio.h>
#include <stdlib.h>

void pv_chrome_set_metrics(pv_chrome_theme_t *t, const int32_t *m, int n) { (void)t; (void)m; (void)n; }
void pv_chrome_set_colors(pv_chrome_theme_t *t, const uint32_t *c, int n) { (void)t; (void)c; (void)n; }

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: pv_scheme_check <bundle>\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror("open"); return 2; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return 2; }
    unsigned char *d = (unsigned char *)malloc(n > 0 ? (size_t)n : 1);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(d); return 2; }
    fclose(f);

    static pv_scheme_t s;
    if (!pv_scheme_parse(d, (size_t)n, &s)) { printf("PARSE_FAIL\n"); free(d); return 1; }

    /* one parseable line for the gate: the card parser's view of the bundle */
    printf("OK colors0=%u metrics0=%d fonts=%u,%u,%u npxm=%u id=%s\n",
           (unsigned)s.colors[0], (int)s.metrics[0],
           (unsigned)s.font[0], (unsigned)s.font[1], (unsigned)s.font[2],
           (unsigned)s.n_pxm, s.id);
    free(d);
    return 0;
}
