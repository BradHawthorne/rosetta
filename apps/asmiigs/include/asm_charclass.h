/*
 * asm_charclass.h - what counts as a letter in a name.
 *
 * One predicate for every place that decides whether text is a name, or a
 * plain (unscoped-prefix) name: the label field, the expression parser, the
 * scoped-key lookups and the import fallbacks.  They must agree.  When the
 * definition side and the reference side disagreed about a byte, a label was
 * defined under one key and looked up under another, and the reference came
 * back as a constant with no relocation (ASM-62).
 *
 * A letter is ASCII A-Z or a-z, or one of the 73 Mac OS Roman letters
 * ORCA/C's charKinds table (Table.asm) takes in an identifier.  ORCA/M's SALID
 * table (Forml.asm) takes 56 of them; the other 17 are the capitals and
 * dotless i that later Mac OS Roman put at $D9, $E5-$EF and $F1-$F5.  None is
 * an operator glyph ($AD, $B2, $B3).  The case fold stays A-Z/a-z only, as in
 * ORCA/M's SHIFT, so A-umlaut and a-umlaut are different names.
 */
#ifndef ASM_CHARCLASS_H
#define ASM_CHARCLASS_H

#include <stdbool.h>

/* bit (c - $80) of this map: a Mac OS Roman letter */
static const unsigned char asm_mac_roman_letters[16] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0x80, 0xC0, 0xF0, 0xFB,
    0x50, 0xF8, 0x00, 0xC3, 0xE0, 0xFF, 0x3E, 0x00
};

static inline bool asm_is_letter(char ch) {
    unsigned char c = (unsigned char)ch;
    if (c >= 0x80)
        return (asm_mac_roman_letters[(c - 0x80) >> 3] >> ((c - 0x80) & 7)) & 1;
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static inline bool asm_is_letter_or_digit(char ch) {
    return asm_is_letter(ch) || (ch >= '0' && ch <= '9');
}

#endif /* ASM_CHARCLASS_H */
