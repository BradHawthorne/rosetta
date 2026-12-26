/**
 * @file pcode_analysis.c
 * @brief UCSD Pascal p-code multi-pass analysis engine
 *
 * Implements multi-pass automated analysis for p-code codefiles:
 *   Pass 1: Label generation at jump/branch targets
 *   Pass 2: Variable naming from procedure metadata
 *   Pass 3: Cross-procedure call graph construction
 *   Pass 4: Type inference from operator usage
 *   Pass 5: String literal collection and usage context
 *   Pass 6: Structured output formatting
 *   Pass 8: Project file (.dproj) load/save
 *   Pass 9: Quality metrics computation
 *
 * Reference: Apple Pascal Operating System Reference Manual
 */

#include "pcode_analysis.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef _MSC_VER
#define strdup _strdup
#endif

#include "pcode_opcodes.h"

/*===========================================================================
 * Helpers
 *===========================================================================*/

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static int16_t rd16s(const uint8_t *p) {
    return (int16_t)rd16(p);
}

/** Decode one operand, return bytes consumed (mirrors pcode_disasm.c) */
static int decode_operand_a(pcode_param_t ptype,
                            const uint8_t *code, size_t code_size,
                            int pos, int32_t *out_val) {
    if (pos >= (int)code_size) return 0;
    switch (ptype) {
    case P_NONE: return 0;
    case P_UB: case P_CSP: case P_DB:
        *out_val = code[pos]; return 1;
    case P_SB:
        *out_val = (int8_t)code[pos]; return 1;
    case P_B:
        if (code[pos] <= 127) { *out_val = code[pos]; return 1; }
        if (pos + 1 >= (int)code_size) return 0;
        *out_val = ((code[pos] & 0x7F) << 8) | code[pos + 1];
        return 2;
    case P_W:
        if (pos + 1 >= (int)code_size) return 0;
        *out_val = rd16s(code + pos); return 2;
    case P_RET: case P_CMP:
        *out_val = code[pos]; return 1;
    default: return 0;
    }
}

/** Compute total instruction size including all operands */
static int instruction_size(const uint8_t *code, size_t code_size, int offset) {
    if (offset >= (int)code_size) return 0;
    uint8_t opcode = code[offset];
    if (opcode <= 0x7F) return 1;  /* SLDC */

    const pcode_opinfo_t *info = &pcode_optable[opcode];
    if (!info->mnemonic) return 1;

    int pos = offset + 1;
    int32_t val;

    switch (info->p1) {
    case P_CXP:
        return 3;  /* opcode + seg + proc */
    case P_CSP:
        return 2;
    case P_LSA: {
        if (pos >= (int)code_size) return 1;
        int slen = code[pos];
        return 2 + slen;  /* opcode + len + chars */
    }
    case P_LDC: {
        if (pos >= (int)code_size) return 1;
        int wcount = code[pos];
        pos++;
        if (pos % 2 != 0) pos++;  /* word-align */
        return (pos - offset) + wcount * 2;
    }
    case P_XJP: {
        pos = offset + 1;
        if ((pos & 1) != 0) pos++;
        if (pos + 5 >= (int)code_size) return 1;
        int16_t min_val = rd16s(code + pos);
        int16_t max_val = rd16s(code + pos + 2);
        int count = max_val - min_val + 1;
        /* Sanity-gate the case count (same range collect_labels_proc uses).
         * An out-of-range count means this isn't a real XJP table (garbage
         * data) — treat it as a 1-byte DB to resynchronize the stream rather
         * than advancing pc by a bogus ~131K and skipping the procedure tail. */
        if (min_val > max_val || count <= 0 || count > 256) return 1;
        return (pos - offset) + 6 + count * 2;
    }
    case P_CMP: {
        if (pos >= (int)code_size) return 1;
        int type_byte = code[pos];
        pos++;
        if (type_byte == 10 || type_byte == 12) {
            int blen = decode_operand_a(P_B, code, code_size, pos, &val);
            pos += blen;
        }
        return pos - offset;
    }
    default:
        break;
    }

    /* Standard operand handling */
    if (info->p1 != P_NONE) {
        int len1 = decode_operand_a(info->p1, code, code_size, pos, &val);
        pos += len1;
    }
    if (info->p2 != P_NONE) {
        int len2 = decode_operand_a(info->p2, code, code_size, pos, &val);
        pos += len2;
    }
    return pos - offset;
}

/*===========================================================================
 * Type Names
 *===========================================================================*/

static const char *type_names[] = {
    [PCODE_TYPE_UNKNOWN]  = "unknown",
    [PCODE_TYPE_INTEGER]  = "INTEGER",
    [PCODE_TYPE_REAL]     = "REAL",
    [PCODE_TYPE_BOOLEAN]  = "BOOLEAN",
    [PCODE_TYPE_CHAR]     = "CHAR",
    [PCODE_TYPE_STRING]   = "STRING",
    [PCODE_TYPE_SET]      = "SET",
    [PCODE_TYPE_POINTER]  = "POINTER",
    [PCODE_TYPE_PACKED]   = "PACKED",
    [PCODE_TYPE_ARRAY]    = "ARRAY",
    [PCODE_TYPE_RECORD]   = "RECORD",
    [PCODE_TYPE_ENUM]     = "ENUM",
};

const char *pcode_type_name(pcode_inferred_type_t type) {
    if (type >= 0 && type <= PCODE_TYPE_ENUM)
        return type_names[type];
    return "unknown";
}

/*===========================================================================
 * Analysis Lifecycle
 *===========================================================================*/

pcode_analysis_t *pcode_analysis_create(const pcode_codefile_t *cf) {
    if (!cf) return NULL;

    pcode_analysis_t *ctx = calloc(1, sizeof(pcode_analysis_t));
    if (!ctx) return NULL;
    ctx->cf = cf;

    /* Allocate per-segment label and variable arrays */
    ctx->labels = calloc(PCODE_MAX_SEGMENTS, sizeof(pcode_label_set_t *));
    ctx->local_vars = calloc(PCODE_MAX_SEGMENTS, sizeof(pcode_var_set_t *));
    if (!ctx->labels || !ctx->local_vars) {
        pcode_analysis_destroy(ctx);
        return NULL;
    }

    for (int s = 0; s < PCODE_MAX_SEGMENTS; s++) {
        const pcode_segment_t *seg = &cf->segments[s];
        if (!seg->active || seg->proc_count == 0) continue;

        ctx->labels[s] = calloc(seg->proc_count, sizeof(pcode_label_set_t));
        ctx->local_vars[s] = calloc(seg->proc_count, sizeof(pcode_var_set_t));
    }

    return ctx;
}

void pcode_analysis_destroy(pcode_analysis_t *ctx) {
    if (!ctx) return;

    if (ctx->labels) {
        for (int s = 0; s < PCODE_MAX_SEGMENTS; s++)
            free(ctx->labels[s]);
        free(ctx->labels);
    }
    if (ctx->local_vars) {
        for (int s = 0; s < PCODE_MAX_SEGMENTS; s++)
            free(ctx->local_vars[s]);
        free(ctx->local_vars);
    }
    if (ctx->project) free(ctx->project);
    free(ctx);
}

/*===========================================================================
 * Pass 1: Label Collection
 *
 * Scans all instructions in each procedure. For jump opcodes (FJP, UJP,
 * EFJ, NFJ), computes the target offset and registers a label. For XJP
 * case tables, registers each case target and the default target.
 *===========================================================================*/

static void add_label(pcode_label_set_t *ls, uint16_t offset,
                       const char *name, bool is_case, int case_value) {
    /* Check for duplicate */
    for (int i = 0; i < ls->count; i++) {
        if (ls->labels[i].offset == offset) {
            ls->labels[i].ref_count++;
            return;
        }
    }
    if (ls->count >= PCODE_MAX_LABELS) return;

    pcode_label_t *lbl = &ls->labels[ls->count++];
    lbl->offset = offset;
    lbl->ref_count = 1;
    lbl->is_case = is_case;
    lbl->case_value = case_value;
    if (name)
        strncpy(lbl->name, name, PCODE_LABEL_NAME_LEN - 1);
    else
        snprintf(lbl->name, PCODE_LABEL_NAME_LEN, "L_%04X", offset);
}

static int compute_jtab_pos(const pcode_codefile_t *cf, int seg_idx, int proc_idx) {
    /* The JTAB position stored during parsing is authoritative for both
     * standard proc dictionaries and --force-pascal/linear-sweep synthetic
     * segments.  A stored 0 means "no JTAB" — e.g. a synthetic whole-segment
     * procedure has jtab_pos==0 and no proc dictionary — so return -1 (the
     * relative-jump fallback then applies), matching pcode_disasm.c:369.
     * The old dictionary-recompute fallback only ever ran for those synthetic
     * procs and fabricated a bogus offset from seg_data[seg_size-4], yielding
     * wrong backward-jump targets/labels. */
    uint16_t stored = cf->segments[seg_idx].procs[proc_idx].jtab_pos;
    return (stored > 0) ? (int)stored : -1;
}

static void collect_labels_proc(pcode_analysis_t *ctx, int seg_idx, int proc_idx) {
    const pcode_segment_t *seg = &ctx->cf->segments[seg_idx];
    const pcode_proc_info_t *proc = &seg->procs[proc_idx];

    if (proc->is_native) return;

    size_t seg_size;
    const uint8_t *code = pcode_get_segment_data(ctx->cf, seg_idx, &seg_size);
    if (!code) return;

    pcode_label_set_t *ls = &ctx->labels[seg_idx][proc_idx];
    int jtab_pos = compute_jtab_pos(ctx->cf, seg_idx, proc_idx);

    int pc = proc->enter_ic;
    int end_pc = proc->exit_ic;
    if (pc >= (int)seg_size || end_pc > (int)seg_size) return;

    while (pc <= end_pc && pc < (int)seg_size) {
        uint8_t opcode = code[pc];
        int isize = instruction_size(code, seg_size, pc);
        if (isize <= 0) { pc++; continue; }

        /* Check for jump opcodes */
        if (opcode == 0xA1 || opcode == 0xB9 ||  /* FJP, UJP */
            opcode == 0xD3 || opcode == 0xD4) {   /* EFJ, NFJ */
            if (pc + 1 < (int)seg_size) {
                int8_t sb = (int8_t)code[pc + 1];
                int target;
                if (sb >= 0) {
                    target = pc + 2 + sb;
                } else {
                    /* Negative = JTAB-relative backward jump */
                    if (jtab_pos > 0) {
                        int jtab_idx = sb / 2;
                        int lookup = jtab_pos + (jtab_idx * 2);
                        if (lookup >= 0 && lookup + 1 < (int)seg_size) {
                            uint16_t joff = rd16(code + lookup);
                            target = lookup - joff;
                        } else {
                            target = pc + 2 + sb;
                        }
                    } else {
                        target = pc + 2 + sb;
                    }
                }
                char name[PCODE_LABEL_NAME_LEN];
                snprintf(name, sizeof(name), "L_%04X", target & 0xFFFF);
                add_label(ls, (uint16_t)(target & 0xFFFF), name, false, 0);
            }
        }

        /* XJP case table targets */
        if (opcode == 0xAC) {
            int xpos = pc + 1;
            if ((xpos & 1) != 0) xpos++;
            if (xpos + 5 < (int)seg_size) {
                int16_t min_val = rd16s(code + xpos);
                int16_t max_val = rd16s(code + xpos + 2);

                /* Validate case table: min <= max and reasonable count.
                 * Sir-Tech Wizardry linear sweep hits data areas that
                 * look like XJP but have garbage min/max values. */
                int count = max_val - min_val + 1;
                if (min_val <= max_val && count > 0 && count <= 256) {
                    /* Default target */
                    uint16_t def_off = rd16(code + xpos + 4);
                    int def_target = (xpos + 4) - def_off;
                    if (def_target >= 0 && def_target < (int)seg_size) {
                        char dname[PCODE_LABEL_NAME_LEN];
                        snprintf(dname, sizeof(dname), "L_%04X", def_target & 0xFFFF);
                        add_label(ls, (uint16_t)(def_target & 0xFFFF), dname, false, 0);
                    }

                    /* Case entries */
                    int epos = xpos + 6;
                    for (int i = 0; i < count && epos + 1 < (int)seg_size; i++) {
                        uint16_t entry = rd16(code + epos);
                        int target = epos - entry;
                        if (target >= 0 && target < (int)seg_size) {
                            char cname[PCODE_LABEL_NAME_LEN];
                            snprintf(cname, sizeof(cname), "case_%d", min_val + i);
                            add_label(ls, (uint16_t)(target & 0xFFFF), cname, true, min_val + i);
                        }
                        epos += 2;
                    }
                }
            }
        }

        pc += isize;
    }
}

int pcode_collect_labels(pcode_analysis_t *ctx) {
    if (!ctx) return -1;
    int total = 0;

    for (int s = 0; s < PCODE_MAX_SEGMENTS; s++) {
        const pcode_segment_t *seg = &ctx->cf->segments[s];
        if (!seg->active || seg->proc_count == 0 || !ctx->labels[s]) continue;

        for (int p = 0; p < seg->proc_count; p++) {
            collect_labels_proc(ctx, s, p);
            total += ctx->labels[s][p].count;
        }
    }
    ctx->quality.labels_generated = total;
    return total;
}

/*===========================================================================
 * Pass 2: Variable Naming
 *
 * Names local variables and parameters from procedure JTAB metadata.
 * Collects global variable offsets from LDO/SRO/LAO/SLDO operands.
 *===========================================================================*/

static void name_vars_proc(pcode_analysis_t *ctx, int seg_idx, int proc_idx) {
    const pcode_segment_t *seg = &ctx->cf->segments[seg_idx];
    const pcode_proc_info_t *proc = &seg->procs[proc_idx];

    if (proc->is_native) return;

    pcode_var_set_t *vs = &ctx->local_vars[seg_idx][proc_idx];

    /* Name locals: local_1..local_N (data_size words) */
    for (int i = 0; i < (int)proc->data_size && vs->count < PCODE_MAX_VARS; i++) {
        pcode_var_t *v = &vs->vars[vs->count++];
        v->offset = i + 1;  /* 1-based (word offset from frame base) */
        snprintf(v->name, PCODE_VAR_NAME_LEN, "local_%d", i + 1);
        v->type = PCODE_TYPE_UNKNOWN;
        v->is_param = false;
        v->is_global = false;
    }

    /* Name params: param_1..param_M (param_size words) */
    for (int i = 0; i < (int)proc->param_size && vs->count < PCODE_MAX_VARS; i++) {
        pcode_var_t *v = &vs->vars[vs->count++];
        v->offset = (int)proc->data_size + 1 + i;
        snprintf(v->name, PCODE_VAR_NAME_LEN, "param_%d", i + 1);
        v->type = PCODE_TYPE_UNKNOWN;
        v->is_param = true;
        v->is_global = false;
    }

    /* Scan instructions for global variable references */
    size_t seg_size;
    const uint8_t *code = pcode_get_segment_data(ctx->cf, seg_idx, &seg_size);
    if (!code) return;

    int pc = proc->enter_ic;
    int end_pc = proc->exit_ic;
    if (pc >= (int)seg_size || end_pc > (int)seg_size) return;

    while (pc <= end_pc && pc < (int)seg_size) {
        uint8_t opcode = code[pc];
        int isize = instruction_size(code, seg_size, pc);
        if (isize <= 0) { pc++; continue; }

        int32_t val = 0;

        /* LDO, SRO, LAO: B operand = global word offset */
        if (opcode == 0xA9 || opcode == 0xAB || opcode == 0xA5) {
            decode_operand_a(P_B, code, seg_size, pc + 1, &val);
            /* Check if already in globals */
            bool found = false;
            for (int g = 0; g < ctx->globals.count; g++) {
                if (ctx->globals.vars[g].offset == (int)val) {
                    ctx->globals.vars[g].access_count++;
                    found = true;
                    break;
                }
            }
            if (!found && ctx->globals.count < PCODE_MAX_GLOBALS) {
                pcode_var_t *gv = &ctx->globals.vars[ctx->globals.count++];
                gv->offset = (int)val;
                snprintf(gv->name, PCODE_VAR_NAME_LEN, "global_%d", (int)val);
                gv->type = PCODE_TYPE_UNKNOWN;
                gv->is_global = true;
                gv->access_count = 1;
            }
        }

        /* SLDO 1-16: short load global */
        if (opcode >= 0xE8 && opcode <= 0xF7) {
            int goffset = opcode - 0xE8 + 1;
            bool found = false;
            for (int g = 0; g < ctx->globals.count; g++) {
                if (ctx->globals.vars[g].offset == goffset) {
                    ctx->globals.vars[g].access_count++;
                    found = true;
                    break;
                }
            }
            if (!found && ctx->globals.count < PCODE_MAX_GLOBALS) {
                pcode_var_t *gv = &ctx->globals.vars[ctx->globals.count++];
                gv->offset = goffset;
                snprintf(gv->name, PCODE_VAR_NAME_LEN, "global_%d", goffset);
                gv->type = PCODE_TYPE_UNKNOWN;
                gv->is_global = true;
                gv->access_count = 1;
            }
        }

        pc += isize;
    }
}

int pcode_name_variables(pcode_analysis_t *ctx) {
    if (!ctx) return -1;
    int total = 0;

    for (int s = 0; s < PCODE_MAX_SEGMENTS; s++) {
        const pcode_segment_t *seg = &ctx->cf->segments[s];
        if (!seg->active || seg->proc_count == 0 || !ctx->local_vars[s]) continue;

        for (int p = 0; p < seg->proc_count; p++) {
            name_vars_proc(ctx, s, p);
            total += ctx->local_vars[s][p].count;
        }
    }
    total += ctx->globals.count;
    return total;
}

/*===========================================================================
 * Pass 3: Call Graph
 *
 * Scans all instructions for call opcodes (CLP, CBP, CGP, CIP, CXP, CSP)
 * and records caller→callee cross-references.
 *===========================================================================*/

static void add_xref(pcode_xref_set_t *xs, int caller_seg, int caller_proc,
                      int callee_seg, int callee_proc,
                      pcode_call_kind_t kind, uint16_t offset,
                      const char *name) {
    if (xs->count >= PCODE_MAX_XREFS) {
        static int warned = 0;
        if (!warned) {
            fprintf(stderr, "warning: xref limit reached (%d), some cross-references dropped\n",
                    PCODE_MAX_XREFS);
            warned = 1;
        }
        return;
    }
    pcode_xref_t *x = &xs->xrefs[xs->count++];
    x->caller_seg = caller_seg;
    x->caller_proc = caller_proc;
    x->callee_seg = callee_seg;
    x->callee_proc = callee_proc;
    x->kind = kind;
    x->offset = offset;
    x->callee_name = name;
}

/** Find which segment contains a given procedure number.
 *  Checks the specified segment first, then falls back to segment 0
 *  (Sir-Tech Wizardry stores shared utility procedures in the main
 *  program segment's extended proc dict). Returns the segment index,
 *  or the caller's seg_idx as fallback if not found anywhere. */
static int find_proc_segment(const pcode_analysis_t *ctx, int seg_idx, int proc_num) {
    /* Check current segment first */
    const pcode_segment_t *seg = &ctx->cf->segments[seg_idx];
    for (int p = 0; p < seg->proc_count; p++) {
        if (seg->procs[p].proc_num == proc_num)
            return seg_idx;
    }
    /* Fall back to segment 0 (main program) */
    if (seg_idx != 0 && ctx->cf->segments[0].active) {
        const pcode_segment_t *main_seg = &ctx->cf->segments[0];
        for (int p = 0; p < main_seg->proc_count; p++) {
            if (main_seg->procs[p].proc_num == proc_num)
                return 0;
        }
    }
    return seg_idx;  /* default: assume local */
}

static void build_calls_proc(pcode_analysis_t *ctx, int seg_idx, int proc_idx) {
    const pcode_segment_t *seg = &ctx->cf->segments[seg_idx];
    const pcode_proc_info_t *proc = &seg->procs[proc_idx];

    if (proc->is_native) return;

    size_t seg_size;
    const uint8_t *code = pcode_get_segment_data(ctx->cf, seg_idx, &seg_size);
    if (!code) return;

    int pc = proc->enter_ic;
    int end_pc = proc->exit_ic;
    if (pc >= (int)seg_size || end_pc > (int)seg_size) return;

    while (pc <= end_pc && pc < (int)seg_size) {
        uint8_t opcode = code[pc];
        int isize = instruction_size(code, seg_size, pc);
        if (isize <= 0) { pc++; continue; }

        switch (opcode) {
        case 0xCE:  /* CLP — call local (with fallback to main segment) */
            if (pc + 1 < (int)seg_size) {
                int target_seg = find_proc_segment(ctx, seg_idx, code[pc + 1]);
                add_xref(&ctx->xrefs, seg_idx, proc->proc_num,
                          target_seg, code[pc + 1], PCODE_CALL_LOCAL, (uint16_t)pc, NULL);
            }
            break;
        case 0xC2:  /* CBP — call base (with fallback) */
            if (pc + 1 < (int)seg_size) {
                int target_seg = find_proc_segment(ctx, seg_idx, code[pc + 1]);
                add_xref(&ctx->xrefs, seg_idx, proc->proc_num,
                          target_seg, code[pc + 1], PCODE_CALL_BASE, (uint16_t)pc, NULL);
            }
            break;
        case 0xCF:  /* CGP — call global (with fallback) */
            if (pc + 1 < (int)seg_size) {
                int target_seg = find_proc_segment(ctx, seg_idx, code[pc + 1]);
                add_xref(&ctx->xrefs, seg_idx, proc->proc_num,
                          target_seg, code[pc + 1], PCODE_CALL_GLOBAL, (uint16_t)pc, NULL);
            }
            break;
        case 0xAE:  /* CIP — call intermediate (with fallback) */
            if (pc + 1 < (int)seg_size) {
                int target_seg = find_proc_segment(ctx, seg_idx, code[pc + 1]);
                add_xref(&ctx->xrefs, seg_idx, proc->proc_num,
                          target_seg, code[pc + 1], PCODE_CALL_INTER, (uint16_t)pc, NULL);
            }
            break;
        case 0xCD:  /* CXP — call external */
            if (pc + 2 < (int)seg_size) {
                int cseg = code[pc + 1];
                int cproc = code[pc + 2];
                const char *name = NULL;
                if (cseg == 0) {
                    name = pcode_cxp_seg0_name(cproc);
                } else {
                    /* Resolve cross-segment calls within this codefile:
                     * CXP segment number matches seg_num from segment info */
                    for (int t = 0; t < PCODE_MAX_SEGMENTS; t++) {
                        if (ctx->cf->segments[t].active &&
                            ctx->cf->segments[t].seg_num == cseg &&
                            ctx->cf->segments[t].name[0]) {
                            /* Name will be resolved at output time via proc_name lookup */
                            break;
                        }
                    }
                }
                add_xref(&ctx->xrefs, seg_idx, proc->proc_num,
                          cseg, cproc, PCODE_CALL_EXTERNAL, (uint16_t)pc, name);
            }
            break;
        case 0x9E:  /* CSP — call standard */
            if (pc + 1 < (int)seg_size) {
                int csp_idx = code[pc + 1];
                const char *name = pcode_csp_name(csp_idx);
                add_xref(&ctx->xrefs, seg_idx, proc->proc_num,
                          -1, csp_idx, PCODE_CALL_STANDARD, (uint16_t)pc, name);
            }
            break;
        }

        pc += isize;
    }
}

int pcode_build_call_graph(pcode_analysis_t *ctx) {
    if (!ctx) return -1;
    ctx->xrefs.count = 0;

    for (int s = 0; s < PCODE_MAX_SEGMENTS; s++) {
        const pcode_segment_t *seg = &ctx->cf->segments[s];
        if (!seg->active || seg->proc_count == 0) continue;

        for (int p = 0; p < seg->proc_count; p++) {
            build_calls_proc(ctx, s, p);
        }
    }
    ctx->quality.xrefs_resolved = ctx->xrefs.count;
    return ctx->xrefs.count;
}

/*===========================================================================
 * Pass 4: Type Inference
 *
 * Walks instruction stream and infers variable types from the operations
 * applied to them:
 *   ADI/SBI/MPI/DVI/MODI/NGI/SQI/ABI → INTEGER
 *   ADR/SBR/MPR/DVR/NGR/SQR/ABR/FLO/FLT → REAL
 *   SAS/LSA/IXS → STRING
 *   INN/UNI/INT/DIF/SGS/SRS → SET
 *   LDP/STP/IXP → PACKED
 *   CSP NEW → POINTER
 *   LAND/LOR/LNOT → BOOLEAN
 *===========================================================================*/

/** Map opcode to the type it implies for its operands */
static pcode_inferred_type_t opcode_implies_type(uint8_t opcode) {
    switch (opcode) {
    /* Integer arithmetic */
    case 0x80: case 0x82: case 0x86: case 0x8E: case 0x8F:
    case 0x91: case 0x95: case 0x98:
        return PCODE_TYPE_INTEGER;
    /* Real arithmetic */
    case 0x81: case 0x83: case 0x87: case 0x90:
    case 0x92: case 0x96: case 0x99:
    case 0x89: case 0x8A:
        return PCODE_TYPE_REAL;
    /* Set operations */
    case 0x85: case 0x8B: case 0x8C: case 0x94: case 0x97: case 0x9C:
        return PCODE_TYPE_SET;
    /* String operations */
    case 0x9B: case 0xAA:
        return PCODE_TYPE_STRING;
    /* Boolean logic */
    case 0x84: case 0x8D: case 0x93:
        return PCODE_TYPE_BOOLEAN;
    /* Packed record */
    case 0xBA: case 0xBB: case 0xC0:
        return PCODE_TYPE_PACKED;
    default:
        return PCODE_TYPE_UNKNOWN;
    }
}

static void infer_types_proc(pcode_analysis_t *ctx, int seg_idx, int proc_idx) {
    const pcode_segment_t *seg = &ctx->cf->segments[seg_idx];
    const pcode_proc_info_t *proc = &seg->procs[proc_idx];

    if (proc->is_native) return;

    size_t seg_size;
    const uint8_t *code = pcode_get_segment_data(ctx->cf, seg_idx, &seg_size);
    if (!code) return;

    pcode_var_set_t *vs = &ctx->local_vars[seg_idx][proc_idx];

    int pc = proc->enter_ic;
    int end_pc = proc->exit_ic;
    if (pc >= (int)seg_size || end_pc > (int)seg_size) return;

    /* Track last variable loaded (for type propagation) */
    int last_var_offset = -1;
    bool last_was_local = false;

    while (pc <= end_pc && pc < (int)seg_size) {
        uint8_t opcode = code[pc];
        int isize = instruction_size(code, seg_size, pc);
        if (isize <= 0) { pc++; continue; }

        /* Track variable loads for type propagation */
        if (opcode >= 0xD8 && opcode <= 0xE7) {
            /* SLDL 1-16 */
            last_var_offset = opcode - 0xD8 + 1;
            last_was_local = true;
        } else if (opcode == 0xCA) {  /* LDL */
            int32_t val;
            decode_operand_a(P_B, code, seg_size, pc + 1, &val);
            last_var_offset = (int)val;
            last_was_local = true;
        } else if (opcode >= 0xE8 && opcode <= 0xF7) {
            /* SLDO 1-16 */
            last_var_offset = opcode - 0xE8 + 1;
            last_was_local = false;
        } else if (opcode == 0xA9) {  /* LDO */
            int32_t val;
            decode_operand_a(P_B, code, seg_size, pc + 1, &val);
            last_var_offset = (int)val;
            last_was_local = false;
        } else {
            /* Check if this opcode implies a type */
            pcode_inferred_type_t implied = opcode_implies_type(opcode);
            if (implied != PCODE_TYPE_UNKNOWN && last_var_offset >= 0) {
                /* Apply type to the last-loaded variable */
                if (last_was_local) {
                    for (int i = 0; i < vs->count; i++) {
                        if (vs->vars[i].offset == last_var_offset) {
                            if (vs->vars[i].type == PCODE_TYPE_UNKNOWN)
                                vs->vars[i].type = implied;
                            break;
                        }
                    }
                } else {
                    for (int i = 0; i < ctx->globals.count; i++) {
                        if (ctx->globals.vars[i].offset == last_var_offset) {
                            if (ctx->globals.vars[i].type == PCODE_TYPE_UNKNOWN)
                                ctx->globals.vars[i].type = implied;
                            break;
                        }
                    }
                }
            }

            /* CSP NEW → last variable is a pointer */
            if (opcode == 0x9E && pc + 1 < (int)seg_size && code[pc + 1] == 1) {
                if (last_var_offset >= 0 && last_was_local) {
                    for (int i = 0; i < vs->count; i++) {
                        if (vs->vars[i].offset == last_var_offset) {
                            vs->vars[i].type = PCODE_TYPE_POINTER;
                            break;
                        }
                    }
                }
            }

            /* LSA → next variable stored is STRING */
            if (opcode == 0xA6) {
                /* Mark type but don't reset last_var_offset */
            }

            /* Reset tracking on non-variable opcodes */
            if (opcode < 0xD8 || opcode > 0xF7) {
                if (opcode != 0xCA && opcode != 0xA9)
                    last_var_offset = -1;
            }
        }

        pc += isize;
    }
}

int pcode_infer_types(pcode_analysis_t *ctx) {
    if (!ctx) return -1;
    int typed = 0;

    for (int s = 0; s < PCODE_MAX_SEGMENTS; s++) {
        const pcode_segment_t *seg = &ctx->cf->segments[s];
        if (!seg->active || seg->proc_count == 0 || !ctx->local_vars[s]) continue;

        for (int p = 0; p < seg->proc_count; p++) {
            infer_types_proc(ctx, s, p);
            for (int v = 0; v < ctx->local_vars[s][p].count; v++) {
                if (ctx->local_vars[s][p].vars[v].type != PCODE_TYPE_UNKNOWN)
                    typed++;
            }
        }
    }

    for (int g = 0; g < ctx->globals.count; g++) {
        if (ctx->globals.vars[g].type != PCODE_TYPE_UNKNOWN)
            typed++;
    }

    ctx->quality.typed_variables = typed;
    return typed;
}

/*===========================================================================
 * Pass 5: String Collection
 *
 * Collects all LSA (Load String Address) literals and infers usage context
 * from the instruction following the LSA.
 *===========================================================================*/

static void collect_strings_proc(pcode_analysis_t *ctx, int seg_idx, int proc_idx) {
    const pcode_segment_t *seg = &ctx->cf->segments[seg_idx];
    const pcode_proc_info_t *proc = &seg->procs[proc_idx];

    if (proc->is_native) return;

    size_t seg_size;
    const uint8_t *code = pcode_get_segment_data(ctx->cf, seg_idx, &seg_size);
    if (!code) return;

    int pc = proc->enter_ic;
    int end_pc = proc->exit_ic;
    if (pc >= (int)seg_size || end_pc > (int)seg_size) return;

    while (pc <= end_pc && pc < (int)seg_size) {
        uint8_t opcode = code[pc];
        int isize = instruction_size(code, seg_size, pc);
        if (isize <= 0) { pc++; continue; }

        /* LSA or LPA */
        if (opcode == 0xA6 || opcode == 0xD0) {
            if (pc + 1 < (int)seg_size && ctx->strings.count < PCODE_MAX_STRINGS) {
                int slen = code[pc + 1];
                pcode_string_t *str = &ctx->strings.strings[ctx->strings.count];
                str->offset = (uint16_t)pc;
                str->seg_idx = seg_idx;
                str->proc_num = proc->proc_num;
                str->length = slen;

                /* Copy string content */
                int copy_len = slen;
                if (copy_len > 255) copy_len = 255;
                for (int i = 0; i < copy_len && pc + 2 + i < (int)seg_size; i++) {
                    uint8_t ch = code[pc + 2 + i];
                    str->text[i] = (ch >= 0x20 && ch <= 0x7E) ? (char)ch : '.';
                }
                str->text[copy_len] = '\0';

                /* Infer usage from following instruction(s) */
                str->usage = PCODE_STR_UNKNOWN;
                int next_pc = pc + isize;
                if (next_pc < end_pc && next_pc < (int)seg_size) {
                    uint8_t next_op = code[next_pc];
                    /* SAS → string assign */
                    if (next_op == 0xAA) str->usage = PCODE_STR_ASSIGN;
                }
                /* Look ahead for CXP/CSP after possible stack ops */
                for (int look = next_pc; look < next_pc + 10 && look < end_pc; look++) {
                    if (look >= (int)seg_size) break;
                    uint8_t lop = code[look];
                    if (lop == 0xCD && look + 2 < (int)seg_size) {  /* CXP */
                        int cseg = code[look + 1];
                        int cproc = code[look + 2];
                        if (cseg == 0) {
                            if (cproc == 19) str->usage = PCODE_STR_PRINT;   /* WRITESTRING */
                            else if (cproc == 17) str->usage = PCODE_STR_PRINT; /* WRITECHAR */
                            else if (cproc == 5) str->usage = PCODE_STR_FILENAME; /* FOPEN */
                            else if (cproc == 27) str->usage = PCODE_STR_SEARCH; /* POS */
                            else if (cproc == 28) str->usage = PCODE_STR_FILENAME; /* BLOCKIO */
                        }
                        break;
                    }
                    if (lop == 0x9E && look + 1 < (int)seg_size) {  /* CSP */
                        break;
                    }
                    /* Stop looking on jumps/calls/returns */
                    if (lop == 0xA1 || lop == 0xB9 || lop == 0xAD || lop == 0xC1)
                        break;
                }

                ctx->strings.count++;
            }
        }

        pc += isize;
    }
}

int pcode_collect_strings(pcode_analysis_t *ctx) {
    if (!ctx) return -1;
    ctx->strings.count = 0;

    for (int s = 0; s < PCODE_MAX_SEGMENTS; s++) {
        const pcode_segment_t *seg = &ctx->cf->segments[s];
        if (!seg->active || seg->proc_count == 0) continue;

        for (int p = 0; p < seg->proc_count; p++) {
            collect_strings_proc(ctx, s, p);
        }
    }
    ctx->quality.string_literals = ctx->strings.count;
    return ctx->strings.count;
}

/*===========================================================================
 * Run All Analysis Passes
 *===========================================================================*/

/*===========================================================================
 * Pass 5b: Auto-name procedures from segment dictionary
 *
 * When no project file provides names, automatically generate procedure
 * names from segment names: SEGNAME_main (single-proc segments) or
 * SEGNAME_proc_N (multi-proc segments).
 *===========================================================================*/

static void auto_name_procedures(pcode_analysis_t *ctx) {
    if (!ctx) return;

    /* Allocate project if not already loaded */
    if (!ctx->project) {
        ctx->project = calloc(1, sizeof(pcode_project_t));
        if (!ctx->project) return;
    }

    for (int s = 0; s < PCODE_MAX_SEGMENTS; s++) {
        const pcode_segment_t *seg = &ctx->cf->segments[s];
        if (!seg->active || seg->proc_count == 0 || !seg->name[0]) continue;

        for (int p = 0; p < seg->proc_count; p++) {
            int proc_num = seg->procs[p].proc_num;

            /* Skip if already named by user project */
            if (pcode_get_proc_name(ctx, s, proc_num)) continue;

            if (ctx->project->proc_name_count >= PCODE_MAX_PROC_NAMES) break;

            pcode_proc_rename_t *pr = &ctx->project->proc_names[ctx->project->proc_name_count];
            pr->seg_idx = s;
            pr->proc_num = proc_num;

            if (seg->proc_count == 1)
                snprintf(pr->name, PCODE_VAR_NAME_LEN, "%s_main", seg->name);
            else
                snprintf(pr->name, PCODE_VAR_NAME_LEN, "%s_proc_%d", seg->name, proc_num);

            ctx->project->proc_name_count++;
        }
    }
}

int pcode_run_analysis(pcode_analysis_t *ctx) {
    if (!ctx) return -1;

    pcode_collect_labels(ctx);      /* Pass 1 */
    pcode_name_variables(ctx);      /* Pass 2 */
    pcode_build_call_graph(ctx);    /* Pass 3 */
    pcode_infer_types(ctx);         /* Pass 4 */
    pcode_collect_strings(ctx);     /* Pass 5 */
    auto_name_procedures(ctx);      /* Pass 5b */

    return 0;
}

/*===========================================================================
 * Query Functions
 *===========================================================================*/

const pcode_label_t *pcode_find_label(const pcode_analysis_t *ctx,
                                       int seg_idx, int proc_idx,
                                       uint16_t offset) {
    if (!ctx || !ctx->labels || seg_idx < 0 || seg_idx >= PCODE_MAX_SEGMENTS)
        return NULL;
    if (!ctx->labels[seg_idx]) return NULL;
    if (proc_idx < 0 || proc_idx >= ctx->cf->segments[seg_idx].proc_count)
        return NULL;
    const pcode_label_set_t *ls = &ctx->labels[seg_idx][proc_idx];
    for (int i = 0; i < ls->count; i++) {
        if (ls->labels[i].offset == offset)
            return &ls->labels[i];
    }
    return NULL;
}

const pcode_var_t *pcode_find_local(const pcode_analysis_t *ctx,
                                     int seg_idx, int proc_idx, int offset) {
    if (!ctx || !ctx->local_vars || seg_idx < 0 || seg_idx >= PCODE_MAX_SEGMENTS)
        return NULL;
    if (!ctx->local_vars[seg_idx]) return NULL;
    if (proc_idx < 0 || proc_idx >= ctx->cf->segments[seg_idx].proc_count)
        return NULL;
    const pcode_var_set_t *vs = &ctx->local_vars[seg_idx][proc_idx];
    for (int i = 0; i < vs->count; i++) {
        if (vs->vars[i].offset == offset)
            return &vs->vars[i];
    }
    return NULL;
}

const pcode_var_t *pcode_find_global(const pcode_analysis_t *ctx, int offset) {
    if (!ctx) return NULL;
    for (int i = 0; i < ctx->globals.count; i++) {
        if (ctx->globals.vars[i].offset == offset)
            return &ctx->globals.vars[i];
    }
    return NULL;
}

int pcode_get_callers(const pcode_analysis_t *ctx, int seg_idx, int proc_num,
                      const pcode_xref_t **out, int max_results) {
    if (!ctx || !out) return 0;
    int count = 0;
    for (int i = 0; i < ctx->xrefs.count && count < max_results; i++) {
        const pcode_xref_t *x = &ctx->xrefs.xrefs[i];
        /* CXP (external) xrefs store the p-System segment NUMBER, while
         * CLP/CBP/CGP/CIP and this query key on the segment ARRAY INDEX.
         * Translate seg_num -> index for external entries so cross-segment
         * "Called by:" entries aren't dropped when index != seg_num (the
         * common Wizardry-overlay case).  Display consumers still read the
         * raw seg_num, so only the comparison is translated here. */
        int cseg = x->callee_seg;
        if (x->kind == PCODE_CALL_EXTERNAL) {
            for (int t = 0; t < PCODE_MAX_SEGMENTS; t++) {
                if (ctx->cf->segments[t].active &&
                    ctx->cf->segments[t].seg_num == x->callee_seg) {
                    cseg = t;
                    break;
                }
            }
        }
        if (cseg == seg_idx && x->callee_proc == proc_num) {
            out[count++] = x;
        }
    }
    return count;
}

int pcode_get_callees(const pcode_analysis_t *ctx, int seg_idx, int proc_num,
                      const pcode_xref_t **out, int max_results) {
    if (!ctx || !out) return 0;
    int count = 0;
    for (int i = 0; i < ctx->xrefs.count && count < max_results; i++) {
        const pcode_xref_t *x = &ctx->xrefs.xrefs[i];
        if (x->caller_seg == seg_idx && x->caller_proc == proc_num) {
            out[count++] = x;
        }
    }
    return count;
}

const char *pcode_get_proc_name(const pcode_analysis_t *ctx,
                                 int seg_idx, int proc_num) {
    if (!ctx || !ctx->project) return NULL;
    for (int i = 0; i < ctx->project->proc_name_count; i++) {
        if (ctx->project->proc_names[i].seg_idx == seg_idx &&
            ctx->project->proc_names[i].proc_num == proc_num)
            return ctx->project->proc_names[i].name;
    }
    return NULL;
}

const char *pcode_get_var_name(const pcode_analysis_t *ctx,
                                int seg_idx, int proc_num,
                                int offset, bool is_global) {
    if (!ctx || !ctx->project) return NULL;
    for (int i = 0; i < ctx->project->var_name_count; i++) {
        const pcode_var_rename_t *vr = &ctx->project->var_names[i];
        if (vr->is_global == is_global && vr->var_offset == offset) {
            if (is_global || (vr->seg_idx == seg_idx && vr->proc_num == proc_num))
                return vr->name;
        }
    }
    return NULL;
}

const char *pcode_get_comment(const pcode_analysis_t *ctx,
                               int seg_idx, int proc_num,
                               uint16_t offset) {
    if (!ctx || !ctx->project) return NULL;
    for (int i = 0; i < ctx->project->comment_count; i++) {
        if (ctx->project->comments[i].seg_idx == seg_idx &&
            ctx->project->comments[i].proc_num == proc_num &&
            ctx->project->comments[i].offset == offset)
            return ctx->project->comments[i].text;
    }
    return NULL;
}

/*===========================================================================
 * Pass 6: Enhanced Disassembly Output (analyzed)
 *
 * Reimplements the disassembly output with labels, variable names,
 * call graph headers, type annotations, and structured formatting.
 *===========================================================================*/

/** Format a call reference for display */
static void format_call_ref(char *buf, size_t buf_size, const pcode_xref_t *x,
                             const pcode_analysis_t *ctx) {
    switch (x->kind) {
    case PCODE_CALL_STANDARD:
        if (x->callee_name)
            snprintf(buf, buf_size, "CSP %s", x->callee_name);
        else
            snprintf(buf, buf_size, "CSP #%d", x->callee_proc);
        break;
    case PCODE_CALL_EXTERNAL: {
        if (x->callee_name) {
            snprintf(buf, buf_size, "CXP %d,%d (%s)", x->callee_seg, x->callee_proc, x->callee_name);
        } else {
            /* Resolve segment name via seg_num lookup */
            const char *sname = NULL;
            int seg_array_idx = -1;
            for (int t = 0; t < PCODE_MAX_SEGMENTS; t++) {
                if (ctx->cf->segments[t].active &&
                    ctx->cf->segments[t].seg_num == x->callee_seg) {
                    sname = ctx->cf->segments[t].name;
                    seg_array_idx = t;
                    break;
                }
            }
            const char *pname = (seg_array_idx >= 0) ?
                pcode_get_proc_name(ctx, seg_array_idx, x->callee_proc) : NULL;
            if (pname)
                snprintf(buf, buf_size, "CXP %d,%d (%s)", x->callee_seg, x->callee_proc, pname);
            else if (sname && sname[0])
                snprintf(buf, buf_size, "CXP %d,%d (%s.proc_%d)", x->callee_seg, x->callee_proc, sname, x->callee_proc);
            else
                snprintf(buf, buf_size, "CXP %d,%d", x->callee_seg, x->callee_proc);
        }
        break;
    }
    default: {
        const char *pname = pcode_get_proc_name(ctx, x->callee_seg, x->callee_proc);
        if (pname)
            snprintf(buf, buf_size, "proc %d (%s)", x->callee_proc, pname);
        else
            snprintf(buf, buf_size, "proc %d", x->callee_proc);
        break;
    }
    }
}

/** Print enhanced procedure header */
static void print_proc_header(const pcode_analysis_t *ctx,
                                int seg_idx, int proc_idx, FILE *out) {
    const pcode_segment_t *seg = &ctx->cf->segments[seg_idx];
    const pcode_proc_info_t *proc = &seg->procs[proc_idx];

    const char *user_name = pcode_get_proc_name(ctx, seg_idx, proc->proc_num);

    fprintf(out, "\n; ==================================================\n");
    fprintf(out, "; Procedure %d of %d", proc->proc_num, seg->proc_count);
    if (user_name)
        fprintf(out, " — %s", user_name);
    fprintf(out, "\n");
    fprintf(out, "; Segment: %s", seg->name[0] ? seg->name : "(unnamed)");
    if (proc->is_native) fprintf(out, "  [NATIVE CODE]");
    fprintf(out, "\n");
    fprintf(out, "; Params: %d words  Locals: %d words  Lex level: %d\n",
            proc->param_size, proc->data_size, proc->lex_level);
    fprintf(out, "; Enter: $%04X  Exit: $%04X\n",
            proc->enter_ic, proc->exit_ic);

    /* Call graph: callees */
    const pcode_xref_t *callees[32];
    int ncallees = pcode_get_callees(ctx, seg_idx, proc->proc_num, callees, 32);
    if (ncallees > 0) {
        fprintf(out, "; Calls: ");
        for (int i = 0; i < ncallees; i++) {
            if (i > 0) fprintf(out, ", ");
            char ref[128];
            format_call_ref(ref, sizeof(ref), callees[i], ctx);
            fprintf(out, "%s", ref);
        }
        fprintf(out, "\n");
    }

    /* Call graph: callers */
    const pcode_xref_t *callers[32];
    int ncallers = pcode_get_callers(ctx, seg_idx, proc->proc_num, callers, 32);
    if (ncallers > 0) {
        fprintf(out, "; Called by: ");
        for (int i = 0; i < ncallers; i++) {
            if (i > 0) fprintf(out, ", ");
            const char *cname = pcode_get_proc_name(ctx, callers[i]->caller_seg,
                                                      callers[i]->caller_proc);
            if (cname)
                fprintf(out, "proc %d (%s, at $%04X)",
                        callers[i]->caller_proc, cname, callers[i]->offset);
            else
                fprintf(out, "proc %d (at $%04X)",
                        callers[i]->caller_proc, callers[i]->offset);
        }
        fprintf(out, "\n");
    }

    /* Variable summary */
    if (ctx->local_vars && ctx->local_vars[seg_idx]) {
        const pcode_var_set_t *vs = &ctx->local_vars[seg_idx][proc_idx];
        if (vs->count > 0) {
            fprintf(out, "; Variables:\n");
            for (int i = 0; i < vs->count; i++) {
                const pcode_var_t *v = &vs->vars[i];
                /* Check for user-assigned name */
                const char *uname = pcode_get_var_name(ctx, seg_idx, proc->proc_num,
                                                        v->offset, false);
                const char *display_name = uname ? uname : v->name;

                fprintf(out, ";   [%d] %s", v->offset, display_name);
                if (v->type != PCODE_TYPE_UNKNOWN)
                    fprintf(out, ": %s", pcode_type_name(v->type));
                if (v->is_param) fprintf(out, " (param)");
                fprintf(out, "\n");
            }
        }
    }

    /* String literals in this procedure */
    bool has_strings = false;
    for (int i = 0; i < ctx->strings.count; i++) {
        if (ctx->strings.strings[i].seg_idx == seg_idx &&
            ctx->strings.strings[i].proc_num == proc->proc_num) {
            if (!has_strings) {
                fprintf(out, "; Strings:\n");
                has_strings = true;
            }
            const pcode_string_t *str = &ctx->strings.strings[i];
            fprintf(out, ";   $%04X: \"%s\"", str->offset, str->text);
            switch (str->usage) {
            case PCODE_STR_PRINT: fprintf(out, " (print)"); break;
            case PCODE_STR_FILENAME: fprintf(out, " (filename)"); break;
            case PCODE_STR_SEARCH: fprintf(out, " (search)"); break;
            case PCODE_STR_ASSIGN: fprintf(out, " (assign)"); break;
            case PCODE_STR_COMPARE: fprintf(out, " (compare)"); break;
            default: break;
            }
            fprintf(out, "\n");
        }
    }

    /* Procedure-level comment from .dproj (offset -1 → 0xFFFF) */
    const char *proc_comment = pcode_get_comment(ctx, seg_idx,
                                                   proc->proc_num, 0xFFFF);
    if (proc_comment && strlen(proc_comment) > 0) {
        fprintf(out, ";\n");
        const char *p = proc_comment;
        while (*p) {
            fprintf(out, "; ");
            int col = 0;
            while (*p && col < 76) {
                if (*p == ' ' && col > 60) {
                    fprintf(out, "\n");
                    p++;
                    break;
                }
                fputc(*p++, out);
                col++;
            }
            if (*p == '\0' || col >= 76) fprintf(out, "\n");
        }
    }

    fprintf(out, "; ==================================================\n");

    /* Procedure label */
    if (user_name)
        fprintf(out, "%s:                          ; proc %d\n", user_name, proc->proc_num);
    else
        fprintf(out, "proc_%d:\n", proc->proc_num);
}

/** Get the variable name for a local/global reference */
static const char *resolve_local_name(const pcode_analysis_t *ctx,
                                       int seg_idx, int proc_idx, int offset) {
    const pcode_segment_t *seg = &ctx->cf->segments[seg_idx];
    int proc_num = seg->procs[proc_idx].proc_num;

    /* Check project file first */
    const char *uname = pcode_get_var_name(ctx, seg_idx, proc_num, offset, false);
    if (uname) return uname;

    /* Then check analysis-generated names */
    const pcode_var_t *v = pcode_find_local(ctx, seg_idx, proc_idx, offset);
    return v ? v->name : NULL;
}

static const char *resolve_global_name(const pcode_analysis_t *ctx, int offset) {
    /* Check project file */
    const char *uname = pcode_get_var_name(ctx, -1, -1, offset, true);
    if (uname) return uname;

    const pcode_var_t *v = pcode_find_global(ctx, offset);
    return v ? v->name : NULL;
}

/** Enhanced instruction output with labels and variable names */
static int print_analyzed_instruction(const pcode_analysis_t *ctx,
                                       int seg_idx, int proc_idx,
                                       const uint8_t *code, size_t code_size,
                                       int offset, int jtab_pos, FILE *out) {
    if (offset >= (int)code_size) return 0;

    /* Check for label at this offset */
    const pcode_label_t *lbl = pcode_find_label(ctx, seg_idx, proc_idx, (uint16_t)offset);
    if (lbl) {
        fprintf(out, "%s:\n", lbl->name);
    }

    /* Check for user comment */
    const pcode_segment_t *seg = &ctx->cf->segments[seg_idx];
    const char *comment = pcode_get_comment(ctx, seg_idx,
                                              seg->procs[proc_idx].proc_num,
                                              (uint16_t)offset);

    /* Emit long comments as block comment above instruction */
    if (comment && strlen(comment) > 60) {
        fprintf(out, "\n");
        /* Word-wrap comment at ~76 columns */
        const char *p = comment;
        while (*p) {
            fprintf(out, "; ");
            int col = 0;
            while (*p && col < 76) {
                if (*p == ' ' && col > 60) {
                    /* Look for a natural break point */
                    fprintf(out, "\n");
                    p++;
                    break;
                }
                fputc(*p++, out);
                col++;
            }
            if (*p == '\0' || col >= 76) fprintf(out, "\n");
        }
        comment = NULL;  /* Don't emit inline */
    }

    uint8_t opcode = code[offset];
    const pcode_opinfo_t *info = &pcode_optable[opcode];
    int pos = offset + 1;

    /* SLDC 0-127 */
    if (opcode <= 0x7F) {
        fprintf(out, "  %04X: %02X          SLDC    %d", offset, opcode, opcode);
        fprintf(out, "           ; push constant %d", opcode);
        if (comment) fprintf(out, "  %s", comment);
        fprintf(out, "\n");
        return 1;
    }

    if (!info->mnemonic || info->mnemonic[0] == '\0') {
        fprintf(out, "  %04X: %02X          DB      $%02X\n", offset, opcode, opcode);
        return 1;
    }

    /* SLDL 1-16: annotate with variable name */
    if (opcode >= 0xD8 && opcode <= 0xE7) {
        int var_off = opcode - 0xD8 + 1;
        const char *vname = resolve_local_name(ctx, seg_idx, proc_idx, var_off);
        fprintf(out, "  %04X: %02X          %-8s", offset, opcode, info->mnemonic);
        if (vname)
            fprintf(out, "       ; push %s", vname);
        else
            fprintf(out, "       ; %s", info->description);
        if (comment) fprintf(out, "  %s", comment);
        fprintf(out, "\n");
        return 1;
    }

    /* SLDO 1-16: annotate with global name */
    if (opcode >= 0xE8 && opcode <= 0xF7) {
        int goff = opcode - 0xE8 + 1;
        const char *gname = resolve_global_name(ctx, goff);
        fprintf(out, "  %04X: %02X          %-8s", offset, opcode, info->mnemonic);
        if (gname)
            fprintf(out, "       ; push %s", gname);
        else
            fprintf(out, "       ; %s", info->description);
        if (comment) fprintf(out, "  %s", comment);
        fprintf(out, "\n");
        return 1;
    }

    /* CXP: annotate with segment name + procedure name */
    if (info->p1 == P_CXP) {
        if (pos + 1 >= (int)code_size) goto short_instr;
        int cseg = code[pos];
        int cproc = code[pos + 1];
        fprintf(out, "  %04X: %02X %02X %02X    %-8s%d,%d",
                offset, opcode, code[pos], code[pos+1], info->mnemonic, cseg, cproc);
        if (cseg == 0) {
            const char *name = pcode_cxp_seg0_name(cproc);
            if (name) fprintf(out, "       ; %s", name);
        } else {
            /* Look up segment by seg_num (not array index) */
            const char *sname = NULL;
            int seg_array_idx = -1;
            for (int t = 0; t < PCODE_MAX_SEGMENTS; t++) {
                if (ctx->cf->segments[t].active &&
                    ctx->cf->segments[t].seg_num == cseg) {
                    sname = ctx->cf->segments[t].name;
                    seg_array_idx = t;
                    break;
                }
            }
            if (sname && sname[0]) {
                const char *pname = pcode_get_proc_name(ctx, seg_array_idx, cproc);
                if (pname)
                    fprintf(out, "       ; %s.%s", sname, pname);
                else
                    fprintf(out, "       ; %s.proc_%d", sname, cproc);
            }
        }
        if (comment) fprintf(out, "  %s", comment);
        fprintf(out, "\n");
        return 3;
    }

    /* CSP: annotate with standard procedure name */
    if (info->p1 == P_CSP) {
        if (pos >= (int)code_size) goto short_instr;
        int idx = code[pos];
        fprintf(out, "  %04X: %02X %02X       %-8s%d", offset, opcode, code[pos], info->mnemonic, idx);
        const char *name = pcode_csp_name(idx);
        if (name) fprintf(out, "        ; %s", name);
        if (comment) fprintf(out, "  %s", comment);
        fprintf(out, "\n");
        return 2;
    }

    /* LSA: show string literal */
    if (info->p1 == P_LSA) {
        if (pos >= (int)code_size) goto short_instr;
        int slen = code[pos];
        fprintf(out, "  %04X: %02X %02X       %-8s%d, '", offset, opcode, code[pos], info->mnemonic, slen);
        pos++;
        for (int i = 0; i < slen && pos < (int)code_size; i++, pos++) {
            uint8_t ch = code[pos];
            if (ch >= 0x20 && ch <= 0x7E) fputc(ch, out);
            else fprintf(out, "\\x%02X", ch);
        }
        fprintf(out, "'");
        if (comment) fprintf(out, "  %s", comment);
        fprintf(out, "\n");
        return 1 + 1 + slen;
    }

    /* LDC: multi-word constant */
    if (info->p1 == P_LDC) {
        if (pos >= (int)code_size) goto short_instr;
        int wcount = code[pos];
        fprintf(out, "  %04X: %02X %02X       %-8s%d\n", offset, opcode, code[pos], info->mnemonic, wcount);
        pos++;
        if (pos % 2 != 0) pos++;
        for (int i = 0; i < wcount && pos + 1 < (int)code_size; i++) {
            uint16_t w = rd16(code + pos);
            fprintf(out, "  %04X:     %02X %02X            DW $%04X\n",
                    pos, code[pos], code[pos+1], w);
            pos += 2;
        }
        return pos - offset;
    }

    /* XJP: case table with labels */
    if (info->p1 == P_XJP) {
        if ((pos & 1) != 0) pos++;
        if (pos + 5 >= (int)code_size) goto short_instr;
        int16_t min_val = rd16s(code + pos);
        int16_t max_val = rd16s(code + pos + 2);

        fprintf(out, "  %04X: %02X          %-8s", offset, opcode, info->mnemonic);
        fprintf(out, "  ; CASE %d..%d\n", min_val, max_val);
        fprintf(out, "  %04X:   %02X %02X            min = %d\n",
                pos, code[pos], code[pos+1], min_val);
        pos += 2;
        fprintf(out, "  %04X:   %02X %02X            max = %d\n",
                pos, code[pos], code[pos+1], max_val);
        pos += 2;
        /* Default */
        uint16_t def_off = rd16(code + pos);
        int def_target = pos - def_off;
        const pcode_label_t *def_lbl = (def_target >= 0 && def_target < (int)code_size)
            ? pcode_find_label(ctx, seg_idx, proc_idx, (uint16_t)(def_target & 0xFFFF))
            : NULL;
        fprintf(out, "  %04X:   %02X %02X            default -> ",
                pos, code[pos], code[pos+1]);
        if (def_lbl) fprintf(out, "%s\n", def_lbl->name);
        else fprintf(out, "$%04X\n", def_target & 0xFFFF);
        pos += 2;
        /* Case entries */
        int count = max_val - min_val + 1;
        for (int i = 0; i < count && pos + 1 < (int)code_size; i++) {
            uint16_t entry = rd16(code + pos);
            int target = pos - entry;
            const pcode_label_t *clbl = (target >= 0 && target < (int)code_size)
                ? pcode_find_label(ctx, seg_idx, proc_idx, (uint16_t)(target & 0xFFFF))
                : NULL;
            fprintf(out, "  %04X:   %02X %02X              [%d] -> ",
                    pos, code[pos], code[pos+1], min_val + i);
            if (clbl) fprintf(out, "%s\n", clbl->name);
            else fprintf(out, "$%04X\n", target & 0xFFFF);
            pos += 2;
        }
        return pos - offset;
    }

    /* CMP: comparison with type */
    if (info->p1 == P_CMP) {
        if (pos >= (int)code_size) goto short_instr;
        int type_byte = code[pos];
        const char *tname = pcode_cmp_type_name(type_byte);
        fprintf(out, "  %04X: %02X %02X", offset, opcode, code[pos]);
        pos++;
        int32_t bval = 0;
        if (type_byte == 10 || type_byte == 12) {
            int blen = decode_operand_a(P_B, code, code_size, pos, &bval);
            if (blen == 1) fprintf(out, " %02X", code[pos]);
            else if (blen == 2) fprintf(out, " %02X %02X", code[pos], code[pos+1]);
            pos += blen;
            fprintf(out, "    %-8s", info->mnemonic);
            if (tname) fprintf(out, " %s, %d", tname, (int)bval);
            else fprintf(out, " type=%d, %d", type_byte, (int)bval);
        } else {
            fprintf(out, "       %-8s", info->mnemonic);
            if (tname) fprintf(out, " %s", tname);
            else fprintf(out, " type=%d", type_byte);
        }
        if (comment) fprintf(out, "  %s", comment);
        fprintf(out, "\n");
        return pos - offset;
    }

    /* Standard operand handling */
    {
        int32_t val1 = 0, val2 = 0;
        int len1 = 0, len2 = 0;

        if (info->p1 != P_NONE) {
            len1 = decode_operand_a(info->p1, code, code_size, pos, &val1);
            pos += len1;
        }
        if (info->p2 != P_NONE) {
            len2 = decode_operand_a(info->p2, code, code_size, pos, &val2);
            pos += len2;
        }

        /* Print raw bytes */
        fprintf(out, "  %04X: %02X", offset, opcode);
        int raw_bytes = len1 + len2;
        for (int i = 0; i < raw_bytes && i < 4; i++)
            fprintf(out, " %02X", code[offset + 1 + i]);
        int pad = (4 - raw_bytes) * 3 + 4;
        if (pad < 4) pad = 4;
        fprintf(out, "%*s", pad, "");

        fprintf(out, "%-8s", info->mnemonic);

        if (len1 > 0 && len2 > 0) {
            fprintf(out, "%d,%d", (int)val1, (int)val2);
            /* LOD/STR: lex level + offset → variable name */
            if (opcode == 0xB6 || opcode == 0xB8) {  /* LOD, STR */
                if ((int)val1 == 0) {  /* lex level 0 = local */
                    const char *vname = resolve_local_name(ctx, seg_idx, proc_idx, (int)val2);
                    if (vname) fprintf(out, "       ; %s", vname);
                }
            }
            /* LDA: lex level + offset → variable address */
            if (opcode == 0xB2) {  /* LDA */
                if ((int)val1 == 0) {
                    const char *vname = resolve_local_name(ctx, seg_idx, proc_idx, (int)val2);
                    if (vname) fprintf(out, "       ; addr of %s", vname);
                }
            }
        } else if (len1 > 0) {
            if (info->p1 == P_SB) {
                /* Jump: resolve target and show label */
                int target;
                if (val1 >= 0) {
                    target = offset + 2 + (int)val1;
                } else {
                    if (jtab_pos > 0) {
                        int jtab_idx = (int)val1 / 2;
                        int lookup = jtab_pos + (jtab_idx * 2);
                        if (lookup >= 0 && lookup + 1 < (int)code_size) {
                            uint16_t joff = rd16(code + lookup);
                            target = lookup - joff;
                        } else {
                            target = offset + 2 + (int)val1;
                        }
                    } else {
                        target = offset + 2 + (int)val1;
                    }
                }
                const pcode_label_t *tlbl = pcode_find_label(ctx, seg_idx, proc_idx,
                                                               (uint16_t)(target & 0xFFFF));
                if (tlbl)
                    fprintf(out, "%s", tlbl->name);
                else
                    fprintf(out, "$%04X", target & 0xFFFF);
            } else if (info->p1 == P_RET) {
                fprintf(out, "%d", (int)val1);
                if (val1 == 0) fprintf(out, "       ; procedure return");
                else if (val1 == 1) fprintf(out, "       ; function return (word)");
                else if (val1 == 2) fprintf(out, "       ; function return (real)");
            } else {
                fprintf(out, "%d", (int)val1);

                /* LDL/STL/LLA: local variable name */
                if (opcode == 0xCA || opcode == 0xCC || opcode == 0xC6) {
                    const char *vname = resolve_local_name(ctx, seg_idx, proc_idx, (int)val1);
                    if (vname) {
                        if (opcode == 0xC6) fprintf(out, "       ; addr of %s", vname);
                        else fprintf(out, "       ; %s", vname);
                    }
                }
                /* LDO/SRO/LAO: global variable name */
                if (opcode == 0xA9 || opcode == 0xAB || opcode == 0xA5) {
                    const char *gname = resolve_global_name(ctx, (int)val1);
                    if (gname) {
                        if (opcode == 0xA5) fprintf(out, "       ; addr of %s", gname);
                        else fprintf(out, "       ; %s", gname);
                    }
                }
                /* CLP/CBP/CGP/CIP: call procedure with name (fall back to main seg) */
                if (opcode == 0xCE || opcode == 0xC2 || opcode == 0xCF || opcode == 0xAE) {
                    int target_seg = find_proc_segment(ctx, seg_idx, (int)val1);
                    const char *pname = pcode_get_proc_name(ctx, target_seg, (int)val1);
                    if (pname) fprintf(out, "       ; %s", pname);
                }
            }
        }

        /* Description comment for no-operand instructions */
        if (info->description && info->p1 == P_NONE && info->p2 == P_NONE) {
            fprintf(out, "           ; %s", info->description);
        }

        if (comment) fprintf(out, "  %s", comment);
        fprintf(out, "\n");
        return pos - offset;
    }

short_instr:
    fprintf(out, "  %04X: %02X          DB      $%02X   ; truncated\n", offset, opcode, opcode);
    return 1;
}

/** Count consecutive ASCII-range SLDC bytes starting at offset */
static int count_ascii_sldc_run(const uint8_t *code, size_t code_size, int offset, int end_pc) {
    int count = 0;
    int pc = offset;
    while (pc <= end_pc && pc < (int)code_size) {
        uint8_t byte = code[pc];
        if (byte >= 0x20 && byte <= 0x7E)
            count++;
        else
            break;
        pc++;
    }
    return count;
}

/** Emit a grouped string comment for a run of ASCII SLDCs */
static void emit_sldc_string_comment(const uint8_t *code, int offset, int run_len, FILE *out) {
    fprintf(out, "                                ; \"");
    for (int i = 0; i < run_len && i < 60; i++) {
        uint8_t ch = code[offset + i];
        if (ch == '"') fprintf(out, "\\\"");
        else fputc(ch, out);
    }
    if (run_len > 60) fprintf(out, "...");
    fprintf(out, "\"\n");
}

/** Disassemble one procedure with analysis annotations */
static int disasm_proc_analyzed(const pcode_analysis_t *ctx,
                                 int seg_idx, int proc_idx, FILE *out) {
    const pcode_segment_t *seg = &ctx->cf->segments[seg_idx];
    const pcode_proc_info_t *proc = &seg->procs[proc_idx];

    print_proc_header(ctx, seg_idx, proc_idx, out);

    if (proc->is_native) {
        size_t seg_size;
        const uint8_t *seg_data = pcode_get_segment_data(ctx->cf, seg_idx, &seg_size);
        if (!seg_data) return -1;

        int start = proc->enter_ic;
        int end = proc->exit_ic;
        if (end <= start) end = start + 64;
        if (end > (int)seg_size) end = (int)seg_size;

        fprintf(out, "; Native code ($%04X-$%04X) — use --format binary for full decode\n",
                start, end);
        for (int i = start; i < end; i += 16) {
            fprintf(out, "  %04X: ", i);
            for (int j = 0; j < 16 && i + j < end; j++)
                fprintf(out, "%02X ", seg_data[i + j]);
            fprintf(out, "\n");
        }
        return 0;
    }

    size_t seg_size;
    const uint8_t *code = pcode_get_segment_data(ctx->cf, seg_idx, &seg_size);
    if (!code) return -1;

    int jtab_pos = compute_jtab_pos(ctx->cf, seg_idx, proc_idx);

    int pc = proc->enter_ic;
    int end_pc = proc->exit_ic;
    if (pc >= (int)seg_size || end_pc > (int)seg_size) {
        fprintf(out, "; ERROR: procedure code out of bounds\n");
        return -1;
    }

    int sldc_run_remaining = 0;  /* Track when inside an announced SLDC run */

    while (pc <= end_pc && pc < (int)seg_size) {
        /* SLDC string grouping: detect runs of consecutive ASCII SLDCs
         * (0x20-0x7E) and emit a string comment before the first one.
         * Only emit at the START of a run (sldc_run_remaining == 0). */
        if (code[pc] >= 0x20 && code[pc] <= 0x7E) {
            if (sldc_run_remaining <= 0) {
                int run = count_ascii_sldc_run(code, seg_size, pc, end_pc);
                if (run >= 4) {
                    emit_sldc_string_comment(code, pc, run, out);
                    sldc_run_remaining = run;
                }
            }
            if (sldc_run_remaining > 0) sldc_run_remaining--;
        } else {
            sldc_run_remaining = 0;
        }

        int consumed = print_analyzed_instruction(ctx, seg_idx, proc_idx,
                                                    code, seg_size, pc, jtab_pos, out);
        if (consumed <= 0) {
            fprintf(out, "  %04X: %02X       DB      $%02X  ; decode error\n",
                    pc, code[pc], code[pc]);
            consumed = 1;
        }
        pc += consumed;
    }

    return 0;
}

int pcode_disasm_analyzed(const pcode_analysis_t *ctx, FILE *out) {
    if (!ctx || !out) return -1;

    fprintf(out, "; UCSD Pascal P-Code Disassembly (Analyzed)\n");
    fprintf(out, "; Generated by deasmiigs p-code analyzer (Rosetta v2 Toolchain)\n");
    fprintf(out, ";\n");

    if (ctx->cf->copyright[0])
        fprintf(out, "; %s\n", ctx->cf->copyright);

    fprintf(out, "; Segments: %d active\n", ctx->cf->active_count);
    fprintf(out, "; Analysis: %d labels, %d variables, %d xrefs, %d strings\n",
            ctx->quality.labels_generated,
            ctx->quality.typed_variables,
            ctx->quality.xrefs_resolved,
            ctx->quality.string_literals);
    fprintf(out, "\n");

    /* Global variable summary */
    if (ctx->globals.count > 0) {
        fprintf(out, "; ==================================================\n");
        fprintf(out, "; Global Variables (%d found)\n", ctx->globals.count);
        fprintf(out, "; ==================================================\n");
        for (int i = 0; i < ctx->globals.count; i++) {
            const pcode_var_t *gv = &ctx->globals.vars[i];
            const char *uname = pcode_get_var_name(ctx, -1, -1, gv->offset, true);
            const char *display = uname ? uname : gv->name;
            fprintf(out, ";   [%d] %s", gv->offset, display);
            if (gv->type != PCODE_TYPE_UNKNOWN)
                fprintf(out, ": %s", pcode_type_name(gv->type));
            fprintf(out, " (%d refs)\n", gv->access_count);
        }
        fprintf(out, "\n");
    }

    /* Segment summary */
    pcode_print_summary(ctx->cf, out);

    /* Disassemble each active segment */
    for (int s = 0; s < PCODE_MAX_SEGMENTS; s++) {
        const pcode_segment_t *seg = &ctx->cf->segments[s];
        if (!seg->active) continue;

        size_t seg_size;
        const uint8_t *seg_data = pcode_get_segment_data(ctx->cf, s, &seg_size);
        if (!seg_data) continue;

        fprintf(out, "\n; =======================================================\n");
        fprintf(out, "; Segment %d: %s (%s, %u bytes",
                s, seg->name[0] ? seg->name : "(unnamed)",
                pcode_seg_kind_name(seg->kind), (unsigned)seg_size);
        if (seg->proc_count > 0)
            fprintf(out, ", %d procedures", seg->proc_count);
        fprintf(out, ")\n");
        fprintf(out, "; =======================================================\n");

        if (seg->proc_count == 0) {
            fprintf(out, "; (no procedure dictionary)\n");
            int limit = (int)seg_size;
            if (limit > 256) limit = 256;
            fprintf(out, "; First %d bytes:\n", limit);
            for (int i = 0; i < limit; i += 16) {
                fprintf(out, ";  %04X: ", i);
                for (int j = 0; j < 16 && i + j < limit; j++)
                    fprintf(out, "%02X ", seg_data[i + j]);
                fprintf(out, "\n");
            }
            continue;
        }

        for (int p = 0; p < seg->proc_count; p++) {
            disasm_proc_analyzed(ctx, s, p, out);
        }
    }

    fprintf(out, "\n; === End of Analyzed P-Code Disassembly ===\n");
    return 0;
}

/*===========================================================================
 * Pass 8: Project File (.dproj) — Simple JSON Parser/Writer
 *
 * Minimal hand-rolled JSON for portability (no external deps).
 * Format:
 * {
 *   "project": "name",
 *   "target": "ASCII.KRN",
 *   "procedures": [
 *     {"seg": 0, "proc": 14, "name": "DrawMaze"},
 *     ...
 *   ],
 *   "variables": [
 *     {"seg": 0, "proc": 14, "offset": 3, "global": false, "name": "cursorX"},
 *     ...
 *   ],
 *   "comments": [
 *     {"seg": 0, "proc": 14, "offset": 42, "text": "Main loop entry"},
 *     ...
 *   ]
 * }
 *===========================================================================*/

/** Skip whitespace in JSON */
static const char *skip_ws(const char *p) {
    while (*p && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
    return p;
}

/** Parse a JSON string value (between quotes), return pointer after closing quote */
static const char *parse_json_string(const char *p, char *out, size_t out_size) {
    if (*p != '"') return p;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i < out_size - 1) {
        if (*p == '\\' && *(p + 1)) { p++; }
        out[i++] = *p++;
    }
    out[i] = '\0';
    /* Skip remaining characters if string was truncated */
    while (*p && *p != '"') {
        if (*p == '\\' && *(p + 1)) p++;
        p++;
    }
    if (*p == '"') p++;
    return p;
}

/** Parse a JSON integer with overflow guard */
static const char *parse_json_int(const char *p, int *out) {
    *out = 0;
    int neg = 0;
    if (*p == '-') { neg = 1; p++; }
    while (*p >= '0' && *p <= '9') {
        if (*out > 200000000) break;  /* prevent overflow */
        *out = *out * 10 + (*p - '0');
        p++;
    }
    if (neg) *out = -*out;
    return p;
}

/** Parse JSON bool ("true"/"false") */
static const char *parse_json_bool(const char *p, bool *out) {
    if (strncmp(p, "true", 4) == 0) { *out = true; return p + 4; }
    if (strncmp(p, "false", 5) == 0) { *out = false; return p + 5; }
    return p;
}

int pcode_project_load(pcode_analysis_t *ctx, const char *path) {
    if (!ctx || !path) return -1;

    FILE *fp = fopen(path, "r");
    if (!fp) return -1;

    /* Read entire file */
    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsize <= 0 || fsize > 10 * 1024 * 1024) { fclose(fp); return -1; }

    char *json = malloc(fsize + 1);
    if (!json) { fclose(fp); return -1; }
    /* Text mode: on Windows CRLF -> LF makes the read SHORTER than fsize, and
     * terminating at fsize left uninitialised bytes inside the JSON. */
    size_t got = fread(json, 1, (size_t)fsize, fp);
    json[got] = '\0';
    fclose(fp);

    if (!ctx->project) {
        ctx->project = calloc(1, sizeof(pcode_project_t));
        if (!ctx->project) { free(json); return -1; }
    }

    const char *p = json;
    p = skip_ws(p);
    if (*p != '{') { free(json); return -1; }
    p++;

    while (*p) {
        p = skip_ws(p);
        if (*p == '}') break;
        if (*p == ',') { p++; continue; }

        /* Parse key */
        char key[64] = {0};
        p = parse_json_string(p, key, sizeof(key));
        p = skip_ws(p);
        if (*p == ':') p++;
        p = skip_ws(p);

        if (strcmp(key, "project") == 0) {
            p = parse_json_string(p, ctx->project->project_name, sizeof(ctx->project->project_name));
        } else if (strcmp(key, "target") == 0) {
            p = parse_json_string(p, ctx->project->target_file, sizeof(ctx->project->target_file));
        } else if (strcmp(key, "procedures") == 0) {
            if (*p != '[') { p++; continue; }
            p++;
            while (*p && *p != ']') {
                p = skip_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p != '{') break;
                p++;

                pcode_proc_rename_t pr = {0};
                while (*p && *p != '}') {
                    p = skip_ws(p);
                    if (*p == ',') { p++; continue; }
                    char fkey[32] = {0};
                    p = parse_json_string(p, fkey, sizeof(fkey));
                    p = skip_ws(p);
                    if (*p == ':') p++;
                    p = skip_ws(p);
                    if (strcmp(fkey, "seg") == 0) p = parse_json_int(p, &pr.seg_idx);
                    else if (strcmp(fkey, "proc") == 0) p = parse_json_int(p, &pr.proc_num);
                    else if (strcmp(fkey, "name") == 0) p = parse_json_string(p, pr.name, sizeof(pr.name));
                }
                if (*p == '}') p++;
                if (ctx->project->proc_name_count < PCODE_MAX_PROC_NAMES)
                    ctx->project->proc_names[ctx->project->proc_name_count++] = pr;
            }
            if (*p == ']') p++;
        } else if (strcmp(key, "variables") == 0) {
            if (*p != '[') { p++; continue; }
            p++;
            while (*p && *p != ']') {
                p = skip_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p != '{') break;
                p++;

                pcode_var_rename_t vr = {0};
                while (*p && *p != '}') {
                    p = skip_ws(p);
                    if (*p == ',') { p++; continue; }
                    char fkey[32] = {0};
                    p = parse_json_string(p, fkey, sizeof(fkey));
                    p = skip_ws(p);
                    if (*p == ':') p++;
                    p = skip_ws(p);
                    if (strcmp(fkey, "seg") == 0) p = parse_json_int(p, &vr.seg_idx);
                    else if (strcmp(fkey, "proc") == 0) p = parse_json_int(p, &vr.proc_num);
                    else if (strcmp(fkey, "offset") == 0) p = parse_json_int(p, &vr.var_offset);
                    else if (strcmp(fkey, "global") == 0) p = parse_json_bool(p, &vr.is_global);
                    else if (strcmp(fkey, "name") == 0) p = parse_json_string(p, vr.name, sizeof(vr.name));
                }
                if (*p == '}') p++;
                if (ctx->project->var_name_count < PCODE_MAX_VARS)
                    ctx->project->var_names[ctx->project->var_name_count++] = vr;
            }
            if (*p == ']') p++;
        } else if (strcmp(key, "comments") == 0) {
            if (*p != '[') { p++; continue; }
            p++;
            while (*p && *p != ']') {
                p = skip_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p != '{') break;
                p++;

                pcode_user_comment_t uc = {0};
                int uoff = 0;
                while (*p && *p != '}') {
                    p = skip_ws(p);
                    if (*p == ',') { p++; continue; }
                    char fkey[32] = {0};
                    p = parse_json_string(p, fkey, sizeof(fkey));
                    p = skip_ws(p);
                    if (*p == ':') p++;
                    p = skip_ws(p);
                    if (strcmp(fkey, "seg") == 0) p = parse_json_int(p, &uc.seg_idx);
                    else if (strcmp(fkey, "proc") == 0) p = parse_json_int(p, &uc.proc_num);
                    else if (strcmp(fkey, "offset") == 0) { p = parse_json_int(p, &uoff); uc.offset = (uint16_t)uoff; }
                    else if (strcmp(fkey, "text") == 0) p = parse_json_string(p, uc.text, sizeof(uc.text));
                }
                if (*p == '}') p++;
                if (ctx->project->comment_count < PCODE_MAX_COMMENTS)
                    ctx->project->comments[ctx->project->comment_count++] = uc;
            }
            if (*p == ']') p++;
        } else {
            /* Skip unknown value */
            if (*p == '"') { char skip[256]; p = parse_json_string(p, skip, sizeof(skip)); }
            else if (*p == '[') { int depth = 1; p++; while (*p && depth > 0) { if (*p == '[') depth++; if (*p == ']') depth--; p++; } }
            else if (*p == '{') { int depth = 1; p++; while (*p && depth > 0) { if (*p == '{') depth++; if (*p == '}') depth--; p++; } }
            else { while (*p && *p != ',' && *p != '}') p++; }
        }
    }

    free(json);
    ctx->quality.named_procedures = ctx->project->proc_name_count;
    return 0;
}

int pcode_project_save(const pcode_analysis_t *ctx, const char *path) {
    if (!ctx || !path) return -1;

    FILE *fp = fopen(path, "w");
    if (!fp) return -1;

    const pcode_project_t *proj = ctx->project;

    fprintf(fp, "{\n");
    fprintf(fp, "  \"project\": \"%s\",\n",
            proj ? proj->project_name : "untitled");
    fprintf(fp, "  \"target\": \"%s\",\n",
            proj ? proj->target_file : "");

    /* Procedures */
    fprintf(fp, "  \"procedures\": [\n");
    int pcount = proj ? proj->proc_name_count : 0;
    for (int i = 0; i < pcount; i++) {
        fprintf(fp, "    {\"seg\": %d, \"proc\": %d, \"name\": \"%s\"}%s\n",
                proj->proc_names[i].seg_idx,
                proj->proc_names[i].proc_num,
                proj->proc_names[i].name,
                (i < pcount - 1) ? "," : "");
    }
    fprintf(fp, "  ],\n");

    /* Variables */
    fprintf(fp, "  \"variables\": [\n");
    int vcount = proj ? proj->var_name_count : 0;
    for (int i = 0; i < vcount; i++) {
        fprintf(fp, "    {\"seg\": %d, \"proc\": %d, \"offset\": %d, \"global\": %s, \"name\": \"%s\"}%s\n",
                proj->var_names[i].seg_idx,
                proj->var_names[i].proc_num,
                proj->var_names[i].var_offset,
                proj->var_names[i].is_global ? "true" : "false",
                proj->var_names[i].name,
                (i < vcount - 1) ? "," : "");
    }
    fprintf(fp, "  ],\n");

    /* Comments */
    fprintf(fp, "  \"comments\": [\n");
    int ccount = proj ? proj->comment_count : 0;
    for (int i = 0; i < ccount; i++) {
        fprintf(fp, "    {\"seg\": %d, \"proc\": %d, \"offset\": %d, \"text\": \"%s\"}%s\n",
                proj->comments[i].seg_idx,
                proj->comments[i].proc_num,
                proj->comments[i].offset,
                proj->comments[i].text,
                (i < ccount - 1) ? "," : "");
    }
    fprintf(fp, "  ]\n");
    fprintf(fp, "}\n");

    fclose(fp);
    return 0;
}

/*===========================================================================
 * Pass 9: Quality Metrics
 *===========================================================================*/

int pcode_compute_quality(pcode_analysis_t *ctx) {
    if (!ctx) return -1;

    ctx->quality.total_segments = ctx->cf->active_count;
    ctx->quality.total_procedures = 0;
    ctx->quality.total_instructions = 0;
    ctx->quality.total_bytes = 0;
    ctx->quality.native_procs = 0;

    for (int s = 0; s < PCODE_MAX_SEGMENTS; s++) {
        const pcode_segment_t *seg = &ctx->cf->segments[s];
        if (!seg->active) continue;
        ctx->quality.total_procedures += seg->proc_count;

        size_t seg_size;
        const uint8_t *code = pcode_get_segment_data(ctx->cf, s, &seg_size);
        if (!code) continue;

        ctx->quality.total_bytes += (int)seg_size;

        for (int p = 0; p < seg->proc_count; p++) {
            const pcode_proc_info_t *proc = &seg->procs[p];
            if (proc->is_native) {
                ctx->quality.native_procs++;
                continue;
            }
            /* Count instructions */
            int pc = proc->enter_ic;
            int end_pc = proc->exit_ic;
            while (pc <= end_pc && pc < (int)seg_size) {
                int isize = instruction_size(code, seg_size, pc);
                if (isize <= 0) { pc++; continue; }
                ctx->quality.total_instructions++;
                pc += isize;
            }
        }
    }

    /* Count resolved calls — calls where we can resolve a name */
    ctx->quality.resolved_calls = 0;
    for (int i = 0; i < ctx->xrefs.count; i++) {
        const pcode_xref_t *x = &ctx->xrefs.xrefs[i];
        if (x->callee_name || x->kind == PCODE_CALL_STANDARD) {
            ctx->quality.resolved_calls++;
        } else if (x->kind == PCODE_CALL_EXTERNAL) {
            /* Check if CXP target segment exists in this codefile */
            for (int t = 0; t < PCODE_MAX_SEGMENTS; t++) {
                if (ctx->cf->segments[t].active &&
                    ctx->cf->segments[t].seg_num == x->callee_seg) {
                    ctx->quality.resolved_calls++;
                    break;
                }
            }
        } else if (x->kind == PCODE_CALL_LOCAL || x->kind == PCODE_CALL_BASE ||
                   x->kind == PCODE_CALL_GLOBAL || x->kind == PCODE_CALL_INTER) {
            /* Same-segment calls are always resolvable */
            ctx->quality.resolved_calls++;
        }
    }

    /* Named procedures from project (includes auto-named) */
    if (ctx->project)
        ctx->quality.named_procedures = ctx->project->proc_name_count;

    /* Star rating (1-5) based on analysis coverage */
    int score = 0;
    if (ctx->quality.labels_generated > 0) score++;
    if (ctx->quality.typed_variables > 0) score++;
    if (ctx->quality.xrefs_resolved > 0) score++;
    if (ctx->quality.string_literals > 0) score++;
    if (ctx->quality.named_procedures > 0 &&
        ctx->quality.named_procedures >= ctx->quality.total_procedures / 2) score++;
    ctx->quality.stars = score > 5 ? 5 : score;

    /* Coverage percentage */
    int possible = ctx->quality.total_procedures * 4;
    if (possible > 0) {
        int achieved = ctx->quality.labels_generated +
                        ctx->quality.typed_variables +
                        ctx->quality.xrefs_resolved +
                        ctx->quality.string_literals;
        ctx->quality.coverage = (float)achieved / (float)possible * 100.0f;
        if (ctx->quality.coverage > 100.0f) ctx->quality.coverage = 100.0f;
    }

    return 0;
}

void pcode_print_quality(const pcode_analysis_t *ctx, FILE *out) {
    if (!ctx || !out) return;

    const pcode_quality_t *q = &ctx->quality;

    fprintf(out, "\n");
    fprintf(out, "P-Code Analysis Quality Report\n");
    fprintf(out, "==============================\n\n");

    /* Stars */
    fprintf(out, "Rating: ");
    for (int i = 0; i < q->stars; i++) fprintf(out, "*");
    for (int i = q->stars; i < 5; i++) fprintf(out, ".");
    fprintf(out, " %d/5\n\n", q->stars);

    fprintf(out, "Segments:        %d\n", q->total_segments);
    fprintf(out, "Procedures:      %d (%d native)\n", q->total_procedures, q->native_procs);
    fprintf(out, "Instructions:    %d\n", q->total_instructions);
    fprintf(out, "Code size:       %d bytes\n", q->total_bytes);
    fprintf(out, "\n");

    fprintf(out, "Labels:          %d\n", q->labels_generated);
    fprintf(out, "Typed vars:      %d\n", q->typed_variables);
    fprintf(out, "Cross-refs:      %d\n", q->xrefs_resolved);
    fprintf(out, "Strings:         %d\n", q->string_literals);
    fprintf(out, "Named procs:     %d / %d\n", q->named_procedures, q->total_procedures);
    fprintf(out, "Resolved calls:  %d / %d\n", q->resolved_calls, q->xrefs_resolved);
    fprintf(out, "\n");
    fprintf(out, "Coverage:        %.1f%%\n", q->coverage);
}
