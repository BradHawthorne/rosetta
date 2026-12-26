#include "analysis.h"
#include "document.h"
#include <stdio.h>
#include <string.h>

static int fail(const char *msg) {
    fprintf(stderr, "test_analysis: %s\n", msg);
    return 1;
}

/* Count diagnostics whose message contains "Undefined symbol". */
static int count_undefined(lsp_analysis_t *an) {
    int n = 0;
    for (size_t i = 0; i < an->diag_count; i++) {
        if (an->diagnostics[i].message &&
            strstr(an->diagnostics[i].message, "Undefined symbol") != NULL) {
            n++;
        }
    }
    return n;
}

int main(void) {
    /* Case 1: hex / binary / char constants must NOT be flagged as undefined
     * symbols.  Before the fix, the '$'/'%'/'\'' prefix was consumed as lone
     * punctuation and the trailing "C000"/"FF"/"B" tokens were reported as
     * undefined symbols on essentially every real asm line. */
    const char *asm_ok =
        " LDA #$C000\n"
        " LDA #$FF\n"
        " CMP #%1010\n"
        " LDA #'B'\n"
        " LDA #0xC000\n"   /* C-style hex: leading 0 must not strip to "xC000" */
        " CMP #0b1010\n"   /* C-style binary: must not strip to "b1010"       */
        " LDA #42\n";      /* plain decimal                                    */

    lsp_document_t *doc = lsp_doc_create("file:///const.s", asm_ok, 1);
    if (!doc) return fail("doc create (const)");

    lsp_analysis_t *an = lsp_analyze(doc);
    if (!an) return fail("analyze (const)");

    int undef = count_undefined(an);
    if (undef != 0) {
        fprintf(stderr, "test_analysis: expected 0 undefined-symbol diagnostics "
                        "for numeric/char constants, got %d\n", undef);
        lsp_analysis_free(an);
        lsp_doc_free(doc);
        return 1;
    }
    lsp_analysis_free(an);
    lsp_doc_free(doc);

    /* Case 2: a genuinely undefined label reference MUST still be flagged, so
     * the fix stays surgical rather than silencing the checker. */
    const char *asm_bad = " LDA NOSUCHLABEL\n";
    lsp_document_t *doc2 = lsp_doc_create("file:///ref.s", asm_bad, 1);
    if (!doc2) return fail("doc create (ref)");

    lsp_analysis_t *an2 = lsp_analyze(doc2);
    if (!an2) return fail("analyze (ref)");

    int undef2 = count_undefined(an2);
    lsp_analysis_free(an2);
    lsp_doc_free(doc2);
    if (undef2 < 1) {
        return fail("expected undefined-symbol diagnostic for NOSUCHLABEL");
    }

    printf("test_analysis: OK\n");
    return 0;
}
