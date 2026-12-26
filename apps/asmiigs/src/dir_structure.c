/**
 * @file dir_structure.c
 * @brief Data structure directive handlers (RECORD, WITH, etc.)
 */

#include "directives_internal.h"
#include "symscope.h"
#include <stdlib.h>
#include <string.h>

/* Ledger ASM-152.  Inside a data record its own labels come first: MPW scopes
 * a record's labels to it, so AppleShare Header.aii's `cmd_tbl record entry`
 * / first / ... / next / `max_cmd equ next-first` means cmd_tbl's first and
 * next, not those of `sys_tbl record entry` below it.  The bare aliases are
 * redefined by each record, so pass 2 read sys_tbl's (max_cmd = 8 where
 * Apple's FST has `cpx #$0067`).  The record's name goes on the WITH stack
 * as an implicit innermost WITH while the record is open.  That slot finds
 * only labels the record defines (SYMF_DATA_MEMBER): AutoLogon.aii's
 * `import lookup:LookupNameRec` gives `lookup.entity` a typed field view
 * (lookup+8), and the `entity` inside `lookup record` is StartTools' own
 * buffer, as Apple wrote it. */
static void data_record_scope_open(codegen_t *gen) {
    gen->data_record_with = 0;
    if (!gen->record_name[0] || gen->with_depth >= 8) return;
    safe_strcpy(gen->with_records[gen->with_depth], gen->record_name,
                sizeof(gen->with_records[0]));
    gen->with_depth++;
    gen->data_record_with = gen->with_depth;
}

void codegen_data_record_scope_close(codegen_t *gen) {
    if (!gen->data_record_with) return;
    int slot = gen->data_record_with;
    gen->data_record_with = 0;
    if (gen->with_depth == slot &&
        strcmp(gen->with_records[slot - 1], gen->record_name) == 0)
        gen->with_records[--gen->with_depth][0] = '\0';
}


/* Ledger ASM-09, ASM-186: a template member is an absolute, private offset.
 * ROSETTA_EXPORT_RECORD_MEMBERS, which exported the members again, is gone. */
symbol_flags_t asmdir_record_member_flags(void)
{
    return (symbol_flags_t)SYMF_ABSOLUTE;
}

static void define_record_meta(codegen_t *gen, const parsed_line_t *line,
                               const char *name, uint32_t value) {
    symbol_flags_t flags = asmdir_record_member_flags();   /* ledger ASM-09 */
    if (gen->in_proc && gen->segment > 0 && gen->symscope) {
        char key[192];
        const char *scoped = symscope_make_key(
            (symscope_t *)gen->symscope, name, SYMSCOPE_OUTER,
            (uint16_t)gen->segment, gen->proc_scope_id, key, sizeof(key));
        symtab_define_at(gen->symbols, scoped, value, SYM_EQUATE, flags,
                         line ? line->file_name : NULL,
                         line ? (uint32_t)line->line_number : 0);
        symbol_t *bare = symtab_lookup(gen->symbols, name);
        bool same_site = bare && line && bare->file && line->file_name &&
            strcmp(bare->file, line->file_name) == 0 &&
            bare->line == (uint32_t)line->line_number;
        if (bare && !(bare->flags & SYMF_FORWARD) && !same_site) return;
    }
    symtab_define_at(gen->symbols, name, value, SYM_EQUATE, flags,
                     line ? line->file_name : NULL,
                     line ? (uint32_t)line->line_number : 0);
}

static void finalize_record_template(codegen_t *gen,
                                     const parsed_line_t *line,
                                     bool emit_metadata) {
    if (!gen || !gen->in_record) return;
    /* Ledger ASM-148.  An import record's fields are offsets from the
     * imported storage: `R.f` reads as `R+off` (ASM-70's ext_base). */
    if (gen->record_import && gen->record_name[0]) {
        char prefix[96];
        snprintf(prefix, sizeof(prefix), "%s.", gen->record_name);
        size_t pl = strlen(prefix);
        for (size_t i = 0; i < gen->symbols->bucket_count; i++) {
            for (symbol_t *s = gen->symbols->buckets[i]; s; s = s->next) {
                if (strncasecmp(s->name, prefix, pl) == 0 && s->name[pl] &&
                    strcasecmp(s->name + pl, "sizeof") != 0 &&
                    !(s->flags & SYMF_RECORD_CONST))   /* ASM-151 */
                    expr_symbol_set_ext_base(s, gen->record_name);
            }
        }
    }
    gen->record_import = false;
    if (emit_metadata && gen->record_name[0]) {
        char name[96];
        snprintf(name, sizeof(name), "%s__SIZEOF", gen->record_name);
        define_record_meta(gen, line, name, gen->record_offset);
        snprintf(name, sizeof(name), "%s.sizeof", gen->record_name);
        define_record_meta(gen, line, name, gen->record_offset);
        snprintf(name, sizeof(name), "%s__END", gen->record_name);
        define_record_meta(gen, line, name, gen->record_offset);
    }
    gen->in_record = false;
    gen->record_decrement = false;
    gen->record_name[0] = '\0';
}

/* Orchard 6.1 census defect D (GSOS61-33).  A DATA record's body is emitted as
 * real storage into the current output segment, and every label INSIDE the
 * body gets that segment (codegen_define_label).  The record NAME went
 * through dir_define_symbol, which records no segment, so it kept segment 0
 * and no reference to it relocated: Character.FST's `jmp (|cmd_tbl-2,x)`,
 * with `cmd_tbl Record` placed after ok_exit's ENDP, assembled to cmd_tbl's
 * offset inside ok_exit's segment with no record at all, and `dc.w tbl` from
 * another PROC got an INTRA-segment cRELOC.  Give the name the segment its
 * storage actually occupies. */
static void data_record_segment(codegen_t *gen, symbol_t *sym) {
    if (!gen || !sym) return;
    if (sym->type == SYM_EXTERNAL || (sym->flags & SYMF_ABSOLUTE)) return;
    sym->segment = gen->segment;
}

/* Ledger ASM-161.  An MPW data module (`name RECORD EXPORT`, `RECORD ENTRY`, or a
 * RECORD with no origin) is a module of its own, as PROC is: MPW AsmIIGS writes it
 * as its own segment, so a library link takes only the records the code names.
 * GS.OS make.MSDos links MSDos.lib, whose MSDos.Data.aii is ~90 such records;
 * Apple's MSDOS.FST holds the referenced ones, each beside the code that pulled
 * it, 970 bytes fewer than the whole block.  The records went into the current
 * segment (~MAIN here).  A direct link lays the segments end to end as before.
 * (The ROSETTA_RECORD_SEGMENTS=0 switch to the old layout was removed by ASM-184.)
 *
 * Ledger ASM-172.  The module is DATA (KIND $0001), private ($4000) unless the
 * record is exported.  Apple's A.U.G/Installer/Objects/GSOString.lib holds
 * `GStrErrorCode Record Export` as GSTRERRORCODE, KIND $0001; Apple's DOS3.3.FST
 * `main` is $4001, the KIND of its first module, `get_file_info0 record`. */
static void data_record_module(codegen_t *gen, const parsed_line_t *line, bool exported,
                               const char *label, expr_context_t *expr_ctx) {
    if (!gen || !line || !label || !*label || gen->in_section) return;
    /* A record opened inside a PROC body stays in the PROC's segment: its
     * labels share the PROC's local scope (AutoLogon.aii's `lookup record`
     * names StartTools' `entity`), which is keyed by segment. */
    if (gen->in_proc) return;
    /* Only the segment changes: the record's labels stay in the scope they
     * were in, where the file's other modules name them (`field`, or
     * `rec.field`). */
    uint32_t scope = gen->proc_scope_id;
    bool in_proc = gen->in_proc;
    int with_depth = gen->with_depth, with_groups = gen->with_groups;
    dir_process_segment(gen, line, DIR_PROC, label, "", expr_ctx);
    if (gen->out_seg)   /* ASM-172 */
        gen->out_seg->kind = (uint16_t)(OMF_KIND_DATA | (exported ? 0 : OMF_ATTR_PRIVATE));
    gen->proc_scope_id = scope;
    gen->in_proc = in_proc;
    gen->with_depth = with_depth;
    gen->with_groups = with_groups;
}

int dir_process_structure(codegen_t *gen, const parsed_line_t *line,
                          directive_id_t dir, const char *label,
                          const char *operand, expr_context_t *expr_ctx) {
    expr_result_t expr_result;
    (void)expr_result;
    (void)line;

    switch (dir) {
        case DIR_RECORD: {
            /* Begin record/structure definition
             * MPW Syntax: name RECORD [offset]
             * Creates a local scope for field offsets starting at offset
             * Fields are defined with DS.x and create recordname.fieldname symbols
             */
            /* Ledger ASM-189.  RECORD is an MPW IIGS directive only: ORCA/M 2.0
             * has no RECORD, WITH or ENDR, and neither has the APW (Cortland
             * Workshop) Assembler Reference, whose directive chapter (pp. 5-1 to
             * 5-19) lists none of them.  On an ORCA/APW line it is therefore an
             * unknown operation, reported here rather than given MPW meaning.
             * (A macro named RECORD still wins: the macro-override path runs
             * first.)  All 500 RECORD lines in the 6.0.1 tree are in MPW files. */
            if (expr_get_orca_ops()) {
                codegen_error(gen, line->line_number,
                    "RECORD is not an ORCA/M or APW directive; this line reads as "
                    "ORCA/APW (per-file dialect).  RECORD/ENDR/WITH are MPW IIGS "
                    "(ledger ASM-189)");
                return -1;
            }
            /* MPW: a run of named RECORDs without ENDR is legal -- the next
             * RECORD implicitly ends the previous one (MPW 3.0 Assembler
             * Reference p. 64).  144 such closes in the 6.0.1 tree. */
            if (gen->in_record)
                finalize_record_template(gen, line, false);
            if (gen->in_data_record) {
                gen->in_data_record = false;
                codegen_data_record_scope_close(gen);   /* ASM-152 */
            }

            /* DATA record: `name Record Export` (Export attribute) is NOT an offset
             * template — it emits its DC/DS body as real storage and the base name is a
             * relocatable address the code references (e.g. std_buffer in Init1: "data
             * which MUST be in non-language-card area, accessed by the console driver").
             * Define+export the base label at the current PC and let the body assemble
             * normally (in_record stays false → DC/DS emit data + define real labels). */
            {
                char attr[16] = {0};
                if (operand && *operand) {
                    const char *p = operand;
                    while (*p && DIR_ISSPACE(*p)) p++;
                    int n = 0;
                    while (*p && !DIR_ISSPACE(*p) && *p != ',' && n < 15) attr[n++] = *p++;
                }
                if (strcasecmp_portable(attr, "Export") == 0) {
                    data_record_module(gen, line, true, label, expr_ctx);   /* ASM-161 */
                    if (label && *label) {
                        data_record_segment(gen,
                            dir_define_symbol(gen, label, gen->pc, SYM_LABEL,
                                              SYMF_EXPORTED | SYMF_DATA));
                        safe_strcpy(gen->record_name, label,
                                    sizeof(gen->record_name));
                    }
                    gen->in_data_record = true;
                    data_record_scope_open(gen);   /* ASM-152 */
                    break;
                }
                /* Ledger ASM-144: `name RECORD ENTRY` is a data module too,
                 * its name file-visible as ENTRY makes it (AppleShare FST
                 * Header.aii `cmd_tbl record entry`, the command table).  It
                 * was an offset template with origin `entry`: no bytes, and
                 * its relocations fell outside the previous segment. */
                if (strcasecmp_portable(attr, "Entry") == 0) {
                    data_record_module(gen, line, false, label, expr_ctx);   /* ASM-161 */
                    if (label && *label) {
                        data_record_segment(gen,
                            dir_define_symbol(gen, label, gen->pc, SYM_LABEL,
                                              SYMF_DATA));
                        codegen_add_entry_name(gen, label);
                        safe_strcpy(gen->record_name, label,
                                    sizeof(gen->record_name));
                    }
                    gen->in_data_record = true;
                    data_record_scope_open(gen);   /* ASM-152 */
                    break;
                }
                /* MPW: a RECORD with NO operand is a DATA MODULE -- storage at its
                 * link position -- and only a RECORD with an operand (an offset
                 * expression, {origin}, IMPORT, or an undefined label) is an
                 * offset TEMPLATE.  MPW 3.0 Assembler Reference p. 76: "When used
                 * to define a data module, RECORD has either no parameters or one
                 * of the terminal symbols EXPORT or ENTRY as its first parameter";
                 * MPW 3.2 Assembler Release Notes repeat the rule.  Shipped bytes:
                 * GS/OS Loader Data.a `Globals Record`, whose `boot_flag dc.w 'GB'`
                 * is live memory.  Ledger ASM-189 removed ROSETTA_MPW_RECORDS=0,
                 * which read this form as a template: no original assembler does. */
                {
                    if (attr[0] == '\0') {
                        data_record_module(gen, line, false, label, expr_ctx);   /* ASM-161 */
                        if (label && *label) {
                            data_record_segment(gen,
                                dir_define_symbol(gen, label, gen->pc,
                                                  SYM_LABEL, SYMF_DATA));
                            safe_strcpy(gen->record_name, label,
                                        sizeof(gen->record_name));
                        }
                        gen->in_data_record = true;
                        data_record_scope_open(gen);   /* ASM-152 */
                        break;
                    }
                }
            }

            gen->in_record = true;
            gen->record_decrement = false;
            gen->record_field_count = 0;

            /* Ledger ASM-148.  `name RECORD IMPORT` describes storage another
             * module exports (AppleShare Flush.aii/Write.aii `SPWrite record
             * import` over Data.aii's `SPWrite record export`).  `import` was
             * read as an undefined origin, 0, and the fields became bare
             * offsets: `sta SPWrite.WrtBufLen` assembled as direct page `85 0F`
             * where Apple's FST has `8D 3B 45`.  The layout is a template at
             * 0; the name is an import; ENDR marks the fields as offsets from
             * it. */
            gen->record_import = false;
            {
                const char *q = operand ? operand : "";
                while (*q && DIR_ISSPACE(*q)) q++;
                if (strncasecmp(q, "import", 6) == 0 &&
                    (q[6] == '\0' || DIR_ISSPACE(q[6]) || q[6] == ';') &&
                    label && *label) {
                    gen->record_import = true;
                    safe_strcpy(gen->record_name, label, sizeof(gen->record_name));
                    gen->record_base = 0;
                    gen->record_offset = 0;
                    gen->record_high = 0;   /* ASM-150 */
                    dir_define_symbol(gen, label, 0, SYM_EXTERNAL, 0);
                    codegen_note_module_import(gen, label);
                    break;
                }
            }

            /* MPW syntax: label is record name, operand is starting offset */
            if (label && *label) {
                strncpy(gen->record_name, label, sizeof(gen->record_name) - 1);
                gen->record_name[sizeof(gen->record_name) - 1] = '\0';
            } else {
                /* Anonymous record */
                snprintf(gen->record_name, sizeof(gen->record_name),
                        "@@rec_%04X", gen->pc);
            }

            /* Parse starting offset from operand (default 0) */
            gen->record_base = 0;
            if (operand && *operand) {
                if (expr_evaluate(operand, expr_ctx, &expr_result) == 0 &&
                    expr_result.is_resolved) {
                    gen->record_base = expr_result.value;
                }
                const char *comma = strchr(operand, ',');
                if (comma) {
                    comma++;
                    while (*comma && DIR_ISSPACE(*comma)) comma++;
                    if (strncasecmp(comma, "decrement", 9) == 0 ||
                        strncasecmp(comma, "down", 4) == 0)
                        gen->record_decrement = true;
                }
            }
            gen->record_offset = gen->record_base;
            gen->record_high = gen->record_base;   /* ASM-150 */
            /* An explicitly based ORCA template's NAME is its absolute origin,
             * so `lda <my_direct_page,x` addresses the $80-based template.
             * Keep it weak because a later real code/data definition may reuse
             * the spelling intentionally. */
            if (operand && *operand && label && *label) {
                symtab_define_at(gen->symbols, label, gen->record_base,
                                 SYM_EQUATE,
                                 SYMF_ABSOLUTE | SYMF_WEAK,
                                 line ? line->file_name : NULL,
                                 line ? (uint32_t)line->line_number : 0);
            }
            break;
        }

        case DIR_ENDR: {
            /* End record definition
             * Calculates total record size and defines _SIZEOF symbol
             */
            if (gen->in_data_record) {
                /* DATA-record close: body already emitted as normal storage with real
                 * labels; nothing to template. */
                gen->in_data_record = false;
                codegen_data_record_scope_close(gen);   /* ASM-152 */
                gen->record_name[0] = '\0';
                break;
            }
            if (!gen->in_record) {
                report_error(gen, "ENDR without matching RECORD");
                break;
            }

            finalize_record_template(gen, line, true);
            break;
        }


        case DIR_WITH: {
            /* WITH recordtype - use record field names without prefix
             * MPW/ORCA feature to access record fields directly.
             * Example: WITH myrec ... lda myfield ... ENDWITH
             */
            if (!operand || !*operand) {
                report_error(gen, "WITH requires a record name");
                break;
            }
            if (gen->with_depth >= 8) {
                report_error(gen, "WITH nesting exceeds 8 levels");
                break;
            }
            /* Ledger ASM-146.  WITH takes a list: AppleShare's `with dp,mydata`
             * names the direct-page template and the typed import together.
             * Only the first name was kept, so `mydata`'s fields fell through
             * to tdata's bare members (a direct-page offset).  Each name is a
             * scope of its own, the last innermost; ENDWITH closes the whole
             * list (with_group records how many one WITH opened). */
            const char *p = operand;
            int opened = 0;
            for (;;) {
                while (*p && DIR_ISSPACE(*p)) p++;
                size_t n = 0;
                while (p[n] && !DIR_ISSPACE(p[n]) && p[n] != ',' && p[n] != ';' && n < 63) n++;
                if (n == 0) break;
                if (gen->with_depth >= 8) {
                    report_error(gen, "WITH nesting exceeds 8 levels");
                    break;
                }
                memcpy(gen->with_records[gen->with_depth], p, n);
                gen->with_records[gen->with_depth][n] = '\0';
                gen->with_depth++;
                opened++;
                p += n;
                while (*p && DIR_ISSPACE(*p)) p++;
                if (*p != ',') break;
                p++;
            }
            if (opened == 0) {
                report_error(gen, "WITH requires a record name");
                break;
            }
            if (gen->with_groups < 8) gen->with_group[gen->with_groups++] = opened;
            break;
        }

        case DIR_ENDWITH: {
            /* End WITH block - restore normal field name resolution
             */
            if (gen->with_depth <= 0) {
                report_error(gen, "ENDWITH without matching WITH");
                break;
            }
            int closing = gen->with_groups > 0 ? gen->with_group[--gen->with_groups] : 1;
            while (closing-- > 0 && gen->with_depth > 0)
                gen->with_records[--gen->with_depth][0] = '\0';
            break;
        }

        case DIR_STRUCT: {
            /* STRUCT name - Begin structure definition with FIELD directives
             *
             * Syntax:  STRUCT Point        (name as label)
             *          STRUCT Point        (name as operand)
             *
             * Fields defined with FIELD create StructName_fieldname symbols.
             * ENDSTRUCT creates StructName_SIZE with total size.
             */
            if (gen->in_struct) {
                report_error(gen, "Nested STRUCT not allowed");
                break;
            }

            const char *struct_name = NULL;
            if (label && *label) {
                struct_name = label;
            } else if (operand && *operand) {
                struct_name = operand;
            }

            if (!struct_name || !*struct_name) {
                report_error(gen, "STRUCT requires a name");
                break;
            }

            /* Check for FLAT keyword: "STRUCT name, FLAT" */
            gen->struct_flat = false;
            if (operand && *operand) {
                /* Name might be followed by ", FLAT" */
                const char *comma = strchr(operand, ',');
                if (comma) {
                    /* Extract just the name part (before comma) */
                    static char name_buf[64];
                    size_t nlen = (size_t)(comma - operand);
                    if (nlen >= sizeof(name_buf)) nlen = sizeof(name_buf) - 1;
                    memcpy(name_buf, operand, nlen);
                    name_buf[nlen] = '\0';
                    /* Trim trailing whitespace from name */
                    while (nlen > 0 && (name_buf[nlen-1] == ' ' || name_buf[nlen-1] == '\t'))
                        name_buf[--nlen] = '\0';
                    struct_name = name_buf;
                    /* Check if keyword after comma is FLAT */
                    const char *kw = comma + 1;
                    while (*kw == ' ' || *kw == '\t') kw++;
                    if (strncasecmp(kw, "FLAT", 4) == 0) {
                        gen->struct_flat = true;
                    }
                }
            }

            gen->in_struct = true;
            strncpy(gen->struct_name, struct_name, sizeof(gen->struct_name) - 1);
            gen->struct_name[sizeof(gen->struct_name) - 1] = '\0';
            gen->struct_offset = 0;
            break;
        }

        case DIR_FIELD: {
            /* FIELD name,size - Define structure field
             *
             * Syntax:  FIELD x,2           (name,size in operand)
             *          x FIELD 2           (name as label, size as operand)
             *
             * Creates symbol StructName_fieldname at current offset.
             */
            if (!gen->in_struct) {
                report_error(gen, "FIELD must be inside STRUCT..ENDSTRUCT");
                break;
            }

            const char *field_name = NULL;
            uint32_t field_size = 0;
            bool size_given = false;     /* a size token was present */
            bool size_resolved = false;  /* the size expr resolved this pass */

            if (label && *label) {
                /* label FIELD size */
                field_name = label;
                if (operand && *operand) {
                    size_given = true;
                    if (expr_evaluate(operand, expr_ctx, &expr_result) == 0 &&
                        expr_result.is_resolved) {
                        field_size = (uint32_t)expr_result.value;
                        size_resolved = true;
                    }
                }
            } else if (operand && *operand) {
                /* FIELD name,size */
                static char field_buf[256];
                strncpy(field_buf, operand, sizeof(field_buf) - 1);
                field_buf[sizeof(field_buf) - 1] = '\0';
                char *comma = strchr(field_buf, ',');
                if (comma) {
                    *comma = '\0';
                    /* Trim trailing spaces from name */
                    char *end = comma - 1;
                    while (end > field_buf && (*end == ' ' || *end == '\t')) *end-- = '\0';
                    field_name = field_buf;
                    /* Parse size from after comma */
                    const char *size_str = comma + 1;
                    while (*size_str == ' ' || *size_str == '\t') size_str++;
                    size_given = true;
                    if (expr_evaluate(size_str, expr_ctx, &expr_result) == 0 &&
                        expr_result.is_resolved) {
                        field_size = (uint32_t)expr_result.value;
                        size_resolved = true;
                    }
                } else {
                    report_error(gen, "FIELD requires name,size or label FIELD size");
                    break;
                }
            }

            if (!field_name || !*field_name || !size_given) {
                report_error(gen, "FIELD requires a name and non-zero size");
                break;
            }
            /* Only a size that genuinely RESOLVED to zero is an error.  A size
             * that is merely unresolved on pass 1 (a forward reference) must be
             * deferred, not rejected: carry a provisional size of 0 here and let
             * pass 2 resolve the real value, rather than aborting the field with
             * a spurious "non-zero size" error. */
            if (size_resolved && field_size == 0) {
                report_error(gen, "FIELD requires a non-zero size");
                break;
            }

            /* Create symbol: qualified (StructName_fieldname) or flat (fieldname) */
            if (gen->struct_flat) {
                symbol_table_add(gen->symbols, field_name,
                                 (int32_t)gen->struct_offset,
                                 SYM_EQU | SYM_GLOBAL | SYM_ABSOLUTE);
            } else {
                char full_name[320];   /* EXT-07: struct_name[64] + '_' + field[255] */
                snprintf(full_name, sizeof(full_name), "%s_%s",
                         gen->struct_name, field_name);
                symbol_table_add(gen->symbols, full_name,
                                 (int32_t)gen->struct_offset,
                                 SYM_EQU | SYM_GLOBAL | SYM_ABSOLUTE);
            }

            gen->struct_offset += field_size;
            break;
        }

        case DIR_ENDSTRUCT: {
            /* ENDSTRUCT - End structure definition
             *
             * Creates StructName_SIZE symbol with total size.
             */
            if (!gen->in_struct) {
                report_error(gen, "ENDSTRUCT without matching STRUCT");
                break;
            }

            /* Define size symbol: StructName_SIZE */
            char size_name[140];
            snprintf(size_name, sizeof(size_name), "%s_SIZE", gen->struct_name);
            symbol_table_add(gen->symbols, size_name,
                             (int32_t)gen->struct_offset,
                             SYM_EQU | SYM_GLOBAL | SYM_ABSOLUTE);

            gen->in_struct = false;
            gen->struct_flat = false;
            gen->struct_name[0] = '\0';
            gen->struct_offset = 0;
            break;
        }

        default:
            return -1;
    }
    return 0;
}
