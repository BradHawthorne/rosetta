#include "text_utils.h"
#include <string.h>
#include <ctype.h>

/**
 * Check if character is valid in an assembly identifier.
 * Allows: alphanumeric, underscore, dot, and @ (local label prefix).
 */
static int is_asm_identifier_char(int c) {
    /* Ledger LSP-05.  `isalnum` is ASCII-only, so any byte of a UTF-8
     * multi-byte sequence ended the identifier: ` LDA CAFE\xCC\x81` tokenised as
     * `CAF` and produced a false "Undefined symbol 'CAF'" diagnostic on a line
     * that is perfectly valid.  Bytes >= 0x80 are UTF-8 lead or continuation
     * bytes and belong to whatever identifier they sit in.
     *
     * Also guard `isalnum` itself: passing a negative value (a signed char with
     * the high bit set) is undefined behaviour, and every caller here casts to
     * unsigned char for exactly that reason -- so accept >= 0x80 first and the
     * cast can never be load-bearing. */
    if (c >= 0x80) return 1;
    return isalnum(c) || c == '_' || c == '.' || c == '@';
}

/* Ledger LSP-05.  The specification defines `Position.character` as an offset in
 * **UTF-16 code units**, and lspiigs used it as a byte offset.  On
 *
 *     "      LDA VAL   ; eee VAL"      (with the three e's accented)
 *
 * the spec-correct index 22 landed mid-token and returned nothing, while byte
 * index 25 -- which no conforming client would ever send -- worked.  Every
 * editor sends the former.
 *
 * Converts a UTF-16 code-unit offset into a byte offset in `line`.  ASCII costs
 * one unit, a 2- or 3-byte sequence costs one, and a 4-byte sequence costs two
 * (it is a surrogate pair in UTF-16).  Clamps to the end of the line, which is
 * what a client's end-of-line position means. */
int lsp_utf16_col_to_byte(const char *line, int utf16_col) {
    if (!line || utf16_col <= 0) return 0;
    size_t b = 0;
    int units = 0;
    while (line[b] && units < utf16_col) {
        unsigned char c = (unsigned char)line[b];
        size_t adv;
        int cost;
        if (c < 0x80)        { adv = 1; cost = 1; }
        else if (c < 0xC0)   { adv = 1; cost = 1; }   /* stray continuation */
        else if (c < 0xE0)   { adv = 2; cost = 1; }
        else if (c < 0xF0)   { adv = 3; cost = 1; }
        else                 { adv = 4; cost = 2; }   /* surrogate pair */
        /* Do not run past a truncated sequence at the end of the line. */
        for (size_t k = 1; k < adv; k++) {
            if (!line[b + k]) { adv = k; break; }
        }
        b += adv;
        units += cost;
    }
    return (int)b;
}

void lsp_get_word_at_pos(const char *line, int col, char *word, size_t max_len) {
    if (!line || !word || max_len == 0) {
        if (word && max_len > 0) word[0] = '\0';
        return;
    }

    size_t line_len = strlen(line);
    if (col < 0 || (size_t)col >= line_len) {
        word[0] = '\0';
        return;
    }

    /* Find word start */
    int start = col;
    while (start > 0 && is_asm_identifier_char((unsigned char)line[start - 1])) {
        start--;
    }

    /* Find word end */
    int end = col;
    while ((size_t)end < line_len && is_asm_identifier_char((unsigned char)line[end])) {
        end++;
    }

    /* Copy word to output buffer */
    size_t len = (size_t)(end - start);
    if (len >= max_len) {
        len = max_len - 1;
    }

    memcpy(word, line + start, len);
    word[len] = '\0';
}
