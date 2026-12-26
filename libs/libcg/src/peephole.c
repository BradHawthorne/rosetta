/**
 * @file peephole.c
 * @brief Native 65816 peephole optimizer
 *
 * Optimizes the 65816 instruction stream after code generation.
 * Works on a buffer of native instruction records, matching patterns
 * and replacing with more efficient sequences.
 *
 * Patterns:
 * 1. PHA/PLA elimination:  PHA ; PLA → (removed, A unchanged)
 * 2. PLA/PHA elimination:  PLA ; PHA → (removed, stack unchanged)
 * 3. Redundant load:       STA dp ; LDA dp → STA dp (A still has value)
 * 4. Redundant load abs:   STA abs ; LDA abs → STA abs
 * 5. LDA #imm + PHA:      LDA #imm ; PHA → PEA #imm (for const push)
 * 6. Dead PLA before PLA:  PLA ; PLA → PLA (first PLA is overwritten)
 *                          (actually need to fix stack — TSC/ADC #2/TCS ; PLA)
 * 7. TSC/CLC/ADC #n/TCS stack adjust consolidation
 * 8. Redundant CMP #0:     PLA ; CMP #0 → PLA (PLA already set N/Z)
 * 9. LDA dp + PHA:         LDA dp ; PHA → PEI dp, when A and N/Z are dead
 */

#include "libcg_codegen.h"
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdio.h>
#include <ctype.h>

/*===========================================================================
 * Native Line Types
 *===========================================================================*/

typedef enum {
    NL_INSN,        /* 65816 instruction */
    NL_LABEL,       /* Label definition */
    NL_COMMENT,     /* Comment line */
    NL_DIRECTIVE,   /* Assembler directive (PROC, ENDP, LONGA, etc.) */
    NL_BLANK,       /* Blank line */
    NL_RAW          /* Raw text (unrecognized) */
} native_line_type_t;

typedef enum {
    AM_IMPLIED,     /* No operand (PHA, PLA, TSC, TCS, etc.) */
    AM_IMMEDIATE,   /* #$XXXX */
    AM_DIRECT,      /* dp offset (LDA 5) */
    AM_ABSOLUTE,    /* label or $XXXX */
    AM_STACK_REL,   /* n,S */
    AM_OTHER        /* Branch targets, raw, etc. */
} addr_mode_t;

typedef struct {
    native_line_type_t type;
    addr_mode_t mode;
    char mnemonic[16];      /* Instruction mnemonic (LDA, STA, PHA, etc.) */
    char operand[128];      /* Full operand text */
    char full_line[256];    /* Complete assembly line text */
    int32_t imm_value;      /* Immediate value if AM_IMMEDIATE */
    int dp_offset;          /* DP offset if AM_DIRECT */
    int stack_offset;       /* Stack offset if AM_STACK_REL */
    bool deleted;           /* Marked for removal */
    /* The verbatim line when it does not fit full_line (owned, else NULL).
     * full_line then holds only a prefix, used for classification; the line
     * is emitted from here.  Truncating it instead dropped the line's tail
     * AND its newline, so the next line was emitted as part of it -- a -g
     * source marker with a long file name swallowed the instruction after it
     * (LOOPA-10 follow-on). */
    char *long_text;
} native_line_t;

/*===========================================================================
 * Buffer Management
 *===========================================================================*/

/* Ledger CC-07.  This was a FIXED array of 4096 lines and `cg_peephole_add_line`
 * returned silently once it was full -- so at -O1/-O2 a function whose assembly
 * exceeded the cap had its TAIL discarded, `RTL` and `ENDP` included, with no
 * diagnostic anywhere.  cciigs emits roughly 8-12 lines per p-code operation, so
 * a few hundred statements reach it.
 *
 * The buffer grows instead.  A cap that silently truncates generated code cannot
 * be made safe by raising it; removing it is the fix. */
#define INITIAL_NATIVE_LINES 4096

typedef struct {
    native_line_t *lines;
    int count;
    int capacity;
} native_buffer_t;

static native_buffer_t *peep_buf = NULL;

/*===========================================================================
 * Line Classification
 *===========================================================================*/

static void classify_line(native_line_t *line) {
    const char *text = line->full_line;

    /* Skip leading whitespace */
    while (*text == ' ' || *text == '\t') text++;

    /* Blank line */
    if (*text == '\0' || *text == '\n') {
        line->type = NL_BLANK;
        return;
    }

    /* Comment */
    if (*text == ';') {
        line->type = NL_COMMENT;
        return;
    }

    /* Check if it's a label (starts at column 0, no leading space) */
    if (line->full_line[0] != ' ' && line->full_line[0] != '\t') {
        /* Could be "label PROC", "_L0", etc. */
        if (strstr(text, "PROC") || strstr(text, "ENDP")) {
            line->type = NL_DIRECTIVE;
        } else {
            line->type = NL_LABEL;
        }
        return;
    }

    /* Directives */
    if (strncmp(text, "LONGA", 5) == 0 || strncmp(text, "LONGI", 5) == 0 ||
        strncmp(text, "DS ", 3) == 0 || strncmp(text, "DC ", 3) == 0 ||
        strncmp(text, "ENDP", 4) == 0 || strncmp(text, "END", 3) == 0 ||
        strncmp(text, "IMPORT", 6) == 0 || strncmp(text, "EXPORT", 6) == 0) {
        line->type = NL_DIRECTIVE;
        return;
    }

    /* It's an instruction — parse mnemonic and operand */
    line->type = NL_INSN;
    line->mode = AM_IMPLIED;

    /* Extract mnemonic */
    int mi = 0;
    while (*text && *text != ' ' && *text != '\n' && mi < 15) {
        line->mnemonic[mi++] = *text++;
    }
    line->mnemonic[mi] = '\0';

    /* Skip space between mnemonic and operand */
    while (*text == ' ' || *text == '\t') text++;

    /* Extract operand */
    int oi = 0;
    while (*text && *text != '\n' && *text != ';' && oi < 127) {
        line->operand[oi++] = *text++;
    }
    /* Trim trailing whitespace */
    while (oi > 0 && (line->operand[oi - 1] == ' ' || line->operand[oi - 1] == '\t')) {
        oi--;
    }
    line->operand[oi] = '\0';

    /* Classify addressing mode */
    if (oi == 0) {
        line->mode = AM_IMPLIED;
    } else if (line->operand[0] == '#') {
        line->mode = AM_IMMEDIATE;
        /* Parse #$XXXX or #decimal */
        if (line->operand[1] == '$') {
            line->imm_value = (int32_t)strtol(line->operand + 2, NULL, 16);
        } else {
            line->imm_value = (int32_t)strtol(line->operand + 1, NULL, 10);
        }
    } else if (strchr(line->operand, ',') && line->operand[strlen(line->operand) - 1] == 'S') {
        line->mode = AM_STACK_REL;
        line->stack_offset = (int)strtol(line->operand, NULL, 10);
    } else if (oi > 0 && line->operand[0] >= '0' && line->operand[0] <= '9' &&
               !strchr(line->operand, ',')) {
        line->mode = AM_DIRECT;
        line->dp_offset = (int)strtol(line->operand, NULL, 10);
    } else if (line->operand[0] == '*') {
        line->mode = AM_OTHER;  /* PC-relative branches */
    } else if (oi == 3 && line->operand[0] == '$' && isxdigit((unsigned char)line->operand[1]) &&
               isxdigit((unsigned char)line->operand[2])) {
        /* Ledger CG-peep-accdp.  `$XX`: the accumulator generator's direct
         * page.  A numeric address is written long or with four digits, and
         * a function touching a volatile object never goes to that generator
         * (CG-05). */
        line->mode = AM_DIRECT;
        line->dp_offset = (int)strtol(line->operand + 1, NULL, 16);
    } else if ((line->operand[0] == '>' && line->operand[1] == '$') ||
               line->operand[0] == '$') {
        /* A numeric address is a constant pointer's target: a soft switch,
         * I/O, fixed memory. The source may be volatile and no symbol says
         * so, so no access to it is merged or dropped (ledger CG-03; the
         * absolute form since TST-21 made the volatile gate per object).
         * AM_OTHER matches no load/store pattern. */
        line->mode = AM_OTHER;
    } else {
        line->mode = AM_ABSOLUTE;
    }
}

/*===========================================================================
 * Pattern Helpers
 *===========================================================================*/

static bool is_mnemonic(const native_line_t *l, const char *m) {
    return l->type == NL_INSN && strcmp(l->mnemonic, m) == 0;
}

static bool is_insn(const native_line_t *l) {
    return l->type == NL_INSN && !l->deleted;
}

/* Forward decl: defined with the redundant-load pass below, reused by the
 * PLA;PHA / PHA;PLA liveness lookahead. */
static bool is_branch_mnemonic(const native_line_t *l);

/* Find next non-deleted instruction */
static int next_insn(const native_buffer_t *buf, int from) {
    for (int i = from + 1; i < buf->count; i++) {
        if (buf->lines[i].deleted) continue;
        if (buf->lines[i].type == NL_INSN) return i;
        if (buf->lines[i].type == NL_LABEL) return -1;  /* Label breaks sequence */
        /* Ledger PC-inline.  Data in the code stream (an INLINE routine's
         * bytes, ORCA/C asm dcb/dcw/dcl) is code the peephole cannot read:
         * it breaks the sequence.  It was skipped like a comment, so a PHA
         * before INLINE bytes and the PLA after them were deleted as a pair
         * (-O2 FindHandle through INLINE read the argument back as its
         * result). */
        if (buf->lines[i].type == NL_DIRECTIVE) {
            const char *t = buf->lines[i].full_line;
            while (*t == ' ' || *t == '\t') t++;
            if (strncmp(t, "DC ", 3) == 0 || strncmp(t, "DS ", 3) == 0) return -1;
        }
        /* Skip comments and blanks */
    }
    return -1;
}

/*===========================================================================
 * Register / flag liveness helpers (bounded lookahead)
 *
 * The peephole has no full dataflow pass, so these answer the narrow
 * questions the PLA;PHA / PHA;PLA rewrites need:
 *   - is the accumulator A provably dead at a given point?  (its current
 *     value is overwritten before any instruction reads it)
 *   - are the N/Z flags provably dead?  (overwritten before any branch
 *     or other flag-consumer reads them)
 *
 * "Provably dead" requires reaching a *definer* before any *reader*.  If we
 * fall off the end of the basic block (a label, a branch/return whose target
 * liveness we cannot see, or the end of the buffer) without proving a
 * redefine, we answer "not dead" (conservative: keep the pair).
 *===========================================================================*/

static bool is_branch_mnemonic(const native_line_t *l);
static bool acc8_at(const native_buffer_t *buf, int pos);
static bool load_is_volatile(const native_line_t *l);

/* Does this instruction read the accumulator A (consume its current value)?
 * Includes read-modify-write ops on A (INA/DEA/shifts/XBA), which read the
 * old value before producing the new one. */
static bool reads_a(const native_line_t *l) {
    if (l->type != NL_INSN) return false;
    return is_mnemonic(l, "STA") ||                          /* store A to mem   */
           is_mnemonic(l, "PHA") ||                          /* push A           */
           is_mnemonic(l, "TAX") || is_mnemonic(l, "TAY") || /* A -> X / Y       */
           is_mnemonic(l, "TCS") || is_mnemonic(l, "TCD") || /* A -> S / D       */
           is_mnemonic(l, "ADC") || is_mnemonic(l, "SBC") || /* A op= mem        */
           is_mnemonic(l, "AND") || is_mnemonic(l, "ORA") ||
           is_mnemonic(l, "EOR") || is_mnemonic(l, "CMP") ||
           is_mnemonic(l, "BIT") ||
           is_mnemonic(l, "INA") || is_mnemonic(l, "DEA") || /* RMW on A         */
           is_mnemonic(l, "ASL") || is_mnemonic(l, "LSR") ||
           is_mnemonic(l, "ROL") || is_mnemonic(l, "ROR") ||
           is_mnemonic(l, "XBA");
}

/* Does this instruction define (fully overwrite) the accumulator A, without
 * first reading the old value?  These set A from a source independent of A's
 * prior contents, so they kill the old value. */
static bool defines_a_fresh(const native_line_t *l) {
    if (l->type != NL_INSN) return false;
    return is_mnemonic(l, "LDA") ||   /* A <- mem/imm                 */
           is_mnemonic(l, "PLA") ||   /* A <- TOS                     */
           is_mnemonic(l, "TXA") ||   /* A <- X                       */
           is_mnemonic(l, "TYA") ||   /* A <- Y                       */
           is_mnemonic(l, "TSC") ||   /* A <- S                       */
           is_mnemonic(l, "TDC");     /* A <- D                       */
}

/* Does this instruction read the N/Z flags (a branch or flag consumer)? */
static bool reads_nz(const native_line_t *l) {
    if (l->type != NL_INSN) return false;
    return is_mnemonic(l, "BEQ") || is_mnemonic(l, "BNE") ||
           is_mnemonic(l, "BMI") || is_mnemonic(l, "BPL") ||
           is_mnemonic(l, "PHP");
}

/* Does this instruction redefine the N/Z flags before reading them?
 * Nearly every load/arith/transfer-into-register op writes N and Z. */
static bool defines_nz(const native_line_t *l) {
    if (l->type != NL_INSN) return false;
    return is_mnemonic(l, "LDA") || is_mnemonic(l, "LDX") || is_mnemonic(l, "LDY") ||
           is_mnemonic(l, "PLA") || is_mnemonic(l, "PLX") || is_mnemonic(l, "PLY") ||
           is_mnemonic(l, "TAX") || is_mnemonic(l, "TAY") ||
           is_mnemonic(l, "TXA") || is_mnemonic(l, "TYA") ||
           is_mnemonic(l, "TSX") || is_mnemonic(l, "TXY") || is_mnemonic(l, "TYX") ||
           is_mnemonic(l, "ADC") || is_mnemonic(l, "SBC") ||
           is_mnemonic(l, "AND") || is_mnemonic(l, "ORA") || is_mnemonic(l, "EOR") ||
           is_mnemonic(l, "CMP") || is_mnemonic(l, "CPX") || is_mnemonic(l, "CPY") ||
           is_mnemonic(l, "BIT") || is_mnemonic(l, "INA") || is_mnemonic(l, "DEA") ||
           is_mnemonic(l, "INX") || is_mnemonic(l, "DEX") ||
           is_mnemonic(l, "INY") || is_mnemonic(l, "DEY") ||
           is_mnemonic(l, "ASL") || is_mnemonic(l, "LSR") ||
           is_mnemonic(l, "ROL") || is_mnemonic(l, "ROR") ||
           is_mnemonic(l, "TRB") || is_mnemonic(l, "TSB") ||
           is_mnemonic(l, "INC") || is_mnemonic(l, "DEC");
}

/* True iff A is provably dead starting at the instruction *after* index
 * `pos`: scanning forward within the basic block, some instruction
 * overwrites A before any instruction reads it.  Falling off the block
 * (label / branch / buffer end) => not provably dead => false. */
static bool a_dead_after(const native_buffer_t *buf, int pos) {
    for (int i = pos + 1; i < buf->count; i++) {
        const native_line_t *l = &buf->lines[i];
        if (l->deleted) continue;
        if (l->type == NL_COMMENT || l->type == NL_BLANK) continue;
        if (l->type != NL_INSN) return false;   /* label/directive: end of view */
        if (reads_a(l)) return false;           /* old value is consumed: live  */
        if (defines_a_fresh(l)) return true;     /* old value overwritten: dead  */
        if (is_branch_mnemonic(l)) return false; /* leaves block A-state unknown */
    }
    return false;   /* fell off buffer without a redefine: assume live */
}

/* True iff the N/Z flags are provably dead starting after index `pos`. */
static bool nz_dead_after(const native_buffer_t *buf, int pos) {
    for (int i = pos + 1; i < buf->count; i++) {
        const native_line_t *l = &buf->lines[i];
        if (l->deleted) continue;
        if (l->type == NL_COMMENT || l->type == NL_BLANK) continue;
        if (l->type != NL_INSN) return false;   /* label/directive: end of view */
        if (reads_nz(l)) return false;          /* flags consumed: live         */
        if (defines_nz(l)) return true;          /* flags overwritten: dead      */
        if (is_branch_mnemonic(l)) return false; /* JMP/JSR/RTS etc: unknown     */
    }
    return false;
}

/* True iff the carry is provably dead after index `pos`: something sets or
 * clears it before anything reads it.  ADC/SBC/ROL/ROR read C before they
 * write it; ASL/LSR, CMP/CPX/CPY, CLC/SEC write it without reading.
 *
 * libcg never carries C into a label, across a call or out of a function:
 * every sequence that reads C sets it first in the same block (measured
 * over the tree's C test programs at -O0 and -O2: no label is followed by a
 * C reader before a C writer).  So a label, BRA/BRL/JMP, a call and a
 * return end the scan as dead, and a conditional branch that does not read
 * C is followed through its fall-through. */
static bool c_dead_after(const native_buffer_t *buf, int pos) {
    for (int i = pos + 1; i < buf->count; i++) {
        const native_line_t *l = &buf->lines[i];
        if (l->deleted) continue;
        if (l->type == NL_COMMENT || l->type == NL_BLANK) continue;
        if (l->type == NL_LABEL) return true;
        if (l->type != NL_INSN) return false;
        if (is_mnemonic(l, "BCC") || is_mnemonic(l, "BCS") ||
            is_mnemonic(l, "ADC") || is_mnemonic(l, "SBC") ||
            is_mnemonic(l, "ROL") || is_mnemonic(l, "ROR") ||
            is_mnemonic(l, "PHP") || is_mnemonic(l, "XCE"))
            return false;
        if (is_mnemonic(l, "CLC") || is_mnemonic(l, "SEC") ||
            is_mnemonic(l, "ASL") || is_mnemonic(l, "LSR") ||
            is_mnemonic(l, "CMP") || is_mnemonic(l, "CPX") ||
            is_mnemonic(l, "CPY"))
            return true;
        if (is_mnemonic(l, "BRA") || is_mnemonic(l, "BRL") ||
            is_mnemonic(l, "JMP") || is_mnemonic(l, "JSL") ||
            is_mnemonic(l, "JSR") || is_mnemonic(l, "RTL") ||
            is_mnemonic(l, "RTS"))
            return true;
        /* BEQ/BNE/BMI/BPL/BVC/BVS: the taken edge reaches a label;
         * keep scanning the fall-through. */
    }
    return true;    /* the buffer is one function: its end is the exit */
}

/*===========================================================================
 * Pattern 1: PHA/PLA elimination
 *
 * PHA       ; push A to stack
 * PLA       ; pop stack back to A
 * → both removed (A value unchanged, stack unchanged)
 *
 * PHA;PLA is value-preserving for A (push then pop the same value), so the
 * accumulator is always safe to leave as-is.  The ONE thing the pair changes
 * that deletion would drop is the N/Z flags: the PLA sets N/Z from the popped
 * value.  Therefore deleting is only correct when the N/Z flags are dead at
 * the PLA — some later instruction overwrites them before any branch/flag
 * consumer reads them.  Otherwise keep the pair (the PLA carries the flags).
 *===========================================================================*/

static int opt_pha_pla(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count; i++) {
        if (!is_insn(&buf->lines[i])) continue;
        if (!is_mnemonic(&buf->lines[i], "PHA")) continue;

        int j = next_insn(buf, i);
        if (j < 0) continue;

        if (is_mnemonic(&buf->lines[j], "PLA")) {
            /* Safe only if the N/Z flags the PLA would set are dead. */
            if (!nz_dead_after(buf, j)) continue;
            buf->lines[i].deleted = true;
            buf->lines[j].deleted = true;
            changes++;
        }
    }
    return changes;
}

/*===========================================================================
 * Pattern 2: PLA/PHA elimination
 *
 * PLA       ; pop stack to A   (non-destructive "peek TOS into A")
 * PHA       ; push A back to stack
 * → both removed (stack restored)
 *
 * DANGER: this pair is the canonical "peek top-of-stack into A" idiom.  The
 * PLA loads TOS into A *and* sets N/Z; the PHA restores the stack.  Deleting
 * both restores the stack but leaves A (and N/Z) holding their STALE prior
 * values — so any later reader of A or of N/Z is miscompiled.
 *
 * Deletion is correct only when BOTH the loaded A value and the N/Z flags it
 * sets are provably dead at the PHA — i.e. a following instruction overwrites
 * A before reading it, and likewise overwrites N/Z before any branch reads
 * them.  Otherwise keep the pair.
 *===========================================================================*/

static int opt_pla_pha(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count; i++) {
        if (!is_insn(&buf->lines[i])) continue;
        if (!is_mnemonic(&buf->lines[i], "PLA")) continue;

        int j = next_insn(buf, i);
        if (j < 0) continue;

        if (is_mnemonic(&buf->lines[j], "PHA")) {
            /* Both the peeked A value and its N/Z flags must be dead. */
            if (!a_dead_after(buf, j)) continue;
            if (!nz_dead_after(buf, j)) continue;
            buf->lines[i].deleted = true;
            buf->lines[j].deleted = true;
            changes++;
        }
    }
    return changes;
}

/*===========================================================================
 * Pattern 3: Redundant load after store (direct page)
 *
 * STA dp    ; store A to direct page
 * LDA dp    ; load from same DP location
 * → remove the LDA (A already holds the value)
 *
 * The value in A is preserved by STA, so deleting the LDA is safe for A.
 * The ONE thing the LDA does that STA does not is set the N/Z flags from the
 * loaded value.  Deleting it therefore drops those flags — so it is only legal
 * when the flags are provably dead (redefined before any branch/flag-consumer
 * reads them).  Otherwise the flags a later BEQ/BMI reads would be stale (e.g.
 * an intervening CMP), miscompiling the branch, so keep the LDA.
 *===========================================================================*/

/* Ledger CG-peep-accdp.  Did the instruction just before the store at `i`
 * (same block) set N and Z from A?  Then the store, which changes neither,
 * leaves them as a reload of what it stored would set them. */
static bool nz_is_a_before(const native_buffer_t *buf, int i) {
    static const char *const from_a[] = { "LDA", "AND", "ORA", "EOR", "ADC", "SBC", "PLA",
                                          "TXA", "TYA", "TSC", "TDC", "INA", "DEA", NULL };
    for (int k = i - 1; k >= 0; k--) {
        const native_line_t *l = &buf->lines[k];
        if (l->deleted || l->type == NL_COMMENT || l->type == NL_BLANK) continue;
        if (l->type != NL_INSN) return false;
        for (int m = 0; from_a[m]; m++)
            if (is_mnemonic(l, from_a[m])) return true;
        if ((is_mnemonic(l, "ASL") || is_mnemonic(l, "LSR") || is_mnemonic(l, "ROL") ||
             is_mnemonic(l, "ROR") || is_mnemonic(l, "INC") || is_mnemonic(l, "DEC")) &&
            (l->operand[0] == 0 || strcmp(l->operand, "A") == 0))
            return true;
        return false;
    }
    return false;
}

static int opt_store_load_dp(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count; i++) {
        if (!is_insn(&buf->lines[i])) continue;
        if (!is_mnemonic(&buf->lines[i], "STA")) continue;
        if (buf->lines[i].mode != AM_DIRECT) continue;

        int j = next_insn(buf, i);
        /* CG-peep-accdp: past other stores that cannot overlap the slot (to
         * a named global, never in the frame, or to direct page two bytes
         * clear of it).  A store changes neither A nor the flags. */
        while (j >= 0 && (is_mnemonic(&buf->lines[j], "STA") || is_mnemonic(&buf->lines[j], "STX") ||
                          is_mnemonic(&buf->lines[j], "STY") || is_mnemonic(&buf->lines[j], "STZ")) &&
               (buf->lines[j].mode == AM_ABSOLUTE ||
                (buf->lines[j].mode == AM_DIRECT &&
                 (buf->lines[j].dp_offset + 2 <= buf->lines[i].dp_offset ||
                  buf->lines[i].dp_offset + 2 <= buf->lines[j].dp_offset))))
            j = next_insn(buf, j);
        if (j < 0) continue;

        if (is_mnemonic(&buf->lines[j], "LDA") &&
            buf->lines[j].mode == AM_DIRECT &&
            buf->lines[j].dp_offset == buf->lines[i].dp_offset) {
            if (load_is_volatile(&buf->lines[j])) continue;
            if (!nz_dead_after(buf, j) && !nz_is_a_before(buf, i)) continue;  /* LDA's N/Z flags are live */
            buf->lines[j].deleted = true;
            changes++;
        }
    }
    return changes;
}

/*===========================================================================
 * Pattern 4: Redundant load after store (absolute)
 *
 * STA abs   ; store A to absolute address
 * LDA abs   ; load from same address
 * → remove the LDA
 *===========================================================================*/

static int opt_store_load_abs(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count; i++) {
        if (!is_insn(&buf->lines[i])) continue;
        if (!is_mnemonic(&buf->lines[i], "STA")) continue;
        if (buf->lines[i].mode != AM_ABSOLUTE) continue;

        int j = next_insn(buf, i);
        if (j < 0) continue;

        if (is_mnemonic(&buf->lines[j], "LDA") &&
            buf->lines[j].mode == AM_ABSOLUTE &&
            strcmp(buf->lines[j].operand, buf->lines[i].operand) == 0) {
            if (load_is_volatile(&buf->lines[j])) continue;
            /* STA leaves A intact; only the LDA's N/Z result is at stake.
             * Elide only when those flags are provably dead. */
            if (!nz_dead_after(buf, j) && !nz_is_a_before(buf, i)) continue;
            buf->lines[j].deleted = true;
            changes++;
        }
    }
    return changes;
}

/*===========================================================================
 * Pattern 5: LDA #imm + PHA → PEA #imm
 *
 * LDA #$XXXX    ; load immediate
 * PHA           ; push A
 * → PEA #$XXXX  (single instruction, doesn't clobber A)
 *
 * Note: PEA is actually "PEA addr" with absolute addressing, not immediate.
 * In asmiigs syntax: PEA #$XXXX pushes the immediate value.
 *===========================================================================*/

/* True when the accumulator is 8-bit at `pos`: the nearest SEP/REP before
 * it in the block is a SEP that sets M.  A label ends the scan, and code at
 * a label runs with M=0 in this emitter, the assumption pattern 9 makes. */
static bool acc8_at(const native_buffer_t *buf, int pos) {
    for (int i = pos - 1; i >= 0; i--) {
        const native_line_t *l = &buf->lines[i];
        if (l->deleted) continue;
        if (l->type == NL_COMMENT || l->type == NL_BLANK) continue;
        if (l->type != NL_INSN) return false;
        if (is_mnemonic(l, "SEP") || is_mnemonic(l, "REP")) {
            if (!(l->imm_value & 0x20)) continue;   /* X/flags only: M kept */
            return is_mnemonic(l, "SEP");
        }
    }
    return false;
}

static int opt_lda_pha_to_pea(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count; i++) {
        if (!is_insn(&buf->lines[i])) continue;
        if (!is_mnemonic(&buf->lines[i], "LDA")) continue;
        if (buf->lines[i].mode != AM_IMMEDIATE) continue;

        int j = next_insn(buf, i);
        if (j < 0) continue;

        /* PEA leaves A and N/Z as they were before the LDA, so the pair
         * folds only when nothing after the PHA reads either (ledger
         * CG-08: `LDA #0 / PHA / PHA` pushed a stale A the second time).
         * PEA always pushes two bytes; an 8-bit PHA pushes one. */
        if (is_mnemonic(&buf->lines[j], "PHA") &&
            a_dead_after(buf, j) && nz_dead_after(buf, j) &&
            !acc8_at(buf, i)) {
            /* Replace LDA #imm with PEA #imm and delete PHA */
            snprintf(buf->lines[i].full_line, sizeof(buf->lines[i].full_line),
                     "        PEA #$%04X\n",
                     (unsigned)buf->lines[i].imm_value & 0xFFFF);
            strcpy(buf->lines[i].mnemonic, "PEA");
            buf->lines[j].deleted = true;
            changes++;
        }
    }
    return changes;
}

/*===========================================================================
 * Pattern 9: LDA dp + PHA → PEI dp
 *
 * LDA dp        ; A = word at direct page
 * PHA           ; push that word
 * → PEI dp      ; push the same word, A unchanged
 *
 * Bytes 3 → 2. Opcode-table cycles: LDA dp is 3 and PHA is 3 (6), and
 * each costs one more when M=0, so the 16-bit pair is 8. PEI is 6 and
 * always pushes 16 bits. This emitter's word loads run with M=0.
 *
 * Runs after the store/reload fold. STA dp / LDA dp / PHA has already
 * deleted the LDA and kept PHA, which is one byte and uses the value
 * still in A. Turning that into PEI would be a longer reload.
 *
 * PEI does not write A or N/Z (the LDA did, and PHA kept both). Skip
 * the rewrite when either is still live.
 *===========================================================================*/

static int opt_lda_dp_pha_to_pei(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count; i++) {
        if (!is_insn(&buf->lines[i])) continue;
        if (!is_mnemonic(&buf->lines[i], "LDA")) continue;
        if (buf->lines[i].mode != AM_DIRECT) continue;
        if (buf->lines[i].long_text) continue;

        int j = next_insn(buf, i);
        if (j < 0) continue;
        if (!is_mnemonic(&buf->lines[j], "PHA")) continue;
        if (!a_dead_after(buf, j) || !nz_dead_after(buf, j)) continue;

        snprintf(buf->lines[i].full_line, sizeof(buf->lines[i].full_line),
                 "        PEI %d\n", buf->lines[i].dp_offset);
        strcpy(buf->lines[i].mnemonic, "PEI");
        buf->lines[i].mode = AM_OTHER;
        buf->lines[j].deleted = true;
        changes++;
    }
    return changes;
}

/* STA dp / PEI dp → STA dp / PHA. A still holds the stored word, so the
 * reload does not need to read memory. PHA is one byte; PEI is two.
 * Adjacent only: a write between them could change the slot. */
static int opt_sta_pei_to_pha(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count; i++) {
        if (!is_insn(&buf->lines[i])) continue;
        if (!is_mnemonic(&buf->lines[i], "STA")) continue;
        if (buf->lines[i].mode != AM_DIRECT) continue;

        int j = next_insn(buf, i);
        if (j < 0) continue;
        if (!is_mnemonic(&buf->lines[j], "PEI")) continue;
        if (buf->lines[j].dp_offset != buf->lines[i].dp_offset) continue;
        if (buf->lines[j].operand[0] < '0' || buf->lines[j].operand[0] > '9')
            continue;
        /* PEI pushes two bytes; an 8-bit PHA pushes one. */
        if (acc8_at(buf, i)) continue;
        if (load_is_volatile(&buf->lines[j])) continue;

        snprintf(buf->lines[j].full_line, sizeof(buf->lines[j].full_line),
                 "        PHA\n");
        strcpy(buf->lines[j].mnemonic, "PHA");
        buf->lines[j].mode = AM_IMPLIED;
        buf->lines[j].operand[0] = '\0';
        changes++;
    }
    return changes;
}

/* PEI dp / PLA → LDA dp. The push exists only to be popped back into A.
 * LDA sets the same N/Z PLA would. Adjacent only. */
static int opt_pei_pla_to_lda(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count; i++) {
        if (!is_insn(&buf->lines[i])) continue;
        if (!is_mnemonic(&buf->lines[i], "PEI")) continue;
        if (buf->lines[i].operand[0] < '0' || buf->lines[i].operand[0] > '9')
            continue;

        int j = next_insn(buf, i);
        if (j < 0) continue;
        if (!is_mnemonic(&buf->lines[j], "PLA")) continue;
        /* An 8-bit PLA pops one of PEI's two bytes. */
        if (acc8_at(buf, i)) continue;

        snprintf(buf->lines[i].full_line, sizeof(buf->lines[i].full_line),
                 "        LDA %d\n", buf->lines[i].dp_offset);
        strcpy(buf->lines[i].mnemonic, "LDA");
        buf->lines[i].mode = AM_DIRECT;
        buf->lines[j].deleted = true;
        changes++;
    }
    return changes;
}

/*===========================================================================
 * Pattern 6: TSC/CLC/ADC consolidation
 *
 * When adjusting the stack pointer with TSC/CLC/ADC #n1/TCS followed
 * later by another TSC/CLC/ADC #n2/TCS, merge them into a single
 * TSC/CLC/ADC #(n1+n2)/TCS.
 *
 * This is common in function epilogues where we pop locals then params.
 *===========================================================================*/

static int opt_stack_adjust_merge(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count - 7; i++) {
        native_line_t *l = &buf->lines[i];
        if (!is_insn(l) || !is_mnemonic(l, "TSC")) continue;

        /* Check for TSC, CLC, ADC #n1, TCS pattern */
        int j1 = next_insn(buf, i);
        if (j1 < 0 || !is_mnemonic(&buf->lines[j1], "CLC")) continue;
        int j2 = next_insn(buf, j1);
        if (j2 < 0 || !is_mnemonic(&buf->lines[j2], "ADC")) continue;
        if (buf->lines[j2].mode != AM_IMMEDIATE) continue;
        int j3 = next_insn(buf, j2);
        if (j3 < 0 || !is_mnemonic(&buf->lines[j3], "TCS")) continue;

        /* Check for second TSC, CLC, ADC #n2, TCS immediately after */
        int k0 = next_insn(buf, j3);
        if (k0 < 0 || !is_mnemonic(&buf->lines[k0], "TSC")) continue;
        int k1 = next_insn(buf, k0);
        if (k1 < 0 || !is_mnemonic(&buf->lines[k1], "CLC")) continue;
        int k2 = next_insn(buf, k1);
        if (k2 < 0 || !is_mnemonic(&buf->lines[k2], "ADC")) continue;
        if (buf->lines[k2].mode != AM_IMMEDIATE) continue;
        int k3 = next_insn(buf, k2);
        if (k3 < 0 || !is_mnemonic(&buf->lines[k3], "TCS")) continue;

        /* The merged add's carry out can differ from the second one's. */
        if (!c_dead_after(buf, k3)) continue;

        /* Merge: add the two ADC values, update first, delete second sequence */
        int32_t total = buf->lines[j2].imm_value + buf->lines[k2].imm_value;
        buf->lines[j2].imm_value = total;
        snprintf(buf->lines[j2].full_line, sizeof(buf->lines[j2].full_line),
                 "        ADC #$%04X\n", (unsigned)total & 0xFFFF);
        snprintf(buf->lines[j2].operand, sizeof(buf->lines[j2].operand),
                 "#$%04X", (unsigned)total & 0xFFFF);

        buf->lines[k0].deleted = true;
        buf->lines[k1].deleted = true;
        buf->lines[k2].deleted = true;
        buf->lines[k3].deleted = true;
        changes++;
    }
    return changes;
}

/*===========================================================================
 * Pattern 7: Redundant STA to stack followed by read
 *
 * STA 1,S   ; store to stack
 * LDA 1,S   ; load from same stack position
 * → remove the LDA (A already has the value)
 *===========================================================================*/

static int opt_store_load_stack(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count; i++) {
        if (!is_insn(&buf->lines[i])) continue;
        if (!is_mnemonic(&buf->lines[i], "STA")) continue;
        if (buf->lines[i].mode != AM_STACK_REL) continue;

        int j = next_insn(buf, i);
        if (j < 0) continue;

        if (is_mnemonic(&buf->lines[j], "LDA") &&
            buf->lines[j].mode == AM_STACK_REL &&
            buf->lines[j].stack_offset == buf->lines[i].stack_offset) {
            if (load_is_volatile(&buf->lines[j])) continue;
            /* STA leaves A intact; only the LDA's N/Z result is at stake.
             * Elide only when those flags are provably dead. */
            if (!nz_dead_after(buf, j)) continue;
            buf->lines[j].deleted = true;
            changes++;
        }
    }
    return changes;
}

/*===========================================================================
 * Pattern 8: Redundant CMP #$0000 after PLA
 *
 * PLA           ; loads value into A — sets N and Z flags
 * CMP #$0000    ; compare A with 0 — sets N and Z flags (redundant)
 * BEQ target    ; branch if zero
 * → PLA ; BEQ target (CMP removed — PLA already set the flags)
 *
 * This pattern arises from FJP/TJP codegen: PLA + CMP #0 + BEQ/BNE.
 * PLA inherently sets Z flag if the loaded value is zero.
 *===========================================================================*/

static int opt_redundant_cmp_zero(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count; i++) {
        if (!is_insn(&buf->lines[i])) continue;
        if (!is_mnemonic(&buf->lines[i], "CMP")) continue;
        if (buf->lines[i].mode != AM_IMMEDIATE) continue;
        if (buf->lines[i].imm_value != 0) continue;

        /* Check that the previous instruction sets flags correctly.
         * PLA, INA, DEA, and arithmetic instructions all set N/Z. */
        int p = -1;
        for (int k = i - 1; k >= 0; k--) {
            if (buf->lines[k].deleted) continue;
            if (buf->lines[k].type == NL_COMMENT || buf->lines[k].type == NL_BLANK) continue;
            if (buf->lines[k].type == NL_INSN) { p = k; break; }
            break;  /* Label or directive — stop */
        }
        if (p < 0) continue;

        /* CMP #0 also sets C, which the producer may leave otherwise. */
        if (!c_dead_after(buf, i)) continue;

        /* These mnemonics all set the Z flag based on the result */
        if (is_mnemonic(&buf->lines[p], "PLA") ||
            is_mnemonic(&buf->lines[p], "LDA") ||
            is_mnemonic(&buf->lines[p], "INA") ||
            is_mnemonic(&buf->lines[p], "DEA") ||
            is_mnemonic(&buf->lines[p], "AND") ||
            is_mnemonic(&buf->lines[p], "ORA") ||
            is_mnemonic(&buf->lines[p], "EOR") ||
            is_mnemonic(&buf->lines[p], "ADC") ||
            is_mnemonic(&buf->lines[p], "SBC")) {
            buf->lines[i].deleted = true;
            changes++;
        }
    }
    return changes;
}

/*===========================================================================
 * Pattern 9: Extended redundant load elimination
 *
 * LDA X        ; load from X
 * <safe ops>   ; instructions that don't modify A or X
 * LDA X        ; redundant reload
 * → delete second LDA
 *
 * "Safe ops" between the two LDAs: STA (to different location), PHA, PHX,
 * PHY, SEC, CLC, comments. Any instruction that modifies A, or a label,
 * or a branch, breaks the chain.
 *===========================================================================*/

static bool modifies_a(const native_line_t *l) {
    if (l->type != NL_INSN || l->deleted) return false;
    /* Instructions that modify A */
    return is_mnemonic(l, "LDA") || is_mnemonic(l, "PLA") ||
           is_mnemonic(l, "TXA") || is_mnemonic(l, "TYA") ||
           is_mnemonic(l, "TSC") || is_mnemonic(l, "TDC") ||
           is_mnemonic(l, "ADC") || is_mnemonic(l, "SBC") ||
           is_mnemonic(l, "AND") || is_mnemonic(l, "ORA") ||
           is_mnemonic(l, "EOR") || is_mnemonic(l, "INA") ||
           is_mnemonic(l, "DEA") || is_mnemonic(l, "ASL") ||
           is_mnemonic(l, "LSR") || is_mnemonic(l, "ROL") ||
           is_mnemonic(l, "ROR") || is_mnemonic(l, "XBA");
}

static bool is_branch_mnemonic(const native_line_t *l) {
    if (l->type != NL_INSN || l->deleted) return false;
    return is_mnemonic(l, "BRA") || is_mnemonic(l, "BEQ") ||
           is_mnemonic(l, "BNE") || is_mnemonic(l, "BCC") ||
           is_mnemonic(l, "BCS") || is_mnemonic(l, "BMI") ||
           is_mnemonic(l, "BPL") || is_mnemonic(l, "BVS") ||
           is_mnemonic(l, "BVC") || is_mnemonic(l, "JMP") ||
           is_mnemonic(l, "JSL") || is_mnemonic(l, "JSR") ||
           is_mnemonic(l, "BRL") || is_mnemonic(l, "RTL") ||
           is_mnemonic(l, "RTS") || is_mnemonic(l, "RTI");
}

static bool same_load_operand(const native_line_t *a, const native_line_t *b) {
    if (a->mode != b->mode) return false;
    switch (a->mode) {
        case AM_DIRECT:    return a->dp_offset == b->dp_offset;
        case AM_ABSOLUTE:  return strcmp(a->operand, b->operand) == 0;
        case AM_IMMEDIATE: return a->imm_value == b->imm_value;
        case AM_STACK_REL: return a->stack_offset == b->stack_offset;
        default:           return false;
    }
}

/* Check if STA could modify the memory location that LDA reads */
static bool sta_clobbers_load(const native_line_t *sta, const native_line_t *lda) {
    /* If they have the same addressing mode and operand, it clobbers */
    if (sta->mode == lda->mode) {
        switch (sta->mode) {
            case AM_DIRECT:    return sta->dp_offset == lda->dp_offset;
            case AM_ABSOLUTE:  return strcmp(sta->operand, lda->operand) == 0;
            case AM_STACK_REL: return sta->stack_offset == lda->stack_offset;
            default:           return true; /* conservative */
        }
    }
    return false; /* Different address spaces — safe */
}

/* May `l` sit between two loads of `ld` without changing A, the loaded
 * memory, or what the operand names?  A whitelist (ledger CG-10): memory
 * read-modify-writes (INC/DEC/TSB/TRB), block moves, stack, direct-page,
 * data-bank and width changes, and anything not listed end the scan. */
static bool reload_transparent(const native_line_t *l, const native_line_t *ld) {
    if (is_mnemonic(l, "CLC") || is_mnemonic(l, "SEC") ||
        is_mnemonic(l, "CLV") || is_mnemonic(l, "NOP") ||
        is_mnemonic(l, "TAX") || is_mnemonic(l, "TAY") ||
        is_mnemonic(l, "TXY") || is_mnemonic(l, "TYX") ||
        is_mnemonic(l, "INX") || is_mnemonic(l, "DEX") ||
        is_mnemonic(l, "INY") || is_mnemonic(l, "DEY") ||
        is_mnemonic(l, "CMP") || is_mnemonic(l, "CPX") ||
        is_mnemonic(l, "CPY") || is_mnemonic(l, "BIT") ||
        is_mnemonic(l, "LDX") || is_mnemonic(l, "LDY"))
        return true;
    if (is_mnemonic(l, "PHA") || is_mnemonic(l, "PHX") || is_mnemonic(l, "PHY"))
        return ld->mode != AM_STACK_REL;
    if (is_mnemonic(l, "STA")) {
        /* A store of A itself leaves an identical location identical.
         * Indirect, indexed and long stores can reach any byte; a word
         * store one byte off overlaps; the frame is both direct page and
         * stack, so a store in the other of those two modes may overlap. */
        if (strchr(l->operand, '(') || strchr(l->operand, '[') ||
            strchr(l->operand, ',') || strchr(l->operand, '+') ||
            strchr(l->operand, '-') || l->operand[0] == '>')
            return false;
        if (l->mode == AM_DIRECT && ld->mode == AM_DIRECT)
            return l->dp_offset == ld->dp_offset ||
                   (l->dp_offset != ld->dp_offset + 1 &&
                    l->dp_offset != ld->dp_offset - 1);
        if (l->mode == AM_STACK_REL && ld->mode == AM_STACK_REL)
            return l->stack_offset == ld->stack_offset ||
                   (l->stack_offset != ld->stack_offset + 1 &&
                    l->stack_offset != ld->stack_offset - 1);
        if ((l->mode == AM_DIRECT && ld->mode == AM_STACK_REL) ||
            (l->mode == AM_STACK_REL && ld->mode == AM_DIRECT))
            return false;
        return l->mode == AM_DIRECT || l->mode == AM_ABSOLUTE ||
               l->mode == AM_STACK_REL;
    }
    return false;
}

static int opt_extended_redundant_load(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count; i++) {
        if (!is_insn(&buf->lines[i])) continue;
        if (!is_mnemonic(&buf->lines[i], "LDA")) continue;
        /* Identical text is not an identical effective address for indexed
         * or indirect loads. For example, LDY between two LDA [$02],Y
         * instructions selects a different word of a wide value. Pointer
         * memory can change too, and may refer to volatile I/O. Keep these
         * loads until this pass can prove address and access stability. */
        if (strchr(buf->lines[i].operand, '[') ||
            strchr(buf->lines[i].operand, '(') ||
            strchr(buf->lines[i].operand, ',')) continue;
        if (load_is_volatile(&buf->lines[i])) continue;

        /* Scan forward for another LDA with the same operand */
        bool safe = true;
        bool nz_clobbered = false;  /* did anything between the LDAs touch N/Z? */
        for (int j = i + 1; j < buf->count && j < i + 20; j++) {
            native_line_t *l = &buf->lines[j];
            if (l->deleted) continue;
            if (l->type == NL_COMMENT || l->type == NL_BLANK) continue;
            if (l->type == NL_LABEL) break;  /* Label breaks safety */

            if (l->type != NL_INSN) break;

            /* Check if this is the matching redundant LDA */
            if (is_mnemonic(l, "LDA") && same_load_operand(&buf->lines[i], l)) {
                /* The reload is redundant for A (nothing between changed it).
                 * Deleting it is flag-correct when EITHER nothing between the
                 * two LDAs clobbered N/Z (the first LDA's flags already equal
                 * what the second would set — e.g. an intervening STA), OR the
                 * reload's flags are dead.  The unsafe case is an intervening
                 * flag-modifier (CMP/BIT) whose result a later branch reads:
                 * LDA/CMP/LDA/BEQ must keep the second LDA. */
                if (safe && (!nz_clobbered || nz_dead_after(buf, j))) {
                    l->deleted = true;
                    changes++;
                }
                break;
            }

            /* Check if this instruction breaks safety */
            if (modifies_a(l)) break;           /* A was changed */
            if (!reload_transparent(l, &buf->lines[i])) break;   /* CG-10 */
            if (defines_nz(l)) nz_clobbered = true;  /* CMP/BIT/etc. touched N/Z */
            if (is_branch_mnemonic(l)) break;   /* Control flow change */

            /* STA to same location would invalidate if it's stack-relative
             * and the stack changed (PHA/PLA), but we already break on PLA */
            if (is_mnemonic(l, "STA") && sta_clobbers_load(l, &buf->lines[i])) {
                /* Store to the same location we loaded from — value may change
                 * if something else modifies it. But since A holds our value
                 * and we're storing A there, it's still fine. Continue. */
            }

            /* Sound aliasing guard: a memory write between the two loads can
             * change the cached value unless provably disjoint.  The mode enum
             * here is coarse (indirect stores parse as ABSOLUTE/OTHER), so
             * detect indirection from the operand text ('(' or '[').
             *  - indirect stores (STA/STX/STY/STZ via a pointer) can alias the
             *    loaded location;
             *  - STX/STY/STZ can write the loaded location with a non-A value.
             * A direct STA is either to the same location (handled above, keeps
             * A valid) or to a disjoint location, so it is safe to skip. */
            if (is_mnemonic(l, "STA") || is_mnemonic(l, "STX") ||
                is_mnemonic(l, "STY") || is_mnemonic(l, "STZ")) {
                /* A numeric long address can name any byte, the loaded
                 * one included (CG-03). */
                bool indirect = (strchr(l->operand, '(') != NULL ||
                                 strchr(l->operand, '[') != NULL ||
                                 (l->operand[0] == '>' && l->operand[1] == '$'));
                bool is_xyz = is_mnemonic(l, "STX") || is_mnemonic(l, "STY") ||
                              is_mnemonic(l, "STZ");
                if (indirect || is_xyz) break;
            }

            /* PHA modifies stack — if our LDA is stack-relative, break */
            if (is_mnemonic(l, "PHA") || is_mnemonic(l, "PHX") ||
                is_mnemonic(l, "PHY")) {
                if (buf->lines[i].mode == AM_STACK_REL) {
                    safe = false;
                    break;
                }
            }
        }
    }
    return changes;
}

/*===========================================================================
 * Pattern 10: SEC/SBC + CLC/ADC stack frame merging
 *
 * TSC          ; prologue: allocate locals
 * SEC
 * SBC #n1
 * TCS
 * ...
 * TSC          ; epilogue: deallocate
 * CLC
 * ADC #n2
 * TCS
 *
 * When n1 == n2 (alloc + dealloc of same size), and nothing between
 * the two sequences uses the stack pointer for locals, this is fine.
 *
 * But the real win is merging ADJACENT stack adjustments:
 * TSC/CLC/ADC #n1/TCS  followed by  TSC/SEC/SBC #n2/TCS
 * → TSC/CLC/ADC #(n1-n2)/TCS  (net adjustment)
 *
 * Or: TSC/SEC/SBC #n1/TCS followed by TSC/SEC/SBC #n2/TCS
 * → TSC/SEC/SBC #(n1+n2)/TCS
 *===========================================================================*/

static int opt_stack_adjust_merge_extended(native_buffer_t *buf) {
    int changes = 0;

    for (int i = 0; i < buf->count - 7; i++) {
        native_line_t *l = &buf->lines[i];
        if (!is_insn(l) || !is_mnemonic(l, "TSC")) continue;

        /* Detect first pattern: TSC, SEC, SBC #n1, TCS */
        int j1 = next_insn(buf, i);
        if (j1 < 0 || !is_mnemonic(&buf->lines[j1], "SEC")) continue;
        int j2 = next_insn(buf, j1);
        if (j2 < 0 || !is_mnemonic(&buf->lines[j2], "SBC")) continue;
        if (buf->lines[j2].mode != AM_IMMEDIATE) continue;
        int j3 = next_insn(buf, j2);
        if (j3 < 0 || !is_mnemonic(&buf->lines[j3], "TCS")) continue;

        /* Check for second TSC pattern immediately after */
        int k0 = next_insn(buf, j3);
        if (k0 < 0 || !is_mnemonic(&buf->lines[k0], "TSC")) continue;
        int k1 = next_insn(buf, k0);
        if (k1 < 0) continue;
        {
            /* The merged sequence's carry out can differ. */
            int last = next_insn(buf, next_insn(buf, k1));
            if (last < 0 || !c_dead_after(buf, last)) continue;
        }

        /* Second pattern could be SEC/SBC or CLC/ADC */
        if (is_mnemonic(&buf->lines[k1], "SEC")) {
            int k2 = next_insn(buf, k1);
            if (k2 < 0 || !is_mnemonic(&buf->lines[k2], "SBC")) continue;
            if (buf->lines[k2].mode != AM_IMMEDIATE) continue;
            int k3 = next_insn(buf, k2);
            if (k3 < 0 || !is_mnemonic(&buf->lines[k3], "TCS")) continue;

            /* SEC/SBC #n1 + SEC/SBC #n2 → SEC/SBC #(n1+n2) */
            int32_t total = buf->lines[j2].imm_value + buf->lines[k2].imm_value;
            buf->lines[j2].imm_value = total;
            snprintf(buf->lines[j2].full_line, sizeof(buf->lines[j2].full_line),
                     "        SBC #$%04X\n", (unsigned)total & 0xFFFF);
            snprintf(buf->lines[j2].operand, sizeof(buf->lines[j2].operand),
                     "#$%04X", (unsigned)total & 0xFFFF);
            buf->lines[k0].deleted = true;
            buf->lines[k1].deleted = true;
            buf->lines[k2].deleted = true;
            buf->lines[k3].deleted = true;
            changes++;
        } else if (is_mnemonic(&buf->lines[k1], "CLC")) {
            int k2 = next_insn(buf, k1);
            if (k2 < 0 || !is_mnemonic(&buf->lines[k2], "ADC")) continue;
            if (buf->lines[k2].mode != AM_IMMEDIATE) continue;
            int k3 = next_insn(buf, k2);
            if (k3 < 0 || !is_mnemonic(&buf->lines[k3], "TCS")) continue;

            /* SEC/SBC #n1 + CLC/ADC #n2: net = n2 - n1 */
            int32_t net = buf->lines[k2].imm_value - buf->lines[j2].imm_value;
            if (net > 0) {
                /* Net positive: CLC/ADC */
                strcpy(buf->lines[j1].mnemonic, "CLC");
                snprintf(buf->lines[j1].full_line, sizeof(buf->lines[j1].full_line),
                         "        CLC\n");
                strcpy(buf->lines[j2].mnemonic, "ADC");
                buf->lines[j2].imm_value = net;
                snprintf(buf->lines[j2].full_line, sizeof(buf->lines[j2].full_line),
                         "        ADC #$%04X\n", (unsigned)net & 0xFFFF);
                snprintf(buf->lines[j2].operand, sizeof(buf->lines[j2].operand),
                         "#$%04X", (unsigned)net & 0xFFFF);
            } else if (net < 0) {
                /* Net negative: SEC/SBC */
                buf->lines[j2].imm_value = -net;
                snprintf(buf->lines[j2].full_line, sizeof(buf->lines[j2].full_line),
                         "        SBC #$%04X\n", (unsigned)(-net) & 0xFFFF);
                snprintf(buf->lines[j2].operand, sizeof(buf->lines[j2].operand),
                         "#$%04X", (unsigned)(-net) & 0xFFFF);
            } else {
                /* Net zero: remove entire first sequence too */
                buf->lines[i].deleted = true;
                buf->lines[j1].deleted = true;
                buf->lines[j2].deleted = true;
                buf->lines[j3].deleted = true;
            }
            buf->lines[k0].deleted = true;
            buf->lines[k1].deleted = true;
            buf->lines[k2].deleted = true;
            buf->lines[k3].deleted = true;
            changes++;
        }
    }
    return changes;
}

/*===========================================================================
 * Public API: Buffer management
 *===========================================================================*/

static void release_lines(native_buffer_t *buf) {
    if (!buf) return;
    for (int i = 0; i < buf->count; i++) {
        free(buf->lines[i].long_text);
        buf->lines[i].long_text = NULL;
    }
    buf->count = 0;
}

/* Ledger CG-05: the function accesses a volatile object it cannot name;
 * every load stays. */
static bool peep_volatile;

void cg_peephole_set_volatile(bool on) {
    peep_volatile = on;
}

/* Ledger TST-21: the volatile operands it names.  Global symbols, and
 * direct-page byte ranges [lo, hi) for volatile locals and parameters. */
#define PEEP_VOL_MAX 32
static char peep_vol_global[PEEP_VOL_MAX][64];
static int peep_vol_nglobals;
static int peep_vol_lo[PEEP_VOL_MAX], peep_vol_hi[PEEP_VOL_MAX];
static int peep_vol_nranges;

void cg_peephole_set_volatile_operands(const char *const *globals, int nglobals,
                                       const int *dp_lo, const int *dp_hi,
                                       int nranges) {
    peep_vol_nglobals = peep_vol_nranges = 0;
    if (nglobals > PEEP_VOL_MAX || nranges > PEEP_VOL_MAX) {
        peep_volatile = true;
        return;
    }
    for (int i = 0; i < nglobals; i++) {
        if (strlen(globals[i]) >= sizeof(peep_vol_global[0])) {
            peep_volatile = true;
            return;
        }
        strcpy(peep_vol_global[peep_vol_nglobals++], globals[i]);
    }
    for (int i = 0; i < nranges; i++) {
        peep_vol_lo[peep_vol_nranges] = dp_lo[i];
        peep_vol_hi[peep_vol_nranges++] = dp_hi[i];
    }
}

/* Does this load read a volatile object?  A direct-page word touches
 * [dp, dp+2); a stack-relative operand may reach a frame slot under another
 * name, so it counts whenever a local or parameter is volatile; a symbol
 * counts by its name with any `>`/`|` force and `+k` stripped. */
static bool load_is_volatile(const native_line_t *l) {
    if (peep_volatile) return true;
    switch (l->mode) {
        case AM_DIRECT:
            for (int i = 0; i < peep_vol_nranges; i++)
                if (l->dp_offset < peep_vol_hi[i] && peep_vol_lo[i] < l->dp_offset + 2)
                    return true;
            return false;
        case AM_STACK_REL:
            return peep_vol_nranges > 0;
        case AM_ABSOLUTE: {
            const char *p = l->operand;
            while (*p == '>' || *p == '|' || *p == '<') p++;
            size_t n = strcspn(p, "+-,");
            for (int i = 0; i < peep_vol_nglobals; i++)
                if (strlen(peep_vol_global[i]) == n &&
                    strncmp(peep_vol_global[i], p, n) == 0)
                    return true;
            return false;
        }
        default:
            return false;
    }
}

void cg_peephole_begin(void) {
    peep_volatile = false;
    peep_vol_nglobals = peep_vol_nranges = 0;
    if (!peep_buf) {
        peep_buf = calloc(1, sizeof(native_buffer_t));
    }
    release_lines(peep_buf);
}

void cg_peephole_add_line(const char *line) {
    if (!peep_buf) return;

    /* Ledger CC-07: grow rather than drop.  Only a genuine allocation failure
     * stops us now, and that returns without corrupting what is already held. */
    if (peep_buf->count >= peep_buf->capacity) {
        int cap = peep_buf->capacity ? peep_buf->capacity * 2 : INITIAL_NATIVE_LINES;
        native_line_t *p = realloc(peep_buf->lines, (size_t)cap * sizeof(native_line_t));
        if (!p) return;
        peep_buf->lines = p;
        peep_buf->capacity = cap;
    }

    native_line_t *nl = &peep_buf->lines[peep_buf->count++];
    memset(nl, 0, sizeof(*nl));
    strncpy(nl->full_line, line, sizeof(nl->full_line) - 1);
    if (strlen(line) >= sizeof(nl->full_line)) {
        /* Keep the whole line.  Should even the copy fail, end the prefix
         * with a newline rather than run into the next line. */
        nl->long_text = strdup(line);
        if (!nl->long_text) nl->full_line[sizeof(nl->full_line) - 2] = '\n';
    }
    classify_line(nl);
    /* A long line is never rewritten: a comment stays a comment (skipped by
     * every pattern), and anything else becomes a barrier, as a label is,
     * since its operand fields hold only a prefix. */
    if (nl->long_text && nl->type != NL_COMMENT && nl->type != NL_BLANK)
        nl->type = NL_LABEL;
}

int cg_peephole_optimize(void) {
    if (!peep_buf) return 0;

    int total = 0;
    int changes;
    int iterations = 0;
    const int max_iter = 10;

    do {
        changes = 0;
        /* These delete a load or replace it with a register: a store
         * then its reload, or one load reused for a later one.  Each
         * refuses a load of a volatile operand (load_is_volatile: CG-05,
         * per object since TST-21). */
        changes += opt_sta_pei_to_pha(peep_buf);
        changes += opt_pha_pla(peep_buf);
        changes += opt_pla_pha(peep_buf);
        changes += opt_store_load_dp(peep_buf);
        changes += opt_store_load_abs(peep_buf);
        changes += opt_store_load_stack(peep_buf);
        changes += opt_lda_pha_to_pea(peep_buf);
        changes += opt_lda_dp_pha_to_pei(peep_buf);
        changes += opt_pei_pla_to_lda(peep_buf);
        changes += opt_stack_adjust_merge(peep_buf);
        changes += opt_redundant_cmp_zero(peep_buf);
        changes += opt_extended_redundant_load(peep_buf);
        changes += opt_stack_adjust_merge_extended(peep_buf);
        total += changes;
        iterations++;
    } while (changes > 0 && iterations < max_iter);

    return total;
}

void cg_peephole_emit(FILE *out) {
    if (!peep_buf || !out) return;

    for (int i = 0; i < peep_buf->count; i++) {
        if (peep_buf->lines[i].deleted) continue;
        fputs(peep_buf->lines[i].long_text ? peep_buf->lines[i].long_text
                                           : peep_buf->lines[i].full_line, out);
    }
}

void cg_peephole_end(void) {
    release_lines(peep_buf);
}

void cg_peephole_free(void) {
    release_lines(peep_buf);
    if (peep_buf) free(peep_buf->lines);   /* CC-07: the line array is now owned */
    free(peep_buf);
    peep_buf = NULL;
}
