/**
 * @file codegen.c
 * @brief Code Generator Implementation
 */

#include "codegen.h"
#include "asm_charclass.h"
#include "debug_info.h"
#include "expression.h"
#include "lib65816_util.h"
#include "mli_check.h"
#include "symscope.h"
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <stdarg.h>

/* Platform compatibility: MSVC deprecates strdup in favor of _strdup. */
#ifdef _MSC_VER
#define strdup _strdup
#endif

/* Apply an opcode's cpu_state auto-update, but (ledger ASM-86) honor the ORCA/M
 * and MPW rule that immediate width follows the
 * longa/longi DIRECTIVE, never rep/sep/xce/plp.  There is no latch: before ASM-86 the
 * width was pinned only once a directive had been seen in the pass, so code above
 * the first LONGI still tracked (ETalk NetBoot: GoComp's `sec/xce ... clc/xce` stack
 * code left X 8-bit and `ldx #$0c03` lost its high byte).  An XCE to emulation does
 * not narrow immediates either: instruction sizing reads only m_flag/x_flag
 * (lib65816_get_operand_size), and e_flag, which still updates, is read only by the
 * directive-side width queries (dir_control.c, assembler.c).  MPW and ORCA/M behave
 * the same way; emulation-mode code states LONGA/LONGI OFF.  Unconditional since
 * ledger ASM-184 (the ROSETTA_LONGA_WINS=0 auto-track was removed). */
static void codegen_cpu_state_update_pinned(codegen_t *gen, uint8_t opcode,
                                            const uint8_t *operand) {
    bool save_m = gen->cpu_state.m_flag;
    bool save_x = gen->cpu_state.x_flag;
    cpu_state_update(&gen->cpu_state, opcode, operand);
    gen->cpu_state.m_flag = save_m;
    gen->cpu_state.x_flag = save_x;
}

/*===========================================================================
 * Initialization
 *===========================================================================*/

/* ==== R3 ROSETTA_TRACE_SYM (default-OFF, READ-ONLY): reloc/EXPR chain tracer, operand-emit
 * side. Dumps the reloc record (type/segoff/shift/addend) + the final operand bytes for a
 * watched symbol; the EXPR-eval "why" half is in expressions.c. Gated stderr observers (emit
 * no bytes) -> byte_identity_floor unaffected. Duplicated per emit-TU (no new TU/header). */
static bool trace_sym_want(const char *name, uint32_t pc) {
    const char *v = getenv("ROSETTA_TRACE_SYM");
    if (!v || !v[0] || !name || !name[0]) return false;
    size_t nlen = strlen(name);
    for (const char *p = v; *p; ) {
        while (*p == ',' || *p == ' ' || *p == '\t') p++;
        if (!*p) break;
        const char *tok = p;
        while (*p && *p != ',') p++;
        const char *at = tok;
        while (at < p && *at != '@') at++;
        size_t mlen = (size_t)(at - tok);
        while (mlen && (tok[mlen-1] == ' ' || tok[mlen-1] == '\t')) mlen--;
        if (mlen != nlen || strncmp(tok, name, nlen) != 0) continue;
        if (at < p && *at == '@') {
            uint32_t want = (uint32_t)strtoul(at + 1, NULL, 16) & 0xFFFFFFu;
            uint32_t here = pc & 0xFFFFFFu;
            if (here == want || (here > want && here < want + 8u)) return true;
        } else {
            return true;
        }
    }
    return false;
}
static const char *trace_lead_sym(const char *expr, char *buf, size_t bufsz) {
    if (bufsz) buf[0] = '\0';
    if (!expr || !bufsz) return buf;
    const char *s = expr;
    while (*s == ' ' || *s == '\t') s++;
    while (*s=='^'||*s=='<'||*s=='>'||*s=='|'||*s=='!'||*s=='#') { s++; while (*s==' '||*s=='\t') s++; }
    size_t i = 0;
    while (*s && i + 1 < bufsz &&
           (asm_is_letter(*s)||(*s>='0'&&*s<='9')||
            *s=='_'||*s=='.'||*s=='@'||*s=='~'||*s==':')) {
        buf[i++] = *s++;
    }
    buf[i] = '\0';
    return buf;
}
static bool trace_seen_once(const char *key) {
    static const char *seen[1024]; static int nseen = 0;
    for (int i = 0; i < nseen; i++)
        if (seen[i] && strcmp(seen[i], key) == 0) return false;
    if (nseen < 1024) { const char *k = strdup(key ? key : "?"); if (k) seen[nseen++] = k; }
    return true;
}

void codegen_init(codegen_t *gen, symbol_table_t *symbols, omf_segment_t *out_seg) {
    if (gen) gen->fatal_errors = 0;   /* whole-run counter; see codegen_reset */
    if (!gen) return;

    memset(gen, 0, sizeof(codegen_t));
    gen->symbols = symbols;
    gen->out_seg = out_seg;
    gen->pass = 1;
    gen->cpu_target = CPU_65816;  /* Default to 65816 for IIgs */
    /* Ledger ASM-184: plain PROC-local labels (entried ones too) always get the
     * per-PROC alias, `>import+const` always carries its extern reference, the
     * relaxer always counts a forward branch's own self-shift, `tempOrg` always
     * reverts at ENDP, LONGA/LONGI alone set immediate width, and an `org X,skip`
     * guard never relocates a segment that holds a PROC label.  The env
     * switches that restored the earlier output were removed. */
    /* `_name` and `~name` end the @ scope like any non-@ label: ledger ASM-192, see assembler.c
     * (plain_label).  The ROSETTA_UNDERSCORE_ENDS_SCOPE=0 opt-out is gone. */
    gen->temporg_active = false;

    cpu_state_init(&gen->cpu_state);
    /* 65816 assembler convention: segments start in native mode
     * with 16-bit registers. e_flag=false so REP/SEP auto-tracking
     * works. m_flag=false, x_flag=false = 16-bit A and XY.
     * This matches ORCA/Merlin convention and v30 behavior. */
    gen->cpu_state.e_flag = false;
    gen->cpu_state.m_flag = false;
    gen->cpu_state.x_flag = false;

    rosetta_ext_init(&gen->rosetta_ext);
    
    gen->in_test_block = false;
    gen->test_list = NULL;
    gen->test_buffer = NULL;
    gen->test_buffer_len = 0;
    gen->test_buffer_cap = 0;
    gen->expecting_mli_cmd = false;

    /* Bug 311: Branch expansion tracking */
    gen->expanded_branch_pcs = NULL;
    gen->expanded_branch_segs = NULL;
    gen->expanded_branch_is_bra = NULL;
    gen->expanded_branch_target_names = NULL;
    gen->expanded_branch_tight = NULL;
    gen->expanded_branch_case = NULL;
    gen->expanded_branch_count = 0;
    gen->expanded_branch_cap = 0;
    gen->relax_branches = false;  /* ASM-FIX-001: off by default for safety */
    gen->emit_debug_info = false;
    gen->debug_info_file[0] = '\0';

    /* The scope-key serializer (symscope.h). */
    symscope_t *ss = (symscope_t *)calloc(1, sizeof(symscope_t));
    if (ss) {
        symscope_init(ss, symbols);
        gen->symscope = ss;
    }
}

void codegen_reset(codegen_t *gen, int pass) {
    if (!gen) return;

    gen->pc = 0;
    gen->pass = pass;
    gen->entry_epoch++;
    gen->errors = 0;
    /* NOTE: fatal_errors is deliberately NOT reset here.  codegen_reset() runs
     * once per pass, and a structural error found on pass 1 (ledger ASM-05:
     * a duplicate segment name) must survive to the end of the run -- zeroing
     * it here made the error print, the object still get written, and the tool
     * still exit 0, which is the precise failure mode the error exists to
     * prevent.  It is cleared once, in codegen_init(). */
    gen->warnings = 0;
    gen->print_nowarn = gen->print_nowarn_default;   /* ASM-245: PRINT state per walk */
    gen->func_return_kind = FUNC_RETURN_UNKNOWN;
    gen->debug_sym_file[0] = '\0';
    gen->debug_sym_format = 0;
    gen->debug_sym_external = false;
    gen->current_file = NULL;
    gen->current_line = 0;
    debug_info_reset(gen);

    cpu_state_init(&gen->cpu_state);
    gen->proc_label_seg = NULL;   /* ASM-87: per pass */
    gen->orca_datachk_off = gen->orca_codechk_off = gen->orca_dynchk_off = false;  /* ASM-220 */

    /* 65816 assembler convention: start in native 16-bit mode */
    if (gen->cpu_target == CPU_65816 || gen->cpu_target == CPU_ALL ||
        gen->cpu_target == 0) {
        gen->cpu_state.e_flag = false;
        gen->cpu_state.m_flag = false;
        gen->cpu_state.x_flag = false;
    }
    
    /* Reset test capture state on pass 2 start */
    if (pass == 2) {
        /* Clear any Pass 1 test artifacts */
        test_block_t *t = gen->test_list;
        while (t) {
            test_block_t *next = t->next;
            free(t->code);
            free(t);
            t = next;
        }
        gen->test_list = NULL;

        /* Reset Rosetta extensions on pass 2 */
        rosetta_ext_free(&gen->rosetta_ext);
        rosetta_ext_init(&gen->rosetta_ext);
    }
    
    gen->in_test_block = false;
    gen->test_buffer_len = 0;
    gen->expecting_mli_cmd = false;
    /* Reuse test_buffer capacity */

    /* Reset peephole tracking state between passes */
    gen->prev_instr_size = 0;
    gen->prev_seg_pos = 0;

    /* GSOS61-31.  STRING is a source-order mode (default ASIS).  Pass 1
     * leaves string_format at whatever the last STRING directive set, and
     * this reset used to keep that value.  Pass 2 then prefixed every lone
     * DC.B that appears before the directive is seen again.  A file whose
     * only STRING PASCAL is near the end assembled its opening strings as
     * Pascal on the emit pass. */
    gen->string_format = 0;

    /* MSB is the same kind of mode.  Pass 1 ends with the last MSB ON or MSB OFF,
     * and pass 2 emitted every DC.B string above the directive with the high
     * bit set.  ProBoot.src declares its plain strings first and says msb on
     * before the three screen messages.  Default is OFF. */
    gen->msb_on = false;
    gen->blanks_off = false;   /* ASM-120: BLANKS is a mode too; MPW's default is ON */
    gen->segattr_bank_set = false;   /* ASM-123 */
    gen->segattr_bank = 0;
}

/*===========================================================================
 * R9/R10 phase-skew set (sorted statement indices)
 *===========================================================================*/

void codegen_skew_mark(codegen_t *gen, uint32_t stmt_idx) {
    if (!gen || gen->pass != 1) return;
    /* Keep the array sorted via insertion so codegen_skew_seen can binary-search.
     * Sites are appended in increasing stmt order, so this is amortized O(1). */
    if (gen->skew_count > 0 &&
        gen->skew_stmt_idx[gen->skew_count - 1] == stmt_idx) {
        return; /* already recorded (same statement) */
    }
    if (gen->skew_count >= gen->skew_capacity) {
        int ncap = gen->skew_capacity ? gen->skew_capacity * 2 : 32;
        uint32_t *n = (uint32_t *)realloc(gen->skew_stmt_idx,
                                          (size_t)ncap * sizeof(uint32_t));
        if (!n) return; /* OOM: silently skip recording (degrade to no-detect) */
        gen->skew_stmt_idx = n;
        gen->skew_capacity = ncap;
    }
    gen->skew_stmt_idx[gen->skew_count++] = stmt_idx;
}

bool codegen_skew_seen(const codegen_t *gen, uint32_t stmt_idx) {
    if (!gen || gen->skew_count == 0 || !gen->skew_stmt_idx) return false;
    int lo = 0, hi = gen->skew_count - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        uint32_t v = gen->skew_stmt_idx[mid];
        if (v == stmt_idx) return true;
        if (v < stmt_idx) lo = mid + 1; else hi = mid - 1;
    }
    return false;
}

/*===========================================================================
 * Error Reporting
 *===========================================================================*/

void codegen_error(codegen_t *gen, int line, const char *fmt, ...) {
    if (!gen) return;

    gen->errors++;

    /* Ledger ASM-43.  Layout-settle walks are not reportable, for exactly the
     * reason `codegen_warning` below already gives for warnings: they run
     * against a symbol table that is still moving, and their diagnostics are
     * DISCARDED afterwards.  Printing them puts "Error at line 8118:
     * Instruction 'PEA' requires 65816 or later" on stderr for a line the
     * final layout never assembles -- and the GS/OS corpus report, which
     * scrapes the first `Error at line`, named that discarded diagnostic as
     * MliSrc.aii's failure reason instead of the real one 5,900 lines earlier.
     * The COUNT is still taken: `walk_ec` is what decides whether a pass-1
     * error survived the settle, so only the printing is suppressed. */
    if (gen->layout_only) return;

    /* GSOS61-41.  The line number alone does not say which include failed.
     * Tool.Records:198 arrived as `Error at line 198` from a file the
     * diagnostic never named.  The `Error at line N:` prefix stays, and the
     * current source path is appended. */
    const char *err_file = (gen->current_file && gen->current_file[0])
                           ? gen->current_file : NULL;
    if (gen->error_cb) {
        char buf[512];
        char located[640];
        va_list args;
        va_start(args, fmt);
        vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);
        if (err_file)
            snprintf(located, sizeof(located), "%s (%s)", buf, err_file);
        else
            snprintf(located, sizeof(located), "%s", buf);
        gen->error_cb(located, line, gen->error_user);
    } else {
        fprintf(stderr, "Error at line %d: ", line);
        va_list args;
        va_start(args, fmt);
        vfprintf(stderr, fmt, args);
        va_end(args);
        if (err_file)
            fprintf(stderr, " (%s)", err_file);
        fprintf(stderr, "\n");
    }
}

void codegen_warning(codegen_t *gen, int line, const char *fmt, ...) {
    if (!gen) return;

    /* Layout-settle passes are not reportable. ASM_LAYOUT_SETTLE re-runs pass 2
     * up to 64 times with layout_only set, deliberately against a symbol table
     * that is still moving, and every one of those passes emitted its warnings to
     * stderr. The result was a build reporting branch-out-of-range relaxations
     * that the FINAL layout resolves perfectly well -- noise that reads exactly
     * like a real problem. It cost a detour to disprove: five "BRA target out of
     * range" lines on a build whose emitted branches were all short.
     *
     * The warning counter is left alone so any caller tracking it still sees the
     * final pass's count; only the reporting is suppressed. */
    if (gen->layout_only) return;

    gen->warnings++;
    /* Ledger ASM-245.  MPW Asm `PRINT NOWARN`, and `-w` ("Suppress warning
     * messages (same as PRINT NOWARN)", MPW 3.0 Reference vol. 2 p. 24):
     * the warning is counted, not printed. */
    if (gen->print_nowarn) return;

    if (gen->error_cb) {
        char buf[512];
        va_list args;
        va_start(args, fmt);
        vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);
        gen->error_cb(buf, line, gen->error_user);
    } else {
        fprintf(stderr, "Warning at line %d: ", line);
        va_list args;
        va_start(args, fmt);
        vfprintf(stderr, fmt, args);
        va_end(args);
        fprintf(stderr, "\n");
    }
}

void codegen_strict_diag(codegen_t *gen, int line, int col,
                         const char *token, const char *rule, ...) {
    if (!gen) return;

    /* error_count convention: a strict-emit DIAG is a hard error so the
     * assembler exits non-zero (shared with E-INGEST's FAIL-LOUD path). The
     * dedicated strict_errors counter is reconciled into the assembler's
     * error_count after pass 2 — it is provably 0 whenever strict_emit is OFF,
     * so the OFF build is byte- AND exit-code-identical to the flag-absent
     * build. */
    gen->errors++;
    gen->strict_errors++;

    /* Render the rule (printf-style) into a buffer first so the located
     * prefix and the rule text can share the error_cb / stderr split. */
    char rule_buf[384];
    va_list args;
    va_start(args, rule);
    vsnprintf(rule_buf, sizeof(rule_buf), rule, args);
    va_end(args);

    const char *file = (gen->current_file && gen->current_file[0])
                       ? gen->current_file : "<input>";
    const char *tok = token ? token : "";

    /* Located form: file:line:col: strict-emit: [token: ]rule */
    char buf[640];
    if (col > 0 && tok[0]) {
        snprintf(buf, sizeof(buf), "%s:%d:%d: strict-emit: %s: %s",
                 file, line, col, tok, rule_buf);
    } else if (col > 0) {
        snprintf(buf, sizeof(buf), "%s:%d:%d: strict-emit: %s",
                 file, line, col, rule_buf);
    } else if (tok[0]) {
        snprintf(buf, sizeof(buf), "%s:%d: strict-emit: %s: %s",
                 file, line, tok, rule_buf);
    } else {
        snprintf(buf, sizeof(buf), "%s:%d: strict-emit: %s",
                 file, line, rule_buf);
    }

    if (gen->error_cb) {
        gen->error_cb(buf, line, gen->error_user);
    } else {
        fprintf(stderr, "%s\n", buf);
    }
}

/*===========================================================================
 * Code Emission
 *===========================================================================*/

int codegen_emit(codegen_t *gen, const uint8_t *bytes, size_t count) {
    if (!gen || !bytes || count == 0) return 0;

    /* RECORD templates describe offsets. DC fields consume template space
     * like DS fields but emit no bytes and never move the physical PC. */
    if (gen->in_record) {
        gen->record_offset += (uint32_t)count;
        return 0;
    }

    /* Only emit on pass 2 (and NOT during a layout-only settle walk: PC still
     * advances at the bottom so labels settle, but no bytes are appended). */
    /* ORCA/M DSECT declarations advance a dummy location counter but never
     * contribute bytes to the current OMF segment.  Keeping this gate here
     * makes every data-definition directive obey that rule consistently. */
    if (gen->pass == 2 && !gen->layout_only && !gen->in_dsect) {
        if (gen->emit_debug_info) {
            if (debug_info_record_line(gen, gen->current_file,
                                       (uint32_t)gen->current_line, 1,
                                       ROSETTA_DEBUG_LINE_FLAG_STMT) < 0) {
                codegen_error(gen, gen->current_line,
                              "Failed to record debug line information");
                return -1;
            }
        }

        /* Check MLI command if expected */
        if (gen->expecting_mli_cmd && count >= 1) {
            uint8_t cmd = bytes[0];
            const char *name, *warning;
            mli_status_t status = mli_check_command(cmd, &name, &warning);

            if (status == MLI_DANGEROUS || status == MLI_WARNING) {
                codegen_warning(gen, gen->current_line, "MLI command %s ($%02X): %s",
                               name, cmd, warning ? warning : "Compatibility warning");
            }
            /* --lint: the opt-in MLI->GS/OS migration lint pass.  A DANGEROUS
             * MLI call (direct ProDOS block I/O — READ_BLOCK/WRITE_BLOCK — that
             * bypasses the GS/OS FST drivers) is surfaced as a dedicated, tagged
             * lint finding so it is greppable and distinct from the soft warning
             * above.  Default OFF and additive: it emits no different bytes,
             * only an extra stderr line under --lint / ROSETTA_LINT. */
            if (gen->lint && status == MLI_DANGEROUS) {
                codegen_warning(gen, gen->current_line,
                    "[lint] MLI %s ($%02X) bypasses GS/OS FST drivers — "
                    "migrate to the GS/OS file-system calls", name, cmd);
            }
            gen->expecting_mli_cmd = false;
        } else if (gen->expecting_mli_cmd) {
            /* If we emit 0 bytes (label?), keep expecting? No, emit is for data/code. */
            /* If we emit > 1 byte, check first byte. */
        }
    
        if (gen->out_seg) {
            if (gen->ovl_back == 0)
                omf_segment_append(gen->out_seg, bytes, count);
            else
                for (size_t i = 0; i < count; i++)
                    codegen_put_byte(gen, bytes[i]);
        }

        /* Capture resource fork data if active */
        if (gen->rosetta_ext.resources.active) {
            rosetta_ext_resource_data(&gen->rosetta_ext, bytes, count);
        }
        
        /* Capture code for unit testing (Phase 2) */
        if (gen->in_test_block) {
            if (gen->test_buffer_len + count > gen->test_buffer_cap) {
                size_t new_cap = gen->test_buffer_cap ? gen->test_buffer_cap * 2 : 256;
                if (new_cap < gen->test_buffer_len + count) new_cap = gen->test_buffer_len + count + 64;
                
                uint8_t *new_buf = (uint8_t*)realloc(gen->test_buffer, new_cap);
                if (new_buf) {
                    gen->test_buffer = new_buf;
                    gen->test_buffer_cap = new_cap;
                }
            }
            
            if (gen->test_buffer && gen->test_buffer_len + count <= gen->test_buffer_cap) {
                memcpy(gen->test_buffer + gen->test_buffer_len, bytes, count);
                gen->test_buffer_len += count;
            }
        }
    }

    gen->pc += (uint32_t)count;
    return 0;
}

/* Forward declaration - defined after peephole section */
static int codegen_emit_instr(codegen_t *gen, const uint8_t *bytes, int size);

/* Bug 311: Record a branch expansion site for pass 1/2 consistency.
 * ASM-FIX-001: extra fields capture whether the site was a BRA vs a
 * conditional inversion+BRL, and the target expression text, so the
 * relaxation pass can re-resolve and decide whether to tighten. */
static void record_expansion_site(codegen_t *gen, bool is_bra,
                                   const char *target_name) {
    if (gen->expanded_branch_count >= gen->expanded_branch_cap) {
        size_t new_cap = gen->expanded_branch_cap ? gen->expanded_branch_cap * 2 : 128;
        /* Grow the seven parallel arrays defensively: realloc into temporaries,
         * commit each successful block immediately (so no gen-> pointer is ever
         * left dangling at a freed block), but only advance expanded_branch_cap
         * once ALL seven succeed.  On partial OOM the cap stays at its old value
         * — every committed array is >= old cap, so indexing remains in-bounds —
         * and we bail loudly rather than half-growing into inconsistent lengths. */
        bool grow_ok = true;
        void *tmp;
        tmp = realloc(gen->expanded_branch_pcs, new_cap * sizeof(uint32_t));
        if (tmp) gen->expanded_branch_pcs = tmp; else grow_ok = false;
        tmp = realloc(gen->expanded_branch_segs, new_cap * sizeof(uint16_t));
        if (tmp) gen->expanded_branch_segs = tmp; else grow_ok = false;
        tmp = realloc(gen->expanded_branch_is_bra, new_cap * sizeof(uint8_t));
        if (tmp) gen->expanded_branch_is_bra = tmp; else grow_ok = false;
        tmp = realloc(gen->expanded_branch_target_names, new_cap * sizeof(char*));
        if (tmp) gen->expanded_branch_target_names = tmp; else grow_ok = false;
        tmp = realloc(gen->expanded_branch_tight, new_cap * sizeof(uint8_t));
        if (tmp) gen->expanded_branch_tight = tmp; else grow_ok = false;
        tmp = realloc(gen->expanded_branch_outer_id, new_cap * sizeof(uint32_t));
        if (tmp) gen->expanded_branch_outer_id = tmp; else grow_ok = false;
        tmp = realloc(gen->expanded_branch_proc_id, new_cap * sizeof(uint32_t));
        if (tmp) gen->expanded_branch_proc_id = tmp; else grow_ok = false;
        tmp = realloc(gen->expanded_branch_case, new_cap * sizeof(uint8_t));
        if (tmp) gen->expanded_branch_case = tmp; else grow_ok = false;
        if (!grow_ok) {
            fprintf(stderr, "asmiigs: out of memory growing the branch-expansion "
                            "table (%zu entries); pass-1/pass-2 branch sizes may "
                            "diverge\n", new_cap);
            return;  /* keep old cap; committed arrays are all >= old cap */
        }
        /* Zero-init the freshly-allocated tail so unrecorded entries
         * don't appear tight or have dangling target-name pointers. */
        for (size_t k = gen->expanded_branch_cap; k < new_cap; k++) {
            gen->expanded_branch_is_bra[k] = 0;
            gen->expanded_branch_target_names[k] = NULL;
            gen->expanded_branch_tight[k] = 0;
            gen->expanded_branch_outer_id[k] = 0;
            gen->expanded_branch_proc_id[k] = 0;
            gen->expanded_branch_case[k] = 0;
        }
        gen->expanded_branch_cap = new_cap;
    }
    size_t idx = gen->expanded_branch_count;
    gen->expanded_branch_pcs[idx] = gen->pc;
    gen->expanded_branch_segs[idx] = gen->segment;
    gen->expanded_branch_outer_id[idx] = gen->outer_label_id;
    gen->expanded_branch_proc_id[idx] = gen->proc_scope_id;
    gen->expanded_branch_case[idx] = (gen->symbols && gen->symbols->case_sensitive) ? 1 : 0;
    gen->expanded_branch_is_bra[idx] = is_bra ? 1 : 0;
    /* Release any stale pointer (index reuse across passes) and copy the
     * target name so pass-2 reparsing can't invalidate it. */
    free(gen->expanded_branch_target_names[idx]);
    gen->expanded_branch_target_names[idx] =
        (target_name && target_name[0]) ? strdup(target_name) : NULL;
    gen->expanded_branch_tight[idx] = 0;
    gen->expanded_branch_count++;
}

/* Ledger ASM-95.  A recorded branch target is the operand's text, so a
 * `label+N` / `label-N` target never resolved by name and its pass-1 long form
 * was never tightened.  Split `name [+-] constant` (decimal or $hex): writes the
 * name to `base` and the signed constant to `*addend`.  Any other text is
 * returned whole with addend 0, so it resolves (or not) exactly as before. */
static const char *branch_target_split(const char *t, char *base, size_t cap,
                                       int32_t *addend) {
    *addend = 0;
    size_t n = 0;
    while (t[n] && (isalnum((unsigned char)t[n]) || t[n] == '_' || t[n] == '@' ||
                    t[n] == '.' || t[n] == '~'))
        n++;
    const char *p = t + n;
    while (*p == ' ' || *p == '\t') p++;
    if (n == 0 || n >= cap || (*p != '+' && *p != '-')) return t;
    int sign = (*p++ == '-') ? -1 : 1;
    while (*p == ' ' || *p == '\t') p++;
    int radix = 10;
    if (*p == '$') { radix = 16; p++; }
    if (!isxdigit((unsigned char)*p) || (radix == 10 && !isdigit((unsigned char)*p)))
        return t;
    char *end = NULL;
    long v = strtol(p, &end, radix);
    while (end && (*end == ' ' || *end == '\t')) end++;
    if (!end || *end || v < 0 || v > 0xFFFFFF) return t;
    memcpy(base, t, n);
    base[n] = '\0';
    *addend = sign * (int32_t)v;
    return base;
}

/* A macro-mangled `@NAME@M<digit>` branch target lives inside the same macro
 * body; such sites are not reserved or relaxed (see the pass-1 note in the
 * branch encoder). */
static bool branch_target_is_macro_local(const char *expr_text) {
    if (!expr_text) return false;
    while (*expr_text == ' ' || *expr_text == '\t') expr_text++;
    if (*expr_text != '@') return false;
    const char *rest = strstr(expr_text + 1, "@M");
    return rest && rest[2] >= '0' && rest[2] <= '9';
}

/* ASM-FIX-001 Phase 1: callback that shifts qualifying symbols. */
typedef struct {
    uint16_t segment;
    uint32_t threshold_pc;
    uint32_t max_code_pc;   /* Upper bound for "code-derived" equate classification */
    int32_t  delta;
} codegen_shift_ctx_t;

static bool codegen_shift_symbol_cb(symbol_t *sym, void *user_data) {
    codegen_shift_ctx_t *sctx = (codegen_shift_ctx_t*)user_data;
    if (!sym) return true;

    /* Position-dependent types include standard labels AND relocatable
     * equates (common `LABEL EQU *` pattern captures the current PC).
     *
     * Externals, forward references, macros, and segment-name
     * metadata are never shifted. */
    bool is_label_like =
        (sym->type == SYM_LABEL || sym->type == SYM_LOCAL ||
         sym->type == SYM_PRIVATE || sym->type == SYM_PROC ||
         sym->type == SYM_ENTRY);
    bool is_equate = (sym->type == SYM_EQUATE);
    if (!is_label_like && !is_equate) return true;
    if (sym->flags & (SYMF_IMPORTED | SYMF_FORWARD | SYMF_ABSOLUTE)) return true;

    /* Duplicate-name guard (ASM-FIX-002): a label name defined in more than one
     * segment (e.g. the GS/OS-source idiom `cont01`/`exit` reused per-PROC)
     * collapses to ONE symtab entry (symtab_define_at sets SYMF_MULTIDEF and
     * keeps the first).  Shifting that single entry for one segment's tightening
     * corrupts the value that branches in OTHER segments resolve by raw name —
     * the relaxation's symbol-shift model assumes name->segment is 1:1.  Never
     * move a MULTIDEF entry; the matching relaxation guard also refuses to
     * tighten a branch whose raw-name target is MULTIDEF, so such branches stay
     * as their (correct, scope-resolved) reserved long form. */
    if (sym->flags & SYMF_MULTIDEF) return true;

    /* Segment match: require exact match for label-like symbols.  For
     * EQUATE symbols, also accept segment == 0 (defensive — some paths
     * define `LABEL EQU *` without segment propagation and we don't
     * want to strand those in a never-shifted state).  The value-range
     * check below provides the secondary guard: code-derived equates
     * live within the emitted-code PC range, while hardware/ROM
     * constants (KBD, COUT, etc.) live outside it. */
    if (sym->segment != sctx->segment) {
        if (!(is_equate && sym->segment == 0)) return true;
    }

    if (sym->value <= sctx->threshold_pc) return true;

    /* Equate-specific guard: only shift when the value falls within
     * the emitted code PC range.  Guards against `HW EQU $C000`-style
     * hardware-constant equates that — under the user-applied segment
     * propagation — now have sym->segment set to the segment that
     * happened to be active at EQU time.  Their VALUE is still a
     * hardware address well outside any segment's emitted code, so
     * the code-PC-range filter keeps them pinned. */
    if (is_equate && sym->value > sctx->max_code_pc) return true;

    if (getenv("ASM_SHIFT_DBG"))
        fprintf(stderr, "[SHIFT] name='%s' type=%d seg=%u value=$%06X -> $%06X (tightenSeg=%u thr=$%06X delta=%d)\n",
                sym->name ? sym->name : "?", (int)sym->type, (unsigned)sym->segment,
                (unsigned)sym->value, (unsigned)((int32_t)sym->value + sctx->delta),
                (unsigned)sctx->segment, (unsigned)sctx->threshold_pc, (int)sctx->delta);

    sym->value = (uint32_t)((int32_t)sym->value + sctx->delta);
    return true;
}

/* #10b layout-settle: order-independent checksum over position-dependent symbol
 * values, to detect a layout fixpoint across settle iterations. */
static bool codegen_layout_sum_cb(symbol_t *sym, void *user_data) {
    uint32_t *acc = (uint32_t *)user_data;
    if (!sym) return true;
    bool pos_dep = (sym->type == SYM_LABEL || sym->type == SYM_LOCAL ||
                    sym->type == SYM_PRIVATE || sym->type == SYM_PROC ||
                    sym->type == SYM_ENTRY || sym->type == SYM_EQUATE);
    if (!pos_dep || (sym->flags & (SYMF_IMPORTED | SYMF_FORWARD))) return true;
    uint32_t h = 2166136261u;
    for (const char *p = sym->name; p && *p; p++) { h ^= (uint8_t)*p; h *= 16777619u; }
    *acc += (h ^ (sym->value * 2654435761u)) + sym->value;
    return true;
}

uint32_t codegen_layout_checksum(codegen_t *gen) {
    uint32_t acc = 0;
    if (gen && gen->symbols) symtab_iterate(gen->symbols, codegen_layout_sum_cb, &acc);
    return acc;
}

/* Ledger ASM-case-pass.  A branch target resolves in the case mode in force at the branch:
 * Teach's MacRez.asm branches `bne Decompress` to `decompress` (case-insensitive there) and
 * says `case on` 450 lines later, so the table is case-sensitive when relaxation runs. */
static void relax_site_case(codegen_t *gen, size_t i) {
    if (gen->expanded_branch_case)
        symtab_set_case_sensitive(gen->symbols, gen->expanded_branch_case[i] != 0);
}

static bool codegen_flattened_pc(const codegen_t *gen, uint16_t segment,
                                 uint32_t local, uint32_t *flat);

/* Ledger ASM-243.  A tightened (or backed-out) site changes its segment's
 * length, and with it the packed-order base of every later PROC that a
 * cross-PROC target is measured in (codegen_flattened_pc). */
static void relax_note_seg_delta(codegen_t *gen, uint16_t seg, int32_t delta) {
    if (seg < gen->seg_prev_cap && gen->seg_prev_len && gen->seg_prev_len[seg])
        gen->seg_prev_len[seg] = (uint32_t)((int32_t)gen->seg_prev_len[seg] + delta);
}

int codegen_relax_branches_phase1(codegen_t *gen) {
    if (!gen || !gen->symbols) return 0;
    if (!gen->relax_branches) return 0;
    if (gen->expanded_branch_count == 0) return 0;
    const bool case_at_entry = gen->symbols->case_sensitive;   /* ASM-case-pass */

    /* Compute upper bound on "code PC" from expansion sites.  Used by
     * the equate-shift guard to distinguish code-derived equates
     * (which should shift) from hardware/ROM constants like `KBD EQU
     * $C000` (which must NOT shift even if they happen to share a
     * segment with the site).  Buffer of 2KB past the last site
     * covers labels defined just past the last branch. */
    uint32_t max_pc_overall = 0;
    for (size_t i = 0; i < gen->expanded_branch_count; i++) {
        if (gen->expanded_branch_pcs[i] > max_pc_overall) {
            max_pc_overall = gen->expanded_branch_pcs[i];
        }
    }
    uint32_t max_code_pc = max_pc_overall + 0x800;

    int tightened_total = 0;

    /* Iterate to fixed point: one tightening can shift labels and bring
     * another site into range.  Bounded by expanded_branch_count iterations.
     *
     * NOTE (2026-06-25): this only tightens branches whose target resolves by
     * RAW name lookup.  The Finder's ~788 forward branches to ORCA @-local
     * labels (stored SCOPED as `_s<seg>_l<id>_@foo`) are NOT resolved here, so
     * they stay 5-byte trampolines (+3 each) = the ~2.4KB that pushes the FINDER
     * load segment over the 64K bank limit ($0201 memErr).  Tightening @-locals
     * was attempted two ways (incremental + prefix-sum compaction) — both crashed
     * PRO.FST, because the relaxation DECISION (pass-1 captured @-scope) can target
     * a different label than the pass-2 EMISSION (live @-scope).  The real fix is a
     * scope-sync between passes (or full iterative re-assembly); kept raw for corpus
     * safety.  See [[boot-disk-ownership-campaign]]. */
    const size_t max_passes = gen->expanded_branch_count + 1;
    for (size_t pass = 0; pass < max_passes; pass++) {
        int tightened_this_pass = 0;

        for (size_t i = 0; i < gen->expanded_branch_count; i++) {
            if (gen->expanded_branch_tight[i]) continue;  /* already tight */

            const char *target_text = gen->expanded_branch_target_names[i];
            if (!target_text) continue;
            relax_site_case(gen, i);
            char target_base[160];
            int32_t target_addend;
            const char *target_name = branch_target_split(
                target_text, target_base, sizeof(target_base), &target_addend);
            uint16_t seg = gen->expanded_branch_segs[i];

            /* @-local relaxation: rebuild the scoped symtab name
             * `_s<seg>_l<outer_id>_@foo` from the outer_label_id captured at the
             * branch site.  Instrumented to compare against pass-2's resolution
             * switch that turned it off was removed by ASM-184. */
            uint32_t target_val = 0;
            uint16_t target_seg = seg;   /* ASM-243 */
            bool resolved;
            if (seg > 0 && target_name[0] == '@') {
                char scoped[160];
                symscope_make_key((symscope_t *)gen->symscope, target_name,
                                  SYMSCOPE_OUTER, seg,
                                  gen->expanded_branch_outer_id[i],
                                  scoped, sizeof(scoped));
                resolved = symtab_get_value(gen->symbols, scoped, &target_val);
            } else {
                resolved = false;
                /* per-PROC plain alias: per-PROC alias FIRST — disambiguates a
                 * plain PROC-local label reused across PROCs in ONE segment (the
                 * gquit `done`/`loop` class) so the NEAREST (correct) instance is
                 * resolved; without it the per-seg key below is MULTIDEF and picks
                 * the first (far) def -> out-of-range -> a needless BRL trampoline. */
                if (seg > 0 && (asm_is_letter(target_name[0]))) {
                    char pk[160];
                    symscope_make_key((symscope_t *)gen->symscope, target_name,
                                      SYMSCOPE_OUTER, (uint16_t)seg,
                                      target_name[0] == '.'
                                          ? gen->expanded_branch_outer_id[i]
                                          : gen->expanded_branch_proc_id[i],
                                      pk, sizeof(pk));
                    resolved = symtab_get_value(gen->symbols, pk, &target_val);
                }
                /* SIG-009: a `_`/`.` target is a
                 * per-PROC ORCA local (`_1`) — resolve its per-PROC alias so
                 * `bcc _1` tightens to the NEAREST (correct) `_1`, not a foreign
                 * PROC's same-named `_1` (the per-seg MULTIDEF that left the
                 * mis-targeted BRL). Additive: a miss falls through. */
                if (!resolved && seg > 0 &&
                    (target_name[0] == '_' || target_name[0] == '.')) {
                    char lk[160];
                    symscope_make_key((symscope_t *)gen->symscope, target_name,
                                      SYMSCOPE_OUTER, (uint16_t)seg,
                                      target_name[0] == '.'
                                          ? gen->expanded_branch_outer_id[i]
                                          : gen->expanded_branch_proc_id[i],
                                      lk, sizeof(lk));
                    resolved = symtab_get_value(gen->symbols, lk, &target_val);
                }
                /* ASM-FIX-003: a PLAIN (alpha-initial) target is PROC-local —
                 * resolve the per-segment scoped name FIRST so intra-PROC plain
                 * branches tighten correctly.  The scoped symbol is unique per
                 * segment, so the shift it triggers can't poison another seg's
                 * same-named label (the cont01 class).  Falls through to the raw
                 * lookup for ENTRY/PROC names (global). */
                if (!resolved && seg > 0 &&
                    (asm_is_letter(target_name[0]))) {
                    char scoped[160];
                    symscope_make_key((symscope_t *)gen->symscope, target_name,
                                      SYMSCOPE_SEG, seg, 0, scoped, sizeof(scoped));
                    resolved = symtab_get_value(gen->symbols, scoped, &target_val);
                }
                if (!resolved) {
                    resolved = symtab_get_value(gen->symbols, target_name, &target_val);
                    /* ASM-FIX-002 band-aid (now rarely fires post-scoping): a raw
                     * MULTIDEF target is still ambiguous/shared across segments —
                     * leave it long. */
                    if (resolved) {
                        symbol_t *tsym = symtab_lookup(gen->symbols, target_name);
                        if (tsym && (tsym->flags & SYMF_MULTIDEF)) continue;
                        /* Ledger ASM-243.  A raw name may be a label of another
                         * PROC of this source (a PROC name, or an ENTRY such as
                         * PAP.aii's `beq closereq`, whose closereq is in the next
                         * PROC).  Its value is an offset in ITS segment; comparing
                         * it with this site's offset measured nothing, so a site
                         * past $7F stayed inverted+BRL whatever the real distance.
                         * Measure it in the packed order pass 2 uses. */
                        if (tsym && seg > 0 && tsym->segment != 0 && tsym->segment != seg &&
                            (tsym->flags & SYMF_DEFINED) &&
                            !(tsym->flags & (SYMF_ABSOLUTE | SYMF_IMPORTED)) &&
                            tsym->type != SYM_EXTERNAL && tsym->type != SYM_EQUATE)
                            target_seg = tsym->segment;
                    }
                }
            }
            if (!resolved) continue;
            target_val = (uint32_t)((int32_t)target_val + target_addend);
            if (target_seg != seg) {
                uint32_t flat_target, flat_site0;
                if (!codegen_flattened_pc(gen, target_seg, target_val, &flat_target) ||
                    !codegen_flattened_pc(gen, seg, 0, &flat_site0))
                    continue;
                target_val = flat_target - flat_site0;
            }

            bool is_bra = (gen->expanded_branch_is_bra &&
                           gen->expanded_branch_is_bra[i]);
            uint32_t site_pc = gen->expanded_branch_pcs[i];

            int32_t short_offset = (int32_t)target_val - (int32_t)(site_pc + 2);
            int32_t delta = is_bra ? -1 : -3;
            /* SIG-028: a FORWARD site's pass-1 over-reservation
             * (5 B Bcc / 3 B BRA) inflates its OWN downstream target by |delta|, so the
             * SETTLED short offset after tightening THIS site is short_offset+delta. Measure
             * THAT for a forward site so a +125..127 boundary branch tightens: the shift
             * below moves the target down by exactly |delta| (fits by construction) and the
             * fixpoint iteration handles multi-site interactions. */
            int32_t eff_offset = short_offset;
            if (short_offset > 127)
                eff_offset = short_offset + delta;   /* forward self-shift (delta<0) */
            if (eff_offset < -128 || eff_offset > 127) continue;

            /* BISECTION KNOB (ASM_RELAX_LIMIT=N): tighten only @-sites with index<N
             * (source order). Lets a golden/crash bisection pin the exact bad @-site
             * to diagnose whether the corpus defect is identification or wrong-target.
             * No effect when unset. */
            if (target_name[0] == '@') {
                const char *lim = getenv("ASM_RELAX_LIMIT");
                if (lim && (long)i >= atol(lim)) continue;
            }

            if (getenv("ASM_RELAX_LOCALS_DBG") && target_name[0] == '@')
                fprintf(stderr, "[RLX] i=%zu '%s' outer=%u seg=%u site=$%06X tgt=$%06X off=%d\n",
                        i, target_name, (unsigned)gen->expanded_branch_outer_id[i],
                        (unsigned)seg, (unsigned)site_pc, (unsigned)target_val, (int)short_offset);

            codegen_shift_ctx_t sctx = {
                .segment = seg,
                .threshold_pc = site_pc,
                .max_code_pc = max_code_pc,
                .delta = delta,
            };
            symtab_iterate(gen->symbols, codegen_shift_symbol_cb, &sctx);

            for (size_t j = 0; j < gen->expanded_branch_count; j++) {
                if (j == i) continue;
                if (gen->expanded_branch_segs[j] == seg &&
                    gen->expanded_branch_pcs[j] > site_pc) {
                    gen->expanded_branch_pcs[j] =
                        (uint32_t)((int32_t)gen->expanded_branch_pcs[j] + delta);
                }
            }

            relax_note_seg_delta(gen, seg, delta);   /* ASM-243 */
            gen->expanded_branch_tight[i] = 1;
            tightened_this_pass++;
            tightened_total++;
        }

        if (tightened_this_pass == 0) break;  /* fixed point reached */
    }

    /* ASM-FIX-004 (S-SCOPE forward-conditional fixpoint settle):
     *
     * The relax loop above commits a tighten using the target value resolved at
     * the MOMENT the site is visited.  For a FORWARD branch, that target lies
     * past the site, so tightening the site itself (and any upstream tighten in
     * the same pass) shifts the target DOWN — the value the decision was made
     * against is a SPECULATIVE interim, not the settled pass-2 layout.  The
     * crash oracle pinned this exactly: `[RLX] @store_it tgt=$0043 off=6` (the
     * interim 5-byte view) vs `[P2BR] @store_it val=$0040 off=3` (the settled
     * 2-byte emit).  The branch displacement that pass-2 emits is recomputed
     * from the settled value so the branch itself is correct, BUT a tighten that
     * was COMMITTED on a stale target can be one whose settled offset no longer
     * fits the short form (or, when @-scoped resolution moves between the relax
     * pass and the trampoline-promoted pass-2, resolves to a DIFFERENT label),
     * leaving the segment's downstream addresses 3 bytes out of phase.
     *
     * cc65 avoids this by relaxing to a FIXPOINT, then assigning FINAL offsets
     * from the SETTLED layout before emitting.  Mirror that here: after the
     * tighten loop reaches its fixed point (symbols are now at their settled
     * values), RE-RESOLVE each committed @-local tighten against the settled
     * symtab and VERIFY the short offset still holds.  If a site's settled
     * target no longer resolves to the same value used to commit the tighten, or
     * the settled offset is out of short range, BACK THE TIGHTEN OUT (un-tight +
     * restore the +|delta| it removed from the segment) so pass-2 emits the
     * size-stable 5-byte form and no address is left phase-skewed.  Iterate the
     * back-out to a second fixpoint (a back-out re-grows the segment and can
     * invalidate a downstream tighten the same way).
     *
     * Gated on the same scope2/tramp predicate as the @-local tighten: a raw-name
     * tighten (the DEFAULT build) is never re-examined here, so the boot golden
     * 8F4CD9894D71D06F is byte-unchanged by construction. */
    {
        bool dbg = getenv("ASM_RELAX_LOCALS_DBG") != NULL;

        for (size_t spass = 0; spass < max_passes; spass++) {
            int backed_out = 0;
            for (size_t i = 0; i < gen->expanded_branch_count; i++) {
                if (!gen->expanded_branch_tight[i]) continue;
                relax_site_case(gen, i);
                char target_base[160];
                int32_t target_addend;
                const char *target_name = gen->expanded_branch_target_names[i];
                if (target_name)
                    target_name = branch_target_split(target_name, target_base,
                                                      sizeof(target_base),
                                                      &target_addend);
                /* Only the @-scoped class is at risk: raw-name and plain
                 * PROC-local targets resolve identically in both passes and
                 * are the long-proven default-build behavior — never touch
                 * them. */
                if (!target_name || target_name[0] != '@') continue;
                uint16_t seg = gen->expanded_branch_segs[i];
                if (seg == 0) continue;

                /* Re-resolve the SETTLED target through the exact scoped key
                 * pass-2 will use for this @-ref. */
                char scoped[160];
                symscope_make_key((symscope_t *)gen->symscope, target_name,
                                  SYMSCOPE_OUTER, seg,
                                  gen->expanded_branch_outer_id[i],
                                  scoped, sizeof(scoped));
                uint32_t settled_val = 0;
                bool ok = symtab_get_value(gen->symbols, scoped, &settled_val);
                settled_val = (uint32_t)((int32_t)settled_val + target_addend);

                bool is_bra = (gen->expanded_branch_is_bra &&
                               gen->expanded_branch_is_bra[i]);
                uint32_t site_pc = gen->expanded_branch_pcs[i];
                int32_t settled_off =
                    (int32_t)settled_val - (int32_t)(site_pc + 2);

                /* Keep the tighten iff the settled target still resolves AND
                 * the settled 2-byte displacement is in range.  Otherwise the
                 * decision was made against a layout pass-2 will not
                 * reproduce — back it out. */
                if (ok && settled_off >= -128 && settled_off <= 127) continue;

                /* Back out: un-tighten and restore the bytes (re-grow the
                 * segment by +|delta|), shifting the same symbols/sites we
                 * shrank when we committed it. */
                int32_t undelta = is_bra ? +1 : +3;
                codegen_shift_ctx_t usctx = {
                    .segment = seg,
                    .threshold_pc = site_pc,
                    .max_code_pc = max_code_pc,
                    .delta = undelta,
                };
                symtab_iterate(gen->symbols, codegen_shift_symbol_cb, &usctx);
                for (size_t j = 0; j < gen->expanded_branch_count; j++) {
                    if (j == i) continue;
                    if (gen->expanded_branch_segs[j] == seg &&
                        gen->expanded_branch_pcs[j] > site_pc) {
                        gen->expanded_branch_pcs[j] =
                            (uint32_t)((int32_t)gen->expanded_branch_pcs[j] + undelta);
                    }
                }
                relax_note_seg_delta(gen, seg, undelta);   /* ASM-243 */
                gen->expanded_branch_tight[i] = 0;
                if (tightened_total > 0) tightened_total--;
                backed_out++;
                if (dbg)
                    fprintf(stderr,
                        "[RLXBACK] i=%zu '%s' seg=%u site=$%06X settled=$%06X off=%d ok=%d (un-tightened)\n",
                        i, target_name, (unsigned)seg, (unsigned)site_pc,
                        (unsigned)settled_val, (int)settled_off, (int)ok);
            }
            if (backed_out == 0) break;  /* settled fixpoint reached */
        }
    }

    symtab_set_case_sensitive(gen->symbols, case_at_entry);   /* ASM-case-pass */
    return tightened_total;
}

/* Ledger LNK-01.  OMF relocation operands and GLOBAL values are SEGMENT-RELATIVE:
 * the loader (or the linker) adds the segment's actual load address.  The
 * segment header already carries `ORG`, so an ORG'd segment that also emitted
 * ORG-absolute operands had the origin counted twice.
 *
 * The record's own OFFSET field has been segment-relative since the fix at
 * `codegen_reloc_cursor()` above; leaving VALUE ORG-absolute made the two halves
 * of a single cRELOC disagree about their coordinate space, which is how this
 * survived: `OSEG START / ORG $1000 / ofunc LDA #$01 / DC.L ofunc` emitted
 * `cRELOC off=$0003 val=$1000` -- offset segment-relative, value ORG-absolute --
 * and linking produced `off=$1003 val=$2000` for a label living at $1000.
 *
 * The convention is written down in docs/design/OMF_ADDRESS_CONVENTIONS.md.
 * Rebasing here rather than in the linker keeps a directly-loadable asmiigs
 * object correct too, which subtracting in linkiigs would not.
 *
 * tempOrg is deliberately excluded: it leaves the OMF ORG at zero and drives its
 * own logical base (see `codegen_reloc_cursor`), so there is nothing to subtract
 * and the same-segment cRELOC path is skipped for it anyway. */
static uint32_t codegen_seg_relative(const omf_segment_t *seg, uint32_t value) {
    if (!seg || seg->org == 0) return value;
    /* Ledger ASM-82: every caller passes a relocatable value in the segment's
     * ORG coordinates; a label minus a constant (Apple's Applesoft
     * `#>RESLST-$100` = $CFD0 in a $D000 segment) can fall below ORG and is
     * still this segment's address.  It used to be returned un-rebased, and
     * the link added ORG a second time.  Modular subtraction keeps the
     * negative offset; the linker's add wraps it back. */
    return value - seg->org;
}

/* Same rebase, for a reference into ANOTHER segment: the operand of an INTERSEG
 * is relative to the start of the TARGET segment, not the referring one. */
static uint32_t codegen_seg_relative_num(const codegen_t *gen, uint16_t seg_num,
                                         uint32_t value) {
    if (!gen || !gen->out_omf || seg_num == 0) return value;
    for (size_t i = 0; i < gen->out_omf->segment_count; i++) {
        if (gen->out_omf->segments[i].seg_num == seg_num)
            return codegen_seg_relative(&gen->out_omf->segments[i], value);
    }
    return value;
}

/* Ledger ASM-216.  An ORCA/M or APW object carries no relocation records:
 * Asm65816 writes every reference as an expression (FSntx EV5D -> FKeep SKEXP),
 * and ORCA Linker 2.0.3's pass 1 sends RELOC, INTERSEG, cRELOC, cINTERSEG and
 * SUPER to its invalid-record error (TermError 8).  A label of the segment
 * being written is its displacement ($87); a label of another segment is its
 * name ($83), which the linker resolves.  Apple's APW objects (European disk
 * 0788 BusyBox, UE.A) write `lda lastWindow+2` in the defining segment as
 * EXPR 2: $87 $79, $81 2, $01. */
static int codegen_orca_ref(codegen_t *gen, uint32_t offset, uint8_t size,
                            uint16_t target_seg, uint32_t value, int8_t shift,
                            const expr_result_t *x) {
    bool own = target_seg == 0 || target_seg == gen->out_seg->seg_num;
    bool base = x && x->orca_base_set && x->orca_base[0] &&
                x->orca_base_seg == (own ? gen->out_seg->seg_num : target_seg);
    int32_t addend = base ? (int32_t)(value - x->orca_base_value) : 0;
    if (own)
        return omf_segment_add_segdisp_ref(gen->out_seg, offset, size, (uint8_t)shift,
            codegen_seg_relative(gen->out_seg, base ? x->orca_base_value : value),
            addend);
    if (base)
        return omf_segment_add_extern_ref_addend(gen->out_seg, offset, size,
                                                 (uint8_t)shift, x->orca_base, addend);
    codegen_error(gen, gen->current_line,
        "ORCA/APW object: this operand addresses segment %u but is not one of its "
        "labels plus a constant, so it has no name to write in an expression "
        "record (ledger ASM-216, tool_gap)", (unsigned)target_seg);
    gen->strict_errors++;
    return -1;
}

/* Ledger ASM-220.  The expression opcode of an ORCA/APW object reference, as Asm65816 2.1.0
 * chooses it.  FSntx EV5D-EV5F, for an instruction operand of N bytes: N = 1 is $EC (ZEXPR),
 * N = 2 or 3 is $ED (BKEXPR); a $EB (EXPR) instead when the operand uses no label from outside
 * the segment (FEval sets GLOBUSE only for an external or undefined label) or its mode is
 * forced (`<`, `|`, `!`, `>`; FSntx EV2A-EV2B forces every PEA); JSL is always $F3 (LEXPR).
 * DC and the MVN/MVP bank bytes are $EB (FSntx MV3).  FKeep SKEXP then: with DATACHK OFF
 * (data-bank instructions) or CODECHK OFF (JMP JSR JSL JML PEA PEI, BANKKIND), $ED becomes
 * $EB; with DYNCHK OFF, $EB and $ED become $F3.  Apple's APW objects of BusyBox (European
 * disk 0788) agree on all 66 instruction references: 23 own-segment $EB, 37 $ED, 6 PEA $EB. */
static bool codegen_orca_code_bank(uint8_t opc) {
    switch (opc) {
    case 0x4C: case 0x6C: case 0x7C: case 0x5C: case 0xDC:   /* JMP, JML */
    case 0x20: case 0xFC: case 0x22:                         /* JSR, JSL */
    case 0xF4: case 0xD4:                                    /* PEA, PEI */
        return true;
    default:
        return false;
    }
}

void codegen_orca_expr_ops(codegen_t *gen, size_t first, const parsed_line_t *line,
                           const gen_result_t *res) {
    if (!gen || !gen->orca_object || gen->pass != 2 || !gen->out_seg || gen->layout_only)
        return;
    omf_segment_t *seg = gen->out_seg;
    bool insn = res && res->size > 0 && res->bytes[0] != 0x54 && res->bytes[0] != 0x44;
    uint8_t opc = insn ? res->bytes[0] : 0;
    bool immediate = line && (line->operand.mode == AM_IMMEDIATE ||
                              line->operand.mode == AM_IMMEDIATE_M ||
                              line->operand.mode == AM_IMMEDIATE_X);
    bool forced = opc == 0xF4 ||
                  (line && !immediate && (line->operand.force_dp || line->operand.force_abs ||
                                          line->operand.force_long));
    for (size_t i = first; i < seg->extern_ref_count; i++) {
        omf_extern_ref_t *r = &seg->extern_refs[i];
        if (r->rel_origin) continue;                 /* RELEXPR (SKREL) is its own record */
        uint8_t op = 0xEB;
        if (insn) {
            bool globuse = !(r->segdisp & 1) || r->name2[0];
            op = r->size == 1 ? 0xEC : 0xED;
            if (!globuse || forced) op = 0xEB;
            if (opc == 0x22) op = 0xF3;
            if (op == 0xED && (codegen_orca_code_bank(opc) ? gen->orca_codechk_off
                                                             : gen->orca_datachk_off))
                op = 0xEB;
        }
        if (gen->orca_dynchk_off && (op == 0xEB || op == 0xED)) op = 0xF3;
        r->expr_op = op;
        r->zexpr = 0;
    }
}

int codegen_reloc(codegen_t *gen, uint32_t offset, uint8_t size, uint32_t value,
                  int8_t shift, const expr_result_t *x) {
    if (!gen || gen->pass != 2 || !gen->out_seg || gen->layout_only) return 0;

    if (gen->orca_object)
        return codegen_orca_ref(gen, offset, size, 0, value, shift, x);
    omf_segment_add_reloc(gen->out_seg, offset, size, (uint8_t)shift,
                          codegen_seg_relative(gen->out_seg, value));   /* LNK-01 */
    return 0;
}

int codegen_reloc_interseg(codegen_t *gen, uint32_t offset, uint8_t size,
                           uint16_t target_seg_num, uint32_t target_offset,
                           int8_t shift, const expr_result_t *x) {
    if (!gen || gen->pass != 2 || !gen->out_seg || gen->layout_only) return 0;

    if (gen->orca_object)
        return codegen_orca_ref(gen, offset, size, target_seg_num, target_offset,
                                shift, x);

    if (target_seg_num != 0 && target_seg_num != gen->out_seg->seg_num) {
        omf_segment_add_interseg(gen->out_seg, offset, size, (uint8_t)shift,
                                  target_seg_num,
                                  codegen_seg_relative_num(gen, target_seg_num,
                                                           target_offset));  /* LNK-01 */
    } else {
        omf_segment_add_reloc(gen->out_seg, offset, size, (uint8_t)shift,
                              codegen_seg_relative(gen->out_seg, target_offset));
    }
    return 0;
}

void codegen_put_byte(codegen_t *gen, uint8_t value) {
    omf_segment_t *seg = gen ? gen->out_seg : NULL;
    if (!seg) return;
    if (gen->ovl_back > 0 && gen->ovl_back <= seg->data_len) {
        seg->data[seg->data_len - gen->ovl_back] = value;
        gen->ovl_back--;
        return;
    }
    gen->ovl_back = 0;
    omf_segment_append_byte(seg, value);
}

void codegen_overlay_end(codegen_t *gen) {
    if (!gen || !gen->org_ovl) return;      /* the PC is already on the mark */
    gen->pc = gen->org_hw;
    gen->org_ovl = false;
    gen->ovl_back = 0;
}

void codegen_close_overlay(codegen_t *gen) {
    if (!gen || !gen->org_ovl) return;
    if (gen->pass == 2 && !gen->layout_only && gen->pc < gen->org_hw &&
        gen->org_rewind_bytes == 0) {
        gen->org_rewind_bytes = gen->org_hw - gen->pc;
        gen->org_rewind_line = gen->org_ovl_line;
    }
    gen->org_ovl = false;
    gen->ovl_back = 0;
}

void codegen_set_pc(codegen_t *gen, uint32_t pc) {
    if (!gen) return;
    /* If the segment is empty (no data emitted yet) and ORG sets a
     * non-zero PC, treat that as the segment's load address rather
     * than as a "pad PC up from 0" instruction.  This matches APW's
     * behaviour: `PROC ORG $C700` produces a segment with org=$C700
     * and length=N (just the code), not org=0 and length=$C700+N.
     * Without this, the segment carries thousands of leading zero
     * bytes (or DS records, post-Iteration5), and crosses bank
     * boundaries during link.
     *
     * Only safe when seg->data_len == 0 — once data is emitted, the
     * org is committed and a later ORG must pad. */
    /* Ledger ASM-96.  A pass that emits no bytes (pass 1, and pass 2's
     * layout-only iterations) keeps `data_len` at 0 throughout, so every
     * ORG in a SEG looked like the empty-segment case: GQuit's
     * `org_dummy_4 proc org b0_obj_pad` (the pad at seg_b0's end) left
     * seg_b0's org at $8400, and the next iteration rebased seg_gldr's
     * `jsr moveblock` INTERSEG against it -- target $FFFFFEB7 for a label
     * at +$B7 -- before that iteration reset the org to $8200.  Without
     * bytes, an ORG is the load address only while the PC has not moved
     * off the segment's start. */
    bool seg_empty = gen->out_seg && gen->out_seg->data_len == 0 &&
                     ((gen->pass == 2 && !gen->layout_only) ||
                      gen->out_seg->org == 0 || gen->pc == gen->out_seg->org);
    if (seg_empty && pc != 0) {
        /* EMPTY-segment ORG: this is the segment's load address (HEADER org, the
         * already-working mechanism). NOT a $E1 body record. UNCHANGED in every
         * configuration. */
        gen->out_seg->org = pc;
    } else if (gen->out_seg && gen->out_seg->data_len != 0 && pc != gen->pc) {
        if (pc > gen->pc && gen->in_section && !gen->org_pad_suppress) {
            /* FORWARD ORG inside a SEG = APW/ORCA "pad to next segment" idiom.
             * GQuit seg_gldr: `org_dummy_2 proc org gldr_obj_pad` ($8200) pads
             * the loader code up from ~$8100 (GLoader_len = gldr_obj_pad -
             * gldr_obj_pstn = $1A00 = 6656). Emit REAL zero bytes (same as
             * DIR_DS) so the segment data — and its OMF LENGTH (omf.c finalize +
             * liblink both set length = data_len) — grow to the new PC, so
             * makebiniigs materialises the gap. A `,skip` org (e.g. seg_e0
             * `org e0_obj_max,skip`) sets org_pad_suppress and is
             * assertion-only: PC advances, nothing is filled. Pass-2 only,
             * matching all byte emission (codegen.c:283). */
            if (gen->pass == 2 && !gen->layout_only) {
                uint32_t gap = pc - gen->pc;
                for (uint32_t i = 0; i < gap; i++)
                    omf_segment_append_byte(gen->out_seg, 0x00);
            }
        }
        /* A backward ORG overlays the bytes already placed (ASM-44's
         * `org *-2 / ds.b 2`).  No $E1 record: its operand is a forward
         * displacement (ledger LNK-24), and ROSETTA_HONOR_ORG used to write
         * the absolute pc into it. */
    }
    gen->org_pad_suppress = false;   /* consume-once */
    gen->pc = pc;
}

void codegen_set_mode(codegen_t *gen, bool m_flag, bool x_flag) {
    if (!gen) return;
    gen->cpu_state.m_flag = m_flag;
    gen->cpu_state.x_flag = x_flag;
    gen->cpu_state.e_flag = false;  /* Native mode */
}

/* 6502 and 65C02 have no BRL ($82). An out-of-range branch on those parts has
 * to expand with JMP instead. Both are three bytes, so nothing about sizing,
 * reservation or relaxation changes -- only the opcode, and whether the
 * operand is a relative offset or an absolute address.
 *
 * Emitting BRL regardless of --cpu produced code that ran off into the weeds
 * on a 6502: $82 is undefined there. An inverted-branch/BRL pair assembled at
 * --cpu 6502 for a DOS shim came out as "bcc *+5 / 82 90 00", and executing
 * it derailed the machine into ROM. */
static bool codegen_cpu_has_brl(const codegen_t *gen) {
    if (!gen) return true;
    return gen->cpu_target != CPU_6502 && gen->cpu_target != CPU_65C02;
}


void codegen_set_cpu(codegen_t *gen, cpu_target_t target) {
    if (!gen) return;
    gen->cpu_target = target;

    /* 6502/65C02 always run in emulation mode with 8-bit registers */
    if (target == CPU_6502 || target == CPU_65C02) {
        gen->cpu_state.e_flag = true;
        gen->cpu_state.m_flag = true;
        gen->cpu_state.x_flag = true;
    }
}

bool codegen_validate_cpu(codegen_t *gen, uint8_t opcode, int line) {
    if (!gen) return false;

    /* If no target set or target is ALL, allow everything */
    if (gen->cpu_target == 0 || gen->cpu_target == CPU_ALL) {
        return true;
    }

    if (!lib65816_validate_opcode_for_cpu(opcode, gen->cpu_target)) {
        const opcode_info_t *info = lib65816_get_opcode(opcode);
        const char *cpu_name = lib65816_cpu_name(gen->cpu_target);

        /* Determine which CPU is required based on what supports the opcode */
        const char *required = "65816";
        if (lib65816_validate_opcode_for_cpu(opcode, CPU_65C02)) required = "65C02";
        else if (lib65816_validate_opcode_for_cpu(opcode, CPU_6502)) required = "6502";

        codegen_error(gen, line,
            "Instruction '%s' requires %s or later (current target: %s)",
            info->name, required, cpu_name);
        return false;
    }

    return true;
}

static bool codegen_strict_iigs_target(const codegen_t *gen) {
    return gen && gen->cpu_target == CPU_65816;
}

static unsigned codegen_cpu_rank(cpu_target_t target) {
    switch (target) {
        case CPU_6502:
            return 1;
        case CPU_65C02:
            return 2;
        case CPU_65816:
            return 3;
        case CPU_EXT32:
            return 4;
        default:
            return 0;
    }
}

static bool codegen_has_gs832_target(const codegen_t *gen) {
    return gen && (gen->cpu_target & CPU_EXT32) != 0;
}

static bool codegen_effective_e32_flag(const codegen_t *gen) {
    return codegen_has_gs832_target(gen) && gen->cpu_state.e32_flag;
}

static cpu_target_t codegen_minimum_opcode_cpu(uint8_t opcode) {
    if (lib65816_validate_opcode_for_cpu(opcode, CPU_6502)) {
        return CPU_6502;
    }
    if (lib65816_validate_opcode_for_cpu(opcode, CPU_65C02)) {
        return CPU_65C02;
    }
    if (lib65816_validate_opcode_for_cpu(opcode, CPU_65816)) {
        return CPU_65816;
    }
    if (lib65816_validate_opcode_for_cpu(opcode, CPU_EXT32)) {
        return CPU_EXT32;
    }
    return 0;
}

static cpu_target_t codegen_segment_cpu_requirement(const omf_segment_t *seg) {
    cpu_target_t target = seg ? (cpu_target_t)seg->unused : 0;

    switch (target) {
        case CPU_6502:
        case CPU_65C02:
        case CPU_65816:
        case CPU_EXT32:
            return target;
        default:
            return 0;
    }
}

static cpu_target_t codegen_instruction_cpu_requirement(const codegen_t *gen,
                                                        const uint8_t *bytes,
                                                        int size) {
    if (!bytes || size <= 0) {
        return 0;
    }

    if (gen && gen->cpu_target == CPU_EXT32) {
        return CPU_EXT32;
    }

    return codegen_minimum_opcode_cpu(bytes[0]);
}

static void codegen_mark_segment_cpu_requirement(codegen_t *gen,
                                                 const uint8_t *bytes,
                                                 int size) {
    if (!gen || !gen->out_seg) {
        return;
    }

    cpu_target_t required = codegen_instruction_cpu_requirement(gen, bytes, size);
    cpu_target_t current = codegen_segment_cpu_requirement(gen->out_seg);

    if (codegen_cpu_rank(required) > codegen_cpu_rank(current)) {
        gen->out_seg->unused = (uint16_t)required;
    }
}

static bool codegen_xce_enters_emulation(const codegen_t *gen) {
    if (!gen || gen->cpu_state.e_flag ||
        !gen->cpu_state.c_known || !gen->cpu_state.c_flag) {
        return false;
    }
    /* Apple slot-firmware idiom: PHP; SEC; XCE; PLP; RTS/RTL returns to
     * emulation inside a PHP/PLP bracket. Any LONGA/LONGI state mismatch
     * is contained — the PLP restores M/X state and no mode-sensitive
     * instructions execute between XCE and PLP. Only warn on unbracketed
     * SEC; XCE where the state leak would cause wrong-sized encoding. */
    if (gen->cpu_state.php_saved) {
        return false;
    }
    return true;
}

static int codegen_invalid_long_mode_size(const codegen_t *gen, addr_mode_t mode) {
    bool m_flag = false;
    bool x_flag = false;
    bool e32_flag = false;

    if (gen) {
        m_flag = gen->cpu_state.m_flag;
        x_flag = gen->cpu_state.x_flag;
        e32_flag = codegen_effective_e32_flag(gen);
    }

    switch (mode) {
        case AM_ABSOLUTE_LONG:
        case AM_ABSOLUTE_X_LONG:
            return 1 + lib65816_get_operand_size(mode, m_flag, x_flag, e32_flag);

        case AM_ABSOLUTE_Y_LONG:
            return 2 + lib65816_get_operand_size(mode, m_flag, x_flag, e32_flag);

        default:
            return 0;
    }
}

static int codegen_reject_iigs_long_mode(codegen_t *gen, gen_result_t *result,
                                         addr_mode_t mode, int line,
                                         const char *message) {
    if (!gen) return -1;

    if (gen->pass == 1) {
        int reserve = codegen_invalid_long_mode_size(gen, mode);
        if (reserve > 0) {
            if (result) {
                result->size = reserve;
            }
            gen->pc += (uint32_t)reserve;
            return 0;
        }
    }

    if (gen->pass == 2) {
        codegen_error(gen, line, "%s", message);
    }
    return -1;
}

/*===========================================================================
 * Label Definition
 *===========================================================================*/

/* Advance the @-local scope boundary.  Called for every non-local label
 * encountered in the source, in both passes, so the outer_label_id that
 * drives @-ref scoping matches between pass 1 (definition) and pass 2
 * (reference). */
void codegen_advance_outer_label(codegen_t *gen) {
    if (!gen) return;
    gen->outer_label_id++;
}

/* ASM-FIX-003: ENTRY-name set. Case-insensitive to match the symtab
 * (libs/lib65816 compares names with strcasecmp_portable). */
static long cg_entry_index(const codegen_t *gen, const char *name) {
    for (size_t i = 0; i < gen->entry_name_count; i++)
        if (gen->entry_names[i] &&
            strcasecmp_portable(gen->entry_names[i], name) == 0)
            return (long)i;
    return -1;
}

/* An ENTRY inside a PROC: remember (name, PROC) and arm it for this pass.  The
 * record outlives the pass; the arming does not, so a same-named label that comes
 * BEFORE the ENTRY statement in its PROC is not the one it names. */
static void cg_note_inproc_entry(codegen_t *gen, long idx) {
    /* Ledger ASM-102: a SEG shared by several PROCs is no exception.  PROCs in a
     * section still get their own proc_scope_id, and an in-PROC `entry out` there
     * names that PROC's label as it does anywhere (SCM.src out80). */
    if (!gen->in_proc) return;
    for (size_t k = 0; k < gen->entry_inproc_count; k++) {
        if (gen->entry_inproc[k].name_idx == (uint32_t)idx &&
            gen->entry_inproc[k].proc == gen->proc_scope_id) {
            gen->entry_inproc[k].armed_epoch = gen->entry_epoch;
            return;
        }
    }
    if (gen->entry_inproc_count == gen->entry_inproc_cap) {
        size_t nc = gen->entry_inproc_cap ? gen->entry_inproc_cap * 2 : 16;
        void *nn = realloc(gen->entry_inproc, nc * sizeof(*gen->entry_inproc));
        if (!nn) return;
        gen->entry_inproc = (struct entry_inproc *)nn;
        gen->entry_inproc_cap = nc;
    }
    gen->entry_inproc[gen->entry_inproc_count].name_idx = (uint32_t)idx;
    gen->entry_inproc[gen->entry_inproc_count].proc = gen->proc_scope_id;
    gen->entry_inproc[gen->entry_inproc_count].armed_epoch = gen->entry_epoch;
    gen->entry_inproc_count++;
}

void codegen_add_entry_name(codegen_t *gen, const char *name) {
    if (!gen || !name || !*name) return;
    long have = cg_entry_index(gen, name);
    if (have >= 0) {
        cg_note_inproc_entry(gen, have);
        return;
    }
    if (gen->entry_name_count == gen->entry_name_cap) {
        size_t nc = gen->entry_name_cap ? gen->entry_name_cap * 2 : 128;
        char **nn = (char**)realloc(gen->entry_names, nc * sizeof(char*));
        if (!nn) return;
        gen->entry_names = nn;
        uint32_t *ne = (uint32_t*)realloc(gen->entry_def_epoch, nc * sizeof(uint32_t));
        if (!ne) return;
        gen->entry_def_epoch = ne;
        uint32_t *np = (uint32_t*)realloc(gen->entry_def_proc, nc * sizeof(uint32_t));
        if (!np) return;
        gen->entry_def_proc = np;
        uint8_t *npv = (uint8_t*)realloc(gen->entry_provisional, nc);
        if (!npv) return;
        gen->entry_provisional = npv;
        uint8_t *nor = (uint8_t*)realloc(gen->entry_orca, nc);   /* ASM-214 */
        if (!nor) return;
        gen->entry_orca = nor;
        gen->entry_name_cap = nc;
    }
    gen->entry_def_epoch[gen->entry_name_count] = 0;
    gen->entry_def_proc[gen->entry_name_count] = 0;
    gen->entry_provisional[gen->entry_name_count] = 0;
    gen->entry_orca[gen->entry_name_count] = expr_get_orca_ops() ? 1 : 0;   /* ASM-214 */
    gen->entry_names[gen->entry_name_count++] = strdup(name);
    cg_note_inproc_entry(gen, (long)gen->entry_name_count - 1);
}

/* Ledger ASM-130.  In MPW a module's labels are its own.  A.U.G/Installer
 * Main.asm defines a plain `inControl` in one PROC (line 895) and two later
 * PROCs `Import inControl` from MainSub.asm.  The bare name was the first
 * PROC's label (its compatibility fallback; the PROC itself resolves through
 * its per-PROC alias), so the imports bound to it.  When an IMPORT inside a
 * PROC finds the bare name held by a plain, unexported PROC-local label of
 * ANOTHER PROC (this PROC has no alias of the name), the bare name becomes the
 * import again.  ENTRY and EXPORTed labels are not PROC-local and still
 * satisfy the import locally (ASM-58, ASM-72).  The reverse order is handled
 * in codegen_define_label. */
void codegen_note_module_import(codegen_t *gen, const char *name) {
    if (!gen || !name || !name[0] || !gen->in_proc || gen->segment == 0) return;
    symbol_t *raw = symtab_lookup(gen->symbols, name);
    if (!raw || raw->type != SYM_LABEL || !(raw->flags & SYMF_DEFINED) ||
        !(raw->flags & SYMF_PROC_LOCAL) ||
        (raw->flags & (SYMF_EXPORTED | SYMF_IMPORTED | SYMF_MULTIDEF)))
        return;
    char pa[160];
    const char *pk = symscope_make_key((symscope_t *)gen->symscope, name,
                                       SYMSCOPE_OUTER, (uint16_t)gen->segment,
                                       gen->proc_scope_id, pa, sizeof(pa));
    symbol_t *own = symtab_lookup(gen->symbols, pk);
    if (own && (own->flags & SYMF_DEFINED)) return;   /* this PROC's own label */
    raw->type = SYM_EXTERNAL;
    raw->value = 0;
    raw->segment = 0;
    /* An import is DEFINED (lib65816 marks every new symbol so, and the
     * resolvers read only defined names) with value 0. */
    raw->flags = (symbol_flags_t)((raw->flags & ~(SYMF_PROC_LOCAL | SYMF_WEAK |
                                                 SYMF_FORWARD)) |
                                  SYMF_DEFINED | SYMF_IMPORTED);
}

/* Ledger ASM-156.  The name a cross-segment BRL's RELEXPR is written against
 * when its operand is not itself such a name (`brl Label+4`, a decompile's
 * `brl &SEGREF(seg,off)`): the nearest EXPORT or ENTRY label at or before the
 * target in the target's segment, typically its PROC name.  Ties go to the
 * lexically first name, so the choice does not depend on hash order. */
typedef struct {
    const codegen_t *gen;
    uint32_t segment, value;
    const symbol_t *best;
} cg_anchor_find_t;

/* Ledger ASM-223.  In an ORCA/APW object every segment name is a name the linker
 * resolves, though no GLOBAL carries it (ASM-221): ORCA Linker 2.0.3 pass1
 * DefineSegment defines it, file-private for a PRIVATE segment, and ORCA/M 2.0
 * p. 332 makes a private segment's name global within its assembly.  SysLib's
 * `brl` to a PRIVATE segment of the same file was refused for want of an EXPORT. */
static bool cg_orca_segment_name(const codegen_t *gen, const symbol_t *s) {
    if (!gen || !gen->orca_object || !gen->out_omf || !s) return false;
    for (size_t i = 0; i < gen->out_omf->segment_count; i++) {
        const omf_segment_t *sg = &gen->out_omf->segments[i];
        if (sg->seg_num == s->segment && strcmp(sg->seg_name, s->name) == 0)
            return true;
    }
    return false;
}

static bool cg_anchor_visit(symbol_t *s, void *user) {
    cg_anchor_find_t *f = user;
    if (!(s->flags & SYMF_DEFINED) || s->type != SYM_LABEL ||
        (s->flags & (SYMF_ABSOLUTE | SYMF_TEMPORG)) || s->segment != f->segment ||
        s->value > f->value ||
        !((s->flags & SYMF_EXPORTED) || codegen_is_entry_name(f->gen, s->name) ||
          cg_orca_segment_name(f->gen, s)))   /* ASM-223 */
        return true;
    if (!f->best || s->value > f->best->value ||
        (s->value == f->best->value && strcmp(s->name, f->best->name) < 0))
        f->best = s;
    return true;
}

static const symbol_t *cg_branch_anchor(const codegen_t *gen, uint32_t segment,
                                        uint32_t value) {
    cg_anchor_find_t f = { gen, segment, value, NULL };
    symtab_iterate(gen->symbols, cg_anchor_visit, &f);
    return f.best;
}

bool codegen_is_entry_name(const codegen_t *gen, const char *name) {
    if (!gen || !name) return false;
    for (size_t i = 0; i < gen->entry_name_count; i++) {
        if (gen->entry_names[i] &&
            strcasecmp_portable(gen->entry_names[i], name) == 0)
            return true;
    }
    return false;
}

/* Audit 2026-10-25.  An ENTRY name is defined once per pass.  badb56f kept the name
 * in a per-file set and treated EVERY later plain label of that name as the ENTRY
 * again, so `Done` in another PROC became a second file-scope definition and the
 * assembler warned MULTIDEF (CDAMenu.asm: ENTRY DONE at 1222, Done at 1907).  The
 * first definition in a pass is the ENTRY's; a same-named label in a DIFFERENT
 * PROC is that PROC's local.  A repeat inside the same PROC stays "the ENTRY" so a
 * true duplicate is still reported. */
/* Does any PROC declare `ENTRY name` from inside itself?  If so the name is
 * bound by that in-PROC ENTRY, and the file-scope declaration is not what
 * picks the label. */
static bool cg_entry_has_inproc(const codegen_t *gen, const char *name) {
    long idx = cg_entry_index(gen, name);
    if (idx < 0) return false;
    for (size_t k = 0; k < gen->entry_inproc_count; k++)
        if (gen->entry_inproc[k].name_idx == (uint32_t)idx) return true;
    return false;
}

bool codegen_entry_label_is_first(codegen_t *gen, const char *name) {
    if (!gen || !name) return true;
    for (size_t i = 0; i < gen->entry_name_count; i++) {
        if (gen->entry_names[i] &&
            strcasecmp_portable(gen->entry_names[i], name) == 0) {
            /* X1: a name that some PROC declares with an in-PROC ENTRY is defined
             * by that PROC's next label of the name and by no other; the file-scope
             * declaration alone does not pick a label. */
            bool has_inproc = false, mine = false;
            for (size_t k = 0; k < gen->entry_inproc_count; k++) {
                if (gen->entry_inproc[k].name_idx != (uint32_t)i) continue;
                has_inproc = true;
                if (gen->entry_inproc[k].proc == gen->proc_scope_id &&
                    gen->entry_inproc[k].armed_epoch == gen->entry_epoch)
                    mine = true;
            }
            if (has_inproc && !mine) return false;
            /* ASM-102: the armed PROC's label is the ENTRY's even when another
             * PROC's label of the name came first in this pass -- in pass 1 that
             * label was read before the in-PROC ENTRY was known.  It now owns the
             * per-pass record (a repeat in this PROC is still a duplicate). */
            if (mine && gen->entry_def_epoch[i] == gen->entry_epoch &&
                gen->entry_def_proc[i] != gen->proc_scope_id) {
                gen->entry_def_proc[i] = gen->proc_scope_id;
                return true;
            }
            if (gen->entry_def_epoch[i] == gen->entry_epoch) {
                return gen->entry_def_proc[i] == gen->proc_scope_id;
            }
            gen->entry_def_epoch[i] = gen->entry_epoch;
            gen->entry_def_proc[i] = gen->proc_scope_id;
            return true;
        }
    }
    return true;
}

/* Offset of the byte gen->pc is about to emit, within the segment body.
 *
 * tempOrg leaves the OMF ORG alone and numbers labels at the temporary
 * address. A region that starts at the beginning of an org-0 segment
 * (boot code `temporg $0800`) has its patch site at pc - temporg_base.
 * Subtracting the segment ORG there records $0800-based offsets into a
 * few-hundred-byte segment.
 *
 * The same subtraction is wrong once the region sits in the middle of an
 * ORG'd SEG: `load_app PROC tempOrg $1010` inside seg_e0 (ORG $E0D000)
 * emitted `off = $1019 - $E0D000`. The physical byte is
 * save_pc + (pc - temporg_base) - segment ORG. For a region that starts
 * at the segment's origin, save_pc == org (or 0), so this is the old
 * pc - temporg_base result. */
static uint32_t codegen_reloc_cursor(const codegen_t *gen) {
    if (!gen) return 0;
    uint32_t org = gen->out_seg ? gen->out_seg->org : 0;
    if (gen->temporg_active) {
        uint32_t delta = gen->pc - gen->temporg_base;
        return (gen->temporg_save_pc + delta) - org;
    }
    return gen->pc - org;
}

void codegen_refuse_blocked_diff(codegen_t *gen, int line_number) {
    char name[64];
    char text[96];
    if (expr_take_unbalanced(text, sizeof(text)) && gen->pass == 2 && !gen->layout_only)
        codegen_error(gen, line_number,
            "`%s`: its relocatable terms neither cancel nor leave one address, "
            "and no relocation record can carry that", text);
    if (expr_take_reloc_op(text, sizeof(text)) && gen->pass == 2 && !gen->layout_only)
        codegen_error(gen, line_number,
            "`%s`: a bitwise, multiply or divide operator has a relocatable or imported address as an operand; "
            "a relocation record can only add the load address (optionally shifted), so no OMF record carries "
            "this value (ledger ASM-179; use >>8, >>16, <, > or ^ to take part of an address)", text);
    if (expr_take_orca_dot_bad(text, sizeof(text)) && gen->pass == 2 && !gen->layout_only)
        codegen_error(gen, line_number,
            "`%s`: an ORCA/APW label holds no '.' (Asm65816 SANID) and this '.' starts no "
            ".AND. .OR. .EOR. or .NOT. operator: operand syntax (ledger ASM-230)", text);
    if (expr_take_orca_logic_refused(text, sizeof(text)) && gen->pass == 2 && !gen->layout_only)
        codegen_error(gen, line_number,
            "`%s`: a relational or logical operator has a relocatable operand (or an import "
            "in a form no expression record carries); the ORCA Linker refuses a relocatable "
            "operand (exp.asm NoRelocate2, error 16) (ledger ASM-230)", text);
    if (expr_take_blocked_diff(name, sizeof(name)) && gen->pass == 2 && !gen->layout_only)
        codegen_error(gen, line_number,
            "a difference uses %s, a label of another segment that is not global: "
            "only the linker knows the distance, and it cannot see %s "
            "(EXPORT or ENTRY it)", name, name);
}

int codegen_add_extern_expr(codegen_t *gen, uint32_t offset, uint8_t size,
                            uint8_t shift, const expr_result_t *r) {
    if (!gen || !gen->out_seg || !r) return -1;
    if (r->orca_postfix_len && gen->orca_object) {   /* ASM-229 */
        expr_consume_orca_postfix(r->orca_postfix_text);
        return omf_segment_add_extern_postfix(gen->out_seg, offset, size, shift,
                                              r->external_name, r->orca_postfix,
                                              r->orca_postfix_len);
    }
    if (!r->link_diff)
        return omf_segment_add_extern_ref_addend(gen->out_seg, offset, size, shift,
                                                 r->external_name, r->value);
    /* Ledger ASM-71: both ends of the difference reach the linker.  A label
     * of this segment is written as its displacement from the segment start. */
    return omf_segment_add_diff_ref(gen->out_seg, offset, size, shift,
        r->diff_name[0][0] ? r->diff_name[0] : NULL,
        codegen_seg_relative(gen->out_seg, r->diff_value[0]),
        r->diff_name[1][0] ? r->diff_name[1] : NULL,
        codegen_seg_relative(gen->out_seg, r->diff_value[1]),
        r->diff_addend);
}

uint32_t codegen_reloc_site(const codegen_t *gen) {
    return codegen_reloc_cursor(gen);
}

/* The complete length of the segment being closed, as this walk saw it.  Pass 1
 * only advances the PC (data_len stays 0); pass 2 also fills data_len; both give
 * the same size. */
void codegen_note_segment_walk_len(codegen_t *gen) {
    if (!gen || !gen->out_seg || gen->out_seg->seg_num == 0) return;
    const omf_segment_t *seg = gen->out_seg;
    size_t len = seg->data_len;
    if (len == 0 && gen->pc > seg->org) len = gen->pc - seg->org;
    if (seg->seg_num >= gen->seg_prev_cap) {
        size_t nc = gen->seg_prev_cap ? gen->seg_prev_cap : 64;
        while (nc <= seg->seg_num) nc *= 2;
        uint32_t *nn = (uint32_t *)realloc(gen->seg_prev_len, nc * sizeof(uint32_t));
        if (!nn) return;
        memset(nn + gen->seg_prev_cap, 0, (nc - gen->seg_prev_cap) * sizeof(uint32_t));
        gen->seg_prev_len = nn;
        gen->seg_prev_cap = nc;
    }
    gen->seg_prev_len[seg->seg_num] = (uint32_t)len;
}

/* ORCA PROC modules in one source are packed in OMF order. A short branch may
 * target an ENTRY in the immediately preceding PROC (ProDOS dealloc_block ->
 * alloc_block::bitmap_corrupt). Compute both logical addresses in that packed
 * coordinate space; comparing their per-PROC offsets directly mis-targets a
 * same-numbered local address. */
static bool codegen_flattened_pc(const codegen_t *gen, uint16_t segment,
                                 uint32_t local, uint32_t *flat) {
    if (!gen || !gen->out_omf || !flat || segment == 0) return false;
    uint32_t base = 0;
    for (size_t i = 0; i < gen->out_omf->segment_count; i++) {
        const omf_segment_t *seg = &gen->out_omf->segments[i];
        if (seg->seg_num == segment) {
            *flat = base + local;
            return true;
        }
        /* A segment's place in the packed order is its COMPLETE length.  data_len
         * is that only for a segment this pass has finished: pass 1 never fills
         * it, the PROC being filled is partial, and a later PROC is still empty
         * (or stale).  The length recorded when a walk closed the segment is the
         * complete one: this walk's for a finished PROC, the previous walk's for
         * the rest. */
        size_t len = seg->data_len;
        if (seg->seg_num < gen->seg_prev_cap && gen->seg_prev_len[seg->seg_num])
            len = gen->seg_prev_len[seg->seg_num];
        base += (uint32_t)len;
    }
    return false;
}

/* Ledger ASM-55: the pending ENTRY/EXPORT list compared names with
 * `strcasecmp_portable` unconditionally, in BOTH directions -- the add-side
 * duplicate check and the take-side match.  Under `-c` (or `CASE ON`), where
 * the symbol table itself distinguishes them, that silently lost one of every
 * pair of exports differing only in case:
 *
 *     EXPORT Val_X / EXPORT Val_x   ->   add("Val_x") scored as a duplicate
 *                                        and never stored, so defining `Val_x`
 *                                        found nothing to take and the symbol
 *                                        was written out unexported.
 *
 * One GEQU where the source asked for two, with exit 0.  ORCA's own C library
 * needs exactly this pair shape (`_Exit`/`_exit`, `~Format_X`/`~Format_x`), so
 * an assembler that cannot emit it makes linkiigs's --case-sensitive (LNK-13)
 * unusable on anything Rosetta assembles.
 *
 * The list must follow whatever policy the symbol table is under, so that a
 * name is one name in both places. */
static int cg_export_name_cmp(const codegen_t *gen, const char *a,
                              const char *b) {
    if (gen && gen->symbols && gen->symbols->case_sensitive)
        return strcmp(a, b);
    return strcasecmp_portable(a, b);
}

bool codegen_add_pending_export(codegen_t *gen, const char *name) {
    if (!gen || !name || !name[0]) return false;
    for (size_t i = 0; i < gen->pending_export_count; i++)
        if (cg_export_name_cmp(gen, gen->pending_exports[i], name) == 0 &&
            gen->pending_export_segments[i] == (uint16_t)gen->segment &&
            gen->pending_export_proc_ids[i] == gen->proc_scope_id)
            return true;
    if (gen->pending_export_count >= 1024) {
        codegen_error(gen, gen->current_line,
                      "Too many pending ENTRY/EXPORT declarations (limit 1024)");
        gen->strict_errors++;
        return false;
    }
    safe_strcpy(gen->pending_exports[gen->pending_export_count], name,
                sizeof(gen->pending_exports[0]));
    gen->pending_export_segments[gen->pending_export_count] =
        (uint16_t)gen->segment;
    gen->pending_export_proc_ids[gen->pending_export_count] =
        gen->proc_scope_id;
    gen->pending_export_count++;
    return true;
}

bool codegen_take_pending_export(codegen_t *gen, const char *name) {
    if (!gen || !name) return false;
    for (size_t i = 0; i < gen->pending_export_count; i++) {
        if (cg_export_name_cmp(gen, gen->pending_exports[i], name) != 0) continue;
        /* ENTRY is scoped to its declaring module/PROC. This prevents a
         * forward export list from globalizing an earlier same-spelled private
         * label in another PROC (ProDOS.FST load_index class). */
        if (gen->pending_export_segments[i] != (uint16_t)gen->segment ||
            gen->pending_export_proc_ids[i] != gen->proc_scope_id)
            continue;
        gen->pending_export_count--;
        if (i != gen->pending_export_count) {
            memcpy(gen->pending_exports[i],
                   gen->pending_exports[gen->pending_export_count],
                   sizeof(gen->pending_exports[i]));
            gen->pending_export_segments[i] =
                gen->pending_export_segments[gen->pending_export_count];
            gen->pending_export_proc_ids[i] =
                gen->pending_export_proc_ids[gen->pending_export_count];
        }
        gen->pending_exports[gen->pending_export_count][0] = '\0';
        return true;
    }
    return false;
}

void codegen_proc_takes_entry_name(codegen_t *gen, const char *name) {
    /* Ledger ASM-100.  A PROC of an ENTRY name defines the name, so in this pass
     * (epoch) no LATER plain label of the name in another PROC is "the ENTRY's
     * label" (codegen_entry_label_is_first); it is that PROC's local.  The PROC
     * line never reaches codegen_define_label, so the per-pass record was never
     * made: ProDOS.FST's `EXPORT get_time / get_time PROC` was followed by
     * fst_specific's private `get_time` label, which then counted as the ENTRY's
     * label, collided (MULTIDEF), and repointed the symbol into fst_specific --
     * pack_time's `jsr get_time` went to fst_specific+$40.  Runs in every pass,
     * before the pass-1-only takeover below; an earlier label's record stands. */
    if (gen && name && gen->entry_def_epoch && gen->entry_def_proc) {
        long di = cg_entry_index(gen, name);
        if (di >= 0 && gen->entry_def_epoch[di] != gen->entry_epoch) {
            gen->entry_def_epoch[di] = gen->entry_epoch;
            gen->entry_def_proc[di] = gen->proc_scope_id;
        }
    }
    /* Ledger ASM-101.  A PROC's name is a public definition.  In a SEG shared by
     * several PROCs, an earlier PROC's private label of the same name holds the raw
     * name only as the in-section compatibility fallback (its own PROC binds it
     * through its per-PROC alias); it is weak against the PROC, which replaces it.
     * Installer Main.asm: StandardProgram's local `inControl` subroutine took the
     * raw name, then `inControl Proc` collided (MULTIDEF, frozen at the label's
     * pass-1 value), so CustomProgram's and KeyDown's `Import inControl` references
     * (a task-table `dc.w`, a `bne`) went to $04D9 -- neither routine.  Pass 1 only,
     * like the provisional takeover below. */
    if (gen && name && gen->pass == 1 && !gen->layout_only) {
        symbol_t *rx = symtab_lookup(gen->symbols, name);
        if (rx && rx->type == SYM_LABEL && (rx->flags & SYMF_DEFINED) &&
            (rx->flags & SYMF_PROC_LOCAL) &&
            !(rx->flags & (SYMF_IMPORTED | SYMF_EXPORTED | SYMF_MULTIDEF)))
            rx->flags |= SYMF_WEAK;
    }
    /* Source order decides: only a provisional label defined BEFORE this PROC (pass 1,
     * which defines labels in file order) is taken over.  A later pass re-reads the
     * PROC line after a LATER same-named label set the flag; that label is not earlier. */
    if (!gen || !name || !gen->entry_provisional || gen->pass != 1 || gen->layout_only) return;
    long pi = cg_entry_index(gen, name);
    if (pi < 0 || gen->entry_provisional[pi] != 1) return;
    /* The earlier private label in another PROC was never the entry: the real
     * definition replaces it silently, as a weak definition is. */
    symbol_t *prov = symtab_lookup(gen->symbols, name);
    if (prov && (prov->flags & SYMF_DEFINED)) prov->flags |= SYMF_WEAK;
    gen->entry_provisional[pi] = 2;   /* taken over by the PROC */
}

/* Ledger ASM-138.  Is `name` on this PROC's pending EXPORT list?  Does not
 * take it (codegen_take_pending_export does, when the label is defined). */
static bool cg_has_pending_export(const codegen_t *gen, const char *name) {
    for (size_t i = 0; i < gen->pending_export_count; i++)
        if (cg_export_name_cmp(gen, gen->pending_exports[i], name) == 0 &&
            gen->pending_export_segments[i] == (uint16_t)gen->segment &&
            gen->pending_export_proc_ids[i] == gen->proc_scope_id)
            return true;
    return false;
}

int codegen_define_label(codegen_t *gen, const char *name, bool is_local) {
    if (!gen || !name || !gen->symbols) return -1;

    /* Ledger ASM-108.  A name declared by ENTRY is a file-scope entry whatever
     * its first character: `_` is an ordinary letter in MPW and ORCA (Forml.asm:120).
     * menumgr.asm: `ENTRY _320_mask` in staticRAM, `lda #_320_mask` in get_apple.
     * Other `_` labels (`_loop`, `_1`) stay PROC-local. */
    /* ASM-138: so is one this PROC EXPORTs (Finder Main.aii:
     * `EXPORT _VolumeChange` / `_VolumeChange NAME`, called from a later PROC). */
    bool entry_underscore = is_local && (name[0] == '_' || name[0] == '~') &&
                            (codegen_is_entry_name(gen, name) || cg_has_pending_export(gen, name));
    if (entry_underscore) is_local = false;

    /* Flush peephole window - patterns must not span labels */
    if (gen->peephole_enabled) {
        peephole_flush();
        gen->prev_instr_size = 0;
    }

    /* A label is a branch target: incoming M/X mode state is unknown,
     * so drop any pending SEP/REP pairing to avoid false --warn-mode
     * diagnostics for patterns like "sep #$20 / label: / sep #$20". */
    gen->prev_opcode = 0;

    /* The @-label scope counter is incremented by codegen_advance_outer_label
     * at parse time (before codegen_define_label is called) so that both
     * pass 1 and pass 2 see the same outer_label_id at each line — pass 2
     * skips the actual symtab_define call since labels are already defined,
     * but we still need the per-pass counter to match for @-ref lookups. */

    /* Scope local labels per segment + outer-label context to prevent
     * cross-segment and cross-subroutine conflicts. ORCA/M and MPW scope
     * local labels to their enclosing non-local label; PROC alone isn't
     * granular enough for tightly nested sub-routines.
     *
     * Underscore-prefixed labels (_loop, _done — common in rt.s) and
     * dot-prefixed labels scope per-segment.  This prevents collisions
     * like the one observed in stdlib/runtime/rt.s where multiple PROCs
     * each define `_loop` and asmiigs resolved BNE _loop to the FIRST
     * occurrence (cross-PROC), branching to the wrong absolute address
     * by the size-difference of the procs.  @-prefixed labels scope
     * per outer-label (finer-grained for tightly nested sub-routines).
     *
     * Exception: the default ~MAIN segment holds file-scope data emitted
     * before any explicit PROC/SEG (e.g., libcg's _S0/_S1 string constants).
     * These are referenced cross-segment from user PROCs, so they must
     * stay unscoped. */
    bool is_default_seg = (gen->out_seg &&
                           strcmp(gen->out_seg->seg_name, "~MAIN") == 0);
    char scoped_name[128];
    /* Scope PLAIN (non-@/_/.) code labels per segment.  A bare label is
     * PROC-local.  An ENTRY name stays unscoped so another segment of this
     * assembly can call it, and it is not an OMF GLOBAL (GSOS61-39).  EXPORT
     * and GLOBAL are the pending-export list and stay public.  The ~MAIN
     * segment holds file-scope data.  A SECTION block shares one segment
     * across PROCs, so those labels stay unscoped too. */
    bool is_plain = (!is_local &&
                     (asm_is_letter(name[0]) || entry_underscore));
    bool scope_local = is_local &&
        (name[0] == '.' || name[0] == '@' || name[0] == '_');
    bool file_entry = is_plain && codegen_is_entry_name(gen, name) &&
                      codegen_entry_label_is_first(gen, name);
    /* A file-scope ENTRY (no in-PROC ENTRY of the name) is a declaration.  The
     * first label of the name is its provisional definition, WEAK: a PROC (or
     * other real definition) of the same name that follows replaces it, because a
     * PROC name is a public definition of its own and the private label in an
     * earlier PROC was never the entry (X3 entry_shadow repro).  When nothing
     * follows, it stays the definition, as before. */
    bool weak_file_entry = file_entry && !cg_entry_has_inproc(gen, name);
    const char *name_raw_for_entry = name;     /* `name` is re-pointed at the scoped key below */
    bool explicit_export = is_plain && codegen_take_pending_export(gen, name);
    bool scope_plain = is_plain && gen->in_proc &&
                       !gen->in_section && !explicit_export && !file_entry;
    {
        const char *scope_dbg = getenv("ASM_SCOPE_DBG");
        if (scope_dbg && *scope_dbg && is_plain &&
            strcasecmp_portable(scope_dbg, name) == 0) {
            fprintf(stderr,
                    "[SCOPE-DEF] %s:%d name=%s seg=%u proc=%u in_proc=%d "
                    "in_section=%d default=%d explicit_export=%d scope_plain=%d\n",
                    gen->current_file ? gen->current_file : "?", gen->current_line,
                    name, (unsigned)gen->segment, (unsigned)gen->proc_scope_id,
                    gen->in_proc ? 1 : 0, gen->in_section ? 1 : 0,
                    is_default_seg ? 1 : 0, explicit_export ? 1 : 0,
                    scope_plain ? 1 : 0);
        }
    }
    /* per-PROC plain alias: capture the RAW base name + this PROC's id BEFORE
     * `name` is reassigned to the per-seg scoped key below, so we can additively
     * define a per-PROC alias `_s<seg>_l<oid>_name` (relaxer resolves it first to
     * disambiguate reused intra-seg PROC-local labels -> tightens in-range branches
     * ORCA keeps short; the per-seg/global primary is untouched). */
    const char *plain_alias_base =
        (gen->in_proc && is_plain &&
         gen->segment > 0 && (!is_default_seg || gen->in_proc)) ? name : NULL;
    uint32_t plain_alias_oid = gen->proc_scope_id;
    /* SIG-009: `_` and `.` ORCA locals are scoped
     * to the enclosing PROC. Generated sources reuse both `_1` and `.nobug`
     * across procedures in the same segment. */
    const char *local_alias_base =
        (gen->in_proc && is_local &&
         (name[0] == '_' || name[0] == '.') &&
         gen->segment > 0 && (!is_default_seg || gen->in_proc)) ? name : NULL;
    uint32_t local_alias_oid = (name[0] == '.')
                             ? gen->outer_label_id : gen->proc_scope_id;
    /* An `@` local is scoped to its enclosing outer label wherever it is
     * defined.  The "~MAIN stays unscoped" exception above is about PLAIN and
     * `_`/`.` labels that other segments reference; nothing can reference an
     * `@` name from outside its outer-label scope, so file-scope (flat) code is
     * scoped like a PROC. */
    bool at_local = scope_local && name[0] == '@';
    if (gen->segment > 0 &&
        (at_local || ((!is_default_seg || gen->in_proc) &&
                      (scope_local || scope_plain)))) {
        /* symscope_make_key() builds the `_s<seg>_l<id>_` / `_s<seg>_` key. */
        symscope_t *ss = (symscope_t *)gen->symscope;
        symscope_class_t cls = (name[0] == '@') ? SYMSCOPE_OUTER : SYMSCOPE_SEG;
        uint32_t oid = (name[0] == '@') ? gen->outer_label_id : 0;
        name = symscope_make_key(ss, name, cls, (uint16_t)gen->segment, oid,
                                 scoped_name, sizeof(scoped_name));
    }

    uint32_t label_pc = codegen_logical_pc(gen);
    if (getenv("ASM_SETTLE_DBG") && gen->pass == 2 &&
        label_pc >= 0x6800 && label_pc < 0x7380)
        fprintf(stderr, "[DEF%s] %-28s $%06X\n",
                gen->layout_only ? "L" : "2", name, (unsigned)label_pc);
    if (gen->layout_only) {
        /* Layout-settle walk: do NOT re-define (would MULTIDEF) — UPDATE an
         * existing position-dependent, non-MULTIDEF symbol to its settled PC so
         * the next iteration's branch sizing sees the true layout. MULTIDEF stays
         * at first-def (pass 2 resolves it by first-def too, the gquit class). */
        symbol_t *ex = symtab_lookup(gen->symbols, name);
        /* A provisional ENTRY label that a PROC has since replaced no longer owns
         * the name; this walk must not move the PROC's symbol to the label. */
        if (ex && weak_file_entry) {
            long pi = cg_entry_index(gen, name_raw_for_entry);
            if (pi >= 0 && gen->entry_provisional && gen->entry_provisional[pi] == 2) ex = NULL;
        }
        /* Ledger ASM-101.  In a shared SEG a PROC-local plain label holds the raw
         * name only as a fallback; once another definition owns it (a PROC, an
         * ENTRY's or an EXPORTed label of the name took it over), this label must
         * not move it.  Otherwise, until the owner's line re-settles it later in
         * the walk, every reference in between is sized against this label's
         * address: Installer KeyDown's `bne inControl` was sized long against
         * StandardProgram's local subroutine, then emitted short against
         * `inControl Proc`, and the layout slipped 3 bytes.  The owner is told
         * apart by its definition site. */
        if (ex && plain_alias_base && gen->in_section && !explicit_export &&
            !file_entry &&
            (ex->line != (uint32_t)gen->current_line ||
             !ex->file || !gen->current_file ||
             strcmp(ex->file, gen->current_file) != 0))
            ex = NULL;
        if (ex) {
            bool pos_dep = (ex->type == SYM_LABEL || ex->type == SYM_LOCAL ||
                            ex->type == SYM_PRIVATE || ex->type == SYM_PROC ||
                            ex->type == SYM_ENTRY);
            if (pos_dep && !(ex->flags & (SYMF_MULTIDEF | SYMF_IMPORTED |
                                          SYMF_FORWARD | SYMF_ABSOLUTE))) {
                ex->value = label_pc;
                ex->segment = gen->segment;
            }
        }
        if (plain_alias_base) {   /* settle the per-PROC plain alias too */
            char pa[160];
            const char *pk = symscope_make_key((symscope_t *)gen->symscope,
                                plain_alias_base, SYMSCOPE_OUTER,
                                (uint16_t)gen->segment, plain_alias_oid,
                                pa, sizeof(pa));
            symbol_t *pex = symtab_lookup(gen->symbols, pk);
            if (pex && (pex->type == SYM_LABEL || pex->type == SYM_LOCAL) &&
                !(pex->flags & (SYMF_MULTIDEF | SYMF_IMPORTED |
                                SYMF_FORWARD | SYMF_ABSOLUTE))) {
                pex->value = label_pc;
                pex->segment = gen->segment;
            }
        }
        if (local_alias_base) {   /* settle the per-PROC `_`-local alias too (SIG-009) */
            char la[160];
            const char *lk = symscope_make_key((symscope_t *)gen->symscope,
                                local_alias_base, SYMSCOPE_OUTER,
                                (uint16_t)gen->segment, local_alias_oid,
                                la, sizeof(la));
            symbol_t *lex = symtab_lookup(gen->symbols, lk);
            if (lex && (lex->type == SYM_LABEL || lex->type == SYM_LOCAL) &&
                !(lex->flags & (SYMF_MULTIDEF | SYMF_IMPORTED |
                                SYMF_FORWARD | SYMF_ABSOLUTE))) {
                lex->value = label_pc;
                lex->segment = gen->segment;
            }
        }
        return 0;
    }
    /* An ordinary label binds once during discovery. Two INCLUDEs may
     * even supply the same file and line in that pass, which the generic
     * symbol table treats as a later layout update. The per-PROC alias is
     * authoritative: a raw fallback can belong to a different procedure. */
    if (gen->strict_symbols && gen->pass == 1 && is_plain &&
        !gen->in_dsect && !gen->in_record && !gen->in_data_record) {
        char key[160];
        const char *binding = plain_alias_base ?
            symscope_make_key((symscope_t *)gen->symscope, plain_alias_base,
                              SYMSCOPE_OUTER, (uint16_t)gen->segment,
                              plain_alias_oid, key, sizeof(key)) : name;
        symbol_t *prior = symtab_lookup(gen->symbols, binding);
        if (prior && prior->type == SYM_LABEL && (prior->flags & SYMF_DEFINED) &&
            !(prior->flags & (SYMF_WEAK | SYMF_FORWARD | SYMF_IMPORTED))) {
            gen->fatal_errors++;
            codegen_error(gen, gen->current_line,
                          "Duplicate label '%s', first defined at %s:%u (--strict-symbols)",
                          name_raw_for_entry, prior->file ? prior->file : "?",
                          (unsigned)prior->line);
            return 0;
        }
    }
    if (gen->pass == 2 && getenv("ASM_RELAX_LOCALS_DBG")) {
        uint32_t prev = 0;
        if (symtab_get_value(gen->symbols, name, &prev) && prev != label_pc)
            fprintf(stderr, "[LBLDIV] '%s' relaxed=$%06X actualPC=$%06X diff=%d\n",
                    name, (unsigned)prev, (unsigned)label_pc, (int)label_pc - (int)prev);
    }
    symbol_t *sym;
    /* DSECT members are absolute offsets, not relocatable code labels.  Mark
     * them explicitly so lib65816 can apply ORCA's narrowly-scoped overlay
     * rule when a specialized layout replaces an earlier generic EQUATE. */
    symbol_type_t def_type = gen->in_dsect ? SYM_EQUATE :
                             (is_local ? SYM_LOCAL : SYM_LABEL);
    symbol_flags_t def_flags = gen->in_dsect ?
        (SYMF_ABSOLUTE | SYMF_DSECT) :
        (gen->in_data_record ? SYMF_DATA : SYMF_NONE);
    if (gen->in_proc && is_plain && !explicit_export && !file_entry)
        def_flags = (symbol_flags_t)(def_flags | SYMF_PROC_LOCAL);
    if (explicit_export)
        def_flags = (symbol_flags_t)(def_flags | SYMF_EXPORTED);
    /* Ledger ASM-154.  A label under `PROC temporg ADDR` is that fixed address
     * (references inside the block already get no relocation).  Marked here,
     * honoured at export; SYMF_ABSOLUTE itself would stop label settling. */
    if (gen->temporg_active && !gen->in_dsect)
        def_flags = (symbol_flags_t)(def_flags | SYMF_TEMPORG);
    /* Inside a SECTION, the per-PROC alias is authoritative for a non-exported
     * plain label.  Keep the raw name only as a one-time compatibility fallback:
     * defining it again for every PROC creates false MULTIDEFs (`done`, `loop`,
     * `exit` throughout GQuit) even though each PROC has a distinct scoped key.
     * A duplicate inside the SAME PROC is still caught when its per-PROC alias
     * is defined below.  Never coalesce external/forward/equate declarations. */
    bool reuse_plain_fallback = false;
    symbol_t *raw_existing = NULL;
    /* The label of an ENTRY name is the declaration's own definition: its forward
     * symbol IS this label, so never reuse that FORWARD raw symbol for it, or the
     * ENTRY stays undefined (segment 0) and an IMPORT from another SEG cannot
     * reach it as a cINTERSEG (SERIAL.aii GETSTAT, GSOS61-39). */
    if (plain_alias_base && gen->in_section && !explicit_export && !file_entry) {
        raw_existing = symtab_lookup(gen->symbols, name);
        reuse_plain_fallback = raw_existing &&
            (((raw_existing->type == SYM_LABEL) &&
              (raw_existing->flags & SYMF_DEFINED) &&
              !(raw_existing->flags & SYMF_IMPORTED)) ||
             /* A top-level ENTRY list creates an exported forward declaration.
              * A same-named local encountered before the real exported body must
              * not consume it; its per-PROC alias below is sufficient. */
             (raw_existing->flags & SYMF_FORWARD));
    }
    /* The segment-scoped spelling of an ORCA local is only a compatibility
     * fallback once a per-PROC key exists. Reusing it prevents false MULTIDEF
     * diagnostics across procedures; defining the authoritative alias below
     * still catches a duplicate inside the same procedure. */
    bool reuse_local_fallback = false;
    symbol_t *local_existing = NULL;
    if (local_alias_base) {
        local_existing = symtab_lookup(gen->symbols, name);
        reuse_local_fallback = local_existing &&
            (local_existing->flags & SYMF_DEFINED) &&
            !(local_existing->flags & SYMF_IMPORTED);
    }
    /* Ledger ASM-98.  The label of an ENTRY name is the definition the name
     * means outside its PROC.  A private label of the same name in an EARLIER
     * PROC of the SEG took the raw name first, as the compatibility fallback
     * above (its own PROC binds it through its per-PROC alias), and the ENTRY's
     * label then collided with it and was frozen out: Finder common.aii's
     * `IMPORT TempRect:rect / PushLong #TempRect` in MyDrawControl pushed
     * COLORMENUDEF's private `TempRect dc.w 0,0,0,0` -- at its stale pass-1
     * address, inside SavedPenState -- not CardData's `ENTRY TempRect /
     * TempRect DS rect`.  The fallback is weak against the ENTRY's label, as a
     * provisional ENTRY label is against a PROC (codegen_proc_takes_entry_name). */
    if (file_entry && !explicit_export && gen->pass == 1 && !gen->layout_only) {
        symbol_t *rx = symtab_lookup(gen->symbols, name);
        if (rx && rx->type == SYM_LABEL && (rx->flags & SYMF_DEFINED) &&
            (rx->flags & SYMF_PROC_LOCAL) &&
            !(rx->flags & (SYMF_IMPORTED | SYMF_EXPORTED | SYMF_MULTIDEF)))
            rx->flags |= SYMF_WEAK;
    }
    /* Ledger ASM-99.  An EXPORTed label of a file-scope ENTRY name, in a later
     * PROC, takes over the name's provisional definition (the first label of the
     * name, in another PROC) as a PROC of that name does
     * (codegen_proc_takes_entry_name).  MediaCtrlMgr.asm: `ENTRY Err10` at file
     * scope names the `Errs` PROC's `EXPORT Err10 / Err10` stub, which
     * DummyDriver's ProcList dispatches to (`DC.L Err10 ;13 MCJogN`), but
     * MCGetErrorMsg's private message string `Err10 str '...'` came first and
     * kept the name, so MCJogN jumped into text.  The earlier PROC keeps its own
     * label through its per-PROC alias.  A label of the name already in THIS
     * PROC (its per-PROC alias defined) is a true duplicate and is not taken
     * over. */
    /* ASM-102: the label an in-PROC `ENTRY name` armed in this PROC takes over
     * the same way (SCM.src: set_pfx's private `out` came before out80's
     * `entry out / out`). */
    bool inproc_armed_here = false;
    if (file_entry && gen->in_proc) {
        long ei = cg_entry_index(gen, name_raw_for_entry);
        for (size_t k = 0; ei >= 0 && k < gen->entry_inproc_count; k++)
            if (gen->entry_inproc[k].name_idx == (uint32_t)ei &&
                gen->entry_inproc[k].proc == gen->proc_scope_id &&
                gen->entry_inproc[k].armed_epoch == gen->entry_epoch)
                inproc_armed_here = true;
    }
    if ((explicit_export || inproc_armed_here) && gen->in_proc && gen->pass == 1 &&
        !gen->layout_only && gen->entry_provisional) {
        long pi = cg_entry_index(gen, name_raw_for_entry);
        if (pi >= 0 && gen->entry_provisional[pi] == 1) {
            bool mine = false;
            if (plain_alias_base) {
                char pa[160];
                const char *pk = symscope_make_key((symscope_t *)gen->symscope,
                                    plain_alias_base, SYMSCOPE_OUTER,
                                    (uint16_t)gen->segment, plain_alias_oid,
                                    pa, sizeof(pa));
                symbol_t *own = symtab_lookup(gen->symbols, pk);
                mine = own && (own->flags & SYMF_DEFINED);
            }
            symbol_t *prov = symtab_lookup(gen->symbols, name);
            if (!mine && prov && (prov->flags & SYMF_DEFINED) &&
                prov->type == SYM_LABEL &&
                !(prov->flags & (SYMF_IMPORTED | SYMF_MULTIDEF))) {
                prov->flags |= SYMF_WEAK;
                gen->entry_provisional[pi] = 2;   /* taken over by the EXPORT */
            }
        }
    }
    /* Ledger ASM-130.  A plain, unexported PROC-local label does not take the
     * bare name from an IMPORT: in MPW a module's labels are its own, so the
     * import is another file's export.  Install.asm imports VolTotalBlocks
     * from MainSub.asm (line 437) and CalcAndCopy later has its own
     * `VolTotalBlocks ds.l 1` (line 2779); Apple's `lda >VolTotalBlocks`
     * reaches MainSub's (segment 2, $308E).  The label is defined through its
     * per-PROC alias only, which its own PROC resolves first.  A data-record
     * member still satisfies the import (ASM-72). */
    if (plain_alias_base && !explicit_export && !file_entry &&
        !gen->in_data_record && !reuse_plain_fallback &&
        strcmp(name, plain_alias_base) == 0) {
        symbol_t *rimp = symtab_lookup(gen->symbols, name);
        /* A first IMPORT leaves a SYM_EXTERNAL without SYMF_IMPORTED (lib65816
         * adds that flag on a repeated declaration); the type is the test. */
        if (rimp && rimp->type == SYM_EXTERNAL) {
            char pa[160];
            const char *pk = symscope_make_key((symscope_t *)gen->symscope,
                                plain_alias_base, SYMSCOPE_OUTER,
                                (uint16_t)gen->segment, plain_alias_oid,
                                pa, sizeof(pa));
            symbol_t *ps = (gen->current_file && gen->current_line > 0) ?
                symtab_define_at(gen->symbols, pk, label_pc, SYM_LABEL, 0,
                                 gen->current_file, (uint32_t)gen->current_line) :
                symtab_define(gen->symbols, pk, label_pc, SYM_LABEL, 0);
            if (ps) {
                ps->segment = gen->segment;
                if (def_flags & SYMF_TEMPORG)   /* ASM-154a: the per-PROC alias too */
                    ps->flags = (symbol_flags_t)(ps->flags | SYMF_TEMPORG);
            }
            return 0;
        }
    }
    if (reuse_plain_fallback) {
        sym = raw_existing;
    } else if (reuse_local_fallback) {
        sym = local_existing;
    } else if (gen->current_file && gen->current_line > 0) {
        sym = symtab_define_at(gen->symbols, name, label_pc,
                               def_type, def_flags,
                               gen->current_file, (uint32_t)gen->current_line);
    } else {
        sym = symtab_define(gen->symbols, name, label_pc,
                            def_type, def_flags);
    }
    if (!sym) {
        return -1;
    }
    if (def_flags & SYMF_TEMPORG)   /* ASM-154: also a reused (imported) entry */
        sym->flags = (symbol_flags_t)(sym->flags | SYMF_TEMPORG);

    if (explicit_export) {
        sym->flags |= SYMF_EXPORTED;
    } else if (file_entry && sym->type != SYM_EQUATE && sym->type != SYM_SET) {
        /* The ENTRY forward reference carried SYMF_EXPORTED so an equate or
         * an undefined name still exports.  A code label must drop it: the
         * name stays in the symbol table for this assembly, and the OMF
         * GLOBAL belongs to EXPORT or to the PROC of that name. */
        sym->flags = (symbol_flags_t)(sym->flags & ~SYMF_EXPORTED);
    }

    /* The first label of a file-scope ENTRY name is only its provisional
     * definition: a PROC of the same name that follows replaces it. */
    if (weak_file_entry && !explicit_export && gen->in_proc &&
        sym->type != SYM_EQUATE && sym->type != SYM_SET &&
        (sym->flags & SYMF_DEFINED)) {
        long pi = cg_entry_index(gen, name_raw_for_entry);
        if (pi >= 0 && gen->entry_provisional && gen->entry_provisional[pi] == 0 &&
            gen->pass == 1 && !gen->layout_only)
            gen->entry_provisional[pi] = 1;
    }

    if (!reuse_plain_fallback && !reuse_local_fallback)
        sym->segment = gen->segment;

    /* Record the tracked M/X width at the point of DEFINITION so a later
     * JSR/JSL from a different width can be diagnosed (see the --warn-mode
     * lint in codegen_emit_instruction). m_flag/x_flag are TRUE for 8-bit, so
     * the 16-bit flags are their negation. Diagnostic only -- no code
     * generation reads these, so emitted bytes are unchanged. */
    if (!reuse_plain_fallback && !reuse_local_fallback) {
        sym->flags = (symbol_flags_t)(sym->flags | SYMF_DEF_WIDTH |
                                      (gen->cpu_state.m_flag ? 0 : SYMF_DEF_M16) |
                                      (gen->cpu_state.x_flag ? 0 : SYMF_DEF_X16));
    }

    if (plain_alias_base) {   /* additive per-PROC plain-label alias */
        char pa[160];
        const char *pk = symscope_make_key((symscope_t *)gen->symscope,
                            plain_alias_base, SYMSCOPE_OUTER,
                            (uint16_t)gen->segment, plain_alias_oid,
                            pa, sizeof(pa));
        symbol_t *ps = (gen->current_file && gen->current_line > 0) ?
            symtab_define_at(gen->symbols, pk, label_pc,
                             is_local ? SYM_LOCAL : SYM_LABEL, 0,
                             gen->current_file, (uint32_t)gen->current_line) :
            symtab_define(gen->symbols, pk, label_pc,
                          is_local ? SYM_LOCAL : SYM_LABEL, 0);
        if (ps) {
            ps->segment = gen->segment;
            if (def_flags & SYMF_TEMPORG)   /* ASM-154a: the per-PROC alias too */
                ps->flags = (symbol_flags_t)(ps->flags | SYMF_TEMPORG);
        }
    }
    if (local_alias_base) {   /* additive per-PROC `_`-local alias (SIG-009) */
        char la[160];
        const char *lk = symscope_make_key((symscope_t *)gen->symscope,
                            local_alias_base, SYMSCOPE_OUTER,
                            (uint16_t)gen->segment, local_alias_oid,
                            la, sizeof(la));
        symbol_t *ls = (gen->current_file && gen->current_line > 0) ?
            symtab_define_at(gen->symbols, lk, label_pc, SYM_LOCAL, 0,
                             gen->current_file, (uint32_t)gen->current_line) :
            symtab_define(gen->symbols, lk, label_pc, SYM_LOCAL, 0);
        if (ls) {
            ls->segment = gen->segment;
            if (def_flags & SYMF_TEMPORG)   /* ASM-154a: the per-PROC alias too */
                ls->flags = (symbol_flags_t)(ls->flags | SYMF_TEMPORG);
        }
    }
    return 0;
}

/*===========================================================================
 * Addressing Mode Selection
 *===========================================================================*/

addr_mode_t select_addr_mode(mnemonic_t mnemonic, const operand_t *operand,
                             uint32_t value, bool m_flag, bool x_flag,
                             bool is_resolved, bool is_relocatable) {
    (void)m_flag; (void)x_flag;  /* Reserved for register-size-aware mode selection */
    if (!operand) {
        /* No-operand accumulator forms: INA/DEA (INC/DEC) and the shift/rotate
         * group ASL/LSR/ROL/ROR (`asl` == `asl A`, $0A). Must mirror parser.c's
         * parse_operand no-operand branch so both width-selection paths agree. */
        if (mnemonic == I_INC || mnemonic == I_DEC ||
            mnemonic == I_ASL || mnemonic == I_LSR ||
            mnemonic == I_ROL || mnemonic == I_ROR) {
            return AM_ACCUMULATOR;
        }
        return AM_IMPLIED;
    }

    addr_mode_t mode = operand->mode;

    /* Handle immediate mode - check for M/X flag dependencies */
    if (mode == AM_IMMEDIATE) {
        switch (mnemonic) {
            case I_LDA: case I_STA: case I_ADC: case I_SBC:
            case I_AND: case I_ORA: case I_EOR: case I_CMP:
            case I_BIT:
                return AM_IMMEDIATE_M;

            case I_LDX: case I_LDY: case I_CPX: case I_CPY:
                return AM_IMMEDIATE_X;

            default:
                return AM_IMMEDIATE;
        }
    }

    /* JSL and JML have ONLY long addressing — a leading size modifier (<,>,|) or a
     * DP-fitting value must NOT change that. ORCA accepts `jsl <label`; without this
     * the force_dp branch below would turn AM_ABSOLUTE into AM_DIRECT_PAGE and the
     * opcode lookup would fail ("Invalid addressing mode for JSL"). The indirect
     * form (JML [addr]) is handled separately further down. */
    if ((mnemonic == I_JSL || mnemonic == I_JML) && !operand->indirect &&
        mode == AM_ABSOLUTE) {
        return AM_ABSOLUTE_LONG;
    }

    /* PEA always encodes a 16-bit word.  In ORCA/MPW syntax `PEA #<symbol`
     * means push the low WORD, not force an 8-bit direct-page operand.  Resolve
     * this before the generic force_dp branch and before strict truncation
     * diagnostics inspect the selected mode. */
    if (mnemonic == I_PEA && mode == AM_ABSOLUTE) {
        return AM_ABSOLUTE;
    }

    /* Handle forced modes */
    if (operand->force_dp) {
        if (mode == AM_ABSOLUTE) return AM_DIRECT_PAGE;
        if (mode == AM_ABSOLUTE_X) return AM_DP_X;
        if (mode == AM_ABSOLUTE_Y) return AM_DP_Y;
    }

    if (operand->force_long) {
        if (mode == AM_ABSOLUTE) return AM_ABSOLUTE_LONG;
        if (mode == AM_ABSOLUTE_X) return AM_ABSOLUTE_X_LONG;
        if (mode == AM_ABSOLUTE_Y) return AM_ABSOLUTE_Y_LONG;
    }

    if (operand->force_abs) {
        /* Keep as absolute (no optimization) */
        return mode;
    }

    /* Handle branch instructions - convert absolute to relative */
    if (mode == AM_ABSOLUTE) {
        switch (mnemonic) {
            case I_BCC: case I_BCS: case I_BEQ: case I_BMI:
            case I_BNE: case I_BPL: case I_BVC: case I_BVS:
            case I_BRA:
            /* M68K-style branch aliases */
            case I_BLE: case I_BGT: case I_BHI: case I_BLO:
            case I_BHS: case I_BLS: case I_BGE: case I_BLT:
                return AM_RELATIVE;
            case I_BRL:
                return AM_RELATIVE_LONG;
            /* JSL and JML only support long addressing */
            case I_JSL:
            case I_JML:
                return AM_ABSOLUTE_LONG;
            default:
                break;
        }
    }

    /* Optimize absolute to direct page if value fits.
     * Skip when expression is unresolved (forward ref in pass 1) to avoid
     * phase errors - unresolved values default to 0, which would falsely
     * trigger DP optimization and produce wrong instruction sizes.
     * Also skip for relocatable expressions: the value is a segment-relative
     * offset that the linker will fix up; the final address may not fit in DP. */
    if (is_resolved && !is_relocatable && mode == AM_ABSOLUTE && value <= 0xFF) {
        /* Check if instruction supports DP mode */
        const opcode_info_t *dp_info = lib65816_find_opcode(mnemonic, AM_DIRECT_PAGE);
        if (dp_info) return AM_DIRECT_PAGE;
    }

    if (is_resolved && !is_relocatable && mode == AM_ABSOLUTE_X && value <= 0xFF) {
        const opcode_info_t *dp_info = lib65816_find_opcode(mnemonic, AM_DP_X);
        if (dp_info) return AM_DP_X;
    }

    if (is_resolved && !is_relocatable && mode == AM_ABSOLUTE_Y && value <= 0xFF) {
        const opcode_info_t *dp_info = lib65816_find_opcode(mnemonic, AM_DP_Y);
        if (dp_info) return AM_DP_Y;
    }

    /* Upgrade absolute to absolute long if value exceeds 16-bit range.
     * Skip when unresolved: an external symbol like "Bottom" with
     * "Bottom-18" wraps around to 0xFFFFFFEE at assembly time and
     * would falsely trigger the long-form promotion. The linker
     * resolves the real address at link time and patches the
     * operand; using ABS leaves 2 bytes for the linker (correct
     * for 65C02 targets) instead of 3 (65816-only long form). */
    if (mode == AM_ABSOLUTE && value > 0xFFFF && is_resolved && !is_relocatable) {
        const opcode_info_t *long_info = lib65816_find_opcode(mnemonic, AM_ABSOLUTE_LONG);
        if (long_info) return AM_ABSOLUTE_LONG;
        /* Orchard 6.1 census defect C (GSOS61-32).  JSR and JMP have no absolute-long opcode
         * of their own, so the lookup above failed and a constant target in
         * another bank kept the 16-bit form -- `jsr deref` (deref equ $01FC38)
         * assembled `20 38 FC`, silently calling $xx/FC38 in the CURRENT bank.
         * MPW AsmIIGS selects the long form for a long constant operand: the
         * shipped Character FST has `22 38 FC 01` for its one `jsr deref`, and
         * both IIgs ROMs have `22 90 16 E1` for mm.asm's `jsr Search`.  Return
         * absolute-long here; the mnemonic fix-up after the relative-mode
         * handling turns JSR/JMP + AM_ABSOLUTE_LONG into JSL/JML, exactly as it
         * already does for an explicit `jsr >target`.  Relocatable and
         * unresolved (external) operands are deliberately excluded, as for
         * every other instruction above: their bank is the linker's to decide. */
        if (mnemonic == I_JSR || mnemonic == I_JMP) return AM_ABSOLUTE_LONG;
    }
    if (mode == AM_ABSOLUTE_X && value > 0xFFFF && is_resolved && !is_relocatable) {
        const opcode_info_t *long_info = lib65816_find_opcode(mnemonic, AM_ABSOLUTE_X_LONG);
        if (long_info) return AM_ABSOLUTE_X_LONG;
    }

    /* Handle indirect modes based on value */
    if (operand->indirect) {
        if (operand->indirect_long) {
            if (operand->index_reg == 'Y') return AM_DP_INDIRECT_LONG_Y;
            /* JML uses absolute indirect long (brackets with 16-bit address) */
            if (mnemonic == I_JML) return AM_ABSOLUTE_INDIRECT_LONG;
            return AM_DP_INDIRECT_LONG;
        }

        if (operand->index_reg == 'X') {
            /* JMP/JSR ($xxxx,X) uses absolute indexed indirect */
            if (mnemonic == I_JMP || mnemonic == I_JSR) return AM_ABSOLUTE_X_INDIRECT;
            return AM_DP_INDIRECT_X;
        }
        if (operand->index_reg == 'Y') {
            return AM_DP_INDIRECT_Y;
        }
        if (operand->index_reg == 'S') {
            /* Ledger ASM-23.  `(d,S),Y` ($B3) exists; `(d,S)` does not.  The
             * parser distinguishes them -- it leaves AM_STACK_RELATIVE when no
             * `,Y` follows the close paren -- and this branch used to discard
             * that, so `LDA ($10,S)` silently encoded as `B3 10`, an instruction
             * the programmer did not write.  Honour the parser's decision and
             * refuse the mode that has no encoding. */
            if (mode == AM_SR_INDIRECT_Y) return AM_SR_INDIRECT_Y;
            return AM_INVALID;
        }

        /* Plain indirect - check for JMP/JML */
        if (mnemonic == I_JMP) {
            return AM_ABSOLUTE_INDIRECT;
        }
        if (mnemonic == I_JML) {
            return AM_ABSOLUTE_INDIRECT_LONG;
        }

        return AM_DP_INDIRECT;
    }

    /* Handle stack relative */
    if (operand->index_reg == 'S') {
        return AM_STACK_RELATIVE;
    }

    return mode;
}

/* per-PROC plain alias: if the branch operand is a BARE plain PROC-local
 * label, override *value with its per-PROC-scoped definition (`_s<seg>_l<proc>_
 * name`) so pass-1 reservation and pass-2 emit resolve the SAME (nearest,
 * in-PROC) instance the relaxer used — otherwise both re-decide from the far
 * first-def MULTIDEF value and re-emit a needless BRL trampoline, undoing the
 * relaxer's tighten. Only fires for a clean bare identifier (never an
 * expression), and only when the per-PROC alias actually exists. No-op OFF. */
static bool codegen_perproc_branch_override(codegen_t *gen,
                                            const parsed_line_t *line,
                                            uint32_t *value) {
    if (gen->segment == 0) return false;
    if (!line) return false;
    const char *s = line->operand.expr_text;
    while (*s == ' ' || *s == '\t') s++;
    if (!(asm_is_letter(*s))) return false;
    char name[128]; size_t n = 0;
    while (s[n] && (asm_is_letter(s[n]) ||
                    (s[n] >= '0' && s[n] <= '9') || s[n] == '_' || s[n] == '.')) {
        if (n < sizeof(name) - 1) name[n] = s[n];
        n++;
    }
    name[n < sizeof(name) ? n : sizeof(name) - 1] = 0;
    const char *rest = s + n;
    while (*rest == ' ' || *rest == '\t') rest++;
    if (*rest != 0) return false;   /* trailing operator/expr -> not a bare label */
    char pk[160];
    symscope_make_key((symscope_t *)gen->symscope, name, SYMSCOPE_OUTER,
                      (uint16_t)gen->segment, gen->proc_scope_id, pk, sizeof(pk));
    uint32_t v;
    if (symtab_get_value(gen->symbols, pk, &v)) { *value = v; return true; }
    return false;
}

/*===========================================================================
 * Instruction Generation
 *===========================================================================*/

/* Ledger ASM-64.  An undeclared name in an operand becomes an import, as
 * ORCA/M makes it one -- but only on the emit pass (a forward reference has
 * resolved by then), and never under --strict-symbols, which rejects it
 * instead.  The name is still reported, so a typo stays visible; what changed
 * is that every operand form now carries the reference to the linker, where
 * before only a lone name did. */
static bool codegen_implicit_extern(const codegen_t *gen) {
    return gen->pass == 2 && !gen->layout_only && !gen->strict_symbols;
}

/* Ledger ASM-194.  In MPW IIGS an @-label is local to the stretch between two
 * ordinary labels and is never an import: MPW 3.0 p. 17, its scope "extends ...
 * to the nearest label that doesn't begin with @" and @-labels "can't be used
 * in directives or outside modules"; p. 16, a label must be "declared or
 * defined before" use, by IMPORT or EXPORT.  So an @-name that resolves to
 * nothing is an undefined identifier: a located error, not an external.  ORCA/M
 * and APW have no @-labels (ORCA/M 2.0 p. 24: a label starts with a letter, `~`
 * or `_`), and there an undefined name is an external the linker resolves
 * (p. 304, p. 483), as before. */
static bool codegen_mpw_undefined_at_label(const char *name) {
    return name && name[0] == '@' && !expr_get_orca_ops();
}

static void codegen_warn_implicit_import(codegen_t *gen, int line_number) {
    char name[64];
    if (expr_take_implicit_import(name, sizeof(name))) {
        if (codegen_mpw_undefined_at_label(name))
            codegen_error(gen, line_number,
                "@-label '%s' is not defined in this scope: an @-label's scope ends at the nearest "
                "label that does not begin with @, and it cannot be imported (MPW 3.0 pp. 16-17)", name);
        else
            codegen_warning(gen, line_number,
                            "External reference: %s (treated as external)", name);
    }
    codegen_refuse_blocked_diff(gen, line_number);
}

/* ROS-003 (external audit 2026-12-25).  A 65816 relative branch (BRL, BRA,
 * Bcc, PER) adds its displacement to the 16-bit PC and never changes the
 * program bank.  The displacement was computed from the full target value, so
 * an absolute target in another bank silently wrapped into the current bank:
 * 'ORG $FFF0; BRL $010002' emitted 82 0F 00, a branch to $00:0002, and
 * 'ORG $2000; BRL $012010' produced the same bytes as 'BRL $002010'.
 *
 * Rule: a target value above $FFFF names a bank in bits 16-23.  If that bank
 * differs from the bank of the instruction's (logical) PC, no relative branch
 * can reach it.  A target of $FFFF or less is a 16-bit address, which names an
 * offset inside the current program bank ('ORG $012000; BRL $2010',
 * 'ORG $FFF0; BRL $0002'), so it is always reachable.  Returns true when the
 * branch must be refused; the caller reports the error on the final pass. */
static bool cg_rel_target_crosses_bank(uint32_t logical_pc, uint32_t target) {
    uint32_t target_bank;
    uint32_t pc_bank = (logical_pc >> 16) & 0xFFu;
    /* A negative expression value (for example the deassembler's
     * 'per *-6019', which evaluates below address 0) arrives sign-extended
     * above $7FFFFFFF.  It names no bank, so it keeps its old encoding. */
    if (target > 0x7FFFFFFFu) return false;
    /* Bits above the 24-bit address are not part of the program bank.
     * Monitor.aii 'BRA MONZ2' evaluates to $01000041, whose low 24 bits are
     * $000041, a 16-bit address inside the current bank. */
    target &= 0xFFFFFFu;
    target_bank = (target >> 16) & 0xFFu;
    if (target <= 0xFFFFu) return false;
    /* A negative expression value (for example the deassembler's
     * 'per *-6019', which evaluates below address 0) arrives sign-extended
     * above $7FFFFFFF.  It names no bank, so it keeps its old encoding. */
    if (target > 0x7FFFFFFFu) return false;
    return target_bank != pc_bank || target > 0xFFFFFFu;
}

/* True when this branch/PER operand is one the assembler resolves itself: a
 * final (pass 2) value that is known, not an import, and not a label in
 * another segment whose address only the linker knows. */
static bool cg_rel_target_checkable(const codegen_t *gen, const parsed_line_t *line,
                                   const expr_result_t *er) {
    (void)line;
    if (gen->pass != 2 || !er->is_resolved) return false;
    /* A PC-relative operand ('brl *+32770', the deassembler's 'per *-6019')
     * is a displacement from this instruction; when it runs past the end of
     * the bank the 16-bit PC wraps inside the same program bank, so the
     * computed value's bank bits do not name another bank. */
    if (er->refs_pc) return false;
    if (er->is_external || (er->ext_in_expr && !er->is_bare_symbol)) return false;
    if (er->segment != 0 && er->segment != gen->segment) return false;
    return true;
}

int codegen_instruction(codegen_t *gen, const parsed_line_t *line, gen_result_t *result) {
    if (!gen || !line || !result) return -1;

    memset(result, 0, sizeof(gen_result_t));

    mnemonic_t mnemonic = line->instr;

    /* Handle implied/accumulator mode instructions */
    if (line->operand.mode == AM_IMPLIED || line->operand.mode == AM_ACCUMULATOR) {
        const opcode_info_t *info = lib65816_find_opcode(mnemonic, line->operand.mode);
        if (!info) {
            codegen_error(gen, line->line_number, "Invalid addressing mode for %s",
                         lib65816_mnemonic_str(mnemonic));
            return -1;
        }

        /* EXT32 WDM extension instructions (F_GS832_EXT flag) */
        if (info->flags & F_GS832_EXT) {
            /* Validate CPU target directly (can't use opcode_cpu_compat[] —
             * the extension byte collides with standard 65816 opcodes) */
            if (!(gen->cpu_target & CPU_EXT32)) {
                if (gen->pass == 2) {
                    codegen_error(gen, line->line_number,
                        "%s requires EXT32 target", lib65816_mnemonic_str(mnemonic));
                }
                return -1;
            }
            result->bytes[0] = 0x42;         /* WDM prefix */
            result->bytes[1] = info->opcode; /* Extension byte */
            result->size = 2;
            codegen_emit_instr(gen, result->bytes, result->size);
            return 0;
        }

        /* Validate instruction for target CPU */
        if (!codegen_validate_cpu(gen, info->opcode, line->line_number)) {
            return -1;
        }

        result->bytes[0] = info->opcode;
        result->size = 1;

        /* Warn if XCE will toggle to emulation because LONGA/LONGI set native */
        if (info->opcode == 0xFB && codegen_xce_enters_emulation(gen) && gen->pass == 2) {
            codegen_warning(gen, line->line_number,
                "XCE will switch to emulation mode (LONGA/LONGI already set "
                "native); place LONGA/LONGI after REP instead");
        }

        /* Track mode changes (pinned, ledger ASM-86, so a longa/longi
         * directive's width isn't overridden by XCE/CLC/SEC/PHP/PLP auto-tracking). */
        codegen_cpu_state_update_pinned(gen, info->opcode, NULL);

        codegen_emit_instr(gen, result->bytes, result->size);
        return 0;
    }

    /* Handle block move instructions MVN/MVP */
    if (line->operand.mode == AM_BLOCK_MOVE) {
        const opcode_info_t *info = lib65816_find_opcode(mnemonic, AM_BLOCK_MOVE);
        if (!info) {
            codegen_error(gen, line->line_number, "Invalid addressing mode for %s",
                         lib65816_mnemonic_str(mnemonic));
            return -1;
        }

        /* Validate instruction for target CPU (MVN/MVP are 65816-only) */
        if (!codegen_validate_cpu(gen, info->opcode, line->line_number)) {
            return -1;
        }

        expr_context_t expr_ctx = {
            .symbols = gen->symbols,
            .pc = codegen_logical_pc(gen),
            .segment = gen->segment,
            .outer_label_id = gen->outer_label_id,
            .proc_scope_id = gen->proc_scope_id,
            .temporg = gen->temporg_active,
            .pass1 = (gen->pass == 1),
            .with_depth = gen->with_depth,
            .with_records = gen->with_records,
            .with_implicit = gen->data_record_with,
            .proc_local_ref = true,
            .local_proc_scope = true,
            .symscope = gen->symscope,
            .msb_on = gen->msb_on,   /* ASM-122 */
            .cref_file = gen->cref_cur_file,
            .cref_line = gen->cref_cur_line,
            .cref_callback = gen->cref_callback,
            .cref_user = gen->cref_user
            /* No implicit_extern: an undeclared block-move operand is
             * refused (ASM-63), which cannot ship wrong bytes. */
        };

        /* Evaluate first operand (source bank) */
        expr_result_t expr1;
        expr_evaluate(line->operand.expr_text, &expr_ctx, &expr1);
        /* MVN/MVP bank: the ORCA/APW convention (and the GS/OS source) writes the
         * operand as a LONG address whose BANK lives in bits 16-23 — e.g.
         * `mvn 0,$E10000` (dest bank $E1) and `mvn display_buffer,display_buffer`
         * with display_buffer=$E12000 (bank $E1, the SHR screen). Using the LOW byte
         * here clears bank $00 (the running gldr at $6800!) instead of $E1 and
         * mis-targets every e0/e1 relocate move. Take bits 16-23 for a >16-bit
         * operand; keep the low byte for a bare ≤16-bit bank literal (e.g. `mvn 0,0`),
         * so small-literal block moves stay byte-identical (corpus-safe).
         *
         * A label is an address, and its bank is not known until the segment
         * is loaded: ORCA/M keeps each operand as an expression shifted right
         * sixteen bits (FSntx.asm MV3, BSHIFT=-16).  A relocatable or imported
         * operand therefore gets a one-byte relocation with shift -16, its field
         * holding the low byte of the offset as other shifted references do.
         * Without it `mvn buf,buf` assembled the offset's low byte as both banks,
         * and an operand in another segment was refused (ASM-63). */
        /* An import is external alone or inside arithmetic (`ext+$10000`),
         * as the general operand path below decides it. */
#define BLOCK_MOVE_EXTERN(x) (((x).is_external || \
                               ((x).ext_in_expr && !(x).is_bare_symbol)) && \
                              (x).external_name[0])
        bool rel1 = BLOCK_MOVE_EXTERN(expr1) || (expr1.is_resolved && expr1.segment != 0);
        /* Ledger ASM-113.  --mv-long-banks is MPW AsmIIGS's rule: every literal
         * operand is an address, so `mvp $FF,$FF` encodes bank $00 (Apple's
         * TOOL032, midi.main.aii).  Without it a literal of $FFFF or less stays a
         * bank number, Rosetta's dialect, which deasmiigs writes (`mvn $E1,$01`). */
        bool mv_long = gen->mv_long_banks;
        uint8_t src_bank = rel1 ? (uint8_t)(expr1.value & 0xFF)
                         : (uint8_t)((mv_long || expr1.value > 0xFFFF) ? ((expr1.value >> 16) & 0xFF)
                                                                       : (expr1.value & 0xFF));

        /* Evaluate second operand (dest bank) */
        expr_result_t expr2;
        expr_evaluate(line->operand.expr_text2, &expr_ctx, &expr2);
        bool rel2 = BLOCK_MOVE_EXTERN(expr2) || (expr2.is_resolved && expr2.segment != 0);
        uint8_t dst_bank = rel2 ? (uint8_t)(expr2.value & 0xFF)
                         : (uint8_t)((mv_long || expr2.value > 0xFFFF) ? ((expr2.value >> 16) & 0xFF)
                                                                       : (expr2.value & 0xFF));

        /* Encode: opcode, dest_bank, src_bank (note: byte order per 65816 spec) */
        result->bytes[0] = info->opcode;
        result->bytes[1] = dst_bank;  /* Destination bank first in memory */
        result->bytes[2] = src_bank;  /* Source bank second */
        result->size = 3;

        /* Ledger ASM-76: the emit pass only.  A settle walk is pass 2 too,
         * but an undeclared name becomes an import only on the emit pass
         * (ASM-64), so a walk saw `MVN $0,ext` as undefined, failed, and
         * aborted the settle loop (DIAG.TESTS.aii:1530). */
        if (((!expr1.is_resolved && !BLOCK_MOVE_EXTERN(expr1)) ||
             (!expr2.is_resolved && !BLOCK_MOVE_EXTERN(expr2))) &&
            gen->pass == 2 && !gen->layout_only) {
            codegen_error(gen, line->line_number, "Undefined symbol in block move operand");
            return -1;
        }

        codegen_emit_instr(gen, result->bytes, result->size);
        if (gen->pass == 2) {
            uint32_t end = codegen_reloc_cursor(gen);
            const expr_result_t *ops[2] = { &expr2, &expr1 };   /* field order */
            for (int k = 0; k < 2; k++) {
                const expr_result_t *x = ops[k];
                uint32_t field = end - 2 + (uint32_t)k;
                int8_t shift = (int8_t)(x->reloc_shift - 16);
                if (BLOCK_MOVE_EXTERN(*x)) {
                    if (gen->out_seg && !gen->layout_only)
                        omf_segment_add_extern_ref_addend(gen->out_seg, field, 1,
                                                          (uint8_t)shift,
                                                          x->external_name, x->value);
                } else if (x->is_resolved && x->segment != 0) {
                    if (x->segment != gen->segment)
                        codegen_reloc_interseg(gen, field, 1, x->segment,
                                               (uint32_t)x->value, shift, x);
                    else if (!gen->temporg_active)
                        codegen_reloc(gen, field, 1, (uint32_t)x->value, shift, x);
                }
            }
        }
#undef BLOCK_MOVE_EXTERN
        return 0;
    }

    /* Evaluate operand expression */
    uint32_t logical_pc = codegen_logical_pc(gen);
    expr_context_t expr_ctx = {
        .symbols = gen->symbols,
        .pc = logical_pc,
        .segment = gen->segment,
        .outer_label_id = gen->outer_label_id,
        .proc_scope_id = gen->proc_scope_id,
        .temporg = gen->temporg_active,
        .pass1 = (gen->pass == 1),
        .with_depth = gen->with_depth,
        .with_records = gen->with_records,
        .with_implicit = gen->data_record_with,
        /* SIG-005 (ledger ASM-184): per-PROC-first resolution of a
         * plain label for a |/>-forced operand (`sta |goadr+2`) or a jsl/jsr target
         * (`jsl goadr`) — the narrow reused-PROC-local reference class. A plain
         * `sta goadr+2` needs no rule here: the per-PROC alias binds it to its
         * own PROC's label (the SIG-022 ROSETTA_PROC_LOCAL_REF_ABS switch for it was
         * removed by ledger ASM-94). No-op unless the label has a per-PROC alias
         * (additive; see expressions.c). */
        .proc_local_ref = (line->operand.force_dp || line->operand.force_abs ||
                           line->operand.force_long ||
                           mnemonic == I_JSL || mnemonic == I_JSR),
        /* SIG-009 (ledger ASM-184): applies to EVERY operand (branch
         * targets included) — resolve `_`-locals per-PROC before the per-seg key. */
        .local_proc_scope = true,
        .symscope = gen->symscope,
        .msb_on = gen->msb_on,   /* ASM-122 */
        .cref_file = gen->cref_cur_file,
        .cref_line = gen->cref_cur_line,
        .cref_callback = gen->cref_callback,
        .cref_user = gen->cref_user,
        /* A branch or PER operand included: its import is a RELEXPR (ASM-65). */
        .implicit_extern = codegen_implicit_extern(gen)
    };

    /* ORCA/M SOPND/LB3--LB6 selects a window of the immediate address:
     * #< is unshifted, #> shifts eight bits, and #^ shifts sixteen. The
     * register width determines how many bytes that window contains. Keep
     * this outside the expression evaluator: < and > inside data expressions
     * are byte-valued unary operators, and folding an imported address here
     * would discard the symbol before the linker can resolve it. */
    const char *operand_expr = line->operand.expr_text;
    unsigned immediate_shift = 0;
    bool immediate_select = false;
    if (line->operand.mode == AM_IMMEDIATE) {
        while (*operand_expr == ' ' || *operand_expr == '\t') operand_expr++;
        if (*operand_expr == '<' || *operand_expr == '>' || *operand_expr == '^') {
            immediate_select = true;
            immediate_shift = *operand_expr == '>' ? 8 : *operand_expr == '^' ? 16 : 0;
            operand_expr++;
        }
    }
    expr_result_t expr_result;
    expr_evaluate(operand_expr, &expr_ctx, &expr_result);
    codegen_warn_implicit_import(gen, line->line_number);
    if (immediate_select) {
        if (expr_result.is_relocatable || expr_result.is_external) {
            expr_result.reloc_shift -= (int8_t)immediate_shift;
        } else {
            expr_result.value = (int32_t)((uint32_t)expr_result.value >> immediate_shift);
        }
    }

    /* Ledger ASM-10: an operand that divided by zero has NO value. The guards in
     * parse_factor() used to leave the numerator in place, so `LDA #100/0`
     * assembled to `A9 64 00` -- the numerator -- with rc=0 and nothing on
     * stderr. Refuse the instruction instead of emitting whatever survived. */
    if (expr_result.div_zero) {
        codegen_error(gen, line->line_number,
                      "division or modulus by zero in operand '%s'",
                      line->operand.expr_text[0] ? line->operand.expr_text : "?");
        gen->fatal_errors++;
        return -1;
    }

    /* Ledger ASM-30: the same operand path, one step weaker. A 32-bit wrap is
     * legal in hand-written mask arithmetic, so this warns rather than refusing
     * -- but it is LOCATED, which is the whole point: before, `LDA #$7FFFFFFF+1`
     * produced the wrapped constant with nothing on stderr, and a UBSan build
     * of the same line aborted with exit 132 and no message at all. */
    if (expr_result.arith_overflow) {
        codegen_warning(gen, line->line_number,
                        "signed 32-bit overflow in operand '%s'; using the wrapped value $%08X",
                        line->operand.expr_text, (unsigned)expr_result.value);
    }

    uint32_t value = (uint32_t)expr_result.value;
    /* GSOS61-36.  1 = cross-segment INTERSEG, 2 = external reference.
     * Set only for a BRL whose displacement the linker must compute. */

    /* per-PROC plain alias (jmp/jml extension): an absolute jmp/jml to a
     * BARE plain PROC-local label reused across PROCs (MULTIDEF -- e.g. the
     * Loader's `old_loader`, defined in ~14 PROCs) must bind the SAME-PROC
     * instance, exactly like the branch paths (1665/1958) already do; otherwise
     * it binds the far first-def (`_s2_old_loader`) and jumps into garbage
     * (boot: myInitLoad's `jmp old_loader` -> $01A891 not $01B111). Absolute jmps
     * aren't relaxed, so they skip the branch override -- apply it here. No-op
     * when the flag is off / the operand isn't a bare identifier / no per-PROC
     * alias exists, so byte_identity_floor (flag-off corpus) is unaffected. */
    if (mnemonic == I_JMP || mnemonic == I_JML)
        codegen_perproc_branch_override(gen, line, &value);

    /* Handle Jxx long branch pseudo-instructions (MPW IIgs) */
    /* These expand to inverted-branch + BRL when target is out of range */
    if (mnemonic >= I_JEQ && mnemonic <= I_JVS) {
        /* Map Jxx to corresponding short branch for range check */
        static const mnemonic_t jxx_to_bxx[] = {
            [I_JEQ - I_JEQ] = I_BEQ,
            [I_JNE - I_JEQ] = I_BNE,
            [I_JCC - I_JEQ] = I_BCC,
            [I_JCS - I_JEQ] = I_BCS,
            [I_JMI - I_JEQ] = I_BMI,
            [I_JPL - I_JEQ] = I_BPL,
            [I_JVC - I_JEQ] = I_BVC,
            [I_JVS - I_JEQ] = I_BVS,
        };
        /* Inverted branches for out-of-range expansion */
        static const mnemonic_t jxx_inverted[] = {
            [I_JEQ - I_JEQ] = I_BNE,  /* JEQ out of range: BNE +3; BRL target */
            [I_JNE - I_JEQ] = I_BEQ,  /* JNE out of range: BEQ +3; BRL target */
            [I_JCC - I_JEQ] = I_BCS,  /* JCC out of range: BCS +3; BRL target */
            [I_JCS - I_JEQ] = I_BCC,  /* JCS out of range: BCC +3; BRL target */
            [I_JMI - I_JEQ] = I_BPL,  /* JMI out of range: BPL +3; BRL target */
            [I_JPL - I_JEQ] = I_BMI,  /* JPL out of range: BMI +3; BRL target */
            [I_JVC - I_JEQ] = I_BVS,  /* JVC out of range: BVS +3; BRL target */
            [I_JVS - I_JEQ] = I_BVC,  /* JVS out of range: BVC +3; BRL target */
        };
        
        mnemonic_t short_branch = jxx_to_bxx[mnemonic - I_JEQ];
        codegen_perproc_branch_override(gen, line, &value);
        int32_t short_offset = (int32_t)value - (int32_t)(logical_pc + 2);
        if (cg_rel_target_checkable(gen, line, &expr_result) &&
            cg_rel_target_crosses_bank(logical_pc, value)) {
            codegen_error(gen, line->line_number,
                "%s target $%06X is in program bank $%02X, but the branch is in "
                "bank $%02X; a relative branch cannot leave its program bank "
                "(use JML/JSL for a cross-bank transfer)",
                lib65816_mnemonic_str(mnemonic), (unsigned)(value & 0xFFFFFFu),
                (unsigned)((value >> 16) & 0xFFu), (unsigned)((logical_pc >> 16) & 0xFFu));
            return -1;
        }


        /* Bug 311 (mirrored from handle_branch): on pass 1 an unresolved
         * forward ref returns value=0, so short_offset = 0-(PC+2) falsely
         * appears in-range when PC < 128 and only 2 bytes get reserved, while a
         * far pass-2 target emits the 5-byte inverted+BRL form — a phase error
         * that shifts every later label.  Conservatively reserve 5 bytes for an
         * unresolved Jxx on pass 1 and record the expansion site.  Macro-local
         * @NAME@M<id> targets stay short (they live inside the macro body), as
         * in handle_branch, to avoid ballooning surrounding branches. */
        if (gen->pass == 1 && !expr_result.is_resolved) {
            bool is_macro_local = false;
            {   /* operand.expr_text is an array: always present */
                const char *op = line->operand.expr_text;
                while (*op == ' ' || *op == '\t') op++;
                if (*op == '@') {
                    const char *rest = strstr(op + 1, "@M");
                    if (rest && rest[2] >= '0' && rest[2] <= '9')
                        is_macro_local = true;
                }
            }
            if (!is_macro_local) {
                record_expansion_site(gen, false, line->operand.expr_text);
                gen->pc += 5;
                return 0;
            }
        }

        if (short_offset >= -128 && short_offset <= 127) {
            /* Target in range - emit short branch */
            const opcode_info_t *info = lib65816_find_opcode(short_branch, AM_RELATIVE);
            if (info && gen->pass == 2) {
                result->bytes[0] = info->opcode;
                result->bytes[1] = (uint8_t)(short_offset & 0xFF);
                result->size = 2;
                codegen_emit_instr(gen, result->bytes, result->size);
            } else {
                gen->pc += 2;
            }
            return 0;
        } else {
            /* Target out of range - emit inverted branch + BRL */
            mnemonic_t inverted = jxx_inverted[mnemonic - I_JEQ];
            const opcode_info_t *inv_info = lib65816_find_opcode(inverted, AM_RELATIVE);
            const opcode_info_t *brl_info = lib65816_find_opcode(I_BRL, AM_RELATIVE_LONG);
            
            if (inv_info && brl_info) {
                /* Calculate BRL offset (from after inverted branch to target) */
                int32_t brl_offset = (int32_t)value - (int32_t)(logical_pc + 5);

                if (gen->pass == 2) {
                    /* Emit inverted branch with +3 offset (skip BRL) */
                    result->bytes[0] = inv_info->opcode;
                    result->bytes[1] = 3;  /* Skip 3 bytes (BRL instruction) */
                    /* Emit BRL to target */
                    if (codegen_cpu_has_brl(gen)) {
                        result->bytes[2] = brl_info->opcode;
                        result->bytes[3] = (uint8_t)(brl_offset & 0xFF);
                        result->bytes[4] = (uint8_t)((brl_offset >> 8) & 0xFF);
                    } else {
                        result->bytes[2] = 0x4C;    /* JMP abs */
                        result->bytes[3] = (uint8_t)(value & 0xFF);
                        result->bytes[4] = (uint8_t)((value >> 8) & 0xFF);
                    }
                    result->size = 5;
                    codegen_emit_instr(gen, result->bytes, result->size);
                } else {
                    gen->pc += 5;
                }
                return 0;
            }
        }
    }

    /* Handle BRAS smart branch pseudo-instruction (Rosetta v2.1.0)
     * Always produces a 3-byte instruction:
     *   - BRL when target is within ±32KB
     *   - JMP when target is farther but within same bank
     */
    if (mnemonic == I_BRAS) {
        if (cg_rel_target_checkable(gen, line, &expr_result) &&
            cg_rel_target_crosses_bank(logical_pc, value)) {
            codegen_error(gen, line->line_number,
                "%s target $%06X is in program bank $%02X, but the branch is in "
                "bank $%02X; a relative branch cannot leave its program bank "
                "(use JML/JSL for a cross-bank transfer)",
                lib65816_mnemonic_str(mnemonic), (unsigned)(value & 0xFFFFFFu),
                (unsigned)((value >> 16) & 0xFFu), (unsigned)((logical_pc >> 16) & 0xFFu));
            return -1;
        }
        int32_t brl_offset = (int32_t)value - (int32_t)(logical_pc + 3);

        /* Check if target is within BRL range (±32KB) */
        if (brl_offset >= -32768 && brl_offset <= 32767) {
            /* Use BRL (Branch Long) */
            const opcode_info_t *brl_info = lib65816_find_opcode(I_BRL, AM_RELATIVE_LONG);
            if (brl_info) {
                if (gen->pass == 2) {
                    if (codegen_cpu_has_brl(gen)) {
                        result->bytes[0] = brl_info->opcode;
                        result->bytes[1] = (uint8_t)(brl_offset & 0xFF);
                        result->bytes[2] = (uint8_t)((brl_offset >> 8) & 0xFF);
                    } else {
                        result->bytes[0] = 0x4C;    /* JMP abs */
                        result->bytes[1] = (uint8_t)(value & 0xFF);
                        result->bytes[2] = (uint8_t)((value >> 8) & 0xFF);
                    }
                    result->size = 3;
                    codegen_emit_instr(gen, result->bytes, result->size);
                } else {
                    gen->pc += 3;
                }
                return 0;
            }
        } else {
            /* Target out of BRL range - use JMP (assumes same bank) */
            const opcode_info_t *jmp_info = lib65816_find_opcode(I_JMP, AM_ABSOLUTE);
            if (jmp_info) {
                if (gen->pass == 2) {
                    result->bytes[0] = jmp_info->opcode;
                    result->bytes[1] = (uint8_t)(value & 0xFF);
                    result->bytes[2] = (uint8_t)((value >> 8) & 0xFF);
                    result->size = 3;
                    codegen_emit_instr(gen, result->bytes, result->size);
                    codegen_warning(gen, line->line_number,
                        "BRAS target out of BRL range, using JMP");
                    /* The JMP operand is an ABSOLUTE address — unlike the BRL
                     * form (PC-relative) it needs a relocation for a
                     * relocatable target, or the linker leaves it frozen at the
                     * within-segment offset.  Mirror the main-path reloc logic. */
                    /* Segment-data-relative offset (subtract the segment ORG);
                     * see the main-path note near the mode!=RELATIVE reloc block. */
                    uint32_t reloc_offset = codegen_reloc_cursor(gen) - 2;
                    if (expr_result.is_external && expr_result.external_name[0]) {
                        if (gen->out_seg &&
                            !gen->layout_only) {  /* SIG-014/021 */
                            codegen_add_extern_expr(gen, reloc_offset, 2,
                                                       (uint8_t)expr_result.reloc_shift, &expr_result);
                        }
                    } else if (expr_result.is_resolved && expr_result.segment != 0) {
                        if (expr_result.segment != gen->segment)
                            codegen_reloc_interseg(gen, reloc_offset, 2,
                                                   expr_result.segment, value,
                                                   expr_result.reloc_shift, &expr_result);
                        else if (!gen->temporg_active)
                            codegen_reloc(gen, reloc_offset, 2, value,
                                          expr_result.reloc_shift, &expr_result);
                    }
                } else {
                    gen->pc += 3;
                }
                return 0;
            }
        }
    }

    /* EXT32 WDM extension instructions with immediate operand (GPR transfers, HAL) */
    if (mnemonic >= I_TAR && mnemonic <= I_HAL) {
        const opcode_info_t *info = lib65816_find_opcode(mnemonic, AM_IMMEDIATE);
        if (info && (info->flags & F_GS832_EXT)) {
            /* Validate CPU target directly */
            if (!(gen->cpu_target & CPU_EXT32)) {
                if (gen->pass == 2) {
                    codegen_error(gen, line->line_number,
                        "%s requires EXT32 target", lib65816_mnemonic_str(mnemonic));
                }
                return -1;
            }
            /* Validate operand range */
            uint8_t reg = (uint8_t)(value & 0xFF);
            uint8_t max_reg = (mnemonic == I_HAL) ? 15 : 7;
            if (gen->pass == 2 && value > max_reg) {
                codegen_error(gen, line->line_number,
                    "%s operand out of range (0-%d)", lib65816_mnemonic_str(mnemonic), max_reg);
                return -1;
            }
            result->bytes[0] = 0x42;                  /* WDM prefix */
            result->bytes[1] = info->opcode + reg;    /* base + register/trap number */
            result->size = 2;
            if (gen->pass == 2) {
                codegen_emit_instr(gen, result->bytes, result->size);
            } else {
                gen->pc += 2;
            }
            return 0;
        }
    }

    /* Select addressing mode */
    addr_mode_t mode = select_addr_mode(mnemonic, &line->operand, value,
                                        gen->cpu_state.m_flag, gen->cpu_state.x_flag,
                                        expr_result.is_resolved,
                                        expr_result.is_relocatable);

    /* Reported from a product build 2026-08-30.  `lda $0000,x` assembled as
     * `B5 00` -- direct page,X -- and the author had to write a dummy
     * `lda $8000,x` to force `BD`.  The narrowing itself is correct and is what
     * ORCA does: width follows the VALUE, and `|` forces absolute (`lda
     * |$0000,x` already emits `BD 00 00`).  Apple's own corpus depends on it
     * everywhere, so the bytes do not change.
     *
     * What was missing is any sign that it happened.  A literal written with
     * three or more hex digits is a width statement by the author; silently
     * emitting the two-byte form against a direct page that may not be zero is
     * a different instruction from the one on the page.  Warn, and name `|`.
     * Only literals -- a symbol that happens to be small is ordinary DP use and
     * would make this noise. */
    /* An explicit `<` is the author choosing the direct-page form (A5), so the
     * "this narrowed behind your back" warning does not apply to it. */
    if (gen->pass == 2 && !gen->layout_only && !line->operand.force_dp &&
        (mode == AM_DIRECT_PAGE || mode == AM_DP_X || mode == AM_DP_Y) &&
        line->operand.expr_text[0] == '$') {
        const char *h = line->operand.expr_text + 1;
        int digits = 0;
        while (h[digits] && ((h[digits] >= '0' && h[digits] <= '9') ||
                             (h[digits] >= 'A' && h[digits] <= 'F') ||
                             (h[digits] >= 'a' && h[digits] <= 'f'))) digits++;
        if (digits >= 3 && h[digits] == '\0') {
            codegen_warning(gen, line->line_number,
                "$%.*s is %d digits but fits the direct page, so this assembled"
                " as %s, not absolute. Write |%s to force the 16-bit form.",
                digits, h, digits,
                mode == AM_DIRECT_PAGE ? "dp" : (mode == AM_DP_X ? "dp,X" : "dp,Y"),
                line->operand.expr_text);
        }
    }

    /* Ledger ASM-02.  The 65816 has NO absolute-indirect-long mode: `[expr]`
     * and `[expr],Y` take a one-byte direct-page OFFSET, and the CPU reads the
     * 24-bit pointer from D + that offset.  When `[label]` named a symbol that
     * is not a direct-page offset, the assembler emitted the two-byte DP form
     * with the operand set to the symbol's LOW BYTE -- `LDA [_ptr]` with `_ptr`
     * at segment offset $CD encoded `A7 CD`, rc=0, no warning, and neither
     * --strict-symbols nor --warn-mode caught it.
     *
     * A RELOCATABLE operand is always wrong here, not merely suspicious: the
     * emitted field is one byte, so there is no relocation that could later
     * carry a full address into it.  The existing DP-direct check below
     * excludes relocatable values on the grounds that they "become final at
     * link time and are validated then"; that reasoning does not extend to a
     * one-byte field, which is why this check is separate and stricter.
     *
     * This is the mechanism behind RT-02: twelve runtime routines dereference a
     * truncated pointer because the assembler accepted an operand the ISA
     * cannot express.  Making it an error is what lets the assembler find them
     * instead of a human reading listings. */
    /* Ledger ASM-42.  ...except that the premise above is not universally true:
     * the 65816 DOES have an absolute-indirect-long mode, on JMP/JML alone
     * (`JML [abs]`, opcode $DC, a TWO-byte operand -- lib65816's own table has
     * it).  `select_addr_mode` labels a bracketed operand AM_DP_INDIRECT_LONG
     * for every instruction, and the JMP -> JML conversion that fixes that up
     * runs at `emit_normal`, hundreds of lines below this guard.  So GS/OS
     * SCM.src's `jmp [handler_addr]` -- correct 65816, correctly encoded here as
     * `DC` + a 16-bit operand -- was rejected as a one-byte DP field, and
     * `jmp [$1234]` was told it "silently encodes $34" while in fact emitting
     * `DC 34 12`.  The whole module failed to assemble on a diagnostic that was
     * describing an encoding the assembler was not using.
     *
     * The precise condition is not a JMP special case: fire only when this
     * instruction ACTUALLY HAS the direct-page form the message describes. If
     * `lib65816_find_opcode` has no such opcode, the bracketed operand is not a
     * direct-page offset for this instruction and the guard's reasoning does not
     * apply to it. */
    const opcode_info_t *dp_form = lib65816_find_opcode(mnemonic, mode);

    if (gen->pass == 2 && !gen->layout_only &&
        (mode == AM_DP_INDIRECT_LONG || mode == AM_DP_INDIRECT_LONG_Y ||
         mode == AM_DP_INDIRECT      || mode == AM_DP_INDIRECT_Y ||
         mode == AM_DP_INDIRECT_X) && dp_form) {
        const char *form =
            (mode == AM_DP_INDIRECT_LONG)   ? "[dp]"   :
            (mode == AM_DP_INDIRECT_LONG_Y) ? "[dp],Y" :
            (mode == AM_DP_INDIRECT)        ? "(dp)"   :
            (mode == AM_DP_INDIRECT_Y)      ? "(dp),Y" : "(dp,X)";
        /* PROMOTED TO FATAL 2026-08-29, now that RT-02 has landed.
         *
         * This diagnostic fired 35 times on the shipped `stdlib/runtime/rt.s`
         * when it was introduced -- the mechanism behind RT-02, where twelve
         * runtime routines dereferenced a truncated pointer because the
         * assembler accepted an operand the ISA cannot express.  It stayed a
         * warning only because making it fatal would have stopped the runtime
         * building before that work existed.  All twelve are now converted to
         * the guarded PHD / LDA #_base / TCD / [<0] / PLD idiom and rt.s
         * assembles with zero such operands, so the guard can be absolute.
         *
         * `fatal_errors` (not `codegen_error`) because this must reach the exit
         * code: the whole shape of ASM-05 and LNK-02 in this ledger is a
         * diagnostic that reports a problem and changes nothing. There is no
         * correct encoding for this operand, so there is nothing to fall back
         * to and no reason to keep going. */
        char detail[1400];   /* EXT-07: form + expr_text (<=1023) never cut */
        /* Ledger ASM-75: an IMPORTED name (alone or plus a constant) is not
         * this module's relocatable address.  Its value is decided at link
         * time and is commonly an absolute direct-page equate of another
         * module (Apple's SCSI drivers' buff_ptr, the firmware's BASL), so
         * the operand takes the one-byte external-expression record the
         * direct forms already emit (`lda <Var`), and liblink range-checks
         * the resolved value against $FF.  The refusal below stays for a
         * relocatable symbol of this module (RT-02).  Since ASM-64 made an
         * undeclared name an import, such operands were refused outright. */
        bool dp_import = (expr_result.is_external ||
                          (expr_result.ext_in_expr &&
                           !expr_result.is_bare_symbol)) &&
                         expr_result.external_name[0];
        if (dp_import) {
            detail[0] = '\0';
        } else if (expr_result.is_relocatable) {
            /* NOTE, recorded rather than acted on.  The wording below --
             * "no relocation can carry it" -- is not accurate: the same
             * relocatable symbol in the NON-indirect direct-page forms both
             * assembles and emits a carrying record,
             *
             *     lda <Var    ->  $F6 cINTERSEG  size=1 shift=0 seg=2 segoff=0
             *     lda <Var,x  ->  same
             *
             * and liblink range-checks size==1 against $FF
             * (liblink_reloc_validate_value, relocation.c:382, live at :249).
             * So the field CAN be carried and CAN be checked at link time.
             *
             * The refusal here is nonetheless deliberate policy, not an
             * oversight -- ASM-26 ("SET / SETA / LCLA symbols are ABSOLUTE, not
             * relocatable") is registered as a test, and RT-02 is a real bug
             * this guard was raised to stop: twelve runtime routines
             * dereferencing a truncated pointer.  Indirect modes dereference
             * what they load, so getting it wrong is worse than for the direct
             * forms, which is a severity argument the representability argument
             * does not answer.
             *
             * Consequence to be aware of: Apple's ADBDriver.aii cannot assemble
             * as written.  Its page-zero storage is
             *     seg 'zdata' / ADBVarsZ record / MsgPtr ds.w 1 / endr
             * reached through `with ADBVarsZ,ADBVars` and dereferenced as
             * `lda (MsgPtr),y`, and IOP.make links @zdata at `-org $0001` so the
             * address is a direct-page one in fact.  Whether MPW's AsmIIGS
             * treats a record field under WITH as an absolute offset (which
             * would satisfy ASM-26 directly) is the question to settle, and it
             * needs MPW rather than reasoning. */
            snprintf(detail, sizeof(detail),
                "%s takes a one-byte direct-page offset, but '%s' is a "
                "relocatable symbol -- its address cannot fit the field and no "
                "relocation can carry it. Point the direct page at the pointer "
                "first (PHD / LDA #_base / TCD, then %s <0>) as ~SCMP does",
                form, line->operand.expr_text[0] ? line->operand.expr_text : "?",
                form);
        } else if (expr_result.is_resolved && value > 0xFF) {
            snprintf(detail, sizeof(detail),
                "%s operand $%X does not fit the one-byte direct-page field "
                "(silently encodes $%02X)", form, value, value & 0xFF);
        } else {
            detail[0] = '\0';
        }
        if (detail[0]) {
            codegen_error(gen, line->line_number, "%s", detail);
            gen->fatal_errors++;
        }
    }

    /* Catch DP-direct operand overflow on pass 2: when the user wrote
     * `LDA <274>` (force_dp) with a value that doesn't fit in the
     * 1-byte DP operand, lib65816_encode silently truncates `value &
     * 0xFF` and emits a wrong DP offset.  Warn so future libcg-style
     * misuses (where the caller emits `LDA n` thinking it'll be DP
     * but n exceeds 255) don't slip through quietly.  Only check
     * resolved, non-relocatable values — relocatable expressions
     * become final at link time and are validated then. */
    /* First-principles A5 / D2: an EXPLICIT `<` is the direct-page SELECTOR,
     * not a "this value is < $100" assertion.  The operand byte is the offset
     * from D, i.e. the low byte (GSOS.CDA.src: D = $BD00, `lda <gsos_dir_page,x`
     * with gsos_dir_page equ $00BD00 is `B5 00`).  So an explicit `<` is accepted
     * without a diagnostic in every strict-emit mode.  The inference path never
     * reaches this block with value > $FF (it only picks DP when the value
     * fits), so the diagnostic below remains for non-selector DP encodings. */
    if (gen->pass == 2 && !line->operand.force_dp &&
        expr_result.is_resolved && !expr_result.is_relocatable &&
        (mode == AM_DIRECT_PAGE || mode == AM_DP_X || mode == AM_DP_Y) &&
        value > 0xFF) {
        if (gen->strict_emit) {
            /* F-FAILLOUD: lossy DP-direct truncation -> located DIAG + error. */
            codegen_strict_diag(gen, line->line_number, line->error_column,
                line->operand.expr_text,
                "DP-direct operand $%X exceeds 1 byte (truncates to $%02X) — "
                "use LDA <$xx>,Y indirect-indexed via a DP self-pointer for "
                "large frames",
                value, value & 0xFF);
        } else {
            codegen_warning(gen, line->line_number,
                "DP-direct operand $%X exceeds 1 byte; truncating to $%02X "
                "(use LDA <$xx>,Y indirect-indexed via DP+$0C self-pointer "
                "for large frames)",
                value, value & 0xFF);
        }
    }

    /* M68K-style compound branch pseudo-instructions.
     * These expand to pairs of 65816 branches. */
    if (mnemonic >= I_BLE && mnemonic <= I_BLT && mode == AM_RELATIVE) {
        /* Compute the branch target from the first instruction's perspective.
         * BLE label: BCC rel(label-pc-2); BEQ rel(label-pc-4)
         * BGT label: BEQ +2; BCS rel(label-pc-4)
         * BHI: same as BGT (unsigned)
         * BLO: BCC rel  (alias)
         * BHS: BCS rel  (alias)
         * BLS: same as BLE (unsigned)
         * BGE: BCS rel  (alias, CMP doesn't set V)
         * BLT: BCC rel  (alias, CMP doesn't set V) */
        /* Simple aliases — map to single 65816 branch */
        if (mnemonic == I_BLO || mnemonic == I_BLT) {
            mnemonic = I_BCC; /* unsigned < or signed < after CMP */
            goto handle_branch;
        }
        if (mnemonic == I_BHS || mnemonic == I_BGE) {
            mnemonic = I_BCS; /* unsigned >= or signed >= after CMP */
            goto handle_branch;
        }
        /* Phase-consistent size reservation for the TRUE compound forms
         * (BLE/BLS and BGT/BHI — the aliases above already jumped away).  These
         * expand to either the 4-byte short or 7-byte long two-branch sequence,
         * and the choice depends on `value`.  On pass 1 an unresolved FORWARD
         * target evaluates to 0, so `value-(pc+k)` can falsely land in short
         * range and reserve 4 bytes while the settled pass-2 target needs 7 —
         * advancing PC without matching byte emission and phase-skewing every
         * later label.  Mirror the conditional-branch guard (handle_branch / the
         * Jxx path): reserve the worst-case 7 bytes on pass 1 and record the
         * expansion site (is_bra=false => the relaxer's 7->4 delta of -3), then
         * on pass 2 honor that reservation so both passes emit the same size
         * (long unless the relaxer tightened the site back to the 4-byte form). */
        bool cmpd_form = (mnemonic == I_BLE || mnemonic == I_BLS ||
                          mnemonic == I_BGT || mnemonic == I_BHI);
        if (cmpd_form && gen->pass == 1 && !expr_result.is_resolved) {
            record_expansion_site(gen, false, line->operand.expr_text);
            gen->pc += 7;   /* worst-case long compound form */
            return 0;
        }
        bool cmpd_reserved = false, cmpd_tight = false;
        if (cmpd_form && gen->pass == 2) {
            for (size_t eb = 0; eb < gen->expanded_branch_count; eb++) {
                if (gen->expanded_branch_segs[eb] == gen->segment &&
                    gen->expanded_branch_pcs[eb] == gen->pc) {
                    cmpd_reserved = true;
                    cmpd_tight = (gen->expanded_branch_tight &&
                                  gen->expanded_branch_tight[eb]);
                    break;
                }
            }
        }
        if (cg_rel_target_checkable(gen, line, &expr_result) &&
            cg_rel_target_crosses_bank(logical_pc, value)) {
            codegen_error(gen, line->line_number,
                "%s target $%06X is in program bank $%02X, but the branch is in "
                "bank $%02X; a relative branch cannot leave its program bank "
                "(use JML/JSL for a cross-bank transfer)",
                lib65816_mnemonic_str(mnemonic), (unsigned)(value & 0xFFFFFFu),
                (unsigned)((value >> 16) & 0xFFu), (unsigned)((logical_pc >> 16) & 0xFFu));
            return -1;
        }

        /* Compound: BLE / BLS → BCC target; BEQ target
         * Long-range: BEQ +3; BCS +3; BRL target (7 bytes) */
        if (mnemonic == I_BLE || mnemonic == I_BLS) {
            int32_t off1 = (int32_t)value - (int32_t)(logical_pc + 2);
            int32_t off2 = (int32_t)value - (int32_t)(logical_pc + 4);
            bool in_range = (off1 >= -128 && off1 <= 127 && off2 >= -128 && off2 <= 127);
            /* A site reserved long on pass 1 stays long unless the relaxer
             * tightened it, keeping pass-1 and pass-2 sizes identical. */
            if (cmpd_reserved) in_range = cmpd_tight;
            if (in_range) {
                if (gen->pass == 2) {
                    uint8_t buf[4];
                    buf[0] = 0x90; buf[1] = (uint8_t)(off1 & 0xFF); /* BCC */
                    buf[2] = 0xF0; buf[3] = (uint8_t)(off2 & 0xFF); /* BEQ */
                    codegen_emit(gen, buf, 4);
                } else {
                    gen->pc += 4;
                }
            } else {
                /* Long: BEQ +3; BCS +3; BRL target */
                if (gen->pass == 2) {
                    int32_t brl_off = (int32_t)value - (int32_t)(logical_pc + 7);
                    uint8_t buf[7];
                    buf[0] = 0xF0; buf[1] = 0x03;  /* BEQ +3 (skip BCS) */
                    buf[2] = 0xB0; buf[3] = 0x03;  /* BCS +3 (skip BRL) */
                    buf[4] = 0x82;                   /* BRL */
                    buf[5] = (uint8_t)(brl_off & 0xFF);
                    buf[6] = (uint8_t)((brl_off >> 8) & 0xFF);
                    codegen_emit(gen, buf, 7);
                } else {
                    gen->pc += 7;
                }
            }
            return 0;
        }
        /* Compound: BGT / BHI → BEQ +2; BCS target
         * Long-range: BEQ +5; BCC +3; BRL target (7 bytes) */
        if (mnemonic == I_BGT || mnemonic == I_BHI) {
            int32_t off_bcs = (int32_t)value - (int32_t)(logical_pc + 4);
            bool in_range = (off_bcs >= -128 && off_bcs <= 127);
            /* Honor the pass-1 long reservation (see the compound note above). */
            if (cmpd_reserved) in_range = cmpd_tight;
            if (in_range) {
                if (gen->pass == 2) {
                    uint8_t buf[4];
                    buf[0] = 0xF0; buf[1] = 0x02;                     /* BEQ +2 */
                    buf[2] = 0xB0; buf[3] = (uint8_t)(off_bcs & 0xFF); /* BCS */
                    codegen_emit(gen, buf, 4);
                } else {
                    gen->pc += 4;
                }
            } else {
                /* Long: BEQ +5; BCC +3; BRL target */
                if (gen->pass == 2) {
                    int32_t brl_off = (int32_t)value - (int32_t)(logical_pc + 7);
                    uint8_t buf[7];
                    buf[0] = 0xF0; buf[1] = 0x05;  /* BEQ +5 (skip BCC+BRL) */
                    buf[2] = 0x90; buf[3] = 0x03;  /* BCC +3 (skip BRL) */
                    buf[4] = 0x82;                   /* BRL */
                    buf[5] = (uint8_t)(brl_off & 0xFF);
                    buf[6] = (uint8_t)((brl_off >> 8) & 0xFF);
                    codegen_emit(gen, buf, 7);
                } else {
                    gen->pc += 7;
                }
            }
            return 0;
        }
    }
handle_branch:

    /* Handle relative branches (Iteration 47: auto BRA→BRL) */
    /* Ledger ASM-65.  A branch or PER to an external symbol has no
     * displacement the assembler can know; ORCA/M keeps it as a relative
     * expression for the linker (FSntx RL7 -> FKeep SKREL, a $EE record whose
     * origin is the field's own length).  asmiigs computed a displacement from
     * the symbol's placeholder value 0 and emitted it with no record: an
     * imported `brl ext` was a branch to offset 0 of the segment, exit 0.
     * Every size decision below is unchanged; the emitter rewrites only the
     * displacement field of the instruction that actually reaches the symbol. */
    gen->rel_ext_pending = false;
    gen->rel_xproc = false;
    if (gen->pass == 2 && gen->out_seg &&
        (mode == AM_RELATIVE || mode == AM_RELATIVE_LONG || mnemonic == I_PER) &&
        (expr_result.is_external ||
         (expr_result.ext_in_expr && !expr_result.is_bare_symbol)) &&
        expr_result.external_name[0] && expr_result.reloc_shift == 0) {
        gen->rel_ext_pending = true;
        safe_strcpy(gen->rel_ext_name, expr_result.external_name,
                    sizeof(gen->rel_ext_name));
        gen->rel_ext_addend = expr_result.value;
    }
    /* Ledger ASM-137.  A short branch into another PROC of this source was
     * measured in the file's packed order (codegen_flattened_pc) with no
     * record: right only if every module between them is linked.  MPW
     * LinkIIGS module selection drops modules -- Patch2 links
     * rects.asm.obj(...,ISTDRECT,FRRECT) without ERect, so iStdRect's
     * `bcc FrRect` landed 8 bytes past FrRect; Patch3's `bra enter470` 38.
     * The target is a module or ENTRY name (a GLOBAL of this object), so keep
     * it for the linker as a RELEXPR too.  Size decisions are unchanged.
     * Ledger ASM-156: a BRL too.  GSOS61-36 carried it as a 2-byte INTERSEG
     * the linker told from data by the $82 before the field, and so
     * HFS.FST's `DC.W ih_ref_num` after a word ending in $82 became a
     * displacement.  A BRL whose operand is not a bare name is written
     * against the nearest name before its target (cg_branch_anchor). */
    else if (gen->pass == 2 && gen->out_seg &&
             (mode == AM_RELATIVE || mode == AM_RELATIVE_LONG) &&
             expr_result.is_resolved &&
             expr_result.segment != 0 && expr_result.segment != gen->segment &&
             expr_result.reloc_shift == 0) {
        const symbol_t *anchor = NULL;
        bool anchor_is_operand = false;
        if (expr_result.is_bare_symbol) {
            symbol_t *ts = symtab_lookup(gen->symbols, line->operand.expr_text);
            if (ts && (ts->flags & SYMF_DEFINED) && ts->type == SYM_LABEL &&
                !(ts->flags & SYMF_ABSOLUTE) && ts->segment == expr_result.segment &&
                ((ts->flags & SYMF_EXPORTED) || codegen_is_entry_name(gen, ts->name) ||
                 cg_orca_segment_name(gen, ts)))   /* ASM-223 */
                anchor = ts, anchor_is_operand = true;
        }
        if (!anchor && mode == AM_RELATIVE_LONG)
            anchor = cg_branch_anchor(gen, expr_result.segment, (uint32_t)expr_result.value);
        if (anchor) {
            gen->rel_ext_pending = true;
            /* ASM-156: a bare operand keeps its own spelling (`brl endDraw`
             * after `ENTRY EndDraw`), which a decompile prints back verbatim;
             * the symbol table's first spelling does not round-trip. */
            safe_strcpy(gen->rel_ext_name,
                        anchor_is_operand ? line->operand.expr_text : anchor->name,
                        sizeof(gen->rel_ext_name));
            gen->rel_ext_addend = (int32_t)((uint32_t)expr_result.value - anchor->value);
            gen->rel_xproc = true;
            gen->rel_xproc_seg = (uint16_t)expr_result.segment;
            gen->rel_xproc_off = (uint32_t)expr_result.value;
        }
    }

    if (mode == AM_RELATIVE) {
        codegen_perproc_branch_override(gen, line, &value);

        if (cg_rel_target_checkable(gen, line, &expr_result) &&
            cg_rel_target_crosses_bank(logical_pc, value)) {
            codegen_error(gen, line->line_number,
                "%s target $%06X is in program bank $%02X, but the branch is in "
                "bank $%02X; a relative branch cannot leave its program bank "
                "(use JML/JSL for a cross-bank transfer)",
                lib65816_mnemonic_str(mnemonic), (unsigned)(value & 0xFFFFFFu),
                (unsigned)((value >> 16) & 0xFFu), (unsigned)((logical_pc >> 16) & 0xFFu));
            return -1;
        }
        /* A target in another PROC of this source is placed in the packed OMF
         * order (see codegen_flattened_pc).  Rebase it into THIS segment's
         * coordinates once, here, so the range check, the short form, and the
         * inverted+BRL forms below all measure the same displacement.
         *
         * Not in pass 1.  There a resolved cross-segment name is only a tentative
         * binding (a same-named label later in THIS PROC, which would win, has not
         * been seen yet) and later PROCs have no size; pass 1 only reserves bytes,
         * and the walks that follow re-measure with every binding final. */
        if (gen->pass == 2 && expr_result.is_resolved && expr_result.segment != 0 &&
            expr_result.segment != gen->segment) {
            uint32_t flat_target, flat_cur0;
            if (codegen_flattened_pc(gen, expr_result.segment, value, &flat_target) &&
                codegen_flattened_pc(gen, (uint16_t)gen->segment, 0, &flat_cur0))
                value = flat_target - flat_cur0;
        }
        int32_t offset = (int32_t)value - (int32_t)(logical_pc + 2);

        if (gen->pass == 2 && getenv("ASM_RELAX_LOCALS_DBG") &&
            line->operand.expr_text[0] == '@')
            fprintf(stderr, "[P2BR] '%s' val=$%06X pc=$%06X off=%d\n",
                    line->operand.expr_text, (unsigned)value,
                    (unsigned)logical_pc, (int)offset);

        /* Bug 311: On pass 1, unresolved symbols return value=0.  When PC < 128,
         * offset = 0-(PC+2) falsely appears in-range (-128..127).  Reserve 5 bytes
         * for ALL unresolved conditional branches on pass 1, BEFORE the range
         * check, so label addresses are consistent between passes.
         *
         * Exception: if the target is a macro-local mangled @NAME@M<id>
         * label (see macros.c @-label mangling), it is guaranteed to live
         * inside the current macro body — almost always <128 bytes away.
         * Reserving 5 bytes for these ballooning expansions pushes the
         * surrounding short branches out of range (e.g. MacRez.asm's
         * many bcsl calls made bcs @ErrDone unreachable).  Emit the
         * 2-byte short form instead. */
        /* Ledger ASM-105.  --no-branch-expand is MPW AsmIIGS's rule: a branch is
         * always its 2-byte form, and only a branch out of range in the final
         * layout is an error.  Pass 1 still reserved 5 bytes for every forward
         * branch, and its out-of-range path still chose the long form, so the
         * provisional layout was the expanding one and the final pass reported
         * in-range branches as errors (GSFirmware Monitor: 100). */
        if (gen->pass == 1 && !expr_result.is_resolved && !gen->no_branch_expand) {
            /* Macro-mangled @NAME@M<id> targets are always close (inside the
             * same macro body) — skip the 5-byte reservation so the compact
             * bcc-skip-brl expansion of user macros like bcsl matches MPW's
             * actual 5-byte output.  Other @-local targets still get the
             * conservative 5-byte reservation (needed to keep pass 1 and
             * pass 2 sizes in sync — see Bug 311).
             */
            bool is_macro_local = false;
            {   /* operand.expr_text is an array: always present */
                const char *op = line->operand.expr_text;
                while (*op == ' ' || *op == '\t') op++;
                if (*op == '@') {
                    const char *rest = strstr(op + 1, "@M");
                    if (rest) {
                        const char *digit = rest + 2;
                        if (*digit >= '0' && *digit <= '9') {
                            is_macro_local = true;
                        }
                    }
                }
            }

            if (!is_macro_local) {
                mnemonic_t inv = I_INVALID;
                switch (mnemonic) {
                    case I_BEQ: inv = I_BNE; break;
                    case I_BNE: inv = I_BEQ; break;
                    case I_BCC: inv = I_BCS; break;
                    case I_BCS: inv = I_BCC; break;
                    case I_BMI: inv = I_BPL; break;
                    case I_BPL: inv = I_BMI; break;
                    case I_BVC: inv = I_BVS; break;
                    case I_BVS: inv = I_BVC; break;
                    default: break;
                }
                if (inv != I_INVALID) {
                    record_expansion_site(gen, false, line->operand.expr_text);
                    gen->pc += 5;  /* Reserve worst-case: inverted (2) + BRL (3) */
                    return 0;
                }
                /* BRA with unresolved target: reserve 3 bytes (BRL) and record site */
                if (mnemonic == I_BRA) {
                    record_expansion_site(gen, true, line->operand.expr_text);
                    gen->pc += 3;  /* Reserve BRL size */
                    return 0;
                }
            }
            /* Macro-local target: fall through to short-form 2-byte emit */
        }

        /* ASM-105: in a provisional layout (pass 1, a settle walk) a strict-mode
         * branch keeps its 2-byte form whatever the provisional offset. */
        bool strict_provisional = gen->no_branch_expand &&
                                  (gen->pass == 1 || gen->layout_only);
        if ((offset < -128 || offset > 127) && !strict_provisional) {
            if (gen->pass == 2 && getenv("ASM_RELAX_LOCALS_DBG") &&
                line->operand.expr_text[0] == '@')
                fprintf(stderr, "[P2OOR] '%s' val=$%06X pc=$%06X off=%d outer=%u\n",
                        line->operand.expr_text, (unsigned)value,
                        (unsigned)logical_pc, (int)offset, (unsigned)gen->outer_label_id);
            /* Strict mode: error instead of auto-expand */
            if (gen->no_branch_expand) {
                if (gen->pass == 2) {
                    codegen_error(gen, line->line_number,
                        "Branch target out of range (use --no-branch-expand=false to auto-expand)");
                    return -1;
                }
            }
            /* Branch out of range - try long branch if available */
            const opcode_info_t *long_info = lib65816_find_opcode(mnemonic, AM_RELATIVE_LONG);
            if (long_info) {
                /* Use long branch instead */
                mode = AM_RELATIVE_LONG;
                offset = (int32_t)value - (int32_t)(logical_pc + 3);
                value = (uint32_t)(offset & 0xFFFF);
                if (gen->pass == 2) {
                    codegen_warning(gen, line->line_number,
                        "Short branch out of range, using long branch");
                }
            } else if (mnemonic == I_BRA) {
                /* BRA has no long form - auto-convert to BRL (MPW compatible) */
                const opcode_info_t *brl_info = lib65816_find_opcode(I_BRL, AM_RELATIVE_LONG);
                if (brl_info && expr_result.is_resolved) {
                    int32_t brl_offset = (int32_t)value - (int32_t)(logical_pc + 3);
                    if (gen->pass == 2) {
                        if (codegen_cpu_has_brl(gen)) {
                            result->bytes[0] = brl_info->opcode;
                            result->bytes[1] = (uint8_t)(brl_offset & 0xFF);
                            result->bytes[2] = (uint8_t)((brl_offset >> 8) & 0xFF);
                        } else {
                            result->bytes[0] = 0x4C;    /* JMP abs */
                            result->bytes[1] = (uint8_t)(value & 0xFF);
                            result->bytes[2] = (uint8_t)((value >> 8) & 0xFF);
                        }
                        result->size = 3;
                        codegen_emit_instr(gen, result->bytes, result->size);
                        /* Say which instruction was actually substituted. The old
                         * text claimed BRL unconditionally, including on a 65C02
                         * where BRL does not exist and the code above correctly
                         * emits JMP instead. On the 65C02 opcode $82 (BRL) is a
                         * two-byte NOP, so "using BRL" on that target reads as a
                         * silent-miscompile warning about a bug that is not there. */
                        codegen_warning(gen, line->line_number,
                            "BRA target out of range, relaxed to %s",
                            (result->bytes[0] == 0x4C) ? "JMP abs" : "BRL");
                    } else {
                        /* ASM-79: a resolved BRA that is out of range only in
                         * pass 1's layout is a site the relaxer may tighten. */
                        if (gen->pass == 1 && !branch_target_is_macro_local(line->operand.expr_text))
                            record_expansion_site(gen, true, line->operand.expr_text);
                        gen->pc += 3;
                    }
                    return 0;
                }
            } else {
                /* No long branch available - auto-expand conditional branches */
                /* This is MPW IIgs compatible behavior */
                mnemonic_t inverted = I_INVALID;
                switch (mnemonic) {
                    case I_BEQ: inverted = I_BNE; break;
                    case I_BNE: inverted = I_BEQ; break;
                    case I_BCC: inverted = I_BCS; break;
                    case I_BCS: inverted = I_BCC; break;
                    case I_BMI: inverted = I_BPL; break;
                    case I_BPL: inverted = I_BMI; break;
                    case I_BVC: inverted = I_BVS; break;
                    case I_BVS: inverted = I_BVC; break;
                    default: break;
                }
                
                if (inverted != I_INVALID &&
                    (expr_result.is_resolved || gen->pass == 2)) {
                    /* Emit inverted branch + BRL.  Allow unresolved externals
                     * in pass 2 too: the linker will fix the BRL offset up
                     * to the real target address.  MacRez.asm's
                     * `bne Decompress` references a symbol that lives in
                     * another module; MPW handles this the same way. */
                    const opcode_info_t *inv_info = lib65816_find_opcode(inverted, AM_RELATIVE);
                    const opcode_info_t *brl_info = lib65816_find_opcode(I_BRL, AM_RELATIVE_LONG);

                    if (inv_info && brl_info) {
                        int32_t brl_offset = (int32_t)value - (int32_t)(logical_pc + 5);

                        if (gen->pass == 2) {
                            result->bytes[0] = inv_info->opcode;
                            result->bytes[1] = 3;  /* Skip BRL (3 bytes) */
                            if (codegen_cpu_has_brl(gen)) {
                                result->bytes[2] = brl_info->opcode;
                                result->bytes[3] = (uint8_t)(brl_offset & 0xFF);
                                result->bytes[4] = (uint8_t)((brl_offset >> 8) & 0xFF);
                            } else {
                                result->bytes[2] = 0x4C;    /* JMP abs */
                                result->bytes[3] = (uint8_t)(value & 0xFF);
                                result->bytes[4] = (uint8_t)((value >> 8) & 0xFF);
                            }
                            result->size = 5;
                            codegen_emit_instr(gen, result->bytes, result->size);
                        } else {
                            /* ASM-79.  A resolved (backward) branch can be out of
                             * range only because pass 1 still reserves 5 bytes for
                             * every forward branch in between.  Record it as a site
                             * so the relaxer models it and may tighten it; unrecorded,
                             * the relaxer kept it 5 bytes while the settle walk
                             * emitted 2, and every later label in its model was 3
                             * bytes high (Applesoft `BNE KLOOP`). */
                            if (gen->pass == 1 && !branch_target_is_macro_local(line->operand.expr_text))
                                record_expansion_site(gen, false, line->operand.expr_text);
                            gen->pc += 5;
                        }
                        return 0;
                    }
                }

                /* Can't auto-expand - report error (pass 1 unresolved handled above) */
                if (gen->pass == 2) {
                    if (mnemonic == I_BRA) {
                        codegen_error(gen, line->line_number,
                            "BRA target out of range (use BRL for long branches)");
                    } else {
                        codegen_error(gen, line->line_number,
                            "Branch target out of range (consider inverting condition + BRL)");
                    }
                    return -1;
                }
            }
            if (gen->pass != 2) {
                /* Pass 1: use estimated size (may resolve in pass 2) */
                value = 0;
            }
        } else {
            /* Bug 311: On pass 2, check if this site was reserved as 5 bytes on pass 1.
             * If so, emit inverted+BRL even though target is in range, to maintain
             * consistent sizing between pass 1 (label computation) and pass 2 (code gen). */
            if (gen->pass == 2 && gen->expanded_branch_count > 0) {
                for (size_t eb = 0; eb < gen->expanded_branch_count; eb++) {
                    if (gen->expanded_branch_segs[eb] == gen->segment &&
                        gen->expanded_branch_pcs[eb] == gen->pc) {
                        /* This site was 5 bytes on pass 1 — force expansion */
                        mnemonic_t inv = I_INVALID;
                        switch (mnemonic) {
                            case I_BEQ: inv = I_BNE; break;
                            case I_BNE: inv = I_BEQ; break;
                            case I_BCC: inv = I_BCS; break;
                            case I_BCS: inv = I_BCC; break;
                            case I_BMI: inv = I_BPL; break;
                            case I_BPL: inv = I_BMI; break;
                            case I_BVC: inv = I_BVS; break;
                            case I_BVS: inv = I_BVC; break;
                            default: break;
                        }
                        if (inv != I_INVALID) {
                            /* ASM-FIX-001 Phase 2: if relaxation tightened
                             * this conditional site, emit the 2-byte short
                             * form directly instead of the 5-byte inverted+
                             * BRL trampoline. */
                            bool emit_short = (gen->expanded_branch_tight &&
                                               gen->expanded_branch_tight[eb]);
                            if (emit_short) {
                                const opcode_info_t *short_info =
                                    lib65816_find_opcode(mnemonic, AM_RELATIVE);
                                if (short_info) {
                                    int32_t sh_off = (int32_t)value -
                                                     (int32_t)(logical_pc + 2);
                                    if (getenv("ASM_RELAX_LOCALS_DBG"))
                                        fprintf(stderr, "[EMT] eb=%zu val=$%06X pc=$%06X off=%d%s\n",
                                                eb, (unsigned)value, (unsigned)logical_pc, (int)sh_off,
                                                ((sh_off < -128 || sh_off > 127) ? " OUT-OF-RANGE" : ""));
                                    /* SIG-028: never emit an
                                     * out-of-range short — a late @-back-out/regrow can
                                     * perturb a tightened plain forward site's target. Fall
                                     * through to the 5-byte inverted+BRL form below. */
                                    if (!(sh_off < -128 || sh_off > 127)) {
                                        result->bytes[0] = short_info->opcode;
                                        result->bytes[1] = (uint8_t)(sh_off & 0xFF);
                                        result->size = 2;
                                        codegen_emit_instr(gen, result->bytes, result->size);
                                        return 0;
                                    }
                                }
                            }
                            const opcode_info_t *inv_info = lib65816_find_opcode(inv, AM_RELATIVE);
                            const opcode_info_t *brl_info = lib65816_find_opcode(I_BRL, AM_RELATIVE_LONG);
                            if (inv_info && brl_info) {
                                int32_t brl_off = (int32_t)value - (int32_t)(logical_pc + 5);
                                result->bytes[0] = inv_info->opcode;
                                result->bytes[1] = 3;
                                if (codegen_cpu_has_brl(gen)) {
                                    result->bytes[2] = brl_info->opcode;
                                    result->bytes[3] = (uint8_t)(brl_off & 0xFF);
                                    result->bytes[4] = (uint8_t)((brl_off >> 8) & 0xFF);
                                } else {
                                    result->bytes[2] = 0x4C;    /* JMP abs */
                                    result->bytes[3] = (uint8_t)(value & 0xFF);
                                    result->bytes[4] = (uint8_t)((value >> 8) & 0xFF);
                                }
                                result->size = 5;
                                codegen_emit_instr(gen, result->bytes, result->size);
                                return 0;
                            }
                        }
                        /* BRA: was reserved as 3 bytes (BRL) on pass 1.
                         * ASM-FIX-001: if relaxation tightened this site,
                         * emit the 2-byte short form instead. */
                        if (mnemonic == I_BRA) {
                            bool emit_short = (gen->expanded_branch_tight &&
                                               gen->expanded_branch_tight[eb]);
                            if (emit_short) {
                                const opcode_info_t *bra_info =
                                    lib65816_find_opcode(I_BRA, AM_RELATIVE);
                                if (bra_info) {
                                    int32_t bra_off = (int32_t)value -
                                                      (int32_t)(logical_pc + 2);
                                    if (getenv("ASM_RELAX_LOCALS_DBG"))
                                        fprintf(stderr, "[EMT] eb=%zu val=$%06X pc=$%06X off=%d BRA\n",
                                                eb, (unsigned)value, (unsigned)logical_pc, (int)bra_off);
                                    result->bytes[0] = bra_info->opcode;
                                    result->bytes[1] = (uint8_t)(bra_off & 0xFF);
                                    result->size = 2;
                                    codegen_emit_instr(gen, result->bytes, result->size);
                                    return 0;
                                }
                            }
                            const opcode_info_t *brl_info = lib65816_find_opcode(I_BRL, AM_RELATIVE_LONG);
                            if (brl_info) {
                                int32_t brl_off = (int32_t)value - (int32_t)(logical_pc + 3);
                                if (codegen_cpu_has_brl(gen)) {
                                    result->bytes[0] = brl_info->opcode;
                                    result->bytes[1] = (uint8_t)(brl_off & 0xFF);
                                    result->bytes[2] = (uint8_t)((brl_off >> 8) & 0xFF);
                                } else {
                                    result->bytes[0] = 0x4C;    /* JMP abs */
                                    result->bytes[1] = (uint8_t)(value & 0xFF);
                                    result->bytes[2] = (uint8_t)((value >> 8) & 0xFF);
                                }
                                result->size = 3;
                                codegen_emit_instr(gen, result->bytes, result->size);
                                return 0;
                            }
                        }
                        break;
                    }
                }
            }
            value = (uint32_t)(offset & 0xFF);
        }
    } else if (mode == AM_RELATIVE_LONG) {
        /* per-PROC plain alias (BRL extension — delta #3 root, workflow 3/3-CONFIRMED
         * + POKE-boot-forward-to-DESKTOP): a DIRECT `brl <bareLabel>` is already
         * AM_RELATIVE_LONG, so it is NOT relaxed and SKIPS the AM_RELATIVE override at
         * line 2147 (and, being relative, the JMP/JML override at 1819). It must still
         * bind the SAME-PROC instance of a plain label reused across PROCs — exactly like
         * the short-branch / jmp / jml paths already do — otherwise it binds the far
         * first-def (Loader `old_loader` = `_s2_old_loader` @$01A97E) instead of the
         * proc-local (`_s2_l22_old_loader` @$01B4FA). The System Loader's Restart.a:41
         * `brl old_loader` then wild-jumped to 01/A97E -> ROL/COP -> the ROM boot-fail
         * handler FF/A3FE -> DisposeHandle -> the EMStatus idle poll, so the owned GS/OS
         * boot never reached the Finder desktop. A no-op unless a per-PROC alias
         * exists (bare label only). */
        codegen_perproc_branch_override(gen, line, &value);

        if (cg_rel_target_checkable(gen, line, &expr_result) &&
            cg_rel_target_crosses_bank(logical_pc, value)) {
            codegen_error(gen, line->line_number,
                "%s target $%06X is in program bank $%02X, but the branch is in "
                "bank $%02X; a relative branch cannot leave its program bank "
                "(use JML/JSL for a cross-bank transfer)",
                lib65816_mnemonic_str(mnemonic), (unsigned)(value & 0xFFFFFFu),
                (unsigned)((value >> 16) & 0xFFu), (unsigned)((logical_pc >> 16) & 0xFFu));
            return -1;
        }
        /* GSOS61-36.  A BRL into another segment stays a BRL ($82).  The
         * displacement is not knowable until the linker places both ends,
         * so the operand is zero here.  Rewriting this to JMP absolute
         * stays in the program bank and drops the branch MPW emits.  A
         * same-segment BRL is still the baked displacement.
         *
         * Ledger ASM-156.  The reference is a RELEXPR naming the target:
         * ASM-65 for an import, ASM-137 for an EXPORT or ENTRY name in
         * another PROC.  GSOS61-36 wrote a 2-byte INTERSEG or EXPR that the
         * linker told from data only by the $82 before the field; a
         * `DC.W far_label` after a word ending in $82 (HFS.FST's handler
         * table) then became a displacement.  A target with no name for the
         * linker to resolve is refused rather than written that way. */
        if (mnemonic == I_BRL &&
            ((expr_result.is_external && expr_result.external_name[0]) ||
             (expr_result.is_resolved && expr_result.segment != 0 &&
              expr_result.segment != gen->segment))) {
            if (gen->pass == 2 && !gen->layout_only && !gen->rel_ext_pending)
                codegen_error(gen, line->line_number,
                              "BRL to '%s' in another segment needs a target the "
                              "linker can name: EXPORT or ENTRY it, or IMPORT it",
                              line->operand.expr_text);
            value = 0;
        } else {
            int32_t offset = (int32_t)value - (int32_t)(logical_pc + 3);
            value = (uint32_t)(offset & 0xFFFF);
        }
    }

    /* Force correct addressing mode for instructions that only support one mode */
    /* JMP >label (force long) should use JML instead since JMP doesn't support absolute long */
    if (mnemonic == I_JMP && mode == AM_ABSOLUTE_LONG) {
        mnemonic = I_JML;
    }
    /* JSR >label (force long) should use JSL instead */
    if (mnemonic == I_JSR && mode == AM_ABSOLUTE_LONG) {
        mnemonic = I_JSL;
    }
    /* MPW IIgs allows PEI expr without parentheses - coerce to indirect */
    if (mnemonic == I_PEI && mode != AM_DP_INDIRECT) {
        mode = AM_DP_INDIRECT;
    }
    /* PEA always pushes absolute 16-bit value */
    if (mnemonic == I_PEA && mode == AM_DIRECT_PAGE) {
        mode = AM_ABSOLUTE;
    }
    /* PER is PC-relative long (similar to BRL but pushes result) */
    if (mnemonic == I_PER && (mode == AM_ABSOLUTE || mode == AM_DIRECT_PAGE)) {
        mode = AM_RELATIVE_LONG;

    if (cg_rel_target_checkable(gen, line, &expr_result) &&
        cg_rel_target_crosses_bank(logical_pc, value)) {
        codegen_error(gen, line->line_number,
            "%s target $%06X is in program bank $%02X, but the branch is in "
            "bank $%02X; a relative branch cannot leave its program bank "
            "(use JML/JSL for a cross-bank transfer)",
            lib65816_mnemonic_str(mnemonic), (unsigned)(value & 0xFFFFFFu),
            (unsigned)((value >> 16) & 0xFFu), (unsigned)((logical_pc >> 16) & 0xFFu));
        return -1;
    }
        int32_t offset = (int32_t)value - (int32_t)(logical_pc + 3);
        value = (uint32_t)(offset & 0xFFFF);
    }

    const opcode_info_t *info = NULL;

    /* EXT32: Handle AM_ABSOLUTE_Y_LONG specially (no opcode table entry) */
    if (mode == AM_ABSOLUTE_Y_LONG) {
        /* Verify mnemonic supports absolute,Y (used as base) */
        const opcode_info_t *abs_y_info = lib65816_find_opcode(mnemonic, AM_ABSOLUTE_Y);
        if (!abs_y_info) {
            codegen_error(gen, line->line_number, "No absolute,Y mode for %s",
                         lib65816_mnemonic_str(mnemonic));
            return -1;
        }
        if (codegen_strict_iigs_target(gen)) {
            return codegen_reject_iigs_long_mode(
                gen, result, mode, line->line_number,
                "no long,Y addressing on the 65816 -- there is no such"
                " opcode. Use long,X (e.g. `txy` then `sta >sym,x`), or an"
                " absolute,Y access with the data bank already set. This"
                " form exists only on the EXT32 target, where it is a WDM"
                " prefix encoding.");
        }
        /* Validate for EXT32 target; fall back to absolute,Y otherwise */
        if (gen->cpu_target != CPU_EXT32) {
            /* Downgrade: absolute long,Y → absolute,Y (bank byte discarded) */
            mode = AM_ABSOLUTE_Y;
            info = abs_y_info;
            value &= 0xFFFF;
            if (gen->pass == 2) {
                codegen_warning(gen, line->line_number,
                    "no long,Y addressing on the 65816; the bank byte is"
                    " being DISCARDED and this is assembling as absolute,Y"
                    " against the current data bank. Use long,X (`txy` then"
                    " `>sym,x`) if the bank matters.");
            }
            goto emit_normal;
        }
        /* Encode using special WDM prefix encoding */
        int size;
        if (lib65816_encode(mnemonic, mode, value,
                            gen->cpu_state.m_flag, gen->cpu_state.x_flag,
                            codegen_effective_e32_flag(gen),
                            result->bytes, &size) < 0) {
            codegen_error(gen, line->line_number, "Encoding error");
            return -1;
        }
        result->size = size;
        if (gen->pass == 2) {
            codegen_emit_instr(gen, result->bytes, result->size);
            /* EXT32 absolute-long,Y is encoded as a 2-byte WDM prefix followed
             * by the 3-byte long operand.  This path used to return without
             * emitting a relocation, so a relocatable operand (segment-relative
             * label, cross-segment, or extern) was frozen at its within-segment
             * offset by the linker.  Emit the operand fixup here, mirroring the
             * normal-path reloc block: the operand is the TRAILING 3 bytes, so
             * the segment-DATA-relative offset is (running pc - ORG - 3). */
            uint32_t reloc_offset = codegen_reloc_cursor(gen) - 3;
            bool emit_ext_ref = (expr_result.is_external ||
                                 (expr_result.ext_in_expr &&
                                  !expr_result.is_bare_symbol)) &&
                                expr_result.external_name[0];
            if (emit_ext_ref) {
                if (gen->out_seg &&
                    !gen->layout_only) {
                    codegen_add_extern_expr(gen, reloc_offset, 3,
                                               (uint8_t)expr_result.reloc_shift, &expr_result);
                }
            } else if (expr_result.is_resolved && expr_result.segment != 0) {
                if (expr_result.segment != gen->segment)
                    codegen_reloc_interseg(gen, reloc_offset, 3,
                                           expr_result.segment, value,
                                           expr_result.reloc_shift, &expr_result);
                else if (!gen->temporg_active)
                    codegen_reloc(gen, reloc_offset, 3, value,
                                  expr_result.reloc_shift, &expr_result);
            }
        } else {
            gen->pc += result->size;
        }
        return 0;
    }

    /* Find opcode */
emit_normal:
    info = lib65816_find_opcode(mnemonic, mode);
    
    /* Auto-convert JMP [addr] to JML [addr] - JMP doesn't support indirect long */
    if (!info && mnemonic == I_JMP && 
        (mode == AM_ABSOLUTE_INDIRECT_LONG || mode == AM_DP_INDIRECT_LONG)) {
        mnemonic = I_JML;
        mode = AM_ABSOLUTE_INDIRECT_LONG;
        info = lib65816_find_opcode(mnemonic, mode);
        if (info && gen->pass == 2) {
            codegen_warning(gen, line->line_number,
                "JMP [addr] converted to JML [addr] (indirect long)");
        }
    }
    
    /* Fallback: if instruction doesn't support absolute long, downgrade to
     * absolute.  Matches ORCA/M behaviour — .L / > on instructions without a
     * long addressing mode silently uses the available shorter mode.  The
     * bank byte is discarded; the programmer is responsible for setting DBR.
     *
     * F-FAILLOUD NOTE: the strict-emit escalation below is a LATENT defensive
     * guard. On the default 65816 target the strict-iigs reject path above
     * fires FIRST, and on a non-65816 target the long-addressing instruction is
     * itself rejected — so the bank-discard branch is not reachable from normal
     * asmiigs usage and cannot fire on the corpus (byte-safe by construction).
     * It is kept (rather than e2e-tested) so that IF a future addressing-mode
     * change makes this path live, the silent bank discard is fail-loud, not
     * silent. The DP-direct / MNOTE / ACTR sites ARE reachable + e2e-tested. */
    if (!info && mode == AM_ABSOLUTE_LONG) {
        const opcode_info_t *fb = lib65816_find_opcode(mnemonic, AM_ABSOLUTE);
        if (fb) {
            if (codegen_strict_iigs_target(gen)) {
                char err[128];
                snprintf(err, sizeof(err),
                    "%s has no absolute-long form on 65816 target",
                    lib65816_mnemonic_str(mnemonic));
                return codegen_reject_iigs_long_mode(
                    gen, result, mode, line->line_number, err);
            }
            uint32_t pre_mask = value;
            info = fb;
            mode = AM_ABSOLUTE;
            value &= 0xFFFF;
            if (gen->pass == 2) {
                if (gen->strict_emit && pre_mask > 0xFFFF) {
                    /* F-FAILLOUD: the bank byte is silently discarded. */
                    codegen_strict_diag(gen, line->line_number,
                        line->error_column, line->operand.expr_text,
                        "%s has no absolute-long form: bank byte of $%06X "
                        "silently dropped (emitting absolute $%04X) — DBR must "
                        "already select the bank",
                        lib65816_mnemonic_str(mnemonic), pre_mask, value);
                } else {
                    codegen_warning(gen, line->line_number,
                        "%s has no absolute-long form; using absolute (ensure DBR is correct)",
                        lib65816_mnemonic_str(mnemonic));
                }
            }
        }
    }
    if (!info && mode == AM_ABSOLUTE_X_LONG) {
        const opcode_info_t *fb = lib65816_find_opcode(mnemonic, AM_ABSOLUTE_X);
        if (fb) {
            if (codegen_strict_iigs_target(gen)) {
                char err[128];
                snprintf(err, sizeof(err),
                    "%s has no absolute-long,X form on 65816 target",
                    lib65816_mnemonic_str(mnemonic));
                return codegen_reject_iigs_long_mode(
                    gen, result, mode, line->line_number, err);
            }
            uint32_t pre_mask = value;
            info = fb;
            mode = AM_ABSOLUTE_X;
            value &= 0xFFFF;
            if (gen->pass == 2) {
                if (gen->strict_emit && pre_mask > 0xFFFF) {
                    /* F-FAILLOUD: the bank byte is silently discarded. */
                    codegen_strict_diag(gen, line->line_number,
                        line->error_column, line->operand.expr_text,
                        "%s has no absolute-long,X form: bank byte of $%06X "
                        "silently dropped (emitting absolute,X $%04X) — DBR "
                        "must already select the bank",
                        lib65816_mnemonic_str(mnemonic), pre_mask, value);
                } else {
                    codegen_warning(gen, line->line_number,
                        "%s has no absolute-long,X form; using absolute,X (ensure DBR is correct)",
                        lib65816_mnemonic_str(mnemonic));
                }
            }
        }
    }

    /* Auto-expand pseudo-instructions that use addressing modes the 65816
     * doesn't support for a given mnemonic.  These are common in ORCA/M-style
     * source and were likely handled by the original assembler. */

    /* STZ [dp],Y  → PHA / LDA #0 / STA [dp],Y / PLA */
    if (!info && mnemonic == I_STZ &&
        (mode == AM_DP_INDIRECT_LONG_Y || mode == AM_DP_INDIRECT_Y ||
         mode == AM_DP_INDIRECT_LONG || mode == AM_DP_INDIRECT)) {
        uint8_t dp_byte = (uint8_t)(value & 0xFF);
        bool m16 = !gen->cpu_state.m_flag;  /* m_flag=0 means 16-bit */
        int exp_size;
        if (mode == AM_DP_INDIRECT_LONG_Y || mode == AM_DP_INDIRECT_LONG) {
            /* STA [dp],Y = $97 dp  or  STA [dp] = $87 dp */
            uint8_t sta_op = (mode == AM_DP_INDIRECT_LONG_Y) ? 0x97 : 0x87;
            exp_size = m16 ? 7 : 6;  /* PHA(1) + LDA#0(2or3) + STA(2) + PLA(1) */
            if (gen->pass == 2) {
                uint8_t buf[8];
                int pos = 0;
                buf[pos++] = 0x48;          /* PHA */
                buf[pos++] = 0xA9;          /* LDA # */
                buf[pos++] = 0x00;
                if (m16) buf[pos++] = 0x00;
                buf[pos++] = sta_op;
                buf[pos++] = dp_byte;
                buf[pos++] = 0x68;          /* PLA */
                codegen_emit(gen, buf, (size_t)pos);
                codegen_warning(gen, line->line_number,
                    "STZ %s auto-expanded to PHA/LDA#0/STA/PLA",
                    (mode == AM_DP_INDIRECT_LONG_Y) ? "[dp],Y" : "[dp]");
            } else {
                gen->pc += (uint32_t)exp_size;
            }
            return 0;
        } else {
            /* STA (dp),Y = $91 dp  or  STA (dp) = $92 dp */
            uint8_t sta_op = (mode == AM_DP_INDIRECT_Y) ? 0x91 : 0x92;
            exp_size = m16 ? 7 : 6;
            if (gen->pass == 2) {
                uint8_t buf[8];
                int pos = 0;
                buf[pos++] = 0x48;
                buf[pos++] = 0xA9;
                buf[pos++] = 0x00;
                if (m16) buf[pos++] = 0x00;
                buf[pos++] = sta_op;
                buf[pos++] = dp_byte;
                buf[pos++] = 0x68;
                codegen_emit(gen, buf, (size_t)pos);
                codegen_warning(gen, line->line_number,
                    "STZ (dp),Y auto-expanded to PHA/LDA#0/STA/PLA");
            } else {
                gen->pc += (uint32_t)exp_size;
            }
            return 0;
        }
    }

    /* STZ abs,Y  → PHA / LDA #0 / STA abs,Y / PLA
     * The 65816 has STZ abs,X ($9E) but NOT STZ abs,Y.  STA abs,Y = $99. */
    if (!info && mnemonic == I_STZ && mode == AM_ABSOLUTE_Y) {
        bool m16 = !gen->cpu_state.m_flag;
        int exp_size = m16 ? 8 : 7;  /* PHA(1) + LDA#0(2or3) + STA abs,Y(3) + PLA(1) */
        if (gen->pass == 2) {
            uint8_t buf[8];
            int pos = 0;
            buf[pos++] = 0x48;              /* PHA */
            buf[pos++] = 0xA9;              /* LDA # */
            buf[pos++] = 0x00;
            if (m16) buf[pos++] = 0x00;
            buf[pos++] = 0x99;              /* STA abs,Y */
            buf[pos++] = (uint8_t)(value & 0xFF);
            buf[pos++] = (uint8_t)((value >> 8) & 0xFF);
            buf[pos++] = 0x68;              /* PLA */
            codegen_emit(gen, buf, (size_t)pos);
            codegen_warning(gen, line->line_number,
                "STZ abs,Y auto-expanded to PHA/LDA#0/STA abs,Y/PLA");
        } else {
            gen->pc += (uint32_t)exp_size;
        }
        return 0;
    }

    /* LDX d,S / LDY d,S  → PHA / LDA (d+adj),S / TAX or TAY / PLA
     * Stack offset is adjusted by the PHA push size (2 for M=0, 1 for M=1). */
    if (!info && (mnemonic == I_LDX || mnemonic == I_LDY) &&
        mode == AM_STACK_RELATIVE) {
        bool m16 = !gen->cpu_state.m_flag;
        uint8_t push_adj = m16 ? 2 : 1;
        uint8_t adj_offset = (uint8_t)((value & 0xFF) + push_adj);
        uint8_t transfer_op = (mnemonic == I_LDX) ? 0xAA : 0xA8;  /* TAX or TAY */
        int exp_size = 5;  /* PHA(1) + LDA d,S(2) + TAX/TAY(1) + PLA(1) */
        if (gen->pass == 2) {
            uint8_t buf[5];
            buf[0] = 0x48;             /* PHA */
            buf[1] = 0xA3;             /* LDA d,S */
            buf[2] = adj_offset;
            buf[3] = transfer_op;      /* TAX or TAY */
            buf[4] = 0x68;             /* PLA */
            codegen_emit(gen, buf, 5);
            codegen_warning(gen, line->line_number,
                "%s d,S auto-expanded to PHA/LDA/T%cX/PLA (offset adjusted +%d)",
                lib65816_mnemonic_str(mnemonic),
                (mnemonic == I_LDX) ? 'A' : 'A',
                push_adj);
        } else {
            gen->pc += (uint32_t)exp_size;
        }
        return 0;
    }

    /* STZ d,S  → PHA / LDA #0 / STA d+adj,S / PLA */
    if (!info && mnemonic == I_STZ && mode == AM_STACK_RELATIVE) {
        bool m16 = !gen->cpu_state.m_flag;
        uint8_t push_adj = m16 ? 2 : 1;
        uint8_t adj_offset = (uint8_t)((value & 0xFF) + push_adj);
        int exp_size = m16 ? 7 : 6;  /* PHA(1) + LDA#0(2or3) + STA d,S(2) + PLA(1) */
        if (gen->pass == 2) {
            uint8_t buf[8];
            int pos = 0;
            buf[pos++] = 0x48;          /* PHA */
            buf[pos++] = 0xA9;          /* LDA # */
            buf[pos++] = 0x00;
            if (m16) buf[pos++] = 0x00;
            buf[pos++] = 0x83;          /* STA d,S */
            buf[pos++] = adj_offset;
            buf[pos++] = 0x68;          /* PLA */
            codegen_emit(gen, buf, (size_t)pos);
        } else {
            gen->pc += (uint32_t)exp_size;
        }
        return 0;
    }

    /* LDX (dp),Y / LDY (dp),Y  → LDA (dp),Y / TAX or TAY
     * Clobbers A — caller must be aware.  No PHA/PLA to avoid complexity. */
    if (!info && (mnemonic == I_LDX || mnemonic == I_LDY) &&
        (mode == AM_DP_INDIRECT_Y || mode == AM_DP_INDIRECT_LONG_Y)) {
        uint8_t dp_byte = (uint8_t)(value & 0xFF);
        uint8_t lda_op = (mode == AM_DP_INDIRECT_LONG_Y) ? 0xB7 : 0xB1;
        uint8_t transfer_op = (mnemonic == I_LDX) ? 0xAA : 0xA8;
        int exp_size = 3;  /* LDA (dp),Y(2) + TAX/TAY(1) */
        if (gen->pass == 2) {
            uint8_t buf[3];
            buf[0] = lda_op;
            buf[1] = dp_byte;
            buf[2] = transfer_op;
            codegen_emit(gen, buf, 3);
        } else {
            gen->pc += (uint32_t)exp_size;
        }
        return 0;
    }

    /* dp,X → abs,X  or  dp,Y → abs,Y promotion when dp indexed form doesn't
     * exist for this instruction (e.g. LDX dp,X doesn't exist but LDX abs,X
     * does; similarly STY dp,Y → STY abs,Y etc.). */
    if (!info && (mode == AM_DP_X || mode == AM_DP_Y)) {
        addr_mode_t promoted = (mode == AM_DP_X) ? AM_ABSOLUTE_X : AM_ABSOLUTE_Y;
        const opcode_info_t *fb = lib65816_find_opcode(mnemonic, promoted);
        if (fb) {
            info = fb;
            mode = promoted;
            /* value is already small enough for abs — zero-extend to 16-bit */
            value &= 0xFFFF;
        }
    }

    /* Reverse: abs,X → dp,X  or  abs,Y → dp,Y demotion when abs indexed form
     * doesn't exist but dp indexed does, and the value fits in DP. STY is the
     * classic case — STY abs,X is not a 65816 opcode but STY dp,X is. MPW
     * automatically picks the DP form when operand resolves under $100 and
     * that's the only option available. */
    if (!info && (mode == AM_ABSOLUTE_X || mode == AM_ABSOLUTE_Y) &&
        (value & ~0xFFu) == 0) {
        addr_mode_t demoted = (mode == AM_ABSOLUTE_X) ? AM_DP_X : AM_DP_Y;
        const opcode_info_t *fb = lib65816_find_opcode(mnemonic, demoted);
        if (fb) {
            info = fb;
            mode = demoted;
        }
    }

    if (!info) {
        codegen_error(gen, line->line_number, "Invalid addressing mode for %s",
                     lib65816_mnemonic_str(mnemonic));
        return -1;
    }

    /* Validate instruction for target CPU */
    if (!codegen_validate_cpu(gen, info->opcode, line->line_number)) {
        return -1;
    }

    /* Opus 5.6 audit (v3.0.1): values that do not fit the operand field were
     * truncated silently, even with --strict-symbols --warn-mode.
     *   LDA $123,S   stack-relative is one byte (0..$FF)
     *   STX $12345   STX/LDX/LDY/CPX/CPY/STZ have no long addressing mode
     * Only resolved, non-relocatable, non-external constants are checked; a
     * relocatable value is range-checked by the linker.  A 16-bit field also
     * accepts a negative constant in -32768..-1 (its two's complement). */
    if (gen->pass == 2 && expr_result.is_resolved && !expr_result.is_relocatable &&
        !expr_result.is_external && !expr_result.ext_in_expr) {
        if ((mode == AM_STACK_RELATIVE || mode == AM_SR_INDIRECT_Y) && value > 0xFF) {
            codegen_error(gen, line->line_number,
                          "%s stack-relative operand $%X does not fit the one-byte field (0-$FF)",
                          lib65816_mnemonic_str(mnemonic), value);
            gen->fatal_errors++;
            return -1;
        }
        /* Opus 5.6 audit (v3.0.2): 24-bit long modes must not silently truncate
         * values > $FFFFFF (e.g. LDA $1000000 -> LDA $000000). */
        if ((mode == AM_ABSOLUTE_LONG || mode == AM_ABSOLUTE_X_LONG ||
             mode == AM_ABSOLUTE_Y_LONG) &&
            value > 0xFFFFFFu && value < 0xFF800000u) {
            codegen_error(gen, line->line_number,
                          "%s operand $%X does not fit the 24-bit address field (0-$FFFFFF)",
                          lib65816_mnemonic_str(mnemonic), value);
            gen->fatal_errors++;
            return -1;
        }
        if ((mode == AM_ABSOLUTE || mode == AM_ABSOLUTE_X || mode == AM_ABSOLUTE_Y ||
             mode == AM_ABSOLUTE_INDIRECT || mode == AM_ABSOLUTE_INDIRECT_LONG ||
             mode == AM_ABSOLUTE_X_INDIRECT) &&
            value > 0xFFFF && value < 0xFFFF8000u) {
            /* Opus 5.6 audit (v3.0.2): check the opcode table systematically
             * rather than a partial list of mnemonics, so INC/DEC/BIT/ASL/LSR/
             * ROL/ROR/TSB/TRB (and any other non-long instruction) do not
             * silently drop bank bits either.  Explicit '|' / '!' (force_abs)
             * and force_absolute still keep their low-16-bit bank-relative
             * encoding; PEA/JSR/JMP keep their existing conventions. */
            bool has_long_form = false;
            if (mode == AM_ABSOLUTE) {
                has_long_form = (lib65816_find_opcode(mnemonic, AM_ABSOLUTE_LONG) != NULL) ||
                                mnemonic == I_PEA || mnemonic == I_JSR || mnemonic == I_JMP;
            } else if (mode == AM_ABSOLUTE_X) {
                has_long_form = (lib65816_find_opcode(mnemonic, AM_ABSOLUTE_X_LONG) != NULL);
            } else if (mode == AM_ABSOLUTE_Y) {
                has_long_form = (lib65816_find_opcode(mnemonic, AM_ABSOLUTE_Y_LONG) != NULL) ||
                                (lib65816_find_opcode(mnemonic, AM_ABSOLUTE_LONG) != NULL);
            }
            if (!line->operand.force_abs && !gen->force_absolute && !has_long_form &&
                (mode == AM_ABSOLUTE || mode == AM_ABSOLUTE_X || mode == AM_ABSOLUTE_Y)) {
                codegen_error(gen, line->line_number,
                              "%s operand $%X does not fit the 16-bit absolute field (0-$FFFF)",
                              lib65816_mnemonic_str(mnemonic), value);
                gen->fatal_errors++;
                return -1;
            }
        }
    }

    /* Encode instruction */
    int size;
    uint32_t encoded_value = value;
    /* A high-byte immediate stores its selected window even though cRELOC
     * retains the full address as its target. Keep the existing bank-byte
     * relocation addend convention. Imported expressions carry their full
     * addend separately in the OMF reference and occupy this operand field. */
    if (immediate_select && immediate_shift == 8 &&
        expr_result.is_relocatable && !expr_result.is_external &&
        !expr_result.ext_in_expr)
        encoded_value >>= 8;
    if (lib65816_encode(mnemonic, mode, encoded_value,
                        gen->cpu_state.m_flag, gen->cpu_state.x_flag,
                        codegen_effective_e32_flag(gen),
                        result->bytes, &size) < 0) {
        codegen_error(gen, line->line_number, "Encoding error");
        return -1;
    }

    result->size = size;

    /* Warn on a 16-bit immediate silently truncated to 8 bits because the
     * register is 8-bit (LONGA/LONGI off — e.g. lingering after an XCE to
     * emulation, or a sep). `ldx #$3704` in 8-bit X assembles as `ldx #$04`,
     * dropping $37 with no error — a silent-corruption class (it sank the M0
     * multi-segment apps when a 2nd PROC inherited a prior @error _Emulation's
     * 8-bit state). Sign-extended small negatives (#-1 = $FFFFFFFF -> $FF) are
     * excluded so legitimate 8-bit negatives don't warn. Gated behind
     * --warn-mode (off by default): legacy 6502 firmware idiomatically relies
     * on this truncation for byte-extraction (`#<label`, `#>expr`, `#SYMBOL`
     * for the low byte), so warning unconditionally is noise on byte-exact
     * builds. Opt-in for fresh app development where it catches the mode bug. */
    /* F-FAILLOUD NOTE: this 8-bit-immediate truncation is DELIBERATELY NOT in
     * the strict-emit fail-loud ladder. The PREREQ "site is dead on the 20
     * owned boot files" does NOT hold here: the bare `#SYMBOL` / `#<expr` /
     * `#>expr` low-/high-byte extraction idiom in 8-bit mode is byte-identical
     * to an accidental truncation, and real owned files use it (AppleDisk3.5
     * `LDY #<AMTOUT` / `LDY #<1500`; EasyMount/DES.aii `lda #s1` / `lda #>s1`).
     * Escalating it to a hard error would wrongly reject genuine GS/OS sources,
     * so it stays an OPT-IN warn_mode warning (its original, byte-safe form).
     * Caught early by the owned-corpus strict-ON sweep that this item runs. */
    /* AN EXPLICIT BYTE-SELECT IS NOT AN ACCIDENT. `#<label` and `#>label` say
     * in the source that only one byte is wanted, so warning about the other
     * one being "dropped" is describing the instruction working as written.
     *
     * The note above explains why this warning is opt-in rather than an error:
     * the byte-extraction idiom is byte-identical to a genuine truncation. It
     * is only indistinguishable when the operand is BARE. Once `<` or `>` is
     * present the parser has already recorded the intent in force_dp/force_long
     * and the two cases separate cleanly.
     *
     * Worth doing rather than tolerating: a 288-byte boot block written for
     * this project produced FIVE of these warnings, every one of them a correct
     * `#<DIRBUF`. That is precisely the "diagnostic that can be filtered is a
     * diagnostic that will be" failure recorded elsewhere in these findings --
     * and it degrades the cross-width JSL lint that now shares this flag. A
     * bare `#$1234` in 8-bit mode still warns, which is the case worth catching. */
    if (gen->warn_mode && gen->pass == 2 &&
        (mode == AM_IMMEDIATE || mode == AM_IMMEDIATE_M || mode == AM_IMMEDIATE_X) &&
        !line->operand.force_dp && !line->operand.force_long &&
        (uint8_t)(result->size - 1) == 1 &&
        value > 0xFFu && value < 0xFFFFFF80u) {
        codegen_warning(gen, line->line_number,
            "immediate #$%X truncated to #$%02X — register is 8-bit "
            "(LONGA/LONGI off); high byte(s) dropped",
            (unsigned)value, (unsigned)(value & 0xFF));
    }

    /* Malformed operand: the expression parser consumed nothing at all, so the
     * value 0 sitting in expr_result was fabricated rather than computed. This
     * is a hard error, not an external reference -- emitting the instruction
     * would silently produce wrong code (the `LDA ]1` -> `LDA $00` class of
     * bug). Reported once, in pass 2, so the message is not duplicated. */
    if (expr_result.malformed && gen->pass == 2) {
        codegen_error(gen, line->line_number,
            "cannot parse operand expression '%s' -- unrecognised syntax "
            "(Merlin ']n' macro parameters are not supported; use MPW '&name')",
            expr_result.undefined_sym);
        return -1;
    }

    /* Check for relocation needed */
    if (!expr_result.is_resolved && gen->pass == 2) {
        /* Treat as external reference - emit warning and continue
         * This allows validation of files with external symbols that
         * would normally be resolved at link time (MPW/ORCA behavior).
         * The instruction is emitted with value=0 for the operand.
         */
        /* --strict-symbols promotes this to a hard error.
         *
         * "Treated as external" is the right default for a linked build, but
         * for a FLAT binary there is no linker coming: the instruction ships
         * with a fabricated operand of zero. That is the same silent-miscompile
         * class as `LDA ]1` -> `LDA $00`, which this assembler already rejects.
         * Downstream builds have been catching it by grepping stderr for the
         * warning text, which is fragile -- a2engine's own output filter once
         * hid every one of these it was meant to surface. */
        if (gen->strict_symbols) {
            if (expr_result.undefined_sym[0]) {
                codegen_error(gen, line->line_number,
                    "Unresolved symbol: %s (--strict-symbols)",
                    expr_result.undefined_sym);
            } else {
                codegen_error(gen, line->line_number,
                    "Unresolved expression: %s (--strict-symbols)",
                    line->operand.expr_text[0] ? line->operand.expr_text : "<empty>");
            }
            return -1;
        }
        if (codegen_mpw_undefined_at_label(expr_result.undefined_sym)) {
            codegen_error(gen, line->line_number,
                "@-label '%s' is not defined in this scope: an @-label's scope ends at the nearest "
                "label that does not begin with @, and it cannot be imported (MPW 3.0 pp. 16-17)", expr_result.undefined_sym);
            return -1;
        }
        if (expr_result.undefined_sym[0]) {
            codegen_warning(gen, line->line_number,
                "External reference: %s (treated as external)",
                expr_result.undefined_sym);
        } else {
            codegen_warning(gen, line->line_number,
                "Unresolved expression: %s (treated as external)",
                line->operand.expr_text[0] ? line->operand.expr_text : "<empty>");
        }
        /* Ledger ASM-51.  "Continue with value=0 - linker would resolve this"
         * was an intent, not a behaviour: nothing was ever emitted FOR the
         * linker to resolve.  An undefined name assembled to zeros, the
         * object carried no external reference, and the link succeeded --
         * so a `jsl >sub_00001F` shipped as `22 00 00 00` with every stage
         * exiting 0.  Found round-tripping `GSToolbox/Sound/sound.asm`,
         * where deasmiigs emitted a name it never defined.
         *
         * Record the name as a genuine import so the LINKER reports it
         * unresolved, which is what the warning already claims happens.
         * Only a lone identifier qualifies -- an arithmetic expression that
         * failed to resolve is a different defect and stays a warning.
         * Real source never reaches here (0 occurrences across the 223
         * corpus modules); decompiler output does. */
        if (!expr_result.external_name[0]) {
            const char *ident = expr_result.undefined_sym[0]
                              ? expr_result.undefined_sym
                              : line->operand.expr_text;
            while (*ident == '<' || *ident == '>' || *ident == '|' ||
                   *ident == '^' || *ident == ' ' || *ident == '\t') ident++;
            bool lone = (*ident == '_' || *ident == '~' ||
                         asm_is_letter(*ident));
            for (const char *q = ident; lone && *q; q++) {
                if (!(asm_is_letter_or_digit(*q) || *q == '_' || *q == '~' ||
                      *q == '.'))
                    lone = false;
            }
            if (lone && *ident) {
                safe_strcpy(expr_result.external_name, ident,
                            sizeof(expr_result.external_name));
                expr_result.is_external = true;
            }
        }
    }

    /* Track mode changes for REP/SEP.
     * Auto-track M/X flags from REP/SEP immediate operands so that
     * source files without explicit LONGA/LONGI directives generate
     * correct operand sizes. LONGA/LONGI still work as overrides. */
    if (info->flags & F_MODE) {
        uint8_t operand = result->bytes[1];

        /* Mode switch warnings (Pass 2 only) */
        if (gen->warn_mode && gen->pass == 2 &&
            (info->opcode == 0xE2 || info->opcode == 0xC2)) {
            bool is_sep = (info->opcode == 0xE2);
            bool affects_m = (operand & 0x20) != 0;
            bool affects_x = (operand & 0x10) != 0;

            /* Check for redundant: setting bits already set (SEP) or
             * clearing bits already cleared (REP) */
            if (affects_m) {
                bool m_already = gen->cpu_state.m_flag;
                if ((is_sep && m_already) || (!is_sep && !m_already)) {
                    codegen_warning(gen, line->line_number,
                        "redundant '%s #$%02X' — M flag already %s",
                        is_sep ? "sep" : "rep", operand,
                        m_already ? "set (8-bit)" : "clear (16-bit)");
                }
            }
            if (affects_x) {
                bool x_already = gen->cpu_state.x_flag;
                if ((is_sep && x_already) || (!is_sep && !x_already)) {
                    codegen_warning(gen, line->line_number,
                        "redundant '%s #$%02X' — X flag already %s",
                        is_sep ? "sep" : "rep", operand,
                        x_already ? "set (8-bit)" : "clear (16-bit)");
                }
            }

            /* Check for immediately overridden: prev was SEP/REP with same bits */
            if (gen->prev_opcode == 0xE2 || gen->prev_opcode == 0xC2) {
                bool prev_is_sep = (gen->prev_opcode == 0xE2);
                bool prev_affects_m = (gen->prev_operand & 0x20) != 0;
                bool prev_affects_x = (gen->prev_operand & 0x10) != 0;
                if (prev_is_sep != is_sep) {
                    /* Opposite operations on same bits */
                    if ((affects_m && prev_affects_m) || (affects_x && prev_affects_x)) {
                        codegen_warning(gen, line->line_number,
                            "'%s #$%02X' immediately overrides '%s #$%02X' at line %d",
                            is_sep ? "sep" : "rep", operand,
                            prev_is_sep ? "sep" : "rep", gen->prev_operand,
                            gen->prev_line);
                    }
                }
            }
        }

        codegen_cpu_state_update_pinned(gen, info->opcode, &operand);
    }

    /* --warn-mode lint: a JSR/JSL whose TARGET was assembled at a different
     * register width than the call site.
     *
     * This is a silent miscompile with correct-looking source. asmiigs tracks
     * immediate width LEXICALLY, so a routine written below the closing
     * `SEP #$30` assembles 8-bit even though it is only ever entered by JSL
     * while the machine is still 16-bit:
     *
     *      sub     LDA #$5555      -> A9 55   (two bytes, not three)
     *              RTL             -> $6B swallowed as the operand's high byte
     *
     * Observed cost when it happened for real: A came back $6B55, execution ran
     * off the end of the subroutine into a BRK loop, and the stack walked down
     * through memory until the program image was destroyed. The first symptom
     * was "every result is zero", nowhere near the one short immediate.
     *
     * OPT-IN, under the existing --warn-mode, and warning-only: no emitted byte
     * changes, so the byte-identity corpus is untouched. A bare symtab_lookup
     * misses scoped/aliased names, which costs false NEGATIVES only -- the
     * right way round for a lint. */
    if (gen->warn_mode && gen->pass == 2 &&
        (info->opcode == 0x20 || info->opcode == 0x22) &&
        line->operand.expr_text[0]) {
        symbol_t *ts = symtab_lookup(gen->symbols, line->operand.expr_text);
        if (ts && (ts->flags & SYMF_DEF_WIDTH)) {
            bool tgt_m16 = (ts->flags & SYMF_DEF_M16) != 0;
            bool tgt_x16 = (ts->flags & SYMF_DEF_X16) != 0;
            bool cur_m16 = !gen->cpu_state.m_flag;
            bool cur_x16 = !gen->cpu_state.x_flag;
            if (tgt_m16 != cur_m16 || tgt_x16 != cur_x16) {
                codegen_warning(gen, line->line_number,
                    "%s target '%s' (defined line %u) was assembled with "
                    "%s-bit A / %s-bit X but is called with %s-bit A / %s-bit X; "
                    "immediates there will be the wrong size -- add LONGA/LONGI "
                    "at the target",
                    info->opcode == 0x22 ? "JSL" : "JSR",
                    line->operand.expr_text, (unsigned)ts->line,
                    tgt_m16 ? "16" : "8", tgt_x16 ? "16" : "8",
                    cur_m16 ? "16" : "8", cur_x16 ? "16" : "8");
            }
        }
    }

    /* Track previous instruction for mode switch analysis.
     * Only retain SEP/REP as prev — other instructions break the "immediate" chain. */
    if (gen->warn_mode && gen->pass == 2) {
        if (info->opcode == 0xE2 || info->opcode == 0xC2) {
            gen->prev_opcode = info->opcode;
            gen->prev_operand = result->bytes[1];
            gen->prev_line = line->line_number;
        } else {
            gen->prev_opcode = 0;
        }
    }

    codegen_emit_instr(gen, result->bytes, result->size);

    /* Emit relocation records for segment-relative address references.
     * Relative branches don't need relocation (PC-relative encoding). */
    if (gen->pass == 2 && mode != AM_RELATIVE && mode != AM_RELATIVE_LONG) {
        uint8_t operand_size = (uint8_t)(result->size - 1);
        if (operand_size > 0 && operand_size <= 3) {
            /* OMF relocation offsets are SEGMENT-DATA-RELATIVE (0-based within
             * the segment body), NOT the load-address-biased running PC.  For a
             * nonzero-ORG segment (e.g. an absolute $D000 header PROC) gen->pc =
             * org + data_cursor, so the raw `gen->pc - operand_size` recorded the
             * fixup org bytes too far into the (much shorter) segment body.
             * Subtract the segment ORG to get the true in-segment byte.  This is
             * byte-identical for org==0 (the default relocatable corpus) and, by
             * using gen->pc (which tracks the running position on layout_only
             * settle walks where data_len is frozen), stays correct across walks. */
            uint32_t reloc_offset = codegen_reloc_cursor(gen) - operand_size;
            /* SIG-024: also emit for a leading-IMPORT arithmetic
             * operand (`>extern+const`), which sets ext_in_expr+external_name but not
             * is_external (expressions.c only marks a LONE identifier is_external). The
             * +const stays baked in the operand as the reloc addend. */
            bool emit_ext_ref = (expr_result.is_external ||
                                 (expr_result.ext_in_expr &&
                                  !expr_result.is_bare_symbol)) &&
                                expr_result.external_name[0];
            if (emit_ext_ref) {
                /* External symbol: emit extern ref for linker resolution.
                 * Skipped on a layout_only settle walk, as codegen_reloc and
                 * codegen_reloc_interseg are: a stale-offset duplicate would
                 * scatter a bank-E1 import (SIG-014/021). */
                if (gen->out_seg &&
                    !gen->layout_only) {
                    codegen_add_extern_expr(gen, reloc_offset,
                                                operand_size,
                                                (uint8_t)expr_result.reloc_shift, &expr_result);
                    /* Ledger ASM-75: a direct-page operand's import must
                     * resolve to a direct-page value: ZEXPR, which the
                     * linker range-checks, not EXPR, which truncates. */
                    if (operand_size == 1 && !expr_result.link_diff &&
                        (mode == AM_DIRECT_PAGE || mode == AM_DP_X || mode == AM_DP_Y ||
                         mode == AM_DP_INDIRECT || mode == AM_DP_INDIRECT_LONG ||
                         mode == AM_DP_INDIRECT_X || mode == AM_DP_INDIRECT_Y ||
                         mode == AM_DP_INDIRECT_LONG_Y))
                        omf_segment_mark_extern_zexpr(gen->out_seg, reloc_offset);
                }
            } else if (expr_result.is_resolved && expr_result.segment != 0) {
                if (expr_result.segment != gen->segment) {
                    /* Cross-segment: emit INTERSEG relocation */
                    codegen_reloc_interseg(gen, reloc_offset, operand_size,
                                            expr_result.segment, value,
                                            expr_result.reloc_shift, &expr_result);
                } else if (!gen->temporg_active) {
                    /* Same-segment: emit cRELOC so linker adjusts absolute
                     * addresses by the segment's final load address.
                     * reloc_shift=-16 for a `pea ^Sym` bank-byte push -> the
                     * loader patches the runtime LOAD bank. */
                    codegen_reloc(gen, reloc_offset, operand_size, value,
                                  expr_result.reloc_shift, &expr_result);
                }
            }
            /* ASM-SYMDIFF-ABS.  A label difference whose bases cancel (ldx
             * #End-Start-2, lda #p8_jump_end-p8_jumper) is an absolute constant and
             * gets no relocation.  A DSM-33 branch here used to add a size-2 cRELOC
             * to it, so the linker added the segment's load address to a length.
             * The shipped 6.0.1 load files carry no relocation on any of the 193
             * label differences located in them (docs/internal/
             * ASM_SYMDIFF_ABS_MEASUREMENT.md). */
            /* R3 ROSETTA_TRACE_SYM: dump the reloc record + final operand bytes for a watched
             * operand (the "what got emitted"; expressions.c dumped the EXPR-eval "why"). */
            if (getenv("ROSETTA_TRACE_SYM") && !gen->layout_only) {
                char lead[128];
                trace_lead_sym(line->operand.expr_text, lead, sizeof(lead));
                const char *who = NULL;
                if (lead[0] && trace_sym_want(lead, logical_pc)) who = lead;
                else if (expr_result.external_name[0] &&
                         trace_sym_want(expr_result.external_name, logical_pc))
                    who = expr_result.external_name;
                if (who) {
                    const char *file = gen->current_file ? gen->current_file : "?";
                    char key[320];
                    snprintf(key, sizeof(key), "C|%s|%s:%d", who, file, line->line_number);
                    if (trace_seen_once(key)) {
                        bool is_ext = (expr_result.is_external ||
                            (expr_result.ext_in_expr &&
                             !expr_result.is_bare_symbol)) && expr_result.external_name[0];
                        const char *rtype = is_ext ? "extern-ref"
                            : (expr_result.is_resolved && expr_result.segment != 0 &&
                               expr_result.segment != gen->segment) ? "INTERSEG"
                            : (expr_result.is_resolved && expr_result.segment != 0) ? "cRELOC"
                            : "none(abs)";
                        char hex[80]; int hl = 0;
                        for (int b = 0; b < result->size && hl < (int)sizeof(hex) - 4; b++)
                            hl += snprintf(hex + hl, sizeof(hex) - hl, "%02X ", result->bytes[b]);
                        fprintf(stderr,
                            "[TRACE_SYM] %s  RELOC %s segoff=$%06X size=%u shift=%d target=$%X tseg=%u"
                            "  BYTES: %s @ %s:%d pc=$%06X\n",
                            who, rtype, (unsigned)reloc_offset, (unsigned)operand_size,
                            (int)expr_result.reloc_shift, (unsigned)value, expr_result.segment,
                            hex, file, line->line_number, (unsigned)(logical_pc & 0xFFFFFFu));
                    }
                }
            }
        }
    }

    /* Check for ProDOS MLI call (JSR $BF00) */
    if (mnemonic == I_JSR && value == 0xBF00 && mode == AM_ABSOLUTE) {
        gen->expecting_mli_cmd = true;
    } else {
        gen->expecting_mli_cmd = false; /* Clear if anything else */
    }

    return 0;
}

/*===========================================================================
 * Peephole Optimizer (Iteration 46)
 *
 * Tracks recent instructions and applies local optimizations.
 * Patterns detected:
 *   - LDA #0; STA X -> STZ X (if STZ supported)
 *   - PHA; PLA -> (remove both)
 *   - TAX; TXA -> (remove TXA)
 *   - CLC; ADC #0 -> (remove both)
 *   - SEC; SBC #0 -> (remove both)
 *   - LDA X; STA X -> (remove STA)
 *   - BRA +3; NOP -> BRA +0 (target adjustment)
 *===========================================================================*/

#define PEEPHOLE_WINDOW 8

typedef struct {
    uint8_t  opcode;
    uint8_t  bytes[8];
    uint8_t  size;
    uint32_t pc;
    bool     valid;
} peep_entry_t;

typedef struct {
    peep_entry_t window[PEEPHOLE_WINDOW];
    int          head;
    int          count;
    int          optimizations;
    bool         enabled;
} peephole_ctx_t;

static peephole_ctx_t g_peephole = {0};

void peephole_init(void) {
    memset(&g_peephole, 0, sizeof(g_peephole));
    g_peephole.enabled = true;
}

void peephole_enable(bool enable) {
    g_peephole.enabled = enable;
}

int peephole_get_count(void) {
    return g_peephole.optimizations;
}

/* Add instruction to peephole window */
static void peephole_add(uint8_t opcode, const uint8_t *bytes, int size, uint32_t pc) {
    if (!g_peephole.enabled) return;

    int idx = g_peephole.head;
    g_peephole.window[idx].opcode = opcode;
    memcpy(g_peephole.window[idx].bytes, bytes, size);
    g_peephole.window[idx].size = (uint8_t)size;
    g_peephole.window[idx].pc = pc;
    g_peephole.window[idx].valid = true;

    g_peephole.head = (g_peephole.head + 1) % PEEPHOLE_WINDOW;
    if (g_peephole.count < PEEPHOLE_WINDOW) g_peephole.count++;
}

/* Get previous instruction (0 = most recent) */
static peep_entry_t* peephole_prev(int n) {
    if (n >= g_peephole.count) return NULL;

    int idx = (g_peephole.head - 1 - n + PEEPHOLE_WINDOW) % PEEPHOLE_WINDOW;
    return g_peephole.window[idx].valid ? &g_peephole.window[idx] : NULL;
}

/* Invalidate last n entries (optimization removed them) */
static void peephole_remove(int n) {
    for (int i = 0; i < n && g_peephole.count > 0; i++) {
        int idx = (g_peephole.head - 1 + PEEPHOLE_WINDOW) % PEEPHOLE_WINDOW;
        g_peephole.window[idx].valid = false;
        g_peephole.head = idx;
        g_peephole.count--;
    }
    g_peephole.optimizations++;
}

/* Check for peephole optimization patterns */
typedef enum {
    OPT_NONE,
    OPT_REMOVE_BOTH,      /* Remove prev and current */
    OPT_REMOVE_CURRENT,   /* Remove current only */
    OPT_REPLACE_BOTH,     /* Replace both with single */
    OPT_REPLACE_CURRENT   /* Replace current with optimized */
} opt_action_t;

typedef struct {
    opt_action_t action;
    uint8_t      replacement[4];
    int          repl_size;
} opt_result_t;

/*===========================================================================
 * Peephole Pattern Lookup Matrix (Iteration 50)
 * O(1) lookup for simple opcode pairs instead of sequential if-else chain
 *===========================================================================*/

/* Pattern types for simple opcode pairs */
#define PAT_NONE           0
#define PAT_REMOVE_BOTH    1  /* Remove both prev and current */
#define PAT_REMOVE_CURRENT 2  /* Keep prev, remove current */

static uint8_t g_peephole_matrix[256][256];
static bool g_peephole_matrix_init = false;

static void init_peephole_matrix(void) {
    if (g_peephole_matrix_init) return;

    memset(g_peephole_matrix, PAT_NONE, sizeof(g_peephole_matrix));

    /* Push/Pull pairs - remove both */
    g_peephole_matrix[0x48][0x68] = PAT_REMOVE_BOTH;  /* PHA/PLA */
    g_peephole_matrix[0xDA][0xFA] = PAT_REMOVE_BOTH;  /* PHX/PLX */
    g_peephole_matrix[0x5A][0x7A] = PAT_REMOVE_BOTH;  /* PHY/PLY */

    /* Transfer round-trips - remove current */
    g_peephole_matrix[0xAA][0x8A] = PAT_REMOVE_CURRENT;  /* TAX/TXA */
    g_peephole_matrix[0xA8][0x98] = PAT_REMOVE_CURRENT;  /* TAY/TYA */
    g_peephole_matrix[0x8A][0xAA] = PAT_REMOVE_CURRENT;  /* TXA/TAX */
    g_peephole_matrix[0x98][0xA8] = PAT_REMOVE_CURRENT;  /* TYA/TAY */

    /* Inc/Dec cancellation - remove both */
    g_peephole_matrix[0xE8][0xCA] = PAT_REMOVE_BOTH;  /* INX/DEX */
    g_peephole_matrix[0xC8][0x88] = PAT_REMOVE_BOTH;  /* INY/DEY */
    g_peephole_matrix[0x1A][0x3A] = PAT_REMOVE_BOTH;  /* INC A/DEC A */
    g_peephole_matrix[0xCA][0xE8] = PAT_REMOVE_BOTH;  /* DEX/INX */
    g_peephole_matrix[0x88][0xC8] = PAT_REMOVE_BOTH;  /* DEY/INY */
    g_peephole_matrix[0x3A][0x1A] = PAT_REMOVE_BOTH;  /* DEC A/INC A */

    /* Duplicate flag operations - remove current */
    g_peephole_matrix[0x18][0x18] = PAT_REMOVE_CURRENT;  /* CLC/CLC */
    g_peephole_matrix[0x38][0x38] = PAT_REMOVE_CURRENT;  /* SEC/SEC */
    g_peephole_matrix[0x78][0x78] = PAT_REMOVE_CURRENT;  /* SEI/SEI */
    g_peephole_matrix[0x58][0x58] = PAT_REMOVE_CURRENT;  /* CLI/CLI */

    g_peephole_matrix_init = true;
}

opt_result_t peephole_check(uint8_t opcode, const uint8_t *bytes, int size) {
    opt_result_t result = {OPT_NONE, {0}, 0};

    if (!g_peephole.enabled || g_peephole.count == 0) return result;

    /* Initialize pattern matrix on first use */
    if (!g_peephole_matrix_init) {
        init_peephole_matrix();
    }

    peep_entry_t *prev = peephole_prev(0);
    if (!prev) return result;

    /* Fast O(1) matrix lookup for simple patterns (Iteration 50) */
    uint8_t pattern = g_peephole_matrix[prev->opcode][opcode];
    if (pattern == PAT_REMOVE_BOTH) {
        result.action = OPT_REMOVE_BOTH;
        return result;
    }
    if (pattern == PAT_REMOVE_CURRENT) {
        result.action = OPT_REMOVE_CURRENT;
        return result;
    }

    /* Complex patterns that require operand checking */

    /* Pattern: CLC (0x18) followed by ADC #0 (0x69 0x00) -> remove both */
    if (prev->opcode == 0x18 && opcode == 0x69 && size >= 2 && bytes[1] == 0x00) {
        result.action = OPT_REMOVE_BOTH;
        return result;
    }

    /* Pattern: SEC (0x38) followed by SBC #0 (0xE9 0x00) -> remove both */
    if (prev->opcode == 0x38 && opcode == 0xE9 && size >= 2 && bytes[1] == 0x00) {
        result.action = OPT_REMOVE_BOTH;
        return result;
    }

    /* Pattern: LDA #0 (0xA9 0x00) followed by STA addr -> STZ addr */
    if (prev->opcode == 0xA9 && prev->size == 2 && prev->bytes[1] == 0x00) {
        /* Check for STA absolute (0x8D) or STA dp (0x85) */
        if (opcode == 0x8D && size == 3) {
            /* STA abs -> STZ abs (0x9C) */
            result.action = OPT_REPLACE_BOTH;
            result.replacement[0] = 0x9C;  /* STZ abs */
            result.replacement[1] = bytes[1];
            result.replacement[2] = bytes[2];
            result.repl_size = 3;
            return result;
        }
        if (opcode == 0x85 && size == 2) {
            /* STA dp -> STZ dp (0x64) */
            result.action = OPT_REPLACE_BOTH;
            result.replacement[0] = 0x64;  /* STZ dp */
            result.replacement[1] = bytes[1];
            result.repl_size = 2;
            return result;
        }
    }

    /* Note: Simple opcode-pair patterns (INX/DEX, CLC/CLC, etc.) are now
     * handled by the O(1) matrix lookup above (Iteration 50) */

    /* Pattern: LDA #imm (0xA9) followed by LDA #imm (0xA9) -> keep only second */
    if (prev->opcode == 0xA9 && opcode == 0xA9) {
        result.action = OPT_REMOVE_BOTH;
        result.replacement[0] = opcode;
        result.replacement[1] = bytes[1];
        result.repl_size = size;
        result.action = OPT_REPLACE_BOTH;
        return result;
    }

    /* Pattern: LDX #imm (0xA2) followed by LDX #imm (0xA2) -> keep only second */
    if (prev->opcode == 0xA2 && opcode == 0xA2) {
        result.action = OPT_REPLACE_BOTH;
        result.replacement[0] = opcode;
        result.replacement[1] = bytes[1];
        result.repl_size = size;
        return result;
    }

    /* Pattern: LDY #imm (0xA0) followed by LDY #imm (0xA0) -> keep only second */
    if (prev->opcode == 0xA0 && opcode == 0xA0) {
        result.action = OPT_REPLACE_BOTH;
        result.replacement[0] = opcode;
        result.replacement[1] = bytes[1];
        result.repl_size = size;
        return result;
    }

    /* Pattern: ASL A (0x0A) followed by LSR A (0x4A) with same width -> depends on carry */
    /* Pattern: NOP (0xEA) -> remove */
    if (opcode == 0xEA) {
        result.action = OPT_REMOVE_CURRENT;
        return result;
    }

    return result;
}

/* Apply peephole optimization if applicable */
int peephole_apply(codegen_t *gen, uint8_t opcode, const uint8_t *bytes, int size, uint32_t pc) {
    (void)gen;  /* Reserved for future output buffer modifications */
    if (!g_peephole.enabled) return 0;

    opt_result_t opt = peephole_check(opcode, bytes, size);

    switch (opt.action) {
        case OPT_REMOVE_BOTH:
            /* Remove previous from output, don't emit current */
            peephole_remove(1);
            return 1;  /* Instruction consumed */

        case OPT_REMOVE_CURRENT:
            /* Don't emit current */
            return 1;

        case OPT_REPLACE_BOTH:
            /* Remove previous, emit replacement instead of current */
            peephole_remove(1);
            peephole_add(opt.replacement[0], opt.replacement, opt.repl_size, pc);
            return 2;  /* Return replacement size indicator */

        case OPT_REPLACE_CURRENT:
            /* Replace current with optimized version */
            peephole_add(opt.replacement[0], opt.replacement, opt.repl_size, pc);
            return 2;

        case OPT_NONE:
        default:
            /* No optimization, add to window */
            peephole_add(opcode, bytes, size, pc);
            return 0;
    }
}

/* Flush remaining instructions (end of pass) */
void peephole_flush(void) {
    g_peephole.head = 0;
    g_peephole.count = 0;
    for (int i = 0; i < PEEPHOLE_WINDOW; i++) {
        g_peephole.window[i].valid = false;
    }
}

/* Print peephole statistics */
void peephole_print_stats(FILE *fp) {
    if (!fp) return;
    fprintf(fp, "; Peephole optimizer: %d optimizations applied\n",
            g_peephole.optimizations);
}

/*===========================================================================
 * Instruction Emission with Peephole Integration
 *===========================================================================*/

static int codegen_emit_instr_raw(codegen_t *gen, const uint8_t *bytes, int size);

/* ASM-65: emit an instruction; when it branches to an external symbol, its
 * displacement goes to the linker as a RELEXPR instead of being computed from
 * the symbol's placeholder value.  The forms are the ones the branch path
 * emits: Bcc/BRA (2 bytes, 1-byte field), BRL/PER (3, 2-byte field), and the
 * relaxed Bcc-over-BRL (5, the BRL's field).  On a CPU without BRL those
 * become JMP abs, whose operand is an ordinary absolute reference. */
static int codegen_emit_instr(codegen_t *gen, const uint8_t *bytes, int size) {
    if (!gen->rel_ext_pending || gen->pass != 2 || !gen->out_seg ||
        size <= 0 || size > 8)
        return codegen_emit_instr_raw(gen, bytes, size);
    gen->rel_ext_pending = false;
    bool xproc = gen->rel_xproc;
    gen->rel_xproc = false;
    if (xproc && size != 2) {
        /* ASM-137: relaxed to a BRL (or a JMP), or (ASM-156) a written BRL.
         * A BRL into another PROC is a RELEXPR naming the target; a JMP keeps
         * its ordinary absolute reference. */
        int bf = (size == 3 && bytes[0] == 0x82) ? 1 : (size == 5 && bytes[2] == 0x82) ? 3 : -1;
        if (bf < 0)
            return codegen_emit_instr_raw(gen, bytes, size);
        memset((uint8_t *)bytes + bf, 0, 2);
        size_t before = gen->out_seg->data_len;
        int rc = codegen_emit_instr_raw(gen, bytes, size);
        if (gen->out_seg->data_len == before + (size_t)size)
            omf_segment_add_extern_relref(gen->out_seg,
                                          codegen_reloc_cursor(gen) - (uint32_t)size + (uint32_t)bf,
                                          2, gen->rel_ext_name, gen->rel_ext_addend, 2);
        return rc;
    }
    int field = -1, width = 0;
    bool absolute = false;
    if (size == 2) {
        field = 1; width = 1;
    } else if (size == 3 && (bytes[0] == 0x82 || bytes[0] == 0x62)) {
        field = 1; width = 2;
    } else if (size == 3 && bytes[0] == 0x4C) {
        field = 1; width = 2; absolute = true;
    } else if (size == 5 && bytes[2] == 0x82) {
        field = 3; width = 2;
    } else if (size == 5 && bytes[2] == 0x4C) {
        field = 3; width = 2; absolute = true;
    }
    if (field < 0)
        return codegen_emit_instr_raw(gen, bytes, size);
    /* Zeroed in the caller's buffer, which is the instruction's own
     * result->bytes: the listing prints those, and it must show what the
     * object holds rather than a displacement from the placeholder 0. */
    memset((uint8_t *)bytes + field, 0, (size_t)width);
    size_t before = gen->out_seg->data_len;
    int rc = codegen_emit_instr_raw(gen, bytes, size);
    if (gen->out_seg->data_len != before + (size_t)size)
        return rc;                   /* the peephole replaced it */
    uint32_t at = codegen_reloc_cursor(gen) - (uint32_t)size + (uint32_t)field;
    if (absolute)
        omf_segment_add_extern_ref_addend(gen->out_seg, at, (uint8_t)width, 0,
                                          gen->rel_ext_name, gen->rel_ext_addend);
    else
        omf_segment_add_extern_relref(gen->out_seg, at, (uint8_t)width,
                                      gen->rel_ext_name, gen->rel_ext_addend,
                                      (uint8_t)width);
    return rc;
}

static int codegen_emit_instr_raw(codegen_t *gen, const uint8_t *bytes, int size) {
    if (!gen->peephole_enabled || size == 0) {
        codegen_mark_segment_cpu_requirement(gen, bytes, size);
        return codegen_emit(gen, bytes, (size_t)size);
    }

    opt_result_t opt = peephole_check((uint8_t)bytes[0], bytes, size);

    switch (opt.action) {
        case OPT_REMOVE_BOTH:
            /* Remove previous instruction from output, don't emit current */
            if (gen->prev_instr_size > 0) {
                if (gen->pass == 2 && gen->out_seg) {
                    gen->out_seg->data_len = gen->prev_seg_pos;
                }
                gen->pc -= (uint32_t)gen->prev_instr_size;
            }
            peephole_remove(1);  /* Also increments optimization count */
            gen->prev_instr_size = 0;
            return 0;

        case OPT_REMOVE_CURRENT:
            /* Don't emit current instruction */
            g_peephole.optimizations++;
            gen->prev_instr_size = 0;
            return 0;

        case OPT_REPLACE_BOTH:
            /* Remove previous, emit replacement instead */
            if (gen->prev_instr_size > 0) {
                if (gen->pass == 2 && gen->out_seg) {
                    gen->out_seg->data_len = gen->prev_seg_pos;
                }
                gen->pc -= (uint32_t)gen->prev_instr_size;
            }
            peephole_remove(1);  /* Also increments optimization count */
            peephole_add(opt.replacement[0], opt.replacement, opt.repl_size, gen->pc);
            gen->prev_seg_pos = gen->out_seg ? gen->out_seg->data_len : 0;
            gen->prev_instr_size = opt.repl_size;
            codegen_mark_segment_cpu_requirement(gen, opt.replacement, opt.repl_size);
            return codegen_emit(gen, opt.replacement, (size_t)opt.repl_size);

        case OPT_REPLACE_CURRENT:
            /* Emit optimized version instead of current */
            g_peephole.optimizations++;
            peephole_add(opt.replacement[0], opt.replacement, opt.repl_size, gen->pc);
            gen->prev_seg_pos = gen->out_seg ? gen->out_seg->data_len : 0;
            gen->prev_instr_size = opt.repl_size;
            codegen_mark_segment_cpu_requirement(gen, opt.replacement, opt.repl_size);
            return codegen_emit(gen, opt.replacement, (size_t)opt.repl_size);

        case OPT_NONE:
        default:
            /* No optimization - track position and emit normally */
            peephole_add((uint8_t)bytes[0], bytes, size, gen->pc);
            gen->prev_seg_pos = gen->out_seg ? gen->out_seg->data_len : 0;
            gen->prev_instr_size = size;
            codegen_mark_segment_cpu_requirement(gen, bytes, size);
            return codegen_emit(gen, bytes, (size_t)size);
    }
}
