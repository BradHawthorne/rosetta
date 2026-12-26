#include "jsonrpc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *msg) {
    fprintf(stderr, "test_transport: %s\n", msg);
    return 1;
}

int main(void) {
    const size_t len = 1024 * 1024 + 17;
    char *body = malloc(len + 1);
    if (!body) return fail("alloc body");
    for (size_t i = 0; i < len; i++) {
        body[i] = (char)('A' + (i % 26));
    }
    body[len] = '\0';

    FILE *fp = tmpfile();
    if (!fp) {
        free(body);
        return fail("tmpfile");
    }

    fprintf(fp, "Content-Length: %zu\r\n\r\n", len);
    if (fwrite(body, 1, len, fp) != len) {
        fclose(fp);
        free(body);
        return fail("write body");
    }
    rewind(fp);

    char *msg = lsp_read_message_from(fp);
    fclose(fp);
    if (!msg) {
        free(body);
        return fail("read message");
    }
    if (strlen(msg) != len || memcmp(msg, body, len) != 0) {
        free(msg);
        free(body);
        return fail("message mismatch");
    }
    free(msg);

    FILE *out = tmpfile();
    if (!out) {
        free(body);
        return fail("tmpfile out");
    }
    /* Ledger TST-07.  SCOPE LIMIT, stated so it is not mistaken for coverage:
     * this exercises `lsp_send_message_to(FILE*)` against a `tmpfile()`.  It
     * therefore says nothing about what the SERVER PROCESS writes to its real
     * stdout, which is where LSP-01 lived -- a `FILE*` opened in text mode on
     * Windows translates '
' on the way out, and a tmpfile does not
     * necessarily share the mode stdout has.
     *
     * The process-level assertion is in apps/lspiigs/tests/test_integration.py,
     * which now inspects the RAW BYTES the process emitted and fails on any
     * bare LF.  Keep both: this one localises a fault to the writer, that one
     * proves the wire is right. */
    lsp_send_message_to(out, "hello");
    rewind(out);
    char header[128];
    if (!fgets(header, sizeof(header), out)) {
        fclose(out);
        free(body);
        return fail("read header");
    }
    if (strncmp(header, "Content-Length: 5", 17) != 0) {
        fclose(out);
        free(body);
        return fail("header length");
    }
    if (!fgets(header, sizeof(header), out)) {
        fclose(out);
        free(body);
        return fail("read blank");
    }
    char payload[6] = {0};
    if (fread(payload, 1, 5, out) != 5) {
        fclose(out);
        free(body);
        return fail("read payload");
    }
    fclose(out);
    free(body);
    if (strcmp(payload, "hello") != 0) return fail("payload mismatch");

    return 0;
}
