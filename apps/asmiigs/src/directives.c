/**
 * @file directives.c
 * @brief Assembler Directive Handler - Hub Dispatcher
 *
 * This file contains the directive lookup infrastructure (hash table,
 * name-to-ID mapping) and the process_directive() dispatch function
 * that routes directive processing to category-specific handler modules:
 *
 *   dir_data.c      - Data-definition directives (DC, DB, DW, etc.)
 *   dir_segment.c   - Segment/scoping directives (ORG, PROC, SCOPE, etc.)
 *   dir_symbol.c    - Symbol-definition directives (EQU, SET, ENTRY, etc.)
 *   dir_structure.c - Structured-type directives (RECORD, WITH, etc.)
 *   dir_control.c   - Assembler-control directives (LONGA, LIST, ERROR, etc.)
 *   dir_rosetta.c   - Rosetta extension directives (TEST, EMULATE, etc.)
 *
 * Part of Project Rosetta v2.0.0 - asmiigs assembler
 */

#include "directives_internal.h"

/*===========================================================================
 * Directive Hash Table (O(1) lookup)
 *===========================================================================*/

/* Ledger ASM-24: the name table and its lookup now live in
 * directive_table.c so `parser.c` can share them without dragging the
 * handler tree into lspiigs.  See the comment at the top of that file. */
directive_id_t lookup_directive(const char *name);

/*===========================================================================
 * Directive Dispatch
 *===========================================================================*/

int process_directive(codegen_t *gen, const parsed_line_t *line) {
    if (!gen || !line) return -1;

    const char *label = line->has_label ? line->label : NULL;

    directive_id_t dir = lookup_directive(line->mnemonic);
    if (dir == DIR_UNKNOWN) {
        codegen_error(gen, line->line_number, "Unknown directive: %s", line->mnemonic);
        return -1;
    }

    /* LONG is context-sensitive in ORCA/M.  As a mode directive its operand
     * is one of the register-width selectors; as a storage declaration it is
     * the four-byte data directive used heavily by DSECT layouts.  The table
     * contains both spellings, so disambiguate here instead of letting the
     * later mode entry silently turn every `field LONG` into a two-byte REP.
     * A source label is decisive.  Without one, only the documented mode
     * selector tokens (or an empty operand, whose mode default is M) select
     * the mode form; expressions remain four-byte data.
     *
     * Ledger ASM-165.  The table's first `LONG` row is DIR_DL4 (ASM-24: the
     * first row wins), so this never ran: a bare `long` was four-byte data
     * with nothing to store and emitted nothing, and `long m` stored the
     * value of a symbol m.  The M16.Util / GS.OS `long` macro is
     * `rep #%00110000` / longa on / longi on.  Decide on the spelling. */
    if (dir == DIR_ORCA_LONG ||
        (dir == DIR_DL4 && strcasecmp_portable(line->mnemonic, "LONG") == 0)) {
        const char *op = line->operand.expr_text;
        while (*op && (*op == ' ' || *op == '\t')) op++;
        char mode[8];
        size_t mn = 0;
        while (op[mn] && op[mn] != ' ' && op[mn] != '\t' &&
               op[mn] != ';' && mn < sizeof(mode) - 1) {
            mode[mn] = op[mn];
            mn++;
        }
        mode[mn] = '\0';
        bool mode_form = !line->has_label &&
            (mn == 0 || strcasecmp_portable(mode, "M") == 0 ||
             strcasecmp_portable(mode, "X") == 0 ||
             strcasecmp_portable(mode, "MX") == 0 ||
             strcasecmp_portable(mode, "A") == 0 ||
             strcasecmp_portable(mode, "I") == 0 ||
             strcasecmp_portable(mode, "AX") == 0 ||
             strcasecmp_portable(mode, "M,X") == 0 ||
             strcasecmp_portable(mode, "X,M") == 0 ||
             strcasecmp_portable(mode, "A,I") == 0 ||
             strcasecmp_portable(mode, "I,A") == 0);
        dir = mode_form ? DIR_ORCA_LONG : DIR_DL4;
    }

    /* Inside a RECORD, `*` refers to the record's current offset, not the
     * generator's PC.  The MPW `g_zpage equ *` pattern (at record offset
     * $40) fails without this because expressions evaluate * as gen->pc
     * (typically 0) and g_zpage ends up as 0, pushing later addressing-
     * mode decisions into absolute territory. */
    expr_context_t expr_ctx = {
        .symbols = gen->symbols,
        /* Ledger ASM-21: this was `gen->pc`, the PHYSICAL program counter,
         * while instruction operands and label definitions use
         * `codegen_logical_pc()` which adds `phase_offset`.  Inside a PHASE
         * block `DW l1,*` therefore emitted a logical address and a physical
         * one side by side -- `00 80 01 20` for `ORG $2000 / PHASE $8000`.
         * Any `DS *-start` or `DW *` in a phased block was wrong. */
        .pc = gen->in_record ? gen->record_offset : codegen_logical_pc(gen),
        .pc_absolute = gen->in_record,   /* ASM-73 */
        .segment = gen->segment,
        .outer_label_id = gen->outer_label_id,
        /* EQU chains inside an ORCA PROC are local to that PROC.  Carry the
         * same scope identity used by instruction operands so `list equ
         * mem_needed+2` does not bind an earlier PROC's mem_needed. */
        .proc_scope_id = gen->proc_scope_id,
        .temporg = gen->temporg_active,
        .with_depth = gen->with_depth,
        .with_records = gen->with_records,
        .with_implicit = gen->data_record_with,
        .proc_local_ref = true,
        .local_proc_scope = true,
        /* Ledger ASM-131: an @-local label in a data operand is an address,
         * as in an instruction operand.  Installer Data.asm:430 `dc.l @1` is
         * relocated in Apple's Main segment ($4CAB -> $4CAF). */
        .msb_on = gen->msb_on,   /* ASM-122 */
        .symscope = gen->symscope,
        .pass1 = (gen->pass == 1),
        .cref_file = gen->cref_cur_file,
        .cref_line = gen->cref_cur_line,
        .cref_callback = gen->cref_callback,
        .cref_user = gen->cref_user
    };

    /* Ledger ASM-64: a data operand imports an undeclared name exactly as an
     * instruction operand does (codegen_implicit_extern).  A count or a fill
     * value is not an address, so DS, FILL and the rest keep an undefined
     * name undefined. */
    expr_ctx.implicit_extern = gen->pass == 2 && !gen->layout_only &&
        !gen->strict_symbols &&
        (dir == DIR_DC || dir == DIR_DB || dir == DIR_DW || dir == DIR_DA ||
         dir == DIR_DL || dir == DIR_DL4 || dir == DIR_ADDR);

    const char *operand = line->operand.expr_text;

    switch (dir) {
        /* === Data-Definition Directives → dir_data.c === */
        case DIR_DC:
        case DIR_ASCIZ:
        case DIR_DB:
        case DIR_DW: case DIR_DA:
        case DIR_DL:
        case DIR_DL4:
        case DIR_DS:
        case DIR_HEX:
        case DIR_ASC: case DIR_STR:
        case DIR_DCB:
        case DIR_DSW:
        case DIR_DSL:
        case DIR_DCBW:
        case DIR_DCBL:
        case DIR_STRING:
        case DIR_MSB:
        case DIR_BLANKS:
        case DIR_ALIGNFILL:
        case DIR_FILL:
        case DIR_FILLTO:
        case DIR_BANKBYTES:
        case DIR_HIBYTES:
        case DIR_LOBYTES:
        case DIR_PSTR:
        case DIR_GSTR:
        case DIR_PSTR2:
        /* Ledger ASM-13: DIR_CSTR and DIR_STRL were in the NAME TABLE and in the
         * parser whitelist but were routed nowhere -- they fell through this
         * switch to `default:` and returned 0, so `c CSTR "Hi"` emitted nothing
         * with rc=0 and left `c` at the address of whatever followed it. */
        case DIR_CSTR:
        case DIR_STRL:
        case DIR_ADDR:
        case DIR_DBYTE:
        case DIR_EVEN:
        case DIR_ODD:
        case DIR_INCBIN: {
            int rc = dir_process_data(gen, line, dir, label, operand, &expr_ctx);
            char imported[64];
            if (expr_take_implicit_import(imported, sizeof(imported)))
                codegen_warning(gen, line->line_number,
                                "External reference: %s (treated as external)", imported);
            codegen_refuse_blocked_diff(gen, line->line_number);
            {   /* Ledger ASM-183: a data operand the parser could not read is an error, not a 0. */
                char bad[96];
                if (expr_take_malformed(bad, sizeof(bad)) && gen->pass == 2 && !gen->layout_only)
                    codegen_error(gen, line->line_number, "cannot parse data operand '%s' (ledger ASM-183)", bad);
            }
            return rc;
        }

        /* === Segment/Scoping Directives → dir_segment.c === */
        case DIR_ORG:
        case DIR_ALIGN:
        case DIR_SEG:
        case DIR_PROC: case DIR_START: case DIR_PRIVATE: case DIR_DATA: case DIR_PRIVDATA: case DIR_DP:
        case DIR_ENDP:
        case DIR_KIND:
        case DIR_SEGNAME:
        case DIR_DSECT:
        case DIR_DEND:
        case DIR_SETDP:
        case DIR_DPAGE:
        case DIR_SCOPE:
        case DIR_ENDSCOPE:
        case DIR_PHASE:
        case DIR_DEPHASE:
            return dir_process_segment(gen, line, dir, label, operand, &expr_ctx);

        /* === Symbol-Definition Directives → dir_symbol.c === */
        case DIR_EQU:
        case DIR_GEQU:
        case DIR_SET:
        case DIR_SETA: case DIR_SETC: case DIR_SETB:
        case DIR_LCLA: case DIR_LCLC: case DIR_LCLB:
        case DIR_GBLA: case DIR_GBLC: case DIR_GBLB:
        case DIR_AIF: case DIR_AGO: case DIR_ANOP:
        case DIR_ENTRY:
        case DIR_EXTERN:
        case DIR_IMPORT_SYM:
        case DIR_EXPORT_SYM:
        case DIR_EQUSECT:
        case DIR_EQUORG:
        case DIR_EQUDS:
        case DIR_EQUDS_B:
        case DIR_EQUDS_A: case DIR_EQUDS_W:
        case DIR_EQUDS_L:
        case DIR_LOCAL:
            return dir_process_symbol(gen, line, dir, label, operand, &expr_ctx);

        /* === Structured-Type Directives → dir_structure.c === */
        case DIR_RECORD:
        case DIR_ENDR:
        case DIR_WITH:
        case DIR_ENDWITH:
        case DIR_STRUCT:
        case DIR_FIELD:
        case DIR_ENDSTRUCT:
            return dir_process_structure(gen, line, dir, label, operand, &expr_ctx);

        /* === Assembler-Control Directives → dir_control.c === */
        case DIR_LONGA:
        case DIR_LONGI: case DIR_LONGX:
        /* Ledger ASM-24: the ON/OFF spellings route here too.  Their only
         * implementation was in the uncompiled `dir_disabled.c`, and this
         * routing switch did not list them either, so `SHORTA` fell to the
         * default arm and did nothing. */
        case DIR_LONGA_ON: case DIR_LONGA_OFF:
        case DIR_LONGI_ON: case DIR_LONGI_OFF:
        case DIR_NOLIST:
        case DIR_MX:
        case DIR_ERROR:
        case DIR_END:
        case DIR_COPY:
        case DIR_LOAD:
        case DIR_MEXIT:
        case DIR_LIST:
        case DIR_PRINT:
        case DIR_TITLE:
        case DIR_PAGE:
        case DIR_PAGESIZE:
        case DIR_NAME:
        case DIR_GEN:
        case DIR_CASE:
        case DIR_MACHINE:
        case DIR_ASSERT:
        case DIR_CODECHK:
        case DIR_DATACHK:
        case DIR_DYNCHK:
        case DIR_OBJFILE:
        case DIR_OBJEND:
        case DIR_CRC16:
        case DIR_ABSADDR:
        case DIR_RELADDR:
        case DIR_DPADDR:
        case DIR_SIZEOF:
        case DIR_TYPEOF:
        case DIR_WARN:
        case DIR_INFO:
        case DIR_ECHO:
        case DIR_PUTS:
        case DIR_GOTO:
        case DIR_ENDF:
        case DIR_SHORTM_EMIT:
        case DIR_LONGM_EMIT:
        case DIR_SHORTAX_EMIT:
        case DIR_LONGAX_EMIT:
        case DIR_SHORTX_EMIT:
        case DIR_LONGX_EMIT:
        case DIR_ORCA_SHORT:
        case DIR_ORCA_LONG:
        case DIR_ORCA_SETCOM:
        case DIR_ORCA_KEEP:
        case DIR_ORCA_PH2:
        case DIR_ORCA_PH4:
        case DIR_ORCA_PL2:
        case DIR_ORCA_PL4:
        case DIR_WRITELN: case DIR_WRITE:
        case DIR_MNOTE: case DIR_MERR:
        case DIR_ACTR:
        case DIR_ENDW:
        case DIR_STATIC_ASSERT:
        case DIR_ASSERT_RANGE:
        case DIR_ASSERT_ALIGN:
            return dir_process_control(gen, line, dir, label, operand, &expr_ctx);

        /* === Rosetta Extension Directives → dir_rosetta.c === */
        case DIR_VERSION:
        case DIR_PROJECT:
        case DIR_BUILD:
        case DIR_DUMP:
        case DIR_MEMMAP:
        case DIR_TEST:
        case DIR_ENDTEST:
        case DIR_CHECK:
        case DIR_TESTRUN:
        case DIR_PERIPHERAL:
        case DIR_OPTIMIZE:
        case DIR_DEBUG_BP:
        case DIR_DEBUG_WATCH:
        case DIR_DEBUG_TRACE:
        case DIR_EMULATE:
        case DIR_EMULATE_END:
        case DIR_TIMING_START:
        case DIR_TIMING_END:
        case DIR_ROMPATCH:
        case DIR_TOOLBOX_VALIDATE:
        case DIR_MLIWARN:
        case DIR_TOOL:
        case DIR_GSOSREC:
        case DIR_GSOSCALL:
        case DIR_PALETTE:
        case DIR_DISKIMAGE:
        case DIR_SHR_SCREEN:
        case DIR_DEBUG_SYMBOLS:
        case DIR_INTERLEAVE:
        case DIR_RESOURCE:
        case DIR_INCRES:
        case DIR_RDEF:
        case DIR_REND:
            return dir_process_rosetta(gen, line, dir, label, operand, &expr_ctx);

        /* === No-op directives (handled implicitly by global symbol table) === */
        case DIR_USING: {
            /* Ledger ASM-204: remember the data areas for `L:label` (the
             * operand's references stay the linker's). */
            const char *u = line->operand.expr_text;
            while (*u == ' ' || *u == '\t') u++;
            size_t n = 0;
            while (u[n] && u[n] != ' ' && u[n] != '\t' && u[n] != ';') n++;
            if (n && n < sizeof(gen->using_segments[0]) && gen->using_count < 32) {
                memcpy(gen->using_segments[gen->using_count], u, n);
                gen->using_segments[gen->using_count][n] = '\0';
                gen->using_count++;
            }
            /* Ledger ASM-227.  Asm65816 2.1.0 FSntx PFLDR: SKLDF, then SKDAT
             * writes $E4 + the name where the line sits; the linker makes the
             * data area's labels local to the segment (ORCA/M 2.0 p. 32). */
            if (gen->orca_object && expr_get_orca_ops() && gen->pass == 2 &&
                !gen->layout_only && gen->orca_in_seg && gen->out_seg && n && n < 256) {
                omf_def_record_t d;
                memset(&d, 0, sizeof(d));
                d.op = OMF_REC_USING;
                memcpy(d.name, u, n);
                d.name_len = (uint8_t)n;
                d.pos = (uint32_t)gen->out_seg->data_len;
                omf_segment_add_def_record(gen->out_seg, &d);
            }
            return 0;
        }

        case DIR_DSECTSIZE: {
            /* MPW: "NAME DSectSize" — NAME := current PC. Inside a DSect, PC
             * tracks the accumulated field-offset, so this captures the size
             * of the section up to this point as a named equate. */
            if (line->has_label) {
                symbol_t *sym = symtab_define_at(gen->symbols, line->label,
                    gen->pc, SYM_EQUATE, 0,
                    gen->current_file, (uint32_t)gen->current_line);
                (void)sym;
            }
            return 0;
        }

        case DIR_SETDBR: {
            /* SETDBR addr — tell the assembler the DBR holds the given bank at
             * this point.  Record it as a real ASSUME/size-tracking input
             * (gen->dbr_known / gen->dbr_value): the assumed bank is now
             * available to the addressing-size selection (ABS vs long on a ref
             * to a symbol in the known bank) instead of being silently dropped.
             * Storing the assumption is golden-neutral — the conservative
             * absolute-range logic only TIGHTENS when the bank is known, and no
             * owned boot file relies on SETDBR to size a reference. */
            if (operand && *operand) {
                expr_result_t r;
                expr_evaluate(operand, &expr_ctx, &r);
                if (r.is_resolved) {
                    gen->dbr_value = (uint8_t)((r.value >> 16) & 0xFF);
                    gen->dbr_known = true;
                } else {
                    /* Unknown/forward bank -> clear the assumption (don't carry
                     * a stale DBR into later size decisions). */
                    gen->dbr_known = false;
                }
            } else {
                gen->dbr_known = false;
            }
            return 0;
        }

        case DIR_CHECKSIZE: {
            /* "CheckSize size,limit" -- assert size <= limit.  Evaluated on
             * pass 2; emits no code.  Ledger ASM-193: an exceeded check is a
             * located error.  CheckSize is Apple's macro, not a directive of
             * either original: A.U.G/Finder/all.macros and DOS3.3/
             * my.all.macros define it as `IF &Eval(&size)<=&Eval(&limit) goto
             * .DONE` then `AError 'Programmer-specified size limit exceeded:
             * ABORT ASSEMBLY!'`, and MPW 3.0 p. 182: AERROR "generates a
             * synthetic Assembler error".  The check states an invariant the
             * programmer declared (this must fit its fixed region); when it
             * fails the output is wrong, so it is never a warning.  No source
             * that assembles changes a byte.  The --checksize-fatal switch,
             * under which this used to be an error, is gone. */
            if (!operand || !*operand) return 0;
            if (gen->pass != 2) return 0;

            /* Split "sym,max" on top-level comma */
            char buf[256];
            size_t src_len = strlen(operand);
            if (src_len >= sizeof(buf)) src_len = sizeof(buf) - 1;
            memcpy(buf, operand, src_len);
            buf[src_len] = '\0';
            char *comma = strchr(buf, ',');
            if (!comma) return 0;
            *comma = '\0';
            const char *left = buf;
            const char *right = comma + 1;
            while (*left && DIR_ISSPACE(*left)) left++;
            while (*right && DIR_ISSPACE(*right)) right++;

            expr_result_t lr, rr;
            expr_evaluate(left, &expr_ctx, &lr);
            expr_evaluate(right, &expr_ctx, &rr);
            if (lr.is_resolved && rr.is_resolved && lr.value > rr.value) {
                codegen_error(gen, line->line_number,
                    "CheckSize: %s ($%X) exceeds max $%X (layout overflow; "
                    "Apple's CheckSize raises AERROR, MPW 3.0 p. 182)",
                    left, lr.value, rr.value);
                gen->strict_errors++;
            }
            return 0;
        }

        case DIR_OPCODE: {
            /* OPCODE mnemonic[,operand]  — emit the opcode byte for the named
             * mnemonic without encoding its normal operand field. Used in MPW
             * code (GSFirmware) for branch-into-next-instruction tricks where
             * "OPCODE BCC" emits $90 and the byte that follows (the next
             * instruction's opcode) is consumed as the BCC offset.
             *
             * For "OPCODE.ZPG LDA" style size-qualified form, prefer the
             * direct-page variant of the mnemonic. */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number,
                    "OPCODE requires a mnemonic operand");
                return -1;
            }

            /* Extract first token from operand (mnemonic name) */
            char mnem[16] = {0};
            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;
            int mi = 0;
            while (*p && !DIR_ISSPACE(*p) && *p != ',' &&
                   mi < (int)sizeof(mnem) - 1) {
                mnem[mi++] = *p++;
            }
            mnem[mi] = '\0';
            if (!mnem[0]) {
                codegen_error(gen, line->line_number,
                    "OPCODE operand must name an instruction mnemonic");
                return -1;
            }

            mnemonic_t instr = lib65816_parse_mnemonic(mnem);
            if (instr == I_INVALID) {
                codegen_error(gen, line->line_number,
                    "OPCODE: unknown mnemonic '%s'", mnem);
                return -1;
            }

            /* Pick an addressing mode. Detect ".ZPG" size suffix on the
             * directive itself (preserves case for matching). */
            bool zpg_hint = (strcasecmp_portable(line->mnemonic, "OPCODE.ZPG") == 0);
            addr_mode_t mode_tries[] = {
                zpg_hint ? AM_DIRECT_PAGE : AM_RELATIVE,
                AM_RELATIVE,
                AM_DIRECT_PAGE,
                AM_ABSOLUTE,
                AM_IMPLIED,
                AM_ACCUMULATOR,
            };
            const opcode_info_t *info = NULL;
            for (size_t i = 0; i < sizeof(mode_tries)/sizeof(mode_tries[0]); i++) {
                info = lib65816_find_opcode(instr, mode_tries[i]);
                if (info) break;
            }
            if (!info) {
                codegen_error(gen, line->line_number,
                    "OPCODE: no suitable encoding for '%s'", mnem);
                return -1;
            }

            uint8_t byte = info->opcode;
            if (gen->pass == 2) {
                codegen_emit(gen, &byte, 1);
            } else {
                gen->pc += 1;
            }
            return 0;
        }

        default:
            /* Conditionals, includes, macros - handled elsewhere */
            break;
    }

    return 0;
}
