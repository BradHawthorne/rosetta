#include "jsonrpc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _MSC_VER
#include <strings.h>
#endif
#include <limits.h>
#include <stdbool.h>
#include <errno.h>

#ifdef _MSC_VER
#define strncasecmp _strnicmp
#endif

#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif

/* Ledger LSP-01.  On Windows the CRT opens stdin/stdout in TEXT mode, which
 * expands every LF written into CR LF.  The framing this file writes already
 * ends CR LF CR LF, so what actually left the process was
 *
 *     Content-Length: 639 CR CR LF CR CR LF {"jsonrpc":"2.0",...
 *
 * and the spec's four-byte CR LF CR LF separator never appeared.  Measured on a
 * well-formed `initialize`: the bytes `0D 0A 0D 0A` were absent from stdout and
 * `0D 0D 0A` was present.  The Content-Length itself was always right, which is
 * why nothing else looked wrong.
 *
 * The same missing mode on stdin miscounts the body of any message containing
 * CRLF whitespace -- legal JSON -- and desynchronises the stream: one
 * pretty-printed `initialize` swallowed the following message's header.
 *
 * Set from every public entry point rather than from main(), so a caller that
 * links this transport directly (the C transport test does) is protected too. */
static void lsp_set_binary_mode(void) {
#ifdef _WIN32
    static int done = 0;
    if (!done) {
        done = 1;
        _setmode(_fileno(stdout), _O_BINARY);
        _setmode(_fileno(stdin),  _O_BINARY);
    }
#endif
}

/* Ledger LSP-04.  Case-insensitive search for the header ANYWHERE in a line.
 *
 * On the normal path a `Content-Length:` header starts at column 0 and this is
 * equivalent to the old `strncasecmp(header, ..., 15)`.  It matters during
 * RESYNC: after a bad header block the stream is positioned inside a body of
 * unknown length, so the next header arrives glued to whatever preceded it
 * (`{}Content-Length: 639`).  Anchoring at column 0 there means never finding
 * another message, which is how "answer the error and keep serving" turns into
 * "answer the error and then ignore the client forever". */
static const char *lsp_find_content_length(const char *line) {
    static const char key[] = "content-length:";
    const size_t klen = sizeof(key) - 1;
    for (const char *p = line; *p; p++) {
        size_t i = 0;
        while (i < klen) {
            char c = p[i];
            if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
            if (c != key[i]) break;
            i++;
        }
        if (i == klen) return p + klen;
    }
    return NULL;
}

char* lsp_read_message_from_ex(FILE *in, lsp_read_status_t *status) {
    char header[512];
    bool saw_error = false;

    if (status) *status = LSP_READ_OK;

    for (;;) {
        long length = -1;
        bool saw_header = false;
        bool bad_length = false;

        /* Skip leading whitespace/newlines */
        int c;
        while ((c = fgetc(in)) != EOF &&
               (c == '\r' || c == '\n' || c == ' ' || c == '\t'));
        if (c == EOF) {
            /* The peer closed.  If we skipped garbage on the way here, that is
             * still a protocol error the caller should report. */
            if (status) *status = saw_error ? LSP_READ_PROTOCOL_ERROR
                                            : LSP_READ_EOF;
            return NULL;
        }
        ungetc(c, in);

        while (fgets(header, sizeof(header), in)) {
            saw_header = true;
            if (strcmp(header, "\r\n") == 0 || strcmp(header, "\n") == 0) break;
            const char *p = lsp_find_content_length(header);
            if (p) {
                while (*p == ' ' || *p == '\t') p++;
                char *end = NULL;
                errno = 0;
                long val = strtol(p, &end, 10);
                /* Negative, non-numeric, saturating or over-cap is a PROTOCOL
                 * ERROR, not an end of stream.  It used to leave `length` at
                 * -1, indistinguishable from "no Content-Length at all", and
                 * both ended the process with exit 0. */
                if (end == p || errno == ERANGE || val <= 0 ||
                    val > 10L * 1024 * 1024) {
                    bad_length = true;
                } else {
                    length = val;
                    bad_length = false;
                }
            }
        }

        if (!saw_header) {
            if (status) *status = saw_error ? LSP_READ_PROTOCOL_ERROR
                                            : LSP_READ_EOF;
            return NULL;
        }
        if (bad_length || length <= 0) {
            saw_error = true;
            continue;               /* skip this block and look for the next */
        }

        char *content = malloc((size_t)length + 1);
        if (!content) {
            if (status) *status = LSP_READ_PROTOCOL_ERROR;
            return NULL;
        }

        size_t total = 0;
        while (total < (size_t)length) {
            size_t n = fread(content + total, 1, (size_t)length - total, in);
            if (n == 0) break;
            total += n;
        }
        if (total != (size_t)length) {
            /* A body shorter than its declared length: the stream is unusable
             * from here, but saying so beats exiting 0. */
            free(content);
            if (status) *status = LSP_READ_PROTOCOL_ERROR;
            return NULL;
        }
        content[length] = '\0';
        if (saw_error && status) *status = LSP_READ_PROTOCOL_ERROR;
        return content;             /* a real message, possibly after garbage */
    }
}

char* lsp_read_message_from(FILE *in) {
    return lsp_read_message_from_ex(in, NULL);
}

char* lsp_read_message_ex(lsp_read_status_t *status) {
    lsp_set_binary_mode();          /* ledger LSP-01 */
    return lsp_read_message_from_ex(stdin, status);
}

char* lsp_read_message(void) {
    return lsp_read_message_ex(NULL);
}

void lsp_send_message_to(FILE *out, const char *content) {
    size_t len = strlen(content);
    fprintf(out, "Content-Length: %zu\r\n\r\n%s", len, content);
    fflush(out);
}

void lsp_send_message(const char *content) {
    lsp_set_binary_mode();          /* ledger LSP-01 */
    lsp_send_message_to(stdout, content);
}
