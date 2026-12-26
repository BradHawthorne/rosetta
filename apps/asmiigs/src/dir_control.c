/**
 * @file dir_control.c
 * @brief Control, listing, CPU mode, and message directive handlers
 */

#include "directives_internal.h"

static void dir_trim_ws(char *s) {
    if (!s) return;
    char *p = s;
    while (*p && DIR_ISSPACE(*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t len = strlen(s);
    while (len > 0 && DIR_ISSPACE(s[len - 1])) s[--len] = '\0';
}

static bool dir_emit_runtime_assert(codegen_t *gen, const parsed_line_t *line,
                                    const char *operand, expr_context_t *expr_ctx) {
    if (!gen || !gen->in_test_block || !operand || !*operand) return false;

    char buf[256];
    safe_strcpy(buf, operand, sizeof(buf));
    dir_trim_ws(buf);
    if (!buf[0]) return false;

    char *p = buf;
    char reg = (char)DIR_TOUPPER(*p);
    if (reg != 'A' && reg != 'X' && reg != 'Y') return false;
    p++;
    while (*p && DIR_ISSPACE(*p)) p++;

    bool not_equal = false;
    if (p[0] == '!' && p[1] == '=') {
        not_equal = true;
        p += 2;
    } else if (p[0] == '=') {
        p += 1;
        if (p[0] == '=') p += 1;
    } else {
        return false;
    }

    while (*p && DIR_ISSPACE(*p)) p++;
    if (*p == '#') p++;
    if (!*p) {
        codegen_error(gen, line->line_number, "ASSERT requires expression");
        return true;
    }

    uint32_t value = 0;
    if (!(expr_ctx && expr_ctx->pass1) && gen->pass == 2) {
        expr_result_t expr_result;
        if (expr_evaluate(p, expr_ctx, &expr_result) != 0 || !expr_result.is_resolved) {
            codegen_error(gen, line->line_number, "ASSERT: invalid expression '%s'", p);
            return true;
        }
        value = (uint32_t)expr_result.value;
    }
    bool a8 = gen->cpu_state.m_flag || gen->cpu_state.e_flag;
    bool x8 = gen->cpu_state.x_flag || gen->cpu_state.e_flag;
    bool is_8bit = (reg == 'A') ? a8 : x8;

    uint8_t cmp_op = (reg == 'A') ? 0xC9 : (reg == 'X' ? 0xE0 : 0xC0);
    emit_byte(gen, cmp_op);
    emit_byte(gen, (uint8_t)(value & 0xFF));
    if (!is_8bit) {
        emit_byte(gen, (uint8_t)((value >> 8) & 0xFF));
    }

    /* Branch over failure trap */
    emit_byte(gen, not_equal ? 0xD0 : 0xF0); /* BNE / BEQ */
    emit_byte(gen, 0x02); /* Skip COP #imm */

    /* COP #$AA - runtime assert failure trap */
    emit_byte(gen, 0x02);
    emit_byte(gen, 0xAA);

    if (gen->listing_on) {
        printf("; ASSERT runtime %c %s %s\n", reg, not_equal ? "!=" : "==", p);
    }

    return true;
}


/* ASM-245: one PRINT option word, case-insensitive. */
static bool dc_word_is(const char *w, size_t n, const char *kw) {
    size_t k = strlen(kw);
    if (n != k) return false;
    for (size_t i = 0; i < n; i++)
        if (toupper((unsigned char)w[i]) != kw[i]) return false;
    return true;
}

int dir_process_control(codegen_t *gen, const parsed_line_t *line,
                        directive_id_t dir, const char *label,
                        const char *operand, expr_context_t *expr_ctx) {
    expr_result_t expr_result;

    switch (dir) {
        case DIR_LONGA: {
            bool on = (strcasecmp_portable(operand, "ON") == 0) ||
                      (strcasecmp_portable(operand, "1") == 0);
            cpu_state_set_longa(&gen->cpu_state, on);
            break;
        }

        case DIR_LONGI:
        case DIR_LONGX: {
            /* LONGI and LONGX are both aliases for setting index register size */
            bool on = (strcasecmp_portable(operand, "ON") == 0) ||
                      (strcasecmp_portable(operand, "1") == 0);
            cpu_state_set_longi(&gen->cpu_state, on);
            break;
        }

        /* Ledger ASM-24.  `SHORTA`/`SHORTI` (and the `LONGA_ON`/`_OFF`
         * spellings, and ORCA's `M8`/`M16`/`X8`/`X16`) had table rows
         * pointing at ids whose ONLY implementation lives in
         * `dir_disabled.c` -- a file that is entirely inside `#if 0` and
         * is not compiled.  They dispatched to nothing and were silently
         * ignored, so `SHORTA` followed by `lda #1` still assembled the
         * 16-bit form `A9 01 00`: three bytes where every other 65816
         * assembler emits two, with exit 0.  The bodies below are the
         * disabled ones, calling the same `cpu_state_set_*` the live
         * `LONGA`/`LONGI` cases above call. */
        case DIR_LONGA_ON:
            cpu_state_set_longa(&gen->cpu_state, true);
            break;

        case DIR_LONGA_OFF:
            cpu_state_set_longa(&gen->cpu_state, false);
            break;

        case DIR_LONGI_ON:
            cpu_state_set_longi(&gen->cpu_state, true);
            break;

        case DIR_LONGI_OFF:
            cpu_state_set_longi(&gen->cpu_state, false);
            break;

        /* Ledger ASM-24.  `NOLIST` was in the parser whitelist with no row
         * in the dispatch table at all, so it reported `Unknown directive`.
         * It cannot be an alias of `DIR_LIST`: that case turns listing ON
         * when the operand is absent, which is the opposite. */
        case DIR_NOLIST:
            gen->listing_on = false;
            break;

        case DIR_MX: {
            expr_evaluate(operand, expr_ctx, &expr_result);
            int mx = expr_result.value & 0x03;
            gen->cpu_state.m_flag = (mx & 0x02) ? true : false;
            gen->cpu_state.x_flag = (mx & 0x01) ? true : false;
            gen->cpu_state.e_flag = false;
            break;
        }

        case DIR_ERROR: {
            /* Ledger ASM-33.  AERROR is ORCA's assembly-time assertion, and the
             * corpus uses it almost exclusively to assert a LAYOUT fact:
             *   if loader_end-procstart < $C80 goto .loader_pad
             *   aerror 'P8 ERROR: loader overflows $2C80'
             * Pass 1 lays code out conservatively (every relative branch sized
             * long) and the settle walk then tightens it -- P8's loader measures
             * over $C80 on the pass-1 layout and exactly $C3E once settled.
             * Reporting on the provisional layout was therefore a false error,
             * and a self-sealing one: `if (settle_on && ctx->error_count > 0)
             * settle_on = false` means a pass-1 error DISABLES the settle walk,
             * so the layout the assertion was wrong about is the one pass 2 then
             * uses.  Assert against the final layout only.  A genuine violation
             * still fires, from the emit pass, with the same message and the
             * same non-zero exit. */
            if (gen->pass == 2 && !gen->layout_only) {
                codegen_error(gen, line->line_number, "%s", operand);
                /* Ledger ASM-34.  AERROR printed `Error at line N: '...'` and
                 * then exited 0, having written the object -- the assembler
                 * reported the source's own abort request and shipped the
                 * artefact anyway.  codegen_error only increments gen->errors,
                 * a counter that once could be kept out of the exit status
                 * (removed, ASM-199).  That escape was right for the ~200
                 * incidental sites it was written for (INCBIN cannot open a
                 * file, FILL overflows); it is wrong here, because AERROR is not
                 * an incident, it is the SOURCE ASKING TO FAIL.  ORCA aborts the
                 * assembly on it, so gate unconditionally via fatal_errors --
                 * the same channel ASM-05 uses for "this object is guaranteed
                 * wrong". */
                gen->fatal_errors++;
            }
            break;
        }

        case DIR_END: {
            /* End of source - handled by caller */
            break;
        }

        case DIR_COPY: {
            /* APW/ORCA COPY directive - same as INCLUDE */
            /* Handled by parser/filestack */
            break;
        }

        case DIR_LOAD: {
            /* LOAD directive - symbol-only include (no code generation)
             * Reads an object file or symbol file and imports its symbols
             * without generating any code. Used for accessing equates and
             * external symbol definitions.
             *
             * Syntax: LOAD filename
             *
             * The file is parsed for:
             * - EQU/SET definitions
             * - ENTRY/EXPORT symbols
             * - Label addresses (as absolute values)
             *
             * No code bytes are emitted.
             */
            if (operand && *operand) {
                /* Note: Full implementation would:
                 * 1. Open the specified file
                 * 2. Parse it for symbol definitions only
                 * 3. Add symbols to symbol table
                 * 4. Skip all code-generating directives
                 */
            }
            break;
        }

        case DIR_MEXIT: {
            /* Exit macro early - handled by macro processor */
            break;
        }

        case DIR_LIST: {
            /* LIST ON/OFF - control listing output */
            if (!operand || strcasecmp_portable(operand, "ON") == 0) {
                gen->listing_on = true;
            } else if (strcasecmp_portable(operand, "OFF") == 0) {
                gen->listing_on = false;
            }
            break;
        }

        case DIR_PRINT: {
            /* PRINT ON/OFF/PUSH/POP/NOGEN/NOHDR - listing control (MPW style)
             * Common forms:
             *   PRINT ON        - enable listing
             *   PRINT OFF       - disable listing
             *   PRINT PUSH      - save state
             *   PRINT POP       - restore state
             *   PRINT PUSH,OFF  - save state and disable
             *   PRINT NOGEN     - disable macro expansion in listing
             *   PRINT NOHDR     - disable header printing
             *   PRINT GEN       - enable macro expansion
             * All silently accepted - actual listing not generated */
            if (!operand) {
                gen->listing_on = true;
            } else if (strcasecmp_portable(operand, "ON") == 0) {
                gen->listing_on = true;
            } else if (strcasecmp_portable(operand, "OFF") == 0) {
                gen->listing_on = false;
            }
            /* PUSH/POP/NOGEN/NOHDR/GEN - silently accepted */
            /* Ledger ASM-245.  MPW PRINT [NO]WARN: whether warnings are printed
             * (MPW 3.0 Assembler Reference, PRINT; GS.OS/P8/MliSrc.aii brackets
             * one IF with `Print NoWarn` / `Print Warn`). */
            if (operand) {
                const char *t = operand;
                while (*t) {
                    while (*t == ' ' || *t == '\t' || *t == ',') t++;
                    const char *w = t;
                    while (*t && *t != ',' && *t != ' ' && *t != '\t' && *t != ';') t++;
                    size_t n = (size_t)(t - w);
                    if (dc_word_is(w, n, "WARN")) gen->print_nowarn = false;
                    else if (dc_word_is(w, n, "NOWARN")) gen->print_nowarn = true;
                    if (*t == ';' || *t == ' ' || *t == '\t') break;
                }
            }
            break;
        }

        case DIR_TITLE: {
            /* TITLE 'text' or TTL 'text' - set listing title */
            if (operand) {
                /* Strip quotes if present */
                const char *p = operand;
                size_t len = strlen(operand);
                if ((p[0] == '\'' || p[0] == '"') && len > 2) {
                    p++;
                    len -= 2;
                }
                if (len >= sizeof(gen->listing_title)) {
                    len = sizeof(gen->listing_title) - 1;
                }
                strncpy(gen->listing_title, p, len);
                gen->listing_title[len] = '\0';
            }
            break;
        }

        case DIR_PAGE: {
            /* PAGE or EJECT - advance to next page in listing */
            gen->page_number++;
            break;
        }

        case DIR_PAGESIZE: {
            /* PAGESIZE n - set listing page size (no-op for cross-assembler) */
            break;
        }

        case DIR_NAME: {
            /* NAME - set symbolic name for proc/label (no-op for cross-assembler) */
            break;
        }

        case DIR_GEN: {
            /* GEN ON/OFF - control macro expansion in listing */
            if (!operand || strcasecmp_portable(operand, "ON") == 0) {
                gen->expand_macros = true;
            } else if (strcasecmp_portable(operand, "OFF") == 0) {
                gen->expand_macros = false;
            }
            break;
        }

        case DIR_CASE: {
            /* Case sensitivity control: CASE ON/OFF/ASIS
             * ON = case sensitive (default for ORCA)
             * OFF = case insensitive
             * ASIS = preserve case but compare insensitively
             */
            if (strcasecmp_portable(operand, "ON") == 0 ||
                strcasecmp_portable(operand, "SENSITIVE") == 0) {
                /* Enable case sensitivity */
                if (gen->symbols) {
                    symtab_set_case_sensitive(gen->symbols, true);
                }
            } else if (strcasecmp_portable(operand, "OFF") == 0 ||
                       strcasecmp_portable(operand, "INSENSITIVE") == 0) {
                /* Disable case sensitivity */
                if (gen->symbols) {
                    symtab_set_case_sensitive(gen->symbols, false);
                }
            } else if (strcasecmp_portable(operand, "ASIS") == 0 ||
                       strcasecmp_portable(operand, "OBJ") == 0 ||
                       strcasecmp_portable(operand, "OBJECT") == 0) {
                /* Preserve case but compare insensitively.
                 * Ledger ASM-case-object: MPW's CASE OBJECT is this mode.
                 * Teach's MacRez.asm says `case on` / `case object` before
                 * `dc.w ButtonItem` (E16.Dialog: buttonItem); ignored, the
                 * file stayed case-sensitive and the names went external. */
                if (gen->symbols) {
                    symtab_set_case_sensitive(gen->symbols, false);
                }
            }
            break;
        }

        case DIR_MACHINE: {
            /* Set processor mode: 65816, 65C816, 65802, 6502, 65C02
             * This affects instruction availability, validation, and default modes
             */
            cpu_target_t target = lib65816_parse_cpu(operand);
            if (target != 0) {
                codegen_set_cpu(gen, target);
            } else if (strcasecmp_portable(operand, "65802") == 0) {
                /* 65802 mode - like 65816 but with 64K limit (same opcodes) */
                codegen_set_cpu(gen, CPU_65816);
            } else {
                codegen_warning(gen, line->line_number,
                    "Unknown CPU target '%s', using 65816", operand);
                codegen_set_cpu(gen, CPU_65816);
            }
            break;
        }

        case DIR_ASSERT: {
            /* Runtime assert inside TEST blocks, compile-time otherwise */
            if (dir_emit_runtime_assert(gen, line, operand, expr_ctx)) {
                break;
            }

            expr_evaluate(operand, expr_ctx, &expr_result);
            if (expr_result.value == 0) {
                codegen_error(gen, line->line_number, "Assertion failed: %s", operand);
            }
            break;
        }

        case DIR_CODECHK:
        case DIR_DATACHK:
        case DIR_DYNCHK: {
            /* Ledger ASM-220.  ORCA/M's bank-check switches (Asm65816 2.1.0 FCODECHK,
             * FDATACHK, FDYNCHK; all ON at start).  They change only which expression
             * record an ORCA/APW object writes for a reference (FKeep SKEXP): OFF maps
             * BKEXPR to EXPR for code- or data-bank instructions, and DYNCHK OFF maps EXPR
             * and BKEXPR to LEXPR.  Before, CODECHK and DATACHK were accepted and ignored,
             * and DYNCHK was an unknown instruction. */
            bool off;
            if (operand && strcasecmp_portable(operand, "OFF") == 0) {
                off = true;
            } else if (operand && strcasecmp_portable(operand, "ON") == 0) {
                off = false;
            } else {
                /* ORCA/M takes ON or OFF only; other dialects keep the old
                 * accept-and-ignore. */
                if (gen->orca_object)
                    codegen_error(gen, line->line_number, "%s needs ON or OFF",
                                  line->mnemonic);
                break;
            }
            if (dir == DIR_CODECHK) gen->orca_codechk_off = off;
            else if (dir == DIR_DATACHK) gen->orca_datachk_off = off;
            else gen->orca_dynchk_off = off;
            break;
        }

        case DIR_OBJFILE: {
            /* OBJFILE "filename" - Set output object file name
             *
             * Specifies the output file name for the assembled object.
             * Can be used to generate multiple object files from one source.
             *
             * Syntax: OBJFILE "myprogram.o"
             * Note: Path is relative to source file or absolute
             */
            if (operand && *operand) {
                char filename[256];
                const char *start = operand;
                const char *end;

                /* Skip leading whitespace */
                while (*start && DIR_ISSPACE(*start)) start++;  /* Iteration 56 */

                /* Remove quotes if present */
                if (*start == '"' || *start == '\'') {
                    char quote = *start++;
                    end = strchr(start, quote);
                    if (end) {
                        size_t len = end - start;
                        if (len >= sizeof(filename)) len = sizeof(filename) - 1;
                        strncpy(filename, start, len);
                        filename[len] = '\0';
                    } else {
                        safe_strcpy(filename, start, sizeof(filename));
                    }
                } else {
                    /* No quotes - take until end or whitespace */
                    end = start;
                    while (*end && !DIR_ISSPACE(*end)) end++;  /* Iteration 56 */
                    size_t len = end - start;
                    if (len >= sizeof(filename)) len = sizeof(filename) - 1;
                    strncpy(filename, start, len);
                    filename[len] = '\0';
                }

                /* Store the output filename in codegen context */
                if (gen->output_file) {
                    free(gen->output_file);
                }
                gen->output_file = strdup(filename);

                if (gen->pass == 2) {
                    printf("; OBJFILE: %s\n", filename);
                }
            }
            break;
        }

        case DIR_OBJEND: {
            /* OBJEND - End current object file and flush
             *
             * Finalizes the current object file output. Useful when
             * generating multiple object files from a single source.
             *
             * All segments are finalized and written before continuing.
             */
            if (gen->pass == 2) {
                /* Finalize all segments */
                if (gen->out_seg) {
                    omf_segment_finalize(gen->out_seg);
                }
                printf("; OBJEND: Finalizing object file\n");
            }
            break;
        }

        case DIR_CRC16: {
            /* CRC16 start,end - Emit CRC-16 of data range
             *
             * Calculates CRC-16/CCITT of the specified range.
             * Polynomial: 0x1021, Init: 0xFFFF
             *
             * Syntax: CRC16 start_label,end_label
             * Output: 2 bytes
             */
            if (operand && *operand) {
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));

                char *start_str = buf;
                char *end_str = strchr(buf, ',');

                if (!end_str) {
                    codegen_error(gen, line->line_number, "CRC16 requires start,end");
                    break;
                }
                *end_str++ = '\0';

                expr_evaluate(start_str, expr_ctx, &expr_result);
                uint32_t start_addr = expr_result.value;

                expr_evaluate(end_str, expr_ctx, &expr_result);
                uint32_t end_addr = expr_result.value;

                if (gen->pass == 2) {
                    uint16_t crc = 0xFFFF;
                    uint32_t base = gen->base_address;

                    if (start_addr >= base && end_addr >= start_addr) {
                        size_t start_off = start_addr - base;
                        size_t end_off = end_addr - base;

                        if (end_off <= gen->out_seg->data_len) {
                            for (size_t i = start_off; i <= end_off; i++) {
                                uint8_t b = gen->out_seg->data[i];
                                crc ^= ((uint16_t)b << 8);
                                for (int bit = 0; bit < 8; bit++) {
                                    if (crc & 0x8000) {
                                        crc = (crc << 1) ^ 0x1021;
                                    } else {
                                        crc <<= 1;
                                    }
                                }
                            }
                        }
                    }

                    omf_segment_append_byte(gen->out_seg, crc & 0xFF);
                    omf_segment_append_byte(gen->out_seg, (crc >> 8) & 0xFF);

                    printf("; CRC16: $%06X-$%06X = $%04X\n",
                           start_addr, end_addr, crc);
                }

                gen->pc += 2;
            }
            break;
        }

        case DIR_ABSADDR: {
            /* ABSADDR ON/OFF - Force absolute addressing mode
             *
             * When ON, all memory references use absolute addressing
             * even when they could use direct page or zero page.
             * Useful when the same code runs from different DPs.
             *
             * Syntax: ABSADDR ON | ABSADDR OFF
             */
            if (operand && *operand) {
                if (strcasecmp_portable(operand, "ON") == 0 ||
                    strcasecmp_portable(operand, "1") == 0 ||
                    strcasecmp_portable(operand, "TRUE") == 0) {
                    gen->force_absolute = true;
                    if (gen->pass == 2) {
                        printf("; ABSADDR ON - forcing absolute addressing\n");
                    }
                } else if (strcasecmp_portable(operand, "OFF") == 0 ||
                           strcasecmp_portable(operand, "0") == 0 ||
                           strcasecmp_portable(operand, "FALSE") == 0) {
                    gen->force_absolute = false;
                    if (gen->pass == 2) {
                        printf("; ABSADDR OFF - using optimal addressing\n");
                    }
                }
            } else {
                /* No operand = toggle or default ON */
                gen->force_absolute = true;
            }
            break;
        }

        case DIR_RELADDR: {
            /* RELADDR ON/OFF - Force relative addressing when possible
             *
             * When ON, branches are preferred over absolute jumps
             * when the target is in range.
             *
             * Syntax: RELADDR ON | RELADDR OFF
             */
            if (operand && *operand) {
                if (strcasecmp_portable(operand, "ON") == 0 ||
                    strcasecmp_portable(operand, "1") == 0) {
                    gen->prefer_relative = true;
                    if (gen->pass == 2) {
                        printf("; RELADDR ON - preferring relative addressing\n");
                    }
                } else {
                    gen->prefer_relative = false;
                    if (gen->pass == 2) {
                        printf("; RELADDR OFF\n");
                    }
                }
            }
            break;
        }

        case DIR_DPADDR: {
            /* DPADDR ON/OFF/value - Force direct page addressing
             *
             * When ON with a value, assumes DP register is set to
             * that value and optimizes addresses in that range.
             *
             * Syntax: DPADDR $2000 | DPADDR ON | DPADDR OFF
             */
            if (operand && *operand) {
                if (strcasecmp_portable(operand, "OFF") == 0 ||
                    strcasecmp_portable(operand, "0") == 0) {
                    gen->dp_base = 0;
                    gen->dp_known = false;
                    if (gen->pass == 2) {
                        printf("; DPADDR OFF\n");
                    }
                } else if (strcasecmp_portable(operand, "ON") == 0) {
                    gen->dp_known = true;
                    if (gen->pass == 2) {
                        printf("; DPADDR ON (DP=$%04X)\n", gen->dp_base);
                    }
                } else {
                    expr_evaluate(operand, expr_ctx, &expr_result);
                    gen->dp_base = expr_result.value & 0xFF00;
                    gen->dp_known = true;
                    if (gen->pass == 2) {
                        printf("; DPADDR $%04X\n", gen->dp_base);
                    }
                }
            }
            break;
        }

        case DIR_SIZEOF: {
            /* SIZEOF symbol - Get size of symbol/structure
             *
             * Returns size in bytes based on symbol's defined type:
             * - Labels: distance to next label or end of segment
             * - EQU: 0 (constants have no size)
             * - Records: sum of field sizes
             * - DC data: size of defined data
             *
             * Result is stored in a generated equate: <label> = size
             */
            if (!label || !*label) {
                report_error(gen, "SIZEOF requires a label to store result");
                break;
            }
            if (!operand || !*operand) {
                report_error(gen, "SIZEOF requires a symbol name");
                break;
            }

            uint32_t size = 0;
            symbol_t *sym = symtab_lookup(gen->symbols, operand);

            if (!sym) {
                if (gen->pass == 2) {
                    report_error(gen, "SIZEOF: undefined symbol '%s'", operand);
                }
            } else {
                /* Determine size based on symbol type */
                switch (sym->type) {
                    case SYM_LABEL:
                        /* Find next label to compute size */
                        size = 1;  /* Size tracking not available */
                        break;
                    case SYM_EQUATE:
                        /* Constants have no storage size */
                        size = 0;
                        break;
                    default:
                        size = 0;
                        break;
                }
            }

            /* Define the result as an equate */
            dir_define_symbol(gen, label, size, SYM_CONSTANT, 0);

            if (gen->pass == 2) {
                printf("; %s = SIZEOF(%s) = %u\n", label, operand, size);
            }
            break;
        }

        case DIR_TYPEOF: {
            /* TYPEOF symbol - Get type of symbol
             *
             * Returns a numeric type code:
             * - 0 = undefined
             * - 1 = label (code address)
             * - 2 = constant (EQU value)
             * - 3 = data (DB/DW/DL defined)
             * - 4 = external (imported)
             * - 5 = macro
             * - 6 = record (structure type)
             * - 7 = register (A, X, Y, S, D, etc.)
             *
             * Result is stored in a generated equate: <label> = type
             */
            if (!label || !*label) {
                report_error(gen, "TYPEOF requires a label to store result");
                break;
            }
            if (!operand || !*operand) {
                report_error(gen, "TYPEOF requires a symbol name");
                break;
            }

            uint32_t type_code = 0;  /* 0 = undefined */
            symbol_t *sym = symtab_lookup(gen->symbols, operand);

            if (sym) {
                /* Use actual symbol_type_t values, not aliases */
                switch (sym->type) {
                    case SYM_LABEL:    type_code = 1; break;
                    case SYM_EQUATE:   type_code = 2; break;  /* Was SYM_CONSTANT */
                    case SYM_MACRO:    type_code = 5; break;
                    case SYM_LOCAL:    type_code = 1; break;  /* Treat as label */
                    default:           type_code = 0; break;
                }
                /* Check flags for external */
                if (sym->flags & SYMF_IMPORTED) type_code = 4;
            }

            /* Define the result as an equate */
            dir_define_symbol(gen, label, type_code, SYM_CONSTANT, 0);

            if (gen->pass == 2) {
                const char *type_names[] = {
                    "UNDEFINED", "LABEL", "CONSTANT", "DATA",
                    "EXTERNAL", "MACRO", "RECORD", "REGISTER"
                };
                const char *tname = type_code < 8 ? type_names[type_code] : "UNKNOWN";
                printf("; %s = TYPEOF(%s) = %u (%s)\n", label, operand, type_code, tname);
            }
            break;
        }

        case DIR_WARN: {
            /* WARN "message" - Emit user-defined warning
             *
             * Prints a warning message during assembly.
             * Does not stop assembly.
             *
             * Syntax: WARN "message text"
             *         WARN condition,"message text"
             */
            if (!operand || !*operand) {
                report_error(gen, "WARN requires a message");
                break;
            }

            /* Check for conditional warning: WARN expr,"message" */
            const char *comma = strchr(operand, ',');
            bool should_warn = true;

            if (comma) {
                /* Extract condition before comma */
                char cond_buf[256];
                size_t cond_len = comma - operand;
                if (cond_len >= sizeof(cond_buf)) cond_len = sizeof(cond_buf) - 1;
                strncpy(cond_buf, operand, cond_len);
                cond_buf[cond_len] = '\0';

                /* Skip leading spaces in condition */
                char *cond = cond_buf;
                while (*cond && DIR_ISSPACE(*cond)) cond++;  /* Iteration 56 */

                /* If not a quoted string, treat as condition */
                if (*cond != '"' && *cond != '\'') {
                    expr_evaluate(cond, expr_ctx, &expr_result);
                    should_warn = (expr_result.value != 0);
                    operand = comma + 1;
                    while (*operand && DIR_ISSPACE(*operand)) operand++;  /* Iteration 56 */
                }
            }

            if (should_warn && gen->pass == 2) {
                /* Extract message from quotes */
                const char *msg = operand;
                if (*msg == '"' || *msg == '\'') {
                    msg++;
                    size_t len = strlen(msg);
                    if (len > 0 && (msg[len-1] == '"' || msg[len-1] == '\'')) {
                        /* Print without trailing quote */
                        fprintf(stderr, "WARNING: %s:%d: %.*s\n",
                                gen->current_file, gen->current_line,
                                (int)(len - 1), msg);
                    } else {
                        fprintf(stderr, "WARNING: %s:%d: %s\n",
                                gen->current_file, gen->current_line, msg);
                    }
                } else {
                    fprintf(stderr, "WARNING: %s:%d: %s\n",
                            gen->current_file, gen->current_line, msg);
                }
                gen->warning_count++;
            }
            break;
        }

        case DIR_INFO: {
            /* INFO "message" - Emit user-defined info message
             *
             * Prints an informational message during assembly.
             * Less severe than a warning.
             *
             * Syntax: INFO "message text"
             */
            if (!operand || !*operand) {
                break;  /* Empty INFO is allowed, just ignored */
            }

            if (gen->pass == 2) {
                /* Extract message from quotes */
                const char *msg = operand;
                if (*msg == '"' || *msg == '\'') {
                    msg++;
                    size_t len = strlen(msg);
                    if (len > 0 && (msg[len-1] == '"' || msg[len-1] == '\'')) {
                        printf("; NOTE: %.*s\n", (int)(len - 1), msg);
                    } else {
                        printf("; NOTE: %s\n", msg);
                    }
                } else {
                    printf("; NOTE: %s\n", msg);
                }
            }
            break;
        }

        case DIR_ECHO: {
            /* ECHO "message" - Print message during assembly
             *
             * Outputs a message to stdout during assembly.
             * Useful for build progress indication.
             * Supports expression interpolation with {expr}.
             *
             * Syntax: ECHO "Building module..."
             *         ECHO "Size is {*-start} bytes"
             */
            if (!operand || !*operand) {
                break;
            }

            /* Only output during pass 2 to avoid duplicates */
            if (gen->pass == 2) {
                const char *p = operand;

                /* Skip leading quote */
                if (*p == '"' || *p == '\'') p++;

                /* Process string with expression interpolation */
                while (*p && *p != '"' && *p != '\'') {
                    if (*p == '{') {
                        /* Expression interpolation */
                        const char *expr_start = p + 1;
                        const char *expr_end = strchr(expr_start, '}');

                        if (expr_end) {
                            /* Extract and evaluate expression */
                            char expr_buf[128];
                            size_t expr_len = expr_end - expr_start;
                            if (expr_len >= sizeof(expr_buf)) expr_len = sizeof(expr_buf) - 1;
                            strncpy(expr_buf, expr_start, expr_len);
                            expr_buf[expr_len] = '\0';

                            expr_evaluate(expr_buf, expr_ctx, &expr_result);
                            printf("$%X", expr_result.value);

                            p = expr_end + 1;
                        } else {
                            putchar(*p++);
                        }
                    } else {
                        putchar(*p++);
                    }
                }
                printf("\n");
            }
            break;
        }

        case DIR_PUTS: {
            /* PUTS symbol - Print string at symbol address
             *
             * Outputs the string value stored at a symbol's address.
             * Useful for debugging and build output.
             *
             * Syntax: PUTS message_label
             */
            if (!operand || !*operand) {
                break;
            }

            if (gen->pass == 2) {
                symbol_t *sym = symtab_lookup(gen->symbols, operand);
                if (sym && sym->type == SYM_DATA) {
                    /* Symbol points to string data - would need data access */
                    printf("; PUTS: %s at $%06X\n", operand, sym->value);
                } else if (sym) {
                    printf("; PUTS: %s = $%06X\n", operand, sym->value);
                } else {
                    printf("; PUTS: undefined symbol '%s'\n", operand);
                }
            }
            break;
        }

        case DIR_GOTO: {
            /* GOTO label - Unconditional branch (pass 1: estimate size) */
            if (!operand || !*operand) {
                report_error(gen, "GOTO requires a target label");
                break;
            }

            /* In pass 1, we need to estimate the size */
            /* Assume BRL (3 bytes) for safety - can optimize in pass 2 */
            gen->pc += 3;
            break;
        }

        case DIR_ENDF: {
            /* ENDF closes a FUNC and emits nothing (MPW: ENDF ends a code
             * module like ENDP).  ENDF/ENDFUNC resolve to DIR_ENDP in the
             * directive table; this case advanced the PC by one byte that was
             * never emitted (GS/OS Loader Misc.a: UsePtr one byte off).
             * Ledger ASM-190 removed ROSETTA_ENDF_NOBYTE, which no spelling
             * reached. */
            break;
        }

        /* Ledger ASM-89.  The SEP/REP pseudo-instructions.  Their only
         * emitting bodies were in the uncompiled `dir_disabled.c` (the ASM-24
         * trap): these cases advanced the location counter by two and emitted
         * nothing, so every later label sat two bytes past its code, and the
         * width never changed.  Each now emits its SEP/REP (codegen_emit
         * advances the counter, in both passes) and sets LONGA/LONGI as the
         * macros they stand for do -- M16.Util2 `longmx` is
         * `rep #%00110000 / longa on / longi on`.  Apple's SCSI Driver Mgmt
         * calls `longmx` without including M16.Util2. */
        case DIR_SHORTM_EMIT:
        case DIR_LONGM_EMIT:
        case DIR_SHORTAX_EMIT:
        case DIR_LONGAX_EMIT:
        case DIR_SHORTX_EMIT:
        case DIR_LONGX_EMIT:
        case DIR_ORCA_SHORT:
        case DIR_ORCA_LONG: {
            bool is_short = (dir == DIR_SHORTM_EMIT || dir == DIR_SHORTAX_EMIT ||
                             dir == DIR_SHORTX_EMIT || dir == DIR_ORCA_SHORT);
            uint8_t mask;
            if (dir == DIR_SHORTM_EMIT || dir == DIR_LONGM_EMIT) mask = 0x20;
            else if (dir == DIR_SHORTX_EMIT || dir == DIR_LONGX_EMIT) mask = 0x10;
            else if (dir == DIR_SHORTAX_EMIT || dir == DIR_LONGAX_EMIT) mask = 0x30;
            else {
                /* ORCA `short`/`long` with m/x/mx/a/i letters; alone = mx. */
                mask = 0;
                const char *p = operand ? operand : "";
                while (*p == ' ' || *p == '	') p++;
                for (; *p && *p != ';'; p++) {
                    char c = *p;
                    if (c == ' ' || c == '	' || c == ',') continue;
                    if (c == 'm' || c == 'M' || c == 'a' || c == 'A') mask |= 0x20;
                    else if (c == 'x' || c == 'X' || c == 'i' || c == 'I') mask |= 0x10;
                    else { mask = 0x20; break; }
                }
                /* Ledger ASM-164.  Alone, both m and x: M16.Util's `short`
                 * (renamed `shortmx` in its v2.0R7) and the GS.OS copies
                 * (Common/BLaunch.Macros, DOS3.3 my.all.macros, GQuit) are
                 * `sep #%00110000` / longa off / longi off, `long` the REP.
                 * GS.OS SCSI Filter startup's `short` / `ldx #$0005` is
                 * `sep #$30` / `ldx #$05` in Apple's SCSICD.DRIVER. */
                if (!mask) mask = 0x30;
            }
            uint8_t bytes[2] = { (uint8_t)(is_short ? 0xE2 : 0xC2), mask };
            codegen_emit(gen, bytes, 2);
            if (mask & 0x20) cpu_state_set_longa(&gen->cpu_state, !is_short);
            if (mask & 0x10) cpu_state_set_longi(&gen->cpu_state, !is_short);
            break;
        }

        case DIR_ORCA_SETCOM: {
            /* ORCA "setcom N" — listing comment column, no code emission */
            break;
        }

        case DIR_ORCA_KEEP: {
            /* ORCA "keep <name>" — hints output binary name, no-op in our
             * flow since the output is driven by the -o CLI flag. */
            break;
        }

        /* Ledger ASM-90.  ORCA's push/pull shorthands.  Like the SEP/REP
         * pseudos (ASM-89) their only emitting bodies were in the uncompiled
         * dir_disabled.c, and those wrote raw absolute bytes with no
         * relocation.  The live cases advanced the location counter and
         * emitted nothing.  Each is now expanded into the lines ORCA's macros
         * stand for and assembled through the same path as a macro expansion
         * (reemit_line), so relocation, dp-versus-absolute and width come out
         * as for hand-written code:
         *   ph2 #e  pea e                ph2 e  lda e / pha
         *   ph4 #e  pea e>>16 / pea e    ph4 e  lda e+2 / pha / lda e / pha
         *   pl2 e   pla / sta e          pl4 e  pla / sta e / pla / sta e+2
         * Operators evaluate left to right, so `e>>16` is the high word of the
         * whole of `e` (a leading `(` would read as indirect).  An index
         * suffix stays at the end: `ph4 tbl,x` -> `lda tbl+2,x`. */
        case DIR_ORCA_PH2:
        case DIR_ORCA_PH4:
        case DIR_ORCA_PL2:
        case DIR_ORCA_PL4: {
            if (!gen->reemit_line) {
                report_error(gen, "%s needs the line re-emit path", line->mnemonic);
                break;
            }
            char op[256];
            const char *src = operand ? operand : "";
            while (*src == ' ' || *src == '\t') src++;
            snprintf(op, sizeof(op), "%s", src);
            size_t n = strlen(op);
            while (n > 0 && (op[n - 1] == ' ' || op[n - 1] == '\t')) op[--n] = '\0';
            if (!*op) {
                report_error(gen, "%s requires an operand", line->mnemonic);
                break;
            }
            bool imm = (op[0] == '#');
            const char *e = imm ? op + 1 : op;
            /* Split `e` into its address and a depth-0 `,index` suffix. */
            /* EXT-07: these lines are re-emitted as code, so they are sized
             * to hold every operand they join (op <= 255): never cut. */
            char base[256], idx[256];
            snprintf(base, sizeof(base), "%s", e);
            idx[0] = '\0';
            {
                int depth = 0;
                for (char *c = base; *c; c++) {
                    if (*c == '(' || *c == '[') depth++;
                    else if ((*c == ')' || *c == ']') && depth > 0) depth--;
                    else if (*c == ',' && depth == 0) {
                        snprintf(idx, sizeof(idx), "%s", c);
                        *c = '\0';
                        break;
                    }
                }
            }
            char l1[600], l2[600];
            if (dir == DIR_ORCA_PH2) {
                if (imm) {
                    snprintf(l1, sizeof(l1), "\tpea\t%s", e);
                    gen->reemit_line(gen->reemit_ctx, l1);
                } else {
                    snprintf(l1, sizeof(l1), "\tlda\t%s", e);
                    gen->reemit_line(gen->reemit_ctx, l1);
                    gen->reemit_line(gen->reemit_ctx, "\tpha");
                }
            } else if (dir == DIR_ORCA_PH4) {
                if (imm) {
                    snprintf(l1, sizeof(l1), "\tpea\t%s>>16", e);
                    snprintf(l2, sizeof(l2), "\tpea\t%s", e);
                    gen->reemit_line(gen->reemit_ctx, l1);
                    gen->reemit_line(gen->reemit_ctx, l2);
                } else {
                    snprintf(l1, sizeof(l1), "\tlda\t%s+2%s", base, idx);
                    snprintf(l2, sizeof(l2), "\tlda\t%s", e);
                    gen->reemit_line(gen->reemit_ctx, l1);
                    gen->reemit_line(gen->reemit_ctx, "\tpha");
                    gen->reemit_line(gen->reemit_ctx, l2);
                    gen->reemit_line(gen->reemit_ctx, "\tpha");
                }
            } else if (imm) {
                report_error(gen, "%s cannot pull into an immediate", line->mnemonic);
            } else if (dir == DIR_ORCA_PL2) {
                snprintf(l1, sizeof(l1), "\tsta\t%s", e);
                gen->reemit_line(gen->reemit_ctx, "\tpla");
                gen->reemit_line(gen->reemit_ctx, l1);
            } else {
                snprintf(l1, sizeof(l1), "\tsta\t%s", e);
                snprintf(l2, sizeof(l2), "\tsta\t%s+2%s", base, idx);
                gen->reemit_line(gen->reemit_ctx, "\tpla");
                gen->reemit_line(gen->reemit_ctx, l1);
                gen->reemit_line(gen->reemit_ctx, "\tpla");
                gen->reemit_line(gen->reemit_ctx, l2);
            }
            break;
        }

        case DIR_WRITELN:
        case DIR_WRITE: {
            /* Ledger ASM-176.  WRITELN/WRITE print their operands, strings and
             * expression values concatenated, on the final pass (a pass-1 or
             * layout-settle line may sit under an IF that the final layout
             * makes false).  A message that starts `###`, MPW's error marker,
             * is a warning: Apple's macros report misuse that way (OPCODE's
             * "### ERROR: OPCODE macro needs ...", FillTo's "### WARNING:
             * ... negative length"), and as a silent no-op those reports hid
             * ASM-104 and ASM-175 behind rc 0.  MNOTE has its own case
             * (DIR_MNOTE, ledger ASM-196). */
            if (gen->pass == 2 && !gen->layout_only && operand && *operand) {
                char msg[512];
                size_t mn = 0;
                const char *q = operand;
                while (*q && mn < sizeof(msg) - 1) {
                    while (*q == ' ' || *q == '\t') q++;
                    if (!*q || *q == ';') break;
                    if (*q == '\'' || *q == '"') {
                        char dl = *q++;
                        while (*q && mn < sizeof(msg) - 1) {
                            if (*q == dl) {
                                if (q[1] == dl) { msg[mn++] = dl; q += 2; continue; }
                                q++;
                                break;
                            }
                            msg[mn++] = *q++;
                        }
                    } else {
                        char item[256];
                        size_t in = 0;
                        int depth = 0;
                        while (*q && in < sizeof(item) - 1 && !(*q == ',' && depth == 0)) {
                            if (*q == '(') depth++;
                            else if (*q == ')' && depth > 0) depth--;
                            item[in++] = *q++;
                        }
                        while (in > 0 && (item[in - 1] == ' ' || item[in - 1] == '\t')) in--;
                        item[in] = '\0';
                        expr_result_t er;
                        if (in && expr_evaluate(item, expr_ctx, &er) == 0 && er.is_resolved)
                            mn += (size_t)snprintf(msg + mn, sizeof(msg) - mn, "%ld", (long)er.value);
                        else
                            mn += (size_t)snprintf(msg + mn, sizeof(msg) - mn, "%s", item);
                        if (mn >= sizeof(msg)) mn = sizeof(msg) - 1;
                    }
                    while (*q == ' ' || *q == '\t') q++;
                    if (*q == ',') q++;
                    else break;
                }
                msg[mn] = '\0';
                if (strncmp(msg, "###", 3) == 0)
                    codegen_warning(gen, line->line_number, "%s", msg);
                else
                    printf("%s\n", msg);
            }
            break;
        }

        /* Ledger ASM-196.  ORCA/M 2.0 p. 353 (CPW for APW): `MNOTE
         * string[,expression]` -- "The assembler prints the message on the
         * output device as a separate line.  If the number is present, it is
         * used as a severity code for an error", and the maximum error level
         * found is reported at the end.  p. 330: MERR "sets the maximum error
         * level that can be tolerated and still allow the assembled program to
         * link edit immediately after the assembly ... The default value is
         * zero"; p. 410, the shell does not call the next program when the
         * level found is greater than merr.  asmiigs compares the highest
         * MNOTE level with MERR when the final pass ends (assembler.c).  MPW
         * 3.0 has neither directive, so in an MPW file each is an error (as
         * ASM-191 does for AIF/AGO); an MPW macro of the name still wins
         * (ASM-25). */
        case DIR_MNOTE:
        case DIR_MERR: {
            bool is_merr = (dir == DIR_MERR);
            if (!expr_get_orca_ops()) {
                if (gen->pass == 2 && !gen->layout_only)
                    codegen_error(gen, line->line_number,
                        "%s is not an MPW IIGS directive (MPW 3.0 Assembler Reference has no "
                        "%s); it is ORCA/M and APW (ORCA/M 2.0 p. %d)",
                        is_merr ? "MERR" : "MNOTE", is_merr ? "MERR" : "MNOTE",
                        is_merr ? 330 : 353);
                break;
            }
            if (is_merr) {
                expr_result_t er;
                if (!operand || !*operand ||
                    expr_evaluate(operand, expr_ctx, &er) != 0 || !er.is_resolved ||
                    er.is_relocatable || er.value < 0 || er.value > 255) {
                    if (gen->pass == 2 && !gen->layout_only)
                        codegen_error(gen, line->line_number,
                            "MERR needs an absolute expression of one byte, 0-255 "
                            "(ORCA/M 2.0 p. 330)");
                    break;
                }
                gen->merr = (int)er.value;
                break;
            }
            if (gen->pass != 2 || gen->layout_only) break;
            if (!operand || (*operand != '\'' && *operand != '"')) {
                codegen_error(gen, line->line_number,
                    "MNOTE needs a string, optionally followed by a comma and an error "
                    "level: MNOTE string[,expression] (ORCA/M 2.0 p. 353)");
                break;
            }
            char msg[512];
            size_t mn = 0;
            const char *q = operand;
            char dl = *q++;
            while (*q && mn < sizeof(msg) - 1) {
                if (*q == dl) {
                    if (q[1] == dl) { msg[mn++] = dl; q += 2; continue; }
                    q++;
                    break;
                }
                msg[mn++] = *q++;
            }
            msg[mn] = '\0';
            while (*q == ' ' || *q == '\t') q++;
            long level = 0;
            if (*q == ',') {
                expr_result_t er;
                q++;
                if (expr_evaluate(q, expr_ctx, &er) != 0 || !er.is_resolved ||
                    er.is_relocatable || er.value < 0 || er.value > 255) {
                    codegen_error(gen, line->line_number,
                        "MNOTE error level must be an absolute value 0-255 (ORCA/M 2.0 p. 353)");
                    break;
                }
                level = (long)er.value;
            }
            if (level > 0) {
                codegen_warning(gen, line->line_number, "MNOTE: %s (error level %ld)",
                                msg, level);
                if (level > gen->mnote_level) {
                    gen->mnote_level = (int)level;
                    snprintf(gen->mnote_file, sizeof(gen->mnote_file), "%s",
                             (gen->current_file && gen->current_file[0]) ? gen->current_file
                             : (line->file_name ? line->file_name : "?"));
                    gen->mnote_line = line->line_number;
                }
            } else {
                printf("%s\n", msg);
            }
            break;
        }

        case DIR_ACTR: {
            /* ACTR count - Set loop counter (MPW macro preprocessor) */
            /* The assembler driver applies this to the macro table before
             * reaching the generic directive dispatcher. */
            break;
        }

        case DIR_ENDW: {
            /* ENDW - End WHILE loop (MPW macro preprocessor) */
            /* Handled by preprocessor, no-op here */
            break;
        }

        case DIR_STATIC_ASSERT: {
            /* STATIC_ASSERT condition, "message" - Compile-time assertion
             *
             * Evaluates condition at assembly time. If false (zero), emits
             * an error with the specified message and halts assembly.
             *
             * Syntax: STATIC_ASSERT VERSION >= 2, "Requires version 2+"
             *         STATIC_ASSERT SIZEOF(record) <= 256, "Record too large"
             *         .STATIC_ASSERT ALIGNMENT == 4, "Must be 4-byte aligned"
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "STATIC_ASSERT requires condition, message");
                break;
            }

            char cond_buf[256] = {0};
            char msg_buf[256] = "Static assertion failed";

            /* Split on the first top-level comma, respecting paren nesting and
             * string literals. Prior code used strrchr('"') which broke when
             * the condition itself contained a quoted string. */
            const char *split = NULL;
            {
                int depth = 0;
                char quote_ch = 0;
                for (const char *p = operand; *p; p++) {
                    if (quote_ch) {
                        if (*p == '\\' && p[1]) { p++; continue; }
                        if (*p == quote_ch) quote_ch = 0;
                        continue;
                    }
                    if (*p == '"' || *p == '\'') { quote_ch = *p; continue; }
                    if (*p == '(' || *p == '[') { depth++; continue; }
                    if (*p == ')' || *p == ']') { if (depth > 0) depth--; continue; }
                    if (*p == ',' && depth == 0) { split = p; break; }
                }
            }

            if (split) {
                size_t cond_len = (size_t)(split - operand);
                if (cond_len >= sizeof(cond_buf)) cond_len = sizeof(cond_buf) - 1;
                strncpy(cond_buf, operand, cond_len);
                cond_buf[cond_len] = '\0';
                char *end = cond_buf + strlen(cond_buf);
                while (end > cond_buf && DIR_ISSPACE(end[-1])) *--end = '\0';

                const char *p = split + 1;
                while (*p && DIR_ISSPACE(*p)) p++;
                if (*p == '"' || *p == '\'') {
                    char delim = *p++;
                    int i = 0;
                    while (*p && *p != delim && i < (int)sizeof(msg_buf) - 1) {
                        if (*p == '\\' && p[1]) p++;  /* skip escape */
                        msg_buf[i++] = *p++;
                    }
                    msg_buf[i] = '\0';
                }
            } else {
                /* No message - use entire operand as condition */
                safe_strcpy(cond_buf, operand, sizeof(cond_buf));
            }

            if (!cond_buf[0]) {
                codegen_error(gen, line->line_number, "STATIC_ASSERT: empty condition");
                break;
            }

            /* Evaluate condition */
            expr_evaluate(cond_buf, expr_ctx, &expr_result);

            if (gen->pass == 2) {
                if (!expr_result.is_resolved) {
                    codegen_error(gen, line->line_number,
                                  "STATIC_ASSERT: cannot evaluate '%s'", cond_buf);
                } else if (expr_result.value == 0) {
                    codegen_error(gen, line->line_number,
                                  "STATIC_ASSERT failed: %s", msg_buf);
                } else if (gen->listing) {
                    fprintf(gen->listing, "; STATIC_ASSERT: %s - OK\n", cond_buf);
                }
            }
            break;
        }

        case DIR_ASSERT_RANGE: {
            /* ASSERT_RANGE expr, min, max[, "message"] - Assert value in range
             *
             * Verifies that an expression evaluates to a value within the
             * specified range [min, max] inclusive. Assembly fails if not.
             *
             * Syntax: ASSERT_RANGE value, $00, $FF
             *         ASSERT_RANGE offset, 0, 255, "Offset out of range"
             *         ASSERT_RANGE *, $1000, $2000, "Code not in expected area"
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "ASSERT_RANGE requires expression, min, max");
                break;
            }

            /* Parse: expr, min, max[, "message"] */
            char ar_expr_str[256] = {0};
            char ar_min_str[64] = {0};
            char ar_max_str[64] = {0};
            char ar_message[256] = "Value out of range";

            const char *ar_p = operand;
            int ar_field = 0;

            while (*ar_p && ar_field < 4) {
                while (*ar_p && DIR_ISSPACE(*ar_p)) ar_p++;

                if (*ar_p == '"') {
                    /* Message string — handle backslash escapes like STATIC_ASSERT */
                    ar_p++;
                    char *m = ar_message;
                    while (*ar_p && *ar_p != '"' && m < ar_message + sizeof(ar_message) - 1) {
                        if (*ar_p == '\\' && ar_p[1]) ar_p++;
                        *m++ = *ar_p++;
                    }
                    *m = '\0';
                    if (*ar_p == '"') ar_p++;
                    break;
                }

                char *dest = NULL;
                size_t max_len = 0;

                switch (ar_field) {
                    case 0: dest = ar_expr_str; max_len = sizeof(ar_expr_str) - 1; break;
                    case 1: dest = ar_min_str; max_len = sizeof(ar_min_str) - 1; break;
                    case 2: dest = ar_max_str; max_len = sizeof(ar_max_str) - 1; break;
                }

                if (dest) {
                    size_t i = 0;
                    while (*ar_p && *ar_p != ',' && i < max_len) {
                        dest[i++] = *ar_p++;
                    }
                    dest[i] = '\0';

                    /* Trim trailing whitespace */
                    while (i > 0 && DIR_ISSPACE(dest[i-1])) dest[--i] = '\0';
                }

                if (*ar_p == ',') ar_p++;
                ar_field++;
            }

            if (!ar_expr_str[0] || !ar_min_str[0] || !ar_max_str[0]) {
                codegen_error(gen, line->line_number, "ASSERT_RANGE requires expression, min, max");
                break;
            }

            /* Evaluate expressions */
            int32_t ar_value = 0, ar_min_val = 0, ar_max_val = 0;
            expr_result_t ar_res;

            if (strcmp(ar_expr_str, "*") == 0) {
                ar_value = gen->pc;
            } else {
                expr_evaluate(ar_expr_str, expr_ctx, &ar_res);
                if (!ar_res.is_resolved && gen->pass == 2) {
                    codegen_error(gen, line->line_number, "ASSERT_RANGE: invalid expression '%s'", ar_expr_str);
                    break;
                }
                ar_value = ar_res.value;
            }

            expr_result_t ar_min_res, ar_max_res;
            expr_evaluate(ar_min_str, expr_ctx, &ar_min_res);
            expr_evaluate(ar_max_str, expr_ctx, &ar_max_res);

            if (gen->pass == 2) {
                if (!ar_min_res.is_resolved || !ar_max_res.is_resolved) {
                    codegen_error(gen, line->line_number, "ASSERT_RANGE: invalid min/max expressions");
                    break;
                }

                ar_min_val = ar_min_res.value;
                ar_max_val = ar_max_res.value;

                if (ar_value < ar_min_val || ar_value > ar_max_val) {
                    codegen_error(gen, line->line_number,
                                  "ASSERT_RANGE failed: %s ($%X not in [$%X, $%X])",
                                  ar_message, ar_value, ar_min_val, ar_max_val);
                } else if (gen->listing) {
                    fprintf(gen->listing, "; ASSERT_RANGE: $%X in [$%X, $%X] - OK\n",
                            ar_value, ar_min_val, ar_max_val);
                }
            }
            break;
        }

        case DIR_ASSERT_ALIGN: {
            /* ASSERT_ALIGN expr, alignment[, "message"] - Assert address alignment
             *
             * Verifies that an expression is aligned to the specified boundary.
             *
             * Syntax: ASSERT_ALIGN *, 256, "Not page aligned"
             *         ASSERT_ALIGN table, 4, "Table not long-aligned"
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "ASSERT_ALIGN requires expression, alignment");
                break;
            }

            char aa_expr_str[256] = {0};
            char aa_align_str[64] = {0};
            char aa_message[256] = "Alignment check failed";

            const char *aa_p = operand;
            int aa_field = 0;

            while (*aa_p && aa_field < 3) {
                while (*aa_p && DIR_ISSPACE(*aa_p)) aa_p++;

                if (*aa_p == '"') {
                    aa_p++;
                    char *m = aa_message;
                    while (*aa_p && *aa_p != '"' && m < aa_message + sizeof(aa_message) - 1) {
                        if (*aa_p == '\\' && aa_p[1]) aa_p++;
                        *m++ = *aa_p++;
                    }
                    *m = '\0';
                    break;
                }

                char *dest = (aa_field == 0) ? aa_expr_str : aa_align_str;
                size_t max_len = (aa_field == 0) ? sizeof(aa_expr_str) - 1 : sizeof(aa_align_str) - 1;
                size_t i = 0;

                while (*aa_p && *aa_p != ',' && i < max_len) {
                    dest[i++] = *aa_p++;
                }
                dest[i] = '\0';
                while (i > 0 && DIR_ISSPACE(dest[i-1])) dest[--i] = '\0';

                if (*aa_p == ',') aa_p++;
                aa_field++;
            }

            if (!aa_expr_str[0] || !aa_align_str[0]) {
                codegen_error(gen, line->line_number, "ASSERT_ALIGN requires expression, alignment");
                break;
            }

            int32_t aa_value = 0;
            expr_result_t aa_res;
            if (strcmp(aa_expr_str, "*") == 0) {
                aa_value = gen->pc;
            } else {
                expr_evaluate(aa_expr_str, expr_ctx, &aa_res);
                if (!aa_res.is_resolved && gen->pass == 2) {
                    codegen_error(gen, line->line_number, "ASSERT_ALIGN: invalid expression");
                    break;
                }
                aa_value = aa_res.value;
            }

            expr_result_t aa_align_res;
            expr_evaluate(aa_align_str, expr_ctx, &aa_align_res);

            if (gen->pass == 2) {
                if (!aa_align_res.is_resolved || aa_align_res.value <= 0) {
                    codegen_error(gen, line->line_number, "ASSERT_ALIGN: invalid alignment value");
                    break;
                }

                uint32_t aa_alignment = aa_align_res.value;
                if ((aa_value & (aa_alignment - 1)) != 0) {
                    codegen_error(gen, line->line_number,
                                  "ASSERT_ALIGN failed: %s ($%X not aligned to %u)",
                                  aa_message, aa_value, aa_alignment);
                } else if (gen->listing) {
                    fprintf(gen->listing, "; ASSERT_ALIGN: $%X aligned to %u - OK\n",
                            aa_value, aa_alignment);
                }
            }
            break;
        }

        default:
            return -1;
    }
    return 0;
}
