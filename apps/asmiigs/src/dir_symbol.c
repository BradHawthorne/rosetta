/**
 * @file dir_symbol.c
 * @brief Symbol-definition directive handlers (EQU, SET, ENTRY, EXTERN, etc.)
 */

#include "directives_internal.h"
#include "asm_charclass.h"
#include "symscope.h"   /* symscope_make_key for the per-PROC EQU alias key */
#include "macro_preproc.h"   /* ASM-249: open-code SETA of symbol-table functions */

static bool ds_equ_is_proc_local(const codegen_t *gen,
                                 const parsed_line_t *line) {
    if (!gen || !line || !gen->in_proc || gen->in_record || !line->has_label ||
        !line->label[0] || gen->segment == 0 || !gen->out_seg)
        return false;
    char c = line->label[0];
    if (!(asm_is_letter(c)))
        return false;
    return strcmp(gen->out_seg->seg_name, "~MAIN") != 0;
}

/* An EQU/GEQU defined INSIDE a RECORD
 * template (e.g. DP.a `dir_page_size EQU *` at the end of `DirectPage Record`)
 * only defined the BARE symbol -- the DS-in-record path (dir_data.c:599-602)
 * builds `record_name.label`, but EQU did not.  So a qualified reference
 * `DirectPage.dir_page_size` (Data.a `ds.b DirectPage.dir_page_size+2`) found
 * no such symbol -> resolved to 0 -> the direct-page buffer reserved 2 bytes
 * instead of 237 -> the System Loader seg0 was 235 B short (Root 2).  ON: ALSO
 * define the qualified `record_name.label` at the EQU's value, mirroring DS.
 * (The ROSETTA_RECORD_EQU_QUALIFY off switch was removed by ASM-184.) */
static void ds_record_qualify_equ(codegen_t *gen, const parsed_line_t *line,
                                  const expr_result_t *r) {
    if (!gen->in_record || !gen->record_name[0] ||
        !line->has_label || !line->label[0]) return;
    char qname[160];
    snprintf(qname, sizeof(qname), "%s.%s", gen->record_name, line->label);
    /* A RECORD-template member is an ABSOLUTE offset within the template, NOT a
     * relocatable address — mirror the DS-in-record path (dir_data.c:601:
     * SYM_EQU|SYM_GLOBAL, NO segment).  `EQU *` marks the bare label relocatable
     * (segment = ctx->segment) which is fine for the template's own use, but the
     * qualified member must stay a plain constant so `ds.b Rec.member+2` is an
     * absolute size, not a relocatable-with-segment expression (which failed the
     * loader link). Value = the EQU's evaluated value (`*` == record_offset). */
    /* Ledger ASM-09: this said SYM_GLOBAL, so an `EQU *` inside a template
     * exported its qualified member as an OMF global like the DS path did.
     * Same gate, same reasoning -- see asmdir_record_member_flags(). */
    symbol_table_add(gen->symbols, qname, r->value,
                     SYM_EQU | ((int)asmdir_record_member_flags() << 8));
    /* Ledger ASM-151.  Mark a member that does not depend on the record's
     * location: its operand has no `*` and names no member of this record.
     * AppleShare's tdata holds `fSetMask equ 7`; under `import mydata:tdata`
     * / `with dp,mydata` the typed import offset it by mydata, so `and
     * #fSetMask` relocated to mydata+7 where Apple's FST has `and #$0007`. */
    symbol_t *qs = symtab_lookup(gen->symbols, qname);
    if (qs) {
        /* Ledger ASM-162.  Count the location terms -- `*`, the record's own
         * name, a member -- with their signs.  When they cancel the member is
         * a size, not a place: MSDos.equ's tBiosParmBlock ends with `bpb_size
         * equ *-tBiosParmBlock`, and under `with bios_parm_block` (a typed
         * import) Apple's MSDOS.FST has `ldy #bpb_size-1` = `ldy #$0012`; it
         * relocated to bios_parm_block+$12.  A location term next to any
         * other operator, or inside parentheses, still counts as located. */
        bool any_loc = false, other_op = false;
        int net = 0, sign = 1;
        bool want_operand = true;
        const char *op = line->operand.expr_text;
        for (const char *q = op; *q; ) {
            if (*q == ' ' || *q == '\t') { q++; continue; }
            if (*q == ';') break;
            if (*q == '\'' || *q == '"') {
                char qc = *q++;
                while (*q && *q != qc) q++;
                if (*q) q++;
                want_operand = false;
                continue;
            }
            if (want_operand) {
                if (*q == '-') { sign = -sign; q++; continue; }
                if (*q == '+') { q++; continue; }
                if (*q == '(') { other_op = true; q++; continue; }
                if (*q == '*') {
                    any_loc = true; net += sign;
                    want_operand = false; q++;
                    continue;
                }
                if (isalpha((unsigned char)*q) || *q == '_' || *q == '@' || *q == '~') {
                    char id[96]; size_t n = 0;
                    while ((isalnum((unsigned char)*q) || *q == '_' || *q == '@' ||
                            *q == '~' || *q == '.') && n < sizeof(id) - 1)
                        id[n++] = *q++;
                    id[n] = '\0';
                    char mq[200];
                    snprintf(mq, sizeof(mq), "%s.%s", gen->record_name, id);
                    if (strcasecmp_portable(id, gen->record_name) == 0 ||
                        symtab_lookup(gen->symbols, mq)) {
                        any_loc = true; net += sign;
                    }
                    want_operand = false;
                    continue;
                }
                /* a number or anything else */
                while (*q && *q != ' ' && *q != '\t' && *q != '+' && *q != '-' &&
                       *q != '*' && *q != '/' && *q != ')' && *q != ';' && *q != ',')
                    q++;
                want_operand = false;
                continue;
            }
            if (*q == '+') { sign = 1; want_operand = true; q++; continue; }
            if (*q == '-') { sign = -1; want_operand = true; q++; continue; }
            if (*q == ')') { q++; continue; }
            other_op = true; sign = 1; want_operand = true; q++;
        }
        bool located = any_loc && (net != 0 || other_op);
        if (located)
            qs->flags = (symbol_flags_t)(qs->flags & ~SYMF_RECORD_CONST);
        else
            qs->flags = (symbol_flags_t)(qs->flags | SYMF_RECORD_CONST);
    }
}

/* Ledger ASM-80.  An EQU inside a RECORD template is a member visible by its
 * plain name, exactly like a DS member (dir_data.c define_record_bare_member):
 * a WEAK, ABSOLUTE bare symbol, so a later member of the same record can say
 * `DSCTMP EQU FAC` (Apple's Applesoft ZPage record, `FAC: EQU *`).  It was
 * stored only as `ZPage.FAC`; the bare lookup inside the record failed and
 * DSCTMP became 0 with no diagnostic.  `*` in a template is the record offset,
 * so the member is absolute.  A real (non-forward) definition of the same
 * name elsewhere is left alone, as on the DS path. */
static void ds_record_bare_equ(codegen_t *gen, const parsed_line_t *line,
                               const expr_result_t *r) {
    if (!gen->in_record || !gen->record_name[0] ||
        !line->has_label || !line->label[0]) return;
    symbol_t *bare = symtab_lookup(gen->symbols, line->label);
    bool same_site = bare && bare->file && line->file_name &&
        strcmp(bare->file, line->file_name) == 0 &&
        bare->line == (uint32_t)line->line_number;
    if (bare && !(bare->flags & SYMF_FORWARD) && !same_site) return;
    symbol_t *s = symtab_define_at(gen->symbols, line->label, r->value, SYM_EQUATE,
                                   SYMF_ABSOLUTE | SYMF_WEAK, line->file_name,
                                   (uint32_t)line->line_number);
    if (s) s->segment = 0;
}

/* SIG-019 EQU sub-case (the $00FC49 wall):
 * a PROC-LOCAL EQU whose name is ALSO used as a plain PROC-local label elsewhere
 * (GS/OS SCM `error equ found_count` in do_type_6, reused as the char-dispatch's
 * plain `error` code label) was defined only as the bare (global-first-def)
 * symbol. codegen.c gives plain LABELS a per-PROC alias `_s<seg>_l<proc>_<name>`
 * that the SIG-005 path (expressions.c) consults FIRST for a
 * `|`/`>`-forced or jsl reference; an EQU (DIR_EQU) got NO such alias. So
 * do_type_6's own `stz|sta|lda |error` fell through to the FAR global first-def
 * (the char-dispatch code label $E3E8) instead of this proc's EQU (found_count
 * $B99C) -> wrote 00 00 over live `BPL +8 / LDX #imm` dispatch code -> the BPL
 * offset became 0 -> fell into the 00 = BRK -> ROM BRK-handler wander to
 * $00FC49 (create_seg/search_seg data, emulation mode). ON: ALSO define the
 * per-PROC alias at the EQU's value so the DEFINING proc's own forced/jsl
 * reference binds its EQU. A miss falls straight through to the global (other
 * procs' `|error` are unaffected).  Unconditional since ASM-184 (the
 * ROSETTA_EQU_PROC_ALIAS switch was removed).  Consumed by expressions.c
 * proc_local_ref. */
static void ds_equ_proc_alias(codegen_t *gen, const parsed_line_t *line,
                              const expr_result_t *r) {
    if (!ds_equ_is_proc_local(gen, line)) return;
    char key[160];
    const char *k = symscope_make_key((symscope_t *)gen->symscope, line->label,
                                      SYMSCOPE_OUTER, (uint16_t)gen->segment,
                                      gen->proc_scope_id, key, sizeof(key));
    symbol_t *as = symtab_define_at(gen->symbols, k, r->value, SYM_EQUATE,
                                    r->is_relocatable ? 0 : SYMF_ABSOLUTE,
                                    line->file_name,
                                    (uint32_t)line->line_number);
    if (as && r->is_relocatable) as->segment = r->segment;
}

/* An @-local equate is a LABEL in its enclosing scope, exactly like an @-local
 * code label (codegen_define_label): its key is the (segment, outer-label-id)
 * scoped name, never the bare spelling.  Entered bare, `@31 equ *` was one
 * global shared by every routine (a MULTIDEF per reuse) and `@31` in an operand
 * never found it - expr_parse_number took the digits as an octal literal, so the
 * reference read $19.  Same applicability test as codegen_define_label: a segment
 * is open.  That includes the implicit ~MAIN segment outside a PROC (flat
 * file-scope code): an `@` name is scoped by its enclosing label wherever it
 * appears, so a forward `bcs @2` over `@2 equ *` sees the settled position. */
static bool ds_at_local_equ_key(const codegen_t *gen, const parsed_line_t *line,
                                char *key, size_t key_sz) {
    if (!gen || !line || !line->has_label || line->label[0] != '@' ||
        gen->in_record || gen->in_data_record || gen->segment == 0 || !gen->out_seg)
        return false;
    const char *k = symscope_make_key((symscope_t *)gen->symscope, line->label,
                                      SYMSCOPE_OUTER, (uint16_t)gen->segment,
                                      gen->outer_label_id, key, key_sz);
    if (k != key) snprintf(key, key_sz, "%s", k);
    return true;
}

/* A code label that ENTRY already defined must not be published again.
 * The handler runs after codegen_define_label, which cleared SYMF_EXPORTED. */
static bool dir_defined_code_label(const symbol_t *sym) {
    return sym && (sym->flags & SYMF_DEFINED) &&
           sym->type != SYM_EQUATE && sym->type != SYM_SET;
}

/* Ledger ASM-195.  MPW 3.0 Assembler Reference p. 16: a module's local
 * identifiers are its own and may be reused in other modules; EXPORT makes the
 * exporting module's definition global.  The bare spelling of an EQU defined
 * inside an earlier PROC is that PROC's compatibility fallback (it binds its
 * own per-PROC alias first, ds_equ_proc_alias).  When EXPORT in a PROC that has
 * no definition of the name of its own finds such an EQU, the EXPORT names this
 * module's coming definition: the EQU is made weak so that definition replaces
 * the bare spelling, as ASM-99 does for an earlier PROC's private label.  IW.ASM
 * (HLD.ASM): PrDrvrVer's stack-frame `PtrType Word 0` (`PtrType equ DummyPC`,
 * $0A) took `Export PtrType` in startLLD, so the object exported PtrType as
 * GEQU $0A instead of startLLD's 10-byte buffer, and the buffer's label was
 * reported as a MULTIDEF. */
static bool dir_foreign_module_equ(codegen_t *gen, const char *name,
                                   const symbol_t *sym) {
    if (!gen || !sym || !gen->in_proc || gen->segment == 0 ||
        sym->type != SYM_EQUATE || !(sym->flags & SYMF_PROC_LOCAL) ||
        (sym->flags & (SYMF_EXPORTED | SYMF_EXPORT_DECL | SYMF_IMPORTED |
                       SYMF_MULTIDEF)))
        return false;
    char key[160];
    const char *k = symscope_make_key((symscope_t *)gen->symscope, name,
                                      SYMSCOPE_OUTER, (uint16_t)gen->segment,
                                      gen->proc_scope_id, key, sizeof(key));
    symbol_t *own = symtab_lookup(gen->symbols, k);
    return !(own && (own->flags & SYMF_DEFINED));
}

/* ENTRY records a file-visible name and a forward reference.  The forward
 * reference keeps SYMF_EXPORTED so an undefined ENTRY is demoted to an import
 * and so a following EQU/GEQU stays a GEQU.  codegen_define_label clears that
 * flag when the name becomes a code label.  EXPORT and GLOBAL stay on the
 * pending-export list and are linker-public. */
static void dir_declare_entry(codegen_t *gen, const char *name,
                              bool entry_spelling) {
    if (entry_spelling)
        codegen_add_entry_name(gen, name);
    else
        codegen_add_pending_export(gen, name);
    symbol_t *sym = symtab_lookup(gen->symbols, name);
    if (sym && !entry_spelling && dir_foreign_module_equ(gen, name, sym)) {
        sym->flags = (symbol_flags_t)(sym->flags | SYMF_WEAK);   /* ASM-195 */
        return;
    }
    if (sym) {
        if (!(entry_spelling && dir_defined_code_label(sym)))
            sym->flags |= SYMF_EXPORTED;
    } else {
        sym = symtab_forward_ref(gen->symbols, name);
        if (sym)
            sym->flags |= SYMF_EXPORTED;
    }
    /* ASM-77: EXPORT/GLOBAL make a PROC's module name public. */
    if (sym && !entry_spelling)
        sym->flags = (symbol_flags_t)(sym->flags | SYMF_EXPORT_DECL);
}

/* Ledger ASM-66.  The bank or middle word of a relocatable address
 * (`L>>16`, `L+4>>8`, `^L`, `L<<8`) is known only to the loader: the expression
 * result carries the FULL segment-relative value plus a shift, and a symbol
 * can carry neither the shift nor the expression.  An EQU of it used to store
 * the full offset as a plain relocatable label, so `dc.w Name` relocated the
 * low word -- a different address.  Neither Apple's GS/OS sources nor ORCA's
 * EQUate one; it is refused, and the name gets the shifted offset so
 * nothing downstream emits a record for it.  Returns true if refused. */
/* Ledger ASM-70.  An EQU whose whole operand is one import plus constants
 * (`Y equ X+2`) names a place in another module.  Record the import on every
 * spelling the EQU defined -- the bare name, its PROC-scoped key, a data
 * record's qualified name -- so a later `sta >Y` assembles as X+2 and not as
 * 2.  An EQU that is not of that shape clears a stale mark. */
static void ds_mark_ext_base(codegen_t *gen, const parsed_line_t *line,
                             const char *operand, expr_context_t *ctx) {
    if (!gen || !line || !line->has_label || !operand || !ctx) return;
    char base[64];
    int32_t addend = 0;
    bool is_ext = expr_import_plus_const(operand, ctx, base, sizeof(base), &addend);
    /* Ledger ASM-74: the name also keeps how many relocatable bases its
     * operand nets to, so a later use weighs it (`K equ A3-A1-A2` is -1;
     * `dc.w K+A1` is the constant A3-A2).  1 is a label's own count. */
    int net = is_ext ? 1 : expr_operand_net_bases(operand, ctx);
    symbol_t *cand[3] = {0};
    cand[0] = symtab_lookup(gen->symbols, line->label);
    cand[1] = expr_lookup_symbol(ctx, line->label);
    if (gen->record_name[0] && (gen->in_record || gen->in_data_record)) {
        char qualified[160];
        snprintf(qualified, sizeof(qualified), "%s.%s", gen->record_name, line->label);
        cand[2] = symtab_lookup(gen->symbols, qualified);
    }
    for (int i = 0; i < 3; i++) {
        symbol_t *s = cand[i];
        if (!s || s->type != SYM_EQUATE) continue;
        s->net_bases = (int8_t)(net == 1 ? 0 : net);
        if (is_ext) {
            s->value = (uint32_t)addend;
            s->segment = 0;
            s->flags = (symbol_flags_t)(s->flags | SYMF_ABSOLUTE);
            expr_symbol_set_ext_base(s, base);
        } else {
            expr_symbol_clear_ext_base(s);
        }
    }
}

/* Ledger ASM-226.  An EQU inside an ORCA/APW segment (START, PRIVATE, DATA,
 * PRIVDATA .. END) is a label of that segment only.  Asm65816 2.1.0 FPas1 P3-P4:
 * "GEQU is the only true global label"; every other label goes to the local
 * symbol table (SINLB, carry clear), which SENDP discards at the segment's END,
 * and SLCHK searches the local table, then the global one.  A name the segment
 * cannot see is an external the linker resolves (ORCA/M 2.0 pp. 304, 483).  The
 * EQU is therefore defined only under the segment's scoped key -- the key code
 * labels already use -- plus the per-segment alias; no bare spelling, so another
 * segment's reference no longer binds it.  Replaces, for ORCA/APW files, the
 * cross-segment bare fallback of e0eba36 (reviewed retroactively).  MPW PROC
 * files keep it.  Returns true when it defined the name. */
static bool ds_equ_undefined;   /* ASM-235: this EQU's operand names something undefined */
static bool ds_orca_segment_equ(codegen_t *gen, const parsed_line_t *line,
                                const char *operand, expr_context_t *ctx,
                                const expr_result_t *r) {
    char key[160];
    const char *k = symscope_make_key((symscope_t *)gen->symscope, line->label,
                                      SYMSCOPE_SEG, (uint16_t)gen->segment, 0,
                                      key, sizeof(key));
    symbol_t *s = dir_define_symbol(gen, k, r->value, SYM_EQUATE,
                                    r->is_relocatable ? SYMF_NONE : SYMF_ABSOLUTE);
    if (!s) return false;
    if (r->is_relocatable) s->segment = r->segment;
    ds_equ_proc_alias(gen, line, r);
    /* ASM-70/74 bookkeeping on this segment's spellings only (ds_mark_ext_base
     * would also stamp a bare symbol of the same name from elsewhere). */
    char base[64];
    int32_t addend = 0;
    bool is_ext = expr_import_plus_const(operand, ctx, base, sizeof(base), &addend);
    int net = is_ext ? 1 : expr_operand_net_bases(operand, ctx);
    /* Ledger ASM-235.  Asm65816 keeps an EQU whose operand is not a constant
     * as an expression label (LBFLAG LBEXPR: FPas1 skips the value check,
     * SLEXP lists the stored tokens into each using operand's postfix, and
     * SOPLS folds only constants and a same-segment difference).  FAsmb SCPCS
     * `LEN EQU ENDPROG-ASM41-2`, ENDPROG in another file: `LDY #LEN` is
     * the linker's ENDPROG-ASM41-2.  The name carries its operand's text, in
     * parentheses, through the ASM-70 expansion: an import that is not a
     * plain import plus a constant, a difference only the linker knows, or a
     * name this file never defines (an external, ORCA/M 2.0 p. 304). */
    char lbexpr[200] = "";
    if (!is_ext && (r->link_diff || r->ext_in_expr ||
                    (!r->is_resolved && ds_equ_undefined))) {
        char xb[512];
        const char *x = expr_expand_ext_text(operand, ctx, xb, sizeof(xb));
        size_t n = strcspn(x, " \t;");
        if (n > 0 && n + 3 < sizeof(lbexpr))
            snprintf(lbexpr, sizeof(lbexpr), "(%.*s)", (int)n, x);
    }
    char akey[160];
    const char *ak = symscope_make_key((symscope_t *)gen->symscope, line->label,
                                       SYMSCOPE_OUTER, (uint16_t)gen->segment,
                                       gen->proc_scope_id, akey, sizeof(akey));
    symbol_t *cand[2] = { s, symtab_lookup(gen->symbols, ak) };
    for (int i = 0; i < 2; i++) {
        symbol_t *c = cand[i];
        if (!c || c->type != SYM_EQUATE || (i == 1 && c == s)) continue;
        c->net_bases = (int8_t)(net == 1 ? 0 : net);
        if (is_ext) {
            c->value = (uint32_t)addend;
            c->segment = 0;
            c->flags = (symbol_flags_t)(c->flags | SYMF_ABSOLUTE);
            expr_symbol_set_ext_base(c, base);
        } else if (lbexpr[0]) {                                     /* ASM-235 */
            c->value = 0;
            c->segment = 0;
            c->net_bases = 0;
            c->flags = (symbol_flags_t)(c->flags | SYMF_ABSOLUTE);
            expr_symbol_set_ext_base(c, lbexpr);
        } else {
            expr_symbol_clear_ext_base(c);
        }
    }
    return true;
}

static bool ds_refuse_shifted_equ(codegen_t *gen, const parsed_line_t *line,
                                  expr_result_t *r) {
    if (!r->is_relocatable || r->reloc_shift == 0) return false;
    r->value = r->reloc_shift < 0
        ? (int32_t)((uint32_t)r->value >> (unsigned)(-r->reloc_shift))
        : (int32_t)((uint32_t)r->value << (unsigned)r->reloc_shift);
    r->is_relocatable = false;
    r->is_external = false;
    r->segment = 0;
    r->reloc_shift = 0;
    if (gen->pass == 2) {
        codegen_error(gen, line->line_number,
            "an EQU cannot hold a shifted relocatable address (its value is "
            "known only at load time); write the expression where it is used");
        gen->fatal_errors++;
    }
    return true;
}


/* Ledger ASM-227: the EQU/GEQU value the ORCA object's record carries. */
static void ds_note_orca_equ(codegen_t *gen, const expr_result_t *r) {
    gen->orca_equ_set = true;
    gen->orca_equ_reloc = r->is_relocatable;
    gen->orca_equ_ext = r->is_external || r->link_diff;
    gen->orca_equ_seg = (uint16_t)r->segment;
    gen->orca_equ_value = (uint32_t)r->value;
}

/* Ledger ASM-183.  An EQU/GEQU operand the parser could not read at all (`X equ "A"` in an MPW file, an
 * unterminated `'abc`) defined X as a silent 0: the instruction path refuses `malformed` (codegen.c), this path
 * did not. */
static void ds_refuse_malformed_equ(codegen_t *gen, const parsed_line_t *line, const char *operand,
                                    const expr_result_t *r) {
    if (!r->malformed || gen->pass != 2 || gen->layout_only) return;
    codegen_error(gen, line->line_number, "EQU %s: cannot parse operand '%s' (ledger ASM-183)",
                  line->has_label ? line->label : "", operand ? operand : "");
}


/* Ledger ASM-240.  Asm65816 2.1.0 reads an EQU/GEQU operand through PIMDR ->
 * SOPND, whose IN2 is `ERROR #6 operand not found` when SOPRF finds none; #6
 * is level 16 in FAsmb LERRT ('Missing Operand', FPas1).  `X EQU` with nothing
 * after it defined X as a silent 0. */
static void ds_refuse_orca_missing_operand(codegen_t *gen, const parsed_line_t *line,
                                           const char *operand) {
    if (!expr_get_orca_ops() || gen->pass != 2 || gen->layout_only) return;
    const char *p = operand ? operand : "";
    while (*p == ' ' || *p == '\t') p++;
    if (*p) return;
    codegen_error(gen, line->line_number,
                  "%s: Missing Operand (ORCA/M error 6, level 16; ledger ASM-240)",
                  line->has_label ? line->label : "EQU");
}

/* Ledger ASM-71.  A symbol holds one value, so an operand whose value is a
 * distance only the linker knows -- `X equ Z-here` with Z imported, or two
 * labels of different segments -- cannot be carried by the name.  The value
 * keeps its old (wrong) meaning and the definition says so, instead of every
 * use of X going wrong in silence. */
static void ds_warn_link_diff(codegen_t *gen, const parsed_line_t *line,
                              const expr_result_t *r, const char *operand) {
    if (!r->link_diff || gen->pass != 2 || gen->layout_only || !line->has_label)
        return;
    codegen_warning(gen, line->line_number,
        "%s: `%s` is a distance only the linker can compute; a symbol cannot "
        "hold it, so uses of %s are not relocated as that difference "
        "(write the difference where it is used)",
        line->label, operand ? operand : "", line->label);
}

static int ds_process_symbol(codegen_t *gen, const parsed_line_t *line,
                             directive_id_t dir, const char *label,
                             const char *operand, expr_context_t *expr_ctx);

int dir_process_symbol(codegen_t *gen, const parsed_line_t *line,
                       directive_id_t dir, const char *label,
                       const char *operand, expr_context_t *expr_ctx) {
    bool saved = expr_ctx ? expr_ctx->equate : false;
    if (expr_ctx) expr_ctx->equate = true;
    int rc = ds_process_symbol(gen, line, dir, label, operand, expr_ctx);
    if (expr_ctx) expr_ctx->equate = saved;
    return rc;
}

static int ds_process_symbol(codegen_t *gen, const parsed_line_t *line,
                             directive_id_t dir, const char *label,
                             const char *operand, expr_context_t *expr_ctx) {
    expr_result_t expr_result;

    switch (dir) {

        case DIR_EQU: {
            expr_evaluate(operand, expr_ctx, &expr_result);
            ds_refuse_orca_missing_operand(gen, line, operand);   /* ASM-240 */
            ds_refuse_malformed_equ(gen, line, operand, &expr_result);   /* ASM-183 */
            /* ASM-235: an ORCA segment's EQU whose operand is no constant is
             * an expression label (ds_orca_segment_equ): a name this file
             * never defines is an external, not a 0, and a distance only the
             * linker knows is carried to every use. */
            ds_equ_undefined = !expr_result.is_resolved && expr_last_undefined_symbol()[0];
            bool orca_lbexpr = gen->orca_object && expr_get_orca_ops() &&
                               !gen->in_record && !gen->in_data_record &&
                               ds_equ_is_proc_local(gen, line);
            if (!orca_lbexpr)
                ds_warn_link_diff(gen, line, &expr_result, operand);
            ds_refuse_shifted_equ(gen, line, &expr_result);
            ds_note_orca_equ(gen, &expr_result);   /* ASM-227 */
            /* Ledger ASM-135.  An EQU naming a symbol defined nowhere took the
             * evaluator's 0 for it with no message (`X equ NoSuchName+1` was
             * 1).  Report it once, in the final pass: a warning, or an error
             * under --strict-symbols.  An operand on an IMPORTed name is an
             * external base (ASM-70), not undefined.  The value is unchanged. */
            if (gen->pass == 2 && !gen->layout_only && !expr_result.is_resolved &&
                !orca_lbexpr && expr_last_undefined_symbol()[0]) {
                char eb[64];
                int32_t eadd = 0;
                if (!expr_import_plus_const(operand, expr_ctx, eb, sizeof(eb), &eadd)) {
                    const char *nm = line->has_label ? line->label : "";
                    if (gen->strict_symbols) {
                        codegen_error(gen, line->line_number,
                            "EQU %s: undefined symbol %s (--strict-symbols)",
                            nm, expr_last_undefined_symbol());
                    } else {
                        codegen_warning(gen, line->line_number,
                            "EQU %s: undefined symbol %s (its value is taken as 0)",
                            nm, expr_last_undefined_symbol());
                    }
                }
            }
            const char *equ_dbg = getenv("ASM_EQU_DBG");
            if (equ_dbg && line->has_label &&
                (!*equ_dbg || strcmp(equ_dbg, "1") == 0 ||
                 strcasecmp_portable(equ_dbg, line->label) == 0)) {
                fprintf(stderr,
                        "[EQU-EVAL] %s:%d pass=%d name=%s expr=\"%s\" "
                        "resolved=%d value=$%08X reloc=%d segment=%u\n",
                        line->file_name ? line->file_name : "?",
                        line->line_number, gen->pass, line->label,
                        operand ? operand : "",
                        expr_result.is_resolved ? 1 : 0,
                        (unsigned)expr_result.value,
                        expr_result.is_relocatable ? 1 : 0,
                        (unsigned)expr_result.segment);
            }
            if (line->has_label) {
                /* `EXPORT name:EQU` makes the following EQU the definition of
                 * the imported/global symbol, even inside a PROC.  Labels
                 * consume this pending marker in codegen_define_label; EQU must
                 * do the same or the imported zero placeholder remains frozen
                 * while only a private alias receives the real value.
                 *
                 * GSOS61-37: take it before the record branches.  A data-record
                 * EQU used to return first and store the name SYMF_WEAK.  A
                 * weak define that arrives on the forward ref ENTRY already
                 * created is discarded, so `term_list_len equ term_list_end-
                 * term_list` inside `std_buffer Record Export` stayed
                 * undefined, was demoted to an import, and never became a
                 * GEQU.  scm.lnk then reported Undefined symbol
                 * 'term_list_len'.  An explicit export is a real equate.  A
                 * name that was not exported stays a weak record alias. */
                bool explicit_export = codegen_take_pending_export(gen, line->label);
                if (gen->in_data_record && gen->record_name[0]) {
                    char qualified[160];
                    snprintf(qualified, sizeof(qualified), "%s.%s",
                             gen->record_name, line->label);
                    symbol_flags_t qflags = expr_result.is_relocatable
                        ? SYMF_NONE : SYMF_ABSOLUTE;
                    symbol_t *qs = symtab_define_at(
                        gen->symbols, qualified, expr_result.value,
                        SYM_EQUATE, qflags, line->file_name,
                        (uint32_t)line->line_number);
                    if (qs && expr_result.is_relocatable)
                        qs->segment = expr_result.segment;

                    symbol_t *raw = symtab_lookup(gen->symbols, line->label);
                    bool same = raw && raw->file && line->file_name &&
                        strcmp(raw->file, line->file_name) == 0 &&
                        raw->line == (uint32_t)line->line_number;
                    /* Ledger ASM-246.  The bare name is this member's own export only
                     * when EXPORT named it here (explicit_export) or the exported symbol
                     * is still this name's declaration (a forward reference) or this
                     * line's own earlier definition.  Another module's exported label
                     * of the same spelling is a different identifier: a data module's
                     * definitions are local to it (MPW 3.0 Assembler Reference p. 16),
                     * and EXPORT acts only within the scope where it is written, before
                     * the definition (p. 86).  Taking that label's EXPORTED flag defined
                     * the record's `access equ DummyPC` as a second exported `access`
                     * (DOS3.3.FST: param.records vs DOS.FST.storage's global_params),
                     * a MULTIDEF frozen at the label. */
                    bool want_export = explicit_export ||
                        (raw && (raw->flags & SYMF_EXPORTED) &&
                         ((raw->flags & SYMF_FORWARD) || same));
                    symbol_flags_t bflags = qflags |
                        (want_export ? SYMF_EXPORTED : SYMF_WEAK);
                    if (want_export || !raw || (raw->flags & SYMF_FORWARD) || same) {
                        symbol_t *rs = symtab_define_at(
                            gen->symbols, line->label, expr_result.value,
                            SYM_EQUATE, bflags,
                            line->file_name, (uint32_t)line->line_number);
                        if (rs && expr_result.is_relocatable)
                            rs->segment = expr_result.segment;
                    }
                    ds_mark_ext_base(gen, line, operand, expr_ctx);   /* ASM-70 */
                    break;
                }
                char at_key[160];
                if (!explicit_export && ds_at_local_equ_key(gen, line, at_key, sizeof at_key)) {
                    symbol_t *as = symtab_define_at(
                        gen->symbols, at_key, expr_result.value, SYM_EQUATE,
                        expr_result.is_relocatable ? SYMF_NONE : SYMF_ABSOLUTE,
                        line->file_name, (uint32_t)line->line_number);
                    if (as && expr_result.is_relocatable)
                        as->segment = expr_result.segment;
                    ds_mark_ext_base(gen, line, operand, expr_ctx);   /* ASM-70 */
                    break;
                }
                bool proc_local = !explicit_export && ds_equ_is_proc_local(gen, line);
                /* ASM-226: the ORCA dialect only (--dialect-orca, an ORCA/APW
                 * object), the mode whose expression records carry the
                 * references this scoping sends to the linker. */
                if (proc_local && !gen->in_record && gen->orca_object &&
                    expr_get_orca_ops() &&
                    ds_orca_segment_equ(gen, line, operand, expr_ctx, &expr_result))
                    break;                                          /* ASM-226 */
                /* Keep the per-PROC alias authoritative, but retain a one-time
                 * bare compatibility spelling.  ORCA sources commonly place
                 * constants after one PROC and immediately before the next
                 * (`rtl`/`jml` and `cr`/`space` in GS/OS SCM).  Since PROC is
                 * terminated implicitly by the following PROC, a streaming
                 * parser cannot know at the EQU line whether the constant is
                 * trailing-local or leading-file scope.  The first bare
                 * spelling provides ORCA's cross-boundary visibility; reused
                 * scratch EQU names remain isolated by their per-PROC aliases
                 * and do not redefine or warn on the fallback. */
                symbol_t *bare = !gen->in_record
                    ? symtab_lookup(gen->symbols, line->label) : NULL;
                bool same_site = bare && bare->file && line->file_name &&
                    strcmp(bare->file, line->file_name) == 0 &&
                    bare->line == (uint32_t)line->line_number;
                if (!gen->in_record &&
                    (explicit_export || !proc_local || !bare ||
                     (bare->flags & (SYMF_FORWARD | SYMF_IMPORTED)) ||
                     same_site)) {
                    uint32_t flags = expr_result.is_relocatable ? 0 : SYMF_ABSOLUTE;
                    /* ASM-195: the bare spelling of a PROC-local EQU is only the
                     * compatibility fallback (its PROC binds the per-PROC alias);
                     * tag it so another module's EXPORT does not bind it
                     * (dir_foreign_module_equ). */
                    if (proc_local)
                        flags |= SYMF_PROC_LOCAL;
                    symbol_t *sym = dir_define_symbol(gen, line->label,
                                                      expr_result.value,
                                                      SYM_EQUATE, flags);
                    if (sym && expr_result.is_relocatable)
                        sym->segment = expr_result.segment;
                    if (sym && explicit_export)
                        sym->flags |= SYMF_EXPORTED;
                } else if (gen->in_record && explicit_export) {
                    /* Same rule inside an offset template.  The qualified
                     * member below stays private; only the exported name
                     * is a GEQU. */
                    uint32_t flags = expr_result.is_relocatable ? 0 : SYMF_ABSOLUTE;
                    symbol_t *sym = dir_define_symbol(gen, line->label,
                                                      expr_result.value,
                                                      SYM_EQUATE, flags);
                    if (sym && expr_result.is_relocatable)
                        sym->segment = expr_result.segment;
                    if (sym)
                        sym->flags |= SYMF_EXPORTED;
                }
                ds_record_qualify_equ(gen, line, &expr_result);
                if (gen->in_record && !explicit_export)
                    ds_record_bare_equ(gen, line, &expr_result);   /* ASM-80 */
                ds_equ_proc_alias(gen, line, &expr_result);
                ds_mark_ext_base(gen, line, operand, expr_ctx);   /* ASM-70 */
            }
            break;
        }

        case DIR_GEQU: {
            /* Global equate — like EQU but visible across all segments in file.
             * In our assembler all symbols share one table, so identical to EQU.
             * NOT exported to OMF (export requires explicit ENTRY directive). */
            expr_evaluate(operand, expr_ctx, &expr_result);
            ds_refuse_orca_missing_operand(gen, line, operand);   /* ASM-240 */
            ds_refuse_malformed_equ(gen, line, operand, &expr_result);   /* ASM-183 */
            ds_warn_link_diff(gen, line, &expr_result, operand);
            ds_refuse_shifted_equ(gen, line, &expr_result);
            ds_note_orca_equ(gen, &expr_result);   /* ASM-227 */
            if (line->has_label) {
                uint32_t flags = expr_result.is_relocatable ? 0 : SYMF_ABSOLUTE;
                symbol_t *sym = dir_define_symbol(gen, line->label, expr_result.value,
                                                  SYM_EQUATE, flags);
                if (sym && expr_result.is_relocatable) {
                    sym->segment = expr_result.segment;
                }
                ds_record_qualify_equ(gen, line, &expr_result);
                ds_equ_proc_alias(gen, line, &expr_result);
                ds_mark_ext_base(gen, line, operand, expr_ctx);   /* ASM-70 */
            }
            break;
        }

        /* Ledger ASM-26.  SET / SETA / SETC / SETB / LCLA / LCLC / LCLB define
         * ASSEMBLY-TIME values -- redefinable equates and macro counters.  They
         * were defined with flags 0, and the expression evaluator derives
         * `is_relocatable = !(sym->flags & SYMF_ABSOLUTE)`, so every one of them
         * evaluated as RELOCATABLE.  The ORCA stack-frame template runs its whole
         * offset counter through SET (`DummyPC SET DummyPC+4`), so `RoutinePtr
         * equ DummyPC` inherited it and the ASM-02 one-byte-DP guard rejected 30
         * modules of untouched Apple source that the real assembler builds. */
        case DIR_SET: {
            expr_evaluate(operand, expr_ctx, &expr_result);
            /* ASM-66: an assembly-time value -- the shifted offset, as before. */
            if (expr_result.is_relocatable && expr_result.reloc_shift < 0)
                expr_result.value = (int32_t)((uint32_t)expr_result.value >>
                                              (unsigned)(-expr_result.reloc_shift));
            else if (expr_result.is_relocatable && expr_result.reloc_shift > 0)
                expr_result.value = (int32_t)((uint32_t)expr_result.value <<
                                              (unsigned)expr_result.reloc_shift);
            if (line->has_label) {
                /* Ledger ASM-139.  In MPW a symbol defined inside a module is
                 * local to it.  A SET inside a PROC defines the PROC's own key
                 * (`_s<seg>_l<proc>_name`, which expressions.c consults before
                 * the bare name), so a file-scope symbol of the same name is
                 * untouched outside the PROC.  A.U.G/Finder/verify.aii:
                 * Pascal.macros InitFrame's `Handle set 4` in VerifyMedium had
                 * overwritten DP.equ's `handle` ($CA) for every later PROC. */
                /* PROCs that share a load segment (`SEG 'Verify'`, as
                 * verify.aii does) are still separate modules; the key carries
                 * the PROC id, so it tells them apart. */
                if (gen->in_proc && !gen->in_record &&
                    gen->segment > 0 && line->label[0] && asm_is_letter(line->label[0])) {
                    char key[160];
                    const char *k = symscope_make_key((symscope_t *)gen->symscope, line->label,
                                                      SYMSCOPE_OUTER, (uint16_t)gen->segment,
                                                      gen->proc_scope_id, key, sizeof(key));
                    dir_define_symbol(gen, k, expr_result.value, SYM_SET, SYMF_ABSOLUTE);
                } else {
                    dir_define_symbol(gen, line->label, expr_result.value, SYM_SET, SYMF_ABSOLUTE);
                }
            }
            break;
        }

        /* MPW Macro Preprocessor Directives - SETA/SETC/SETB */
        case DIR_SETA:
        case DIR_SETC:
        case DIR_SETB: {
            /* SETA/SETC/SETB: &varname SETA expression
             * Sets the variable to the value of the expression.
             * Works both inside and outside macros. */
            if (line->has_label && operand && *operand) {
                const char *varname = line->label;
                /* Skip leading & if present */
                if (*varname == '&') varname++;
                if (*varname) {
                    /* Ledger ASM-249.  An open-code SETA may call MPW's
                     * symbol-table functions (`&t SETA &NEWSYMTBL`); the
                     * expression evaluator does not know them and read 0.  Run
                     * the operand through the macro language, refuse what it
                     * refuses, and keep the variable there as well, so a later
                     * `&FINDSYM(&t,...)` sees the table's ID. */
                    macro_preproc_ctx_t *pp = (macro_preproc_ctx_t *)gen->preproc_ctx;
                    bool symfn = false;
                    static const char *const symfns[] = { "&NEWSYMTBL", "&ENTERSYM(",
                                                          "&FINDSYM(", "&DELSYMTBL(", NULL };
                    for (const char *q = operand; *q && !symfn; q++)
                        for (int k = 0; symfns[k] && !symfn; k++)
                            if (strncasecmp(q, symfns[k], strlen(symfns[k])) == 0) symfn = true;
                    if (symfn && pp && dir == DIR_SETC) {
                        /* Ledger ASM-250.  Open-code SETC goes through the same
                         * str-expr evaluation as a macro body's
                         * (macro_preproc_setc_operand), once, so the macro
                         * language holds the string.  The assembler's own SET
                         * symbol gets the value `&s SETC 'text'` gives it. */
                        unsigned seq0 = macro_preproc_error_seq(pp);
                        bool ok = macro_preproc_setc_operand(pp, varname, operand);
                        if (!ok || macro_preproc_error_seq(pp) != seq0) {
                            const char *msg = macro_preproc_get_error(pp);
                            codegen_error(gen, line->line_number, "%s",
                                          msg ? msg : "SETC failed (ledger ASM-250)");
                            break;
                        }
                        const char *val = NULL;
                        if (!macro_preproc_get_str(pp, varname, &val) || !val) val = "";
                        size_t vl = strlen(val);
                        char *lit = (char *)malloc(vl * 2 + 3);
                        if (!lit) break;
                        size_t li = 0;
                        lit[li++] = '\'';
                        for (size_t k = 0; k < vl; k++) {
                            if (val[k] == '\'') lit[li++] = '\'';
                            lit[li++] = val[k];
                        }
                        lit[li++] = '\'';
                        lit[li] = '\0';
                        expr_evaluate(lit, expr_ctx, &expr_result);
                        free(lit);
                        dir_define_symbol(gen, varname, expr_result.value, SYM_SET, SYMF_ABSOLUTE);
                        break;
                    } else if (symfn && pp) {
                        unsigned seq0 = macro_preproc_error_seq(pp);
                        char *sub = macro_preproc_substitute_vars(pp, operand);
                        if (macro_preproc_error_seq(pp) != seq0) {
                            codegen_error(gen, line->line_number, "%s",
                                          macro_preproc_get_error(pp));
                            free(sub);
                            break;
                        }
                        expr_evaluate(sub ? sub : operand, expr_ctx, &expr_result);
                        free(sub);
                        macro_preproc_seta(pp, varname, (int64_t)(int32_t)expr_result.value);
                    } else {
                        expr_evaluate(operand, expr_ctx, &expr_result);
                    }
                    dir_define_symbol(gen, varname, expr_result.value, SYM_SET, SYMF_ABSOLUTE);
                }
            }
            break;
        }

        case DIR_LCLA:
        case DIR_LCLC:
        case DIR_LCLB: {
            /* LCLA/LCLC/LCLB: LCLA &varname  OR  &varname LCLA
             * Declares a local variable with initial value 0. */
            const char *varname = NULL;

            /* Check if variable name is in label (MPW style: &var LCLA) */
            if (line->has_label) {
                varname = line->label;
            }
            /* Or in operand (MPW style: LCLA &var) */
            else if (operand && *operand) {
                varname = operand;
            }

            if (varname) {
                /* Skip leading & if present */
                if (*varname == '&') varname++;
                if (*varname) {
                    dir_define_symbol(gen, varname, 0, SYM_SET, SYMF_ABSOLUTE);
                }
            }
            break;
        }

        case DIR_GBLA:
        case DIR_GBLC:
        case DIR_GBLB: {
            /* GBLA/GBLC/GBLB: GBLA &varname  OR  &varname GBLA
             * Declares a global variable with initial value 0.
             * In MPW, global variables persist across macro invocations. */
            const char *varname = NULL;

            /* Check if variable name is in label (MPW style: &var GBLA) */
            if (line->has_label) {
                varname = line->label;
            }
            /* Or in operand (MPW style: GBLA &var) */
            else if (operand && *operand) {
                varname = operand;
            }

            if (varname) {
                /* Skip leading & if present */
                if (*varname == '&') varname++;
                if (*varname) {
                    dir_define_symbol(gen, varname, 0, SYM_SET, SYMF_ABSOLUTE);
                }
            }
            break;
        }

        case DIR_AIF:
        case DIR_AGO:
        case DIR_ANOP: {
            /* Conditional assembly directives - placeholder for now */
            /* Full implementation requires macro expansion context */
            break;
        }

        case DIR_ENTRY: {
            /* ENTRY / EXPORT / GLOBAL share this handler.  The spellings do
             * not mean the same thing.
             *
             *   ENTRY   name        file-visible (GSOS61-39).  Other segments
             *                       of this assembly can call it.  A code label
             *                       is not an OMF GLOBAL: windmgr.asm's
             *                       `ENTRY pushwrect` and WDefProc.asm's
             *                       `pushwrect PROC` link together.
             *   EXPORT  name        linker-public, as is GLOBAL.  An equate
             *                       reached through either spelling stays a
             *                       GEQU (GSOS61-37).
             *
             *   ENTRY   NEWSYMBOL:CODE
             *   ENTRY   (sym1,sym2):DATA
             * The :TYPE qualifier selects an MPW linker section.  asmiigs
             * strips it.  `AltEnt ENTRY` (the label-field form) is registered
             * before the PC label is defined; see assembler.c.
             */
            bool entry_spelling =
                strcasecmp_portable(line->mnemonic, "ENTRY") == 0;

            /* First check operand for symbol name(s) - MPW style: ENTRY symbol */
            if (operand && *operand) {
                char *work = strdup(operand);
                char *ptr = work;

                /* Skip leading whitespace */
                while (*ptr && DIR_ISSPACE(*ptr)) ptr++;

                /* Grouped form: (sym1,sym2,...)[:TYPE] */
                if (*ptr == '(') {
                    ptr++;
                    char *close_paren = strchr(ptr, ')');
                    if (close_paren) *close_paren = '\0';
                    /* (anything after the close paren is the :TYPE qualifier and
                     * is intentionally ignored) */
                }

                char *token = strtok(ptr, ",");

                while (token) {
                    /* Trim whitespace */
                    while (*token && DIR_ISSPACE(*token)) token++;
                    char *end = token + strlen(token) - 1;
                    while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';

                    /* Strip MPW :TYPE qualifier (e.g. CDBusy:DATA → CDBusy) */
                    char *colon = strchr(token, ':');
                    if (colon) *colon = '\0';

                    /* Re-trim in case whitespace preceded the colon */
                    end = token + strlen(token) - 1;
                    while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';

                    if (*token)
                        dir_declare_entry(gen, token, entry_spelling);
                    token = strtok(NULL, ",");
                }
                free(work);
            }
            /* Label field, no operand: `AltEnt ENTRY`.  The PC label was
             * defined before this handler.  Do not create a second forward
             * reference when the scoped lookup misses. */
            else if (line->has_label) {
                if (entry_spelling)
                    codegen_add_entry_name(gen, line->label);
                else
                    codegen_add_pending_export(gen, line->label);
                symbol_t *sym = symtab_lookup(gen->symbols, line->label);
                if (sym && !(entry_spelling && dir_defined_code_label(sym)))
                    sym->flags |= SYMF_EXPORTED;
            }
            break;
        }

        case DIR_EXTERN: {
            /* IMPORT/EXTERN symbol[,symbol...] - External references
             * Parse comma-separated list of symbols to import
             * Supports typed syntax: IMPORT name:RecordType
             * Supports grouped syntax: IMPORT (sym1,sym2,sym3):DATA
             */
            if (!operand || !*operand) {
                report_error(gen, "IMPORT requires symbol name(s)");
                break;
            }

            char *work = strdup(operand);
            char *ptr = work;

            /* Skip leading whitespace */
            while (*ptr && DIR_ISSPACE(*ptr)) ptr++;

            /* Check for grouped syntax: (sym1,sym2,...):TYPE */
            if (*ptr == '(') {
                ptr++;  /* Skip opening paren */
                char *close_paren = strchr(ptr, ')');
                if (close_paren) {
                    *close_paren = '\0';
                    /* Parse symbols between parentheses */
                    char *sym_token = strtok(ptr, ",");
                    while (sym_token) {
                        /* Trim whitespace */
                        while (*sym_token && DIR_ISSPACE(*sym_token)) sym_token++;
                        char *end = sym_token + strlen(sym_token) - 1;
                        while (end > sym_token && DIR_ISSPACE(*end)) *end-- = '\0';

                        if (*sym_token) {
                            dir_define_symbol(gen, sym_token, 0, SYM_EXTERNAL, 0);
                            codegen_note_module_import(gen, sym_token);   /* ASM-130 */
                        }
                        sym_token = strtok(NULL, ",");
                    }
                }
                free(work);
                break;
            }

            char *token = strtok(work, ",");

            while (token) {
                /* Trim whitespace */
                while (*token && DIR_ISSPACE(*token)) token++;
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';

                if (*token) {
                    /* Check for :type syntax (e.g., NextMouse:Point) */
                    char *colon = strchr(token, ':');
                    if (colon) {
                        *colon = '\0';
                        char *sym_name = token;
                        char *type_name = colon + 1;

                        /* Trim whitespace from type name */
                        while (*type_name && DIR_ISSPACE(*type_name)) type_name++;
                        char *tend = type_name + strlen(type_name) - 1;
                        while (tend > type_name && DIR_ISSPACE(*tend)) *tend-- = '\0';

                        /* Define the base symbol as external */
                        dir_define_symbol(gen, sym_name, 0, SYM_EXTERNAL, 0);
                        codegen_note_module_import(gen, sym_name);   /* ASM-130 */

                        /* Look up the record type and create field symbols */
                        if (*type_name && gen->in_record == false) {
                            /* Search for fields defined as typename.fieldname */
                            char prefix[128];
                            snprintf(prefix, sizeof(prefix), "%s.", type_name);
                            size_t prefix_len = strlen(prefix);

                            /* Iterate through symbol table looking for record fields */
                            for (size_t i = 0; i < gen->symbols->bucket_count; i++) {
                                symbol_t *sym = gen->symbols->buckets[i];
                                while (sym) {
                                    if (strncasecmp(sym->name, prefix, prefix_len) == 0) {
                                        /* Found a field - create instance.field symbol */
                                        char field_name[128];
                                        snprintf(field_name, sizeof(field_name), "%s.%s",
                                                sym_name, sym->name + prefix_len);
                                        /* Repeating `IMPORT instance:Record` in
                                         * multiple procedures is an idempotent
                                         * declaration in ORCA/M.  Coalesce only
                                         * an identical generated field; a type
                                         * mismatch or changed offset still goes
                                         * through the normal MULTIDEF diagnostic. */
                                        symbol_t *field = symtab_lookup(
                                            gen->symbols, field_name);
                                        /* Ledger ASM-69: once `instance DS Record`
                                         * has defined the field as storage (a
                                         * label, from pass 1 on), a later pass
                                         * re-reading this IMPORT leaves it be. */
                                        if (field && field->type == SYM_LABEL) {
                                            sym = sym->next;
                                            continue;
                                        }
                                        if (!field || field->type != SYM_EQUATE ||
                                            field->value != sym->value) {
                                            /* A typed IMPORT describes offsets
                                             * until a real `instance DS Record`
                                             * definition appears later in the
                                             * same master.  Mark the generated
                                             * member weak so that storage-backed
                                             * definition can authoritatively
                                             * replace it. */
                                            dir_define_symbol(gen, field_name,
                                                              sym->value,
                                                              SYM_EQUATE,
                                                              SYMF_WEAK);
                                        }
                                        /* Ledger ASM-70: the field is an offset
                                         * from the imported storage.  ASM-151:
                                         * a record constant is not. */
                                        if (!(sym->flags & SYMF_RECORD_CONST))
                                            expr_symbol_set_ext_base(
                                                symtab_lookup(gen->symbols, field_name),
                                                sym_name);
                                    }
                                    sym = sym->next;
                                }
                            }
                        }
                    } else {
                        dir_define_symbol(gen, token, 0, SYM_EXTERNAL, 0);
                        codegen_note_module_import(gen, token);   /* ASM-130 */
                    }
                }

                token = strtok(NULL, ",");
            }

            free(work);
            break;
        }

        case DIR_IMPORT_SYM: {
            /* IMPORTAS name[,segment[,type]] - Import external symbol with attributes
             *
             * More explicit external symbol declaration:
             *   name    - Symbol name to import
             *   segment - Optional: which segment provides it
             *   type    - Optional: CODE, DATA, JUMP, DPSTACK
             *
             * This generates a USING or STRONG record in the OMF output.
             */
            if (operand && *operand) {
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));

                char *name_str = buf;
                char *seg_str = strchr(buf, ',');
                char *type_str = NULL;

                if (seg_str) {
                    *seg_str++ = '\0';
                    type_str = strchr(seg_str, ',');
                    if (type_str) *type_str++ = '\0';
                }

                /* Trim whitespace from name */
                while (*name_str && DIR_ISSPACE(*name_str)) name_str++;
                char *end = name_str + strlen(name_str) - 1;
                while (end > name_str && DIR_ISSPACE(*end)) *end-- = '\0';

                /* Remove quotes if present */
                if (*name_str == '"' || *name_str == '\'') {
                    name_str++;
                    size_t len = strlen(name_str);
                    if (len > 0 && (name_str[len-1] == '"' || name_str[len-1] == '\'')) {
                        name_str[len-1] = '\0';
                    }
                }

                /* Define as external symbol */
                uint32_t flags = SYMF_EXTERNAL;
                if (type_str) {
                    if (strcasecmp_portable(type_str, "CODE") == 0) {
                        flags |= ASMDIR_SYMF_CODE;
                    } else if (strcasecmp_portable(type_str, "DATA") == 0) {
                        flags |= SYMF_DATA;
                    }
                }

                dir_define_symbol(gen, name_str, 0, SYM_EXTERNAL, flags);

                if (gen->pass == 2) {
                    printf("; IMPORT: %s", name_str);
                    if (seg_str && *seg_str) printf(" from %s", seg_str);
                    if (type_str && *type_str) printf(" type=%s", type_str);
                    printf("\n");
                }
            }
            break;
        }

        case DIR_EXPORT_SYM: {
            /* EXPORTAS name[,value[,type]] - Export symbol with attributes
             *
             * More explicit symbol export:
             *   name  - Symbol name to export (or label on line)
             *   value - Optional: explicit value (default is current label value)
             *   type  - Optional: CODE, DATA, ENTRY, WEAK
             *
             * Generates GLOBAL record with appropriate flags.
             */
            if (operand && *operand) {
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));

                char *name_str = buf;
                char *value_str = strchr(buf, ',');
                char *type_str = NULL;

                if (value_str) {
                    *value_str++ = '\0';
                    type_str = strchr(value_str, ',');
                    if (type_str) *type_str++ = '\0';
                }

                /* Trim whitespace */
                while (*name_str && DIR_ISSPACE(*name_str)) name_str++;

                /* Remove quotes if present */
                if (*name_str == '"' || *name_str == '\'') {
                    name_str++;
                    size_t len = strlen(name_str);
                    if (len > 0 && (name_str[len-1] == '"' || name_str[len-1] == '\'')) {
                        name_str[len-1] = '\0';
                    }
                }

                /* Get or compute value */
                uint32_t sym_value = gen->pc;
                if (value_str && *value_str) {
                    while (*value_str && DIR_ISSPACE(*value_str)) value_str++;
                    expr_evaluate(value_str, expr_ctx, &expr_result);
                    sym_value = expr_result.value;
                }

                /* Parse type flags */
                uint32_t flags = SYMF_EXPORTED;
                bool is_weak = false;
                if (type_str) {
                    while (*type_str && DIR_ISSPACE(*type_str)) type_str++;
                    if (strcasecmp_portable(type_str, "CODE") == 0) {
                        flags |= ASMDIR_SYMF_CODE;
                    } else if (strcasecmp_portable(type_str, "DATA") == 0) {
                        flags |= SYMF_DATA;
                    } else if (strcasecmp_portable(type_str, "ENTRY") == 0) {
                        flags |= ASMDIR_SYMF_ENTRY;
                    } else if (strcasecmp_portable(type_str, "WEAK") == 0) {
                        is_weak = true;
                        flags |= SYMF_WEAK;
                    }
                }

                /* Define or update symbol */
                symbol_t *sym = symtab_lookup(gen->symbols, name_str);
                if (sym) {
                    sym->flags |= flags;
                    if (is_weak) sym->flags |= SYMF_WEAK;
                } else {
                    dir_define_symbol(gen, name_str, sym_value, SYM_LABEL, flags);
                    sym = symtab_lookup(gen->symbols, name_str);
                    if (sym && is_weak) sym->flags |= SYMF_WEAK;
                }

                if (gen->pass == 2) {
                    printf("; EXPORT: %s = $%06X", name_str, sym_value);
                    if (type_str && *type_str) printf(" type=%s", type_str);
                    printf("\n");
                }
            } else if (line->has_label) {
                /* Export the label on this line */
                symbol_t *sym = symtab_lookup(gen->symbols, line->label);
                if (sym) {
                    sym->flags |= SYMF_EXPORTED;
                }
                if (gen->pass == 2) {
                    printf("; EXPORT: %s = $%06X\n", line->label, gen->pc);
                }
            }
            break;
        }

        case DIR_EQUSECT: {
            /* EQUSECT addr - Set base address for EQUDS */
            expr_evaluate(operand, expr_ctx, &expr_result);
            gen->equsect_addr = expr_result.value;
            gen->in_equsect = true;
            /* Define label if present */
            if (label && *label) {
                dir_define_symbol(gen, label, gen->equsect_addr, SYM_EQUATE, 0);
            }
            break;
        }

        case DIR_EQUORG: {
            /* EQUORG addr - Reset equate section address
             * Unlike EQUSECT, this doesn't start a new section,
             * just changes the current address within the section.
             */
            expr_evaluate(operand, expr_ctx, &expr_result);
            gen->equsect_addr = expr_result.value;
            /* Define label if present */
            if (label && *label) {
                dir_define_symbol(gen, label, gen->equsect_addr, SYM_EQUATE, 0);
            }
            break;
        }

        case DIR_EQUDS: {
            /* EQUDS label|* - Define label at current equate address */
            if (label && *label) {
                dir_define_symbol(gen, label, gen->equsect_addr, SYM_EQUATE, 0);
            }
            /* EQUDS * just defines label at current addr, no increment */
            /* EQUDS count would increment, but MPW usage shows EQUDS * mostly */
            break;
        }

        case DIR_EQUDS_B: {
            /* EQUDS.B count - Advance equate address by count bytes */
            if (label && *label) {
                dir_define_symbol(gen, label, gen->equsect_addr, SYM_EQUATE, 0);
            }
            expr_evaluate(operand, expr_ctx, &expr_result);
            gen->equsect_addr += expr_result.value;
            break;
        }

        case DIR_EQUDS_A:
        case DIR_EQUDS_W: {
            /* EQUDS.W count - Advance equate address by count words */
            if (label && *label) {
                dir_define_symbol(gen, label, gen->equsect_addr, SYM_EQUATE, 0);
            }
            expr_evaluate(operand, expr_ctx, &expr_result);
            gen->equsect_addr += expr_result.value * 2;
            break;
        }

        case DIR_EQUDS_L: {
            /* EQUDS.L count - Advance equate address by count longs */
            if (label && *label) {
                dir_define_symbol(gen, label, gen->equsect_addr, SYM_EQUATE, 0);
            }
            expr_evaluate(operand, expr_ctx, &expr_result);
            gen->equsect_addr += expr_result.value * 4;
            break;
        }

        case DIR_ENDSECT: {
            /* ENDSECT - End equate section
             * Terminates an EQUSECT block and resets to normal assembly mode.
             */
            gen->in_equsect = false;
            break;
        }

        case DIR_LOCAL: {
            /* LOCAL symbol[,symbol...] - Declare local symbols
             *
             * Explicitly marks symbols as local to the current scope.
             * These symbols get the scope prefix automatically.
             *
             * Syntax: LOCAL temp1,temp2,count
             */
            if (!operand || !*operand) {
                report_error(gen, "LOCAL requires symbol name(s)");
                break;
            }

            if (gen->scope_depth <= 0) {
                report_warning(gen, "LOCAL outside of SCOPE - symbol will be global");
            }

            /* Parse comma-separated list */
            char *work = strdup(operand);
            char *token = strtok(work, ",");

            while (token) {
                /* Trim whitespace */
                while (*token && DIR_ISSPACE(*token)) token++;
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';

                if (*token) {
                    char local_name[128];
                    if (gen->scope_depth > 0) {
                        snprintf(local_name, sizeof(local_name), "%s.%s",
                                 gen->scope_prefix[gen->scope_depth - 1], token);
                    } else {
                        strncpy(local_name, token, sizeof(local_name) - 1);
                        local_name[sizeof(local_name) - 1] = '\0';
                    }

                    /* Mark as local (value will be set later) */
                    dir_define_symbol(gen, local_name, 0, SYM_LOCAL, 0);

                    if (gen->pass == 2 && gen->listing) {
                        fprintf(gen->listing, "; LOCAL %s\n", local_name);
                    }
                }

                token = strtok(NULL, ",");
            }

            free(work);
            break;
        }

        default:
            return -1;
    }
    return 0;
}
