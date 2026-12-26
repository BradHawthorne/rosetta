/**
 * @file dir_rosetta.c
 * @brief Rosetta-specific extension directive handlers
 */

#include "directives_internal.h"
#include "sigdb.h"   /* C-SIGDB: sigdb_find_tool / sigdb_kind_words for _TOOL */

/* Attribute entry type for resource attribute lookup */
typedef struct { const char *name; uint16_t value; } attr_entry_t;

/* Resource attribute lookup (Mac-style) - replaces 4 strcasestr() calls */
static const attr_entry_t g_res_attrs[] = {
    {"locked", 0x0001}, {"purgeable", 0x0002}, {"preload", 0x0004}, {"protected", 0x0008},
    {NULL, 0}
};
#define RESATTR_HASH_SIZE 8
static int8_t g_resattr_lookup[RESATTR_HASH_SIZE];
static bool g_resattr_hash_init = false;

/* Resource attribute lookup - used by DIR_RESOURCE */
static uint16_t parse_resource_attrs(const char *attr_str) {
    if (!attr_str || !*attr_str) return 0;

    if (!g_resattr_hash_init) {
        memset(g_resattr_lookup, -1, sizeof(g_resattr_lookup));
        for (int i = 0; g_res_attrs[i].name; i++) {
            uint32_t h = dir_strhash(g_res_attrs[i].name) % RESATTR_HASH_SIZE;
            while (g_resattr_lookup[h] >= 0) h = (h + 1) % RESATTR_HASH_SIZE;
            g_resattr_lookup[h] = (int8_t)i;
        }
        g_resattr_hash_init = true;
    }

    uint16_t result = 0;
    char buf[128];
    strncpy(buf, attr_str, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    /* Tokenize and lookup each attribute */
    char *saveptr = NULL;
    char *token = strtok_r(buf, " ,|+", &saveptr);
    while (token) {
        char lower[32];
        int i = 0;
        while (token[i] && i < 31) { lower[i] = DIR_TOLOWER(token[i]); i++; }
        lower[i] = '\0';

        uint32_t h = dir_strhash(lower) % RESATTR_HASH_SIZE;
        for (int tries = 0; tries < RESATTR_HASH_SIZE; tries++) {
            int8_t idx = g_resattr_lookup[h];
            if (idx < 0) break;
            if (strcmp(lower, g_res_attrs[idx].name) == 0) {
                result |= g_res_attrs[idx].value;
                break;
            }
            h = (h + 1) % RESATTR_HASH_SIZE;
        }
        token = strtok_r(NULL, " ,|+", &saveptr);
    }
    return result;
}

static void dir_trim(char *s) {
    if (!s) return;
    char *p = s;
    while (*p && DIR_ISSPACE(*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t len = strlen(s);
    while (len > 0 && DIR_ISSPACE(s[len - 1])) s[--len] = '\0';
}

static void dir_strip_quotes(char *s) {
    if (!s) return;
    size_t len = strlen(s);
    if (len >= 2 && ((s[0] == '"' && s[len - 1] == '"') ||
                     (s[0] == '\'' && s[len - 1] == '\''))) {
        memmove(s, s + 1, len - 2);
        s[len - 2] = '\0';
    }
}

/*===========================================================================
 * C-TOOL — _TOOL self-numbering typed error-checked toolbox-call statement.
 *
 *   _TOOL Mgr:Func in:(arg,...) out:(sym,...) err:Label
 *
 * Desugars BYTE-IDENTICALLY to the toolglue.aii frame (the authoritative
 * reference apps/asmiigs/data/orcacdefs/toolglue.aii) by routing synthetic
 * source lines through process_line (gen->reemit_line) — the SAME assembly
 * path the macro expander uses, so the bytes are identical to the same lines
 * written by hand, by construction:
 *
 *   (a) reserve result space   = sum(out-kind words) x `pha`   (toolglue: pha)
 *   (b) push in:() operands Pascal L->R, by DB kind:
 *         W2/BOOL2 -> `pea  arg`                  (one word)
 *         L4       -> `pea  +^arg` ; `pea arg`    (hi word then lo word)
 *         PTR4/REC4-> `pea  +^arg` ; `pea arg`    (bank/hi then offset/lo)
 *   (c) `ldx  #callnum` ; `jsl  $E10000`
 *   (d) err:Label -> `bcs Label`
 *   (e) pull out:() results -> `pla` ; `sta sym`  (low word first), with the
 *       high word of a 4-byte result as `pla` ; `sta sym+2`.
 *
 * Type-checking: argument COUNT must equal the DB nparams (the source provides
 * argument expressions, not kinds; the DB kinds drive push width). A mismatch
 * is FAIL-LOUD (located diagnostic + a strict_errors bump that reconciles into
 * the assembler error_count -> non-zero exit + object suppression).
 *
 * GATE: DEFAULT-OFF (gen->tool_emit). _TOOL is a NEW keyword in neither
 * dialect's namespace, so no owned boot file reaches it; the 20-file
 * byte-identity + boot golden 8F4CD989 hold by construction.
 *===========================================================================*/

/* Split a parenthesized, comma-separated list "(a, b, c)" into trimmed tokens.
 * Returns the count; tokens point into `buf` (modified in place). A bare ()
 * or missing list yields 0. */
static int ctool_split_list(char *buf, char **toks, int max_toks) {
    if (!buf) return 0;
    char *p = buf;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '(') return 0;
    p++;
    int n = 0;
    while (*p && *p != ')' && n < max_toks) {
        while (*p == ' ' || *p == '\t') p++;
        char *start = p;
        int depth = 0;
        while (*p && (depth > 0 || (*p != ',' && *p != ')'))) {
            if (*p == '(') depth++;
            else if (*p == ')') depth--;
            p++;
        }
        /* Remember the separator (comma/paren/end) BEFORE we overwrite it with
         * the token NUL — otherwise writing '\0' at *p clobbers the comma that
         * advances us to the next token. */
        char sep = *p;
        char *next = (*p) ? p + 1 : p;
        char *end = p;
        while (end > start && (end[-1] == ' ' || end[-1] == '\t')) end--;
        *end = '\0';
        if (*start) toks[n++] = start;
        if (sep == ')') break;
        p = next;
    }
    return n;
}

/* Find a section keyword ("in:", "out:", "err:") in `s`, return a pointer to
 * the first char AFTER the colon, or NULL. Word-boundary aware (the keyword
 * must start at `s` or follow whitespace) so "err:" inside a label can't match
 * spuriously. */
static char *ctool_find_section(char *s, const char *key) {
    size_t klen = strlen(key);
    char *p = s;
    while ((p = strstr(p, key)) != NULL) {
        bool left_ok = (p == s) || p[-1] == ' ' || p[-1] == '\t';
        if (left_ok) return p + klen;
        p += klen;
    }
    return NULL;
}

/* C-GSOSREC: one planned param-block field (resolved offset/width + value). */
typedef struct {
    uint16_t off;
    uint16_t width;
    bool     is_ptr;     /* @ptr -> emit a RELOCATABLE longword (dc a4) */
    char     val[160];
} gsosrec_field_t;

/* Emit one synthetic line through the assembler's process_line path. */
static void ctool_emit(codegen_t *gen, const char *line) {
    if (gen->reemit_line) {
        gen->reemit_line(gen->reemit_ctx, line);
    }
}

static size_t parse_hex_bytes(const char *s, uint8_t *out, size_t max_out) {
    if (!s || !out || max_out == 0) return 0;
    size_t count = 0;
    while (*s && count < max_out) {
        while (*s && !DIR_ISXDIGIT(*s)) s++;
        if (!s[0] || !s[1]) break;
        uint8_t hi = DIR_HEXVAL(s[0]);
        uint8_t lo = DIR_HEXVAL(s[1]);
        if (hi == 0xFF || lo == 0xFF) break;
        out[count++] = (uint8_t)((hi << 4) | lo);
        s += 2;
    }
    return count;
}

int dir_process_rosetta(codegen_t *gen, const parsed_line_t *line,
                        directive_id_t dir, const char *label,
                        const char *operand, expr_context_t *expr_ctx) {
    expr_result_t expr_result;
    (void)label;

    switch (dir) {
        case DIR_VERSION: {
            /* VERSION "major.minor.patch" - Set project version
             * Parses semantic versioning string
             */
            if (operand && *operand) {
                /* Remove quotes if present */
                const char *ver = operand;
                if (*ver == '"' || *ver == '\'') ver++;
                safe_strcpy(gen->version_str, ver, sizeof(gen->version_str));
                size_t len = strlen(gen->version_str);
                if (len > 0 && (gen->version_str[len-1] == '"' ||
                               gen->version_str[len-1] == '\'')) {
                    gen->version_str[len-1] = '\0';
                }

                /* Parse major.minor.patch */
                gen->version_major = 0;
                gen->version_minor = 0;
                gen->version_patch = 0;
                sscanf(gen->version_str, "%d.%d.%d",
                       &gen->version_major, &gen->version_minor, &gen->version_patch);
            }
            break;
        }

        case DIR_PROJECT: {
            /* PROJECT "name" - Set project name */
            if (operand && *operand) {
                const char *name = operand;
                if (*name == '"' || *name == '\'') name++;
                safe_strcpy(gen->project_name, name, sizeof(gen->project_name));
                size_t len = strlen(gen->project_name);
                if (len > 0 && (gen->project_name[len-1] == '"' ||
                               gen->project_name[len-1] == '\'')) {
                    gen->project_name[len-1] = '\0';
                }
            }
            break;
        }

        case DIR_BUILD: {
            /* BUILD "identifier" - Set build identifier */
            if (operand && *operand) {
                const char *bid = operand;
                if (*bid == '"' || *bid == '\'') bid++;
                safe_strcpy(gen->build_id, bid, sizeof(gen->build_id));
                size_t len = strlen(gen->build_id);
                if (len > 0 && (gen->build_id[len-1] == '"' ||
                               gen->build_id[len-1] == '\'')) {
                    gen->build_id[len-1] = '\0';
                }
            }
            break;
        }

        case DIR_DUMP: {
            /* DUMP "filename" - Export symbols to binary file
             * Format: Each symbol is written as:
             *   - 1 byte: name length
             *   - N bytes: name (not null-terminated)
             *   - 4 bytes: value (little-endian)
             *   - 1 byte: flags (0x01 = exported, 0x02 = local)
             */
            if (gen->pass == 2 && operand && *operand) {
                char filename[256];
                const char *fn = operand;
                if (*fn == '"' || *fn == '\'') fn++;
                safe_strcpy(filename, fn, sizeof(filename));
                size_t len = strlen(filename);
                if (len > 0 && (filename[len-1] == '"' || filename[len-1] == '\'')) {
                    filename[len-1] = '\0';
                }

                FILE *fp = fopen(filename, "wb");
                if (fp) {
                    /* Iteration 52: Use write buffer to batch I/O calls */
                    uint8_t wbuf[4096];
                    size_t wpos = 0;

                    /* Write magic header */
                    wbuf[wpos++] = 'S'; wbuf[wpos++] = 'Y';
                    wbuf[wpos++] = 'M'; wbuf[wpos++] = '1';

                    /* Write symbols from symbol table */
                    if (gen->symbols) {
                        size_t sym_count = symtab_count(gen->symbols);
                        /* Write count as 16-bit LE */
                        wbuf[wpos++] = (uint8_t)(sym_count & 0xFF);
                        wbuf[wpos++] = (uint8_t)((sym_count >> 8) & 0xFF);

                        /* Iterate symbols and write each */
                        for (size_t i = 0; i < sym_count; i++) {
                            symbol_t *sym = symtab_get_by_index(gen->symbols, (int)i);
                            if (sym && sym->name) {
                                uint8_t name_len = (uint8_t)strlen(sym->name);
                                if (name_len > 63) name_len = 63;

                                /* Check if buffer needs flushing (need 70 bytes worst case) */
                                if (wpos + 70 > sizeof(wbuf)) {
                                    fwrite(wbuf, 1, wpos, fp);
                                    wpos = 0;
                                }

                                /* Write symbol: name_len + name + value(4) + flags(1) */
                                wbuf[wpos++] = name_len;
                                memcpy(wbuf + wpos, sym->name, name_len);
                                wpos += name_len;
                                /* Value (4 bytes LE) */
                                wbuf[wpos++] = (uint8_t)(sym->value & 0xFF);
                                wbuf[wpos++] = (uint8_t)((sym->value >> 8) & 0xFF);
                                wbuf[wpos++] = (uint8_t)((sym->value >> 16) & 0xFF);
                                wbuf[wpos++] = (uint8_t)((sym->value >> 24) & 0xFF);
                                /* Flags */
                                uint8_t flags = 0;
                                if (sym_is_exported(sym)) flags |= 0x01;
                                if (sym_is_local(sym)) flags |= 0x02;
                                wbuf[wpos++] = flags;
                            }
                        }
                    }
                    /* Flush remaining buffer */
                    if (wpos > 0) {
                        fwrite(wbuf, 1, wpos, fp);
                    }
                    fclose(fp);
                }
            }
            break;
        }

        case DIR_MEMMAP: {
            /* MEMMAP "filename" - Generate memory map visualization
             * Format: Text file with ASCII art memory layout
             */
            if (gen->pass == 2 && operand && *operand) {
                char filename[256];
                const char *fn = operand;
                if (*fn == '"' || *fn == '\'') fn++;
                safe_strcpy(filename, fn, sizeof(filename));
                size_t len = strlen(filename);
                if (len > 0 && (filename[len-1] == '"' || filename[len-1] == '\'')) {
                    filename[len-1] = '\0';
                }

                FILE *fp = fopen(filename, "w");
                if (fp) {
                    fprintf(fp, "=== Memory Map ===\n\n");

                    /* Header */
                    fprintf(fp, "Project: %s\n", gen->project_name[0] ? gen->project_name : "(unnamed)");
                    if (gen->version_str[0]) {
                        fprintf(fp, "Version: %s\n", gen->version_str);
                    }
                    fprintf(fp, "PC: $%06X\n\n", gen->pc);

                    /* Segment info */
                    if (gen->out_omf) {
                        fprintf(fp, "Segments:\n");
                        fprintf(fp, "+--------+----------+----------+----------+-------+\n");
                        fprintf(fp, "| Seg#   | Name     | Start    | End      | Size  |\n");
                        fprintf(fp, "+--------+----------+----------+----------+-------+\n");
                        for (size_t i = 0; i < gen->out_omf->segment_count; i++) {
                            omf_segment_t *seg = &gen->out_omf->segments[i];
                            uint32_t start = seg->org;
                            uint32_t end = start + (uint32_t)seg->data_len;
                            fprintf(fp, "| %-6zu | %-8.8s | $%06X  | $%06X  | %-5zu |\n",
                                    i + 1, seg->seg_name, start, end, seg->data_len);
                        }
                        fprintf(fp, "+--------+----------+----------+----------+-------+\n\n");
                    }

                    /* Symbol summary */
                    if (gen->symbols) {
                        fprintf(fp, "Exported Symbols:\n");
                        size_t sym_count = symtab_count(gen->symbols);
                        size_t exported = 0;
                        for (size_t i = 0; i < sym_count; i++) {
                            symbol_t *sym = symtab_get_by_index(gen->symbols, (int)i);
                            if (sym && sym_is_exported(sym)) {
                                fprintf(fp, "  %-20s = $%06X\n", sym->name, sym->value);
                                exported++;
                            }
                        }
                        if (exported == 0) {
                            fprintf(fp, "  (none)\n");
                        }
                        fprintf(fp, "\nTotal symbols: %zu (%zu exported)\n\n", sym_count, exported);
                    }

                    /* Bank utilization (visual) */
                    fprintf(fp, "Bank Utilization:\n");
                    fprintf(fp, "Bank 00: [");
                    uint32_t used = gen->pc > 0x10000 ? 0x10000 : gen->pc;
                    int bars = (int)((used * 50) / 0x10000);
                    for (int i = 0; i < 50; i++) {
                        fprintf(fp, i < bars ? "#" : ".");
                    }
                    fprintf(fp, "] %d%%\n", (int)((used * 100) / 0x10000));

                    fprintf(fp, "\nGenerated by asmiigs (Rosetta v2.0)\n");
                    fclose(fp);
                }
            }
            break;
        }

        case DIR_TEST: {
            /* TEST "name" - Begin a test block
             * Tests are only assembled when in test mode
             * Phase 2: Capture code for runtime execution
             */
            if (gen->pass == 2 && operand && *operand) {
                /* Extract test name */
                char name[64];
                const char *n = operand;
                if (*n == '"' || *n == '\'') n++;
                safe_strcpy(name, n, sizeof(name));
                size_t len = strlen(name);
                if (len > 0 && (name[len-1] == '"' || name[len-1] == '\'')) {
                    name[len-1] = '\0';
                }

                /* Start capturing test block */
                safe_strcpy(gen->current_test_name, name, sizeof(gen->current_test_name));
                gen->in_test_block = true;
                gen->test_start_addr = gen->pc;
                gen->test_m8 = gen->cpu_state.m_flag || gen->cpu_state.e_flag;
                gen->test_x8 = gen->cpu_state.x_flag || gen->cpu_state.e_flag;
                gen->test_emulation = gen->cpu_state.e_flag;
                gen->test_buffer_len = 0;

                /* Output test marker comment */
                printf("; TEST: %s (at $%06X)\n", name, gen->pc);
            }
            break;
        }

        case DIR_ENDTEST: {
            /* ENDTEST - End a test block */
            if (gen->pass == 2) {
                if (gen->in_test_block) {
                    gen->in_test_block = false;

                    /* Save captured test */
                    if (gen->test_buffer_len > 0) {
                        test_block_t *test = (test_block_t*)calloc(1, sizeof(test_block_t));
                        if (test) {
                            safe_strcpy(test->name, gen->current_test_name, sizeof(test->name));
                            test->start_addr = gen->test_start_addr;
                            test->m8 = gen->test_m8;
                            test->x8 = gen->test_x8;
                            test->emulation = gen->test_emulation;
                            test->code_size = gen->test_buffer_len;
                            test->code = (uint8_t*)malloc(test->code_size);
                            if (test->code) {
                                memcpy(test->code, gen->test_buffer, test->code_size);

                                /* Add to list (append) */
                                if (!gen->test_list) {
                                    gen->test_list = test;
                                } else {
                                    test_block_t *curr = gen->test_list;
                                    while (curr->next) curr = curr->next;
                                    curr->next = test;
                                }
                            } else {
                                free(test);
                            }
                        }
                    }
                }
                printf("; ENDTEST (at $%06X)\n", gen->pc);
            }
            break;
        }

        case DIR_CHECK: {
            /* CHECK expr - Verify condition at assembly time
             * If expr evaluates to 0 (false), report test failure
             */
            if (gen->pass == 2 && operand && *operand) {
                expr_evaluate(operand, expr_ctx, &expr_result);
                if (expr_result.value == 0) {
                    codegen_warning(gen, line->line_number,
                                   "CHECK failed: %s", operand);
                }
            }
            break;
        }

        case DIR_TESTRUN: {
            /* TESTRUN "output" - Run all tests and output results */
            if (gen->pass == 2 && operand && *operand) {
                char filename[256];
                const char *fn = operand;
                if (*fn == '"' || *fn == '\'') fn++;
                safe_strcpy(filename, fn, sizeof(filename));
                size_t len = strlen(filename);
                if (len > 0 && (filename[len-1] == '"' || filename[len-1] == '\'')) {
                    filename[len-1] = '\0';
                }

                FILE *fp = fopen(filename, "w");
                if (fp) {
                    fprintf(fp, "=== Test Results ===\n\n");
                    fprintf(fp, "Project: %s\n", gen->project_name[0] ? gen->project_name : "(unnamed)");

                    /* Initialize Simulator */
                    sim_context_t *ctx = lib65816_sim_create();
                    int passed = 0;
                    int failed = 0;

                    if (ctx && gen->test_list) {
                        test_block_t *test = gen->test_list;
                        while (test) {
                            /* Reset for each test */
                            lib65816_sim_reset(ctx);

                            /* Load test code */
                            lib65816_sim_load(ctx, test->start_addr, test->code, test->code_size);

                            /* Set PC */
                            ctx->regs.pc = (uint16_t)test->start_addr;
                            ctx->regs.pbr = (uint8_t)(test->start_addr >> 16);
                            /* Assume DBR=0, DP=0, Stack=01FF from reset */

                            /* Start in the CPU mode the assembler assumed at TEST.
                             * Reset leaves emulation mode with 8-bit registers, but
                             * the default assembly is native with 16-bit A/X/Y, so
                             * LDA #$00 was A9 00 00: the simulator took the third
                             * byte as BRK and reported "BRK trap #$DB" (CI run
                             * 49703091195 Unit Tests, 37/38). */
                            ctx->regs.e = test->emulation;
                            ctx->regs.p = (uint8_t)(ctx->regs.p & ~0x30);
                            if (test->m8) ctx->regs.p |= 0x20;
                            if (test->x8) ctx->regs.p |= 0x10;

                            /* RTS exit sentinel: RTS pulls an address and resumes
                             * one byte past it, so push ret_addr - 1 to land on the
                             * STP (before, an RTS resumed at $FF01 past the STP). */
                            const uint16_t ret_addr = 0xFF00;
                            const uint16_t ret_push = (uint16_t)(ret_addr - 1);
                            lib65816_sim_write8(ctx, ret_addr, 0xDB); /* STP */
                            ctx->regs.s = 0x01FD;
                            lib65816_sim_write8(ctx, 0x01FE, (uint8_t)(ret_push & 0xFF));
                            lib65816_sim_write8(ctx, 0x01FF, (uint8_t)((ret_push >> 8) & 0xFF));

                            /* Run */
                            /* Limit cycles to prevent infinite loops (e.g. 100,000 cycles) */
                            ctx->cycle_limit = 100000;
                            lib65816_sim_run(ctx);

                            /* Classify by the simulator's own stop reason.  The old
                             * check looked at the bytes before the stop PC and called
                             * any stop with $00 two bytes back a BRK, so a STP after
                             * LDA #$00 was a "BRK trap #$DB". */
                            sim_stop_reason_t why = ctx->regs.stopped ? ctx->stop_reason : SIM_STOP_NONE;
                            bool timed_out = (why == SIM_STOP_CYCLE_LIMIT);
                            bool stop_by_stp = (why == SIM_STOP_STP || why == SIM_STOP_WAI);
                            bool stop_by_cop = (why == SIM_STOP_COP);
                            bool stop_by_brk = (why == SIM_STOP_BRK);
                            uint8_t trap_sig = 0;
                            if (stop_by_cop || stop_by_brk) {
                                /* BRK/COP consume two bytes: the signature is at pc-1. */
                                uint32_t bank = ((uint32_t)ctx->regs.pbr) << 16;
                                trap_sig = lib65816_sim_read8(ctx, bank | (uint16_t)(ctx->regs.pc - 1));
                            }

                            bool success = (!timed_out && stop_by_stp);

                            if (success) {
                                fprintf(fp, "[PASS] %s (%llu cycles)\n", test->name, (unsigned long long)ctx->cycles);
                                passed++;
                            } else {
                                if (timed_out) {
                                    fprintf(fp, "[FAIL] %s (Timeout)\n", test->name);
                                } else if (stop_by_cop) {
                                    fprintf(fp, "[FAIL] %s (ASSERT trap COP #$%02X)\n", test->name, trap_sig);
                                } else if (stop_by_brk) {
                                    fprintf(fp, "[FAIL] %s (BRK trap #$%02X)\n", test->name, trap_sig);
                                } else if (why == SIM_STOP_UNKNOWN_OPCODE) {
                                    fprintf(fp, "[FAIL] %s (Unknown opcode $%02X at $%06X)\n", test->name,
                                            ctx->unknown_opcode, (unsigned)ctx->unknown_opcode_pc);
                                } else if (ctx->regs.stopped) {
                                    fprintf(fp, "[FAIL] %s (Stopped unexpectedly: %s)\n", test->name,
                                            lib65816_sim_stop_reason_name(why));
                                } else {
                                    fprintf(fp, "[FAIL] %s (No stop)\n", test->name);
                                }
                                failed++;
                            }

                            test = test->next;
                        }
                    } else {
                        fprintf(fp, "No tests found or simulator init failed.\n");
                    }
                    /* Destroy on every path: with no captured tests the simulator
                     * (529,688 bytes) leaked (ASan, asmiigs_testrun_modes). */
                    if (ctx) lib65816_sim_destroy(ctx);

                    fprintf(fp, "\nSummary: %d Passed, %d Failed\n", passed, failed);
                    fclose(fp);

                    /* Also print to stdout */
                    printf("Test execution complete: %d passed, %d failed. Results in %s\n",
                           passed, failed, filename);
                }
            }
            break;
        }

        case DIR_PERIPHERAL: {
            /* PERIPHERAL type[,options] - Declare hardware requirements
             *
             * Supported peripheral types:
             *   ADB        - Apple Desktop Bus (keyboard, mouse)
             *   SOUND      - Ensoniq DOC (sound chip)
             *   SCSI       - SCSI interface
             *   SERIAL     - Serial ports
             *   SLOT1-7    - Specific slot requirement
             *   RAM_XXX    - Memory requirement (e.g., RAM_1MB)
             *   ROM01      - ROM version 01
             *   ROM03      - ROM version 03
             *   TRANSWARP  - TransWarp GS accelerator
             *   ZIPGS      - ZipGS accelerator
             *   VGC        - Video Graphics Controller
             *   FPE        - Floating Point Engine
             *   SUPERSHR   - Super hi-res (3200 mode capable)
             *
             * These are recorded as metadata and can be:
             *   1. Written to symbol file for documentation
             *   2. Used by emulator to configure hardware
             *   3. Checked at load time by loader
             */
            if (gen->pass == 2 && operand && *operand) {
                /* Parse peripheral type */
                char periph[32];
                const char *p = operand;
                size_t i = 0;
                while (*p && *p != ',' && !DIR_ISSPACE(*p) && i < sizeof(periph) - 1) {  /* Iteration 56 */
                    periph[i++] = (char)DIR_TOUPPER(*p++);  /* Iteration 58 */
                }
                periph[i] = '\0';

                /* Parse optional options string */
                char opts_buf[128] = "";
                const char *comma = strchr(operand, ',');
                if (comma) {
                    safe_strcpy(opts_buf, comma + 1, sizeof(opts_buf));
                    dir_trim(opts_buf);
                }

                /* Validate known peripheral types */
                static const char *known_peripherals[] = {
                    "ADB", "SOUND", "DOC", "SCSI", "SERIAL", "MODEM",
                    "SLOT1", "SLOT2", "SLOT3", "SLOT4", "SLOT5", "SLOT6", "SLOT7",
                    "RAM_256K", "RAM_512K", "RAM_1MB", "RAM_2MB", "RAM_4MB", "RAM_8MB",
                    "ROM01", "ROM03", "TRANSWARP", "ZIPGS", "VGC", "FPE", "SUPERSHR",
                    "PRINTER", "APPLETALK", "MIDI", "SMARTPORT",
                    NULL
                };

                bool found = false;
                for (int j = 0; known_peripherals[j]; j++) {
                    if (strcmp(periph, known_peripherals[j]) == 0) {
                        found = true;
                        break;
                    }
                }

                if (!found) {
                    printf("; WARNING: Unknown peripheral '%s' at $%06X\n", periph, gen->pc);
                } else {
                    printf("; PERIPHERAL: %s required (declared at $%06X)\n", periph, gen->pc);
                }

                rosetta_ext_add_peripheral(&gen->rosetta_ext, periph,
                                           opts_buf[0] ? opts_buf : NULL);
            }
            break;
        }

        case DIR_OPTIMIZE: {
            /* OPTIMIZE mode - Set optimization hints
             *
             * Modes:
             *   1MHZ      - Optimize for 1MHz Apple II compatibility
             *   FAST      - Optimize for accelerated IIgs (2.8MHz+)
             *   ZIPGS     - ZipGS accelerator timing
             *   TRANSWARP - TransWarp GS accelerator timing
             *   SIZE      - Optimize for code size
             *   SPEED     - Optimize for execution speed
             *   NONE      - No optimization (default)
             *
             * These hints affect:
             *   - Wait loop timing calculations
             *   - Cycle count annotations
             *   - Emulator speed configuration
             */
            if (operand && *operand) {
                char mode[32];
                safe_strcpy(mode, operand, sizeof(mode));
                dir_trim(mode);
                for (size_t i = 0; mode[i]; i++) {
                    mode[i] = (char)DIR_TOUPPER(mode[i]);
                }

                static const char *opt_modes[] = {
                    "1MHZ", "FAST", "ZIPGS", "TRANSWARP", "SIZE", "SPEED", "NONE",
                    NULL
                };

                bool valid = false;
                for (int j = 0; opt_modes[j]; j++) {
                    if (strcmp(mode, opt_modes[j]) == 0) {
                        valid = true;
                        break;
                    }
                }

                if (gen->pass == 2) {
                    if (!valid) {
                        printf("; WARNING: Unknown optimization mode '%s'\n", mode);
                    } else {
                        bool enable = !(strcmp(mode, "NONE") == 0);
                        gen->peephole_enabled = enable;
                        if (enable) {
                            peephole_init();
                            peephole_enable(true);
                            printf("; OPTIMIZE: %s (peephole enabled)\n", mode);
                        } else {
                            peephole_enable(false);
                            printf("; OPTIMIZE: OFF\n");
                        }
                    }
                }
            }
            break;
        }

        case DIR_DEBUG_BP: {
            /* DEBUG_BREAKPOINT [signature] - Insert BRK software breakpoint
             *
             * Emits a BRK instruction (opcode $00) followed by an optional
             * signature byte. The signature helps debuggers identify this
             * as an intentional breakpoint vs. code corruption.
             *
             * Usage:
             *   DEBUG_BREAKPOINT       ; emits BRK $00
             *   DEBUG_BREAKPOINT $42   ; emits BRK $42 (custom signature)
             */
            if (gen->pass == 2) {
                uint8_t signature = 0x00;  /* Default signature */
                const char *condition = NULL;
                char buf[128];
                if (operand && *operand) {
                    safe_strcpy(buf, operand, sizeof(buf));
                    dir_trim(buf);
                    char *endptr = NULL;
                    long sig_val = strtol(buf, &endptr, 0);
                    if (endptr && *endptr == '\0') {
                        signature = (uint8_t)sig_val;
                        printf("; BREAKPOINT: BRK #$%02X at $%06X\n", signature, gen->pc);
                    } else {
                        condition = buf;
                        printf("; BREAKPOINT: BRK at $%06X (%s)\n", gen->pc, buf);
                    }
                } else {
                    printf("; BREAKPOINT: BRK at $%06X\n", gen->pc);
                }

                rosetta_ext_add_breakpoint(&gen->rosetta_ext, gen->pc, condition);

                /* Emit BRK opcode */
                emit_byte(gen, 0x00);
                /* Emit signature byte */
                emit_byte(gen, signature);
            } else {
                /* Pass 1: reserve 2 bytes (BRK + signature) */
                gen->pc += 2;
            }
            break;
        }

        case DIR_DEBUG_WATCH: {
            /* DEBUG_WATCH address[,size] - Set memory watchpoint
             *
             * Records a memory address to watch for read/write access.
             * Used by emulators for debugging memory corruption.
             */
            if (gen->pass == 2 && operand && *operand) {
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));

                char *addr_str = strtok(buf, ",");
                char *size_str = strtok(NULL, ",");
                char *flags_str = strtok(NULL, ",");
                char *name_str = strtok(NULL, ",");

                if (addr_str) {
                    dir_trim(addr_str);
                    expr_evaluate(addr_str, expr_ctx, &expr_result);
                    uint32_t addr = (uint32_t)expr_result.value;

                    uint8_t size = 1;
                    if (size_str) {
                        dir_trim(size_str);
                        size = (uint8_t)strtol(size_str, NULL, 0);
                        if (size == 0) size = 1;
                    }

                    uint8_t flags = 0;
                    if (flags_str) {
                        dir_trim(flags_str);
                        for (const char *p = flags_str; *p; p++) {
                            char c = (char)DIR_TOUPPER(*p);
                            if (c == 'R') flags |= 1;
                            if (c == 'W') flags |= 2;
                        }
                    }
                    if (flags == 0) flags = 3;

                    char name_buf[64] = "";
                    if (name_str) {
                        dir_trim(name_str);
                        safe_strcpy(name_buf, name_str, sizeof(name_buf));
                        dir_strip_quotes(name_buf);
                    }

                    rosetta_ext_add_watchpoint(&gen->rosetta_ext, addr, size, flags,
                                               name_buf[0] ? name_buf : NULL);

                    if (gen->listing_on) {
                        printf("; WATCHPOINT: $%06X size=%u flags=%u\n", addr, size, flags);
                    }
                }
            }
            break;
        }

        case DIR_DEBUG_TRACE: {
            /* DEBUG_TRACE [message] - Insert trace point
             *
             * Records a trace point that emulators can use to log
             * execution flow. Optionally includes a message.
             */
            if (gen->pass == 2) {
                char msg_buf[128] = "";
                if (operand && *operand) {
                    safe_strcpy(msg_buf, operand, sizeof(msg_buf));
                    dir_trim(msg_buf);
                    dir_strip_quotes(msg_buf);
                }

                rosetta_ext_add_tracepoint(&gen->rosetta_ext, gen->pc,
                                           msg_buf[0] ? msg_buf : NULL);

                if (gen->listing_on) {
                    printf("; TRACE: %s at $%06X\n",
                           msg_buf[0] ? msg_buf : "(default)", gen->pc);
                }
            }
            break;
        }

        case DIR_EMULATE: {
            /* EMULATE [options] - Begin emulator execution block
             *
             * Marks a section of code that should be executed in an
             * emulator for testing. Options can include:
             *   VERIFY   - Verify register state after execution
             *   TRACE    - Enable instruction tracing
             *   CYCLES   - Count cycles during execution
             *   MEMORY   - Track memory accesses
             *
             * The emulator block ends at EMULATE_END.
             */
            if (gen->pass == 2) {
                bool verify = false;
                bool trace = false;
                bool cycles = false;
                bool memory = false;
                uint16_t exp_a = 0;
                uint16_t exp_x = 0;
                uint16_t exp_y = 0;
                uint16_t exp_sp = 0;
                uint8_t exp_p = 0;
                bool check_a = false;
                bool check_x = false;
                bool check_y = false;
                bool check_sp = false;
                bool check_p = false;

                if (operand && *operand) {
                    char buf[256];
                    safe_strcpy(buf, operand, sizeof(buf));
                    char *token = strtok(buf, ",");
                    while (token) {
                        dir_trim(token);
                        if (*token == '\0') {
                            token = strtok(NULL, ",");
                            continue;
                        }

                        char *eq = strchr(token, '=');
                        if (eq) {
                            *eq++ = '\0';
                            dir_trim(token);
                            dir_trim(eq);
                            for (char *p = token; *p; p++) *p = (char)DIR_TOUPPER(*p);

                            if (*eq == '\0') {
                                codegen_warning(gen, line->line_number,
                                               "EMULATE expects value for '%s='", token);
                            } else {
                                expr_evaluate(eq, expr_ctx, &expr_result);
                                if (expr_result.undefined_count == 0 && expr_result.is_resolved) {
                                    if (strcmp(token, "A") == 0) {
                                        exp_a = (uint16_t)expr_result.value;
                                        check_a = true;
                                    } else if (strcmp(token, "X") == 0) {
                                        exp_x = (uint16_t)expr_result.value;
                                        check_x = true;
                                    } else if (strcmp(token, "Y") == 0) {
                                        exp_y = (uint16_t)expr_result.value;
                                        check_y = true;
                                    } else if (strcmp(token, "SP") == 0 || strcmp(token, "S") == 0) {
                                        exp_sp = (uint16_t)expr_result.value;
                                        check_sp = true;
                                    } else if (strcmp(token, "P") == 0) {
                                        exp_p = (uint8_t)expr_result.value;
                                        check_p = true;
                                    } else {
                                        codegen_warning(gen, line->line_number,
                                                       "EMULATE: unknown expectation '%s='", token);
                                    }
                                } else {
                                    codegen_warning(gen, line->line_number,
                                                   "EMULATE: unresolved expectation '%s=%s'", token, eq);
                                }
                            }
                        } else {
                            for (char *p = token; *p; p++) *p = (char)DIR_TOUPPER(*p);
                            if (strcmp(token, "VERIFY") == 0) verify = true;
                            else if (strcmp(token, "TRACE") == 0) trace = true;
                            else if (strcmp(token, "CYCLES") == 0) cycles = true;
                            else if (strcmp(token, "MEMORY") == 0) memory = true;
                            else {
                                codegen_warning(gen, line->line_number,
                                               "EMULATE: unknown option '%s'", token);
                            }
                        }
                        token = strtok(NULL, ",");
                    }
                }

                if (check_a || check_x || check_y || check_sp || check_p) {
                    verify = true;
                }

                int block_index = rosetta_ext_emulate_begin(&gen->rosetta_ext, gen->pc,
                                                            verify, trace, cycles, memory);
                if (block_index >= 0) {
                    emulate_block_t *block = &gen->rosetta_ext.emulate.blocks[block_index];
                    block->expected.a = exp_a;
                    block->expected.x = exp_x;
                    block->expected.y = exp_y;
                    block->expected.sp = exp_sp;
                    block->expected.p = exp_p;
                    block->expected.check_a = check_a;
                    block->expected.check_x = check_x;
                    block->expected.check_y = check_y;
                    block->expected.check_sp = check_sp;
                    block->expected.check_p = check_p;
                }

                if (gen->listing_on) {
                    printf("; EMULATE_START: at $%06X%s\n",
                           gen->pc, operand && *operand ? " (options set)" : "");
                }
            }
            break;
        }

        case DIR_EMULATE_END: {
            /* EMULATE_END - End emulator execution block
             *
             * Terminates a block started by EMULATE.
             * Emulator should report results here.
             */
            if (gen->pass == 2) {
                rosetta_ext_emulate_end(&gen->rosetta_ext, gen->pc);
                if (gen->listing_on) {
                    printf("; EMULATE_END: at $%06X\n", gen->pc);
                }
            }
            break;
        }

        case DIR_TIMING_START: {
            /* TIMING_START [label] - Begin cycle timing measurement
             *
             * Marks the start of a code region for cycle counting.
             * The emulator will track CPU cycles from this point.
             * An optional label identifies the timing region.
             */
            if (gen->pass == 2) {
                char label_buf[64] = "";
                if (operand && *operand) {
                    safe_strcpy(label_buf, operand, sizeof(label_buf));
                    dir_trim(label_buf);
                    dir_strip_quotes(label_buf);
                }
                rosetta_ext_timing_start(&gen->rosetta_ext, gen->pc,
                                         label_buf[0] ? label_buf : NULL);
                if (gen->listing_on) {
                    if (label_buf[0]) {
                        printf("; TIMING_START: '%s' at $%06X\n", label_buf, gen->pc);
                    } else {
                        printf("; TIMING_START: at $%06X\n", gen->pc);
                    }
                }
            }
            break;
        }

        case DIR_TIMING_END: {
            /* TIMING_END [label] - End cycle timing measurement
             *
             * Marks the end of a timing region. The emulator will
             * report the cycle count for the region.
             */
            if (gen->pass == 2) {
                rosetta_ext_timing_end(&gen->rosetta_ext, gen->pc);
                if (gen->listing_on) {
                    if (operand && *operand) {
                        printf("; TIMING_END: '%s' at $%06X (cycles counted)\n", operand, gen->pc);
                    } else {
                        printf("; TIMING_END: at $%06X (cycles counted)\n", gen->pc);
                    }
                }
            }
            break;
        }

        case DIR_ROMPATCH: {
            /* ROMPATCH addr,data[,mask] - Define ROM patch
             *
             * Specifies a patch to apply to ROM at runtime or in
             * a patched ROM image. Format:
             *   addr  - 24-bit ROM address to patch
             *   data  - Patch data (byte, word, or long)
             *   mask  - Optional mask for partial patches
             *
             * Patches are recorded for:
             *   1. ROM patching tools to apply
             *   2. Emulators to apply at startup
             *   3. Documentation of required modifications
             */
            if (gen->pass == 2 && operand && *operand) {
                /* Parse: addr,data[,mask] */
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));
                char *addr_str = buf;
                char *data_str = strchr(buf, ',');
                char *mask_str = NULL;
                char *file_str = NULL;

                if (data_str) {
                    *data_str++ = '\0';
                    mask_str = strchr(data_str, ',');
                    if (mask_str) {
                        *mask_str++ = '\0';
                        file_str = strchr(mask_str, ',');
                        if (file_str) {
                            *file_str++ = '\0';
                        }
                    }
                }

                if (data_str) {
                    dir_trim(addr_str);
                    dir_trim(data_str);
                    if (mask_str) dir_trim(mask_str);
                    if (file_str) dir_trim(file_str);

                    expr_evaluate(addr_str, expr_ctx, &expr_result);
                    uint32_t addr = (uint32_t)expr_result.value;

                    uint8_t data_bytes[32];
                    size_t data_len = parse_hex_bytes(data_str, data_bytes, sizeof(data_bytes));

                    uint8_t mask_bytes[32];
                    size_t mask_len = 0;
                    bool has_mask = false;
                    if (mask_str && *mask_str) {
                        mask_len = parse_hex_bytes(mask_str, mask_bytes, sizeof(mask_bytes));
                        has_mask = (mask_len > 0);
                    }

                    if (data_len > 0) {
                        if (has_mask && mask_len != data_len) {
                            codegen_warning(gen, line->line_number,
                                            "ROMPATCH mask length (%zu) != data length (%zu)",
                                            mask_len, data_len);
                        }
                        rosetta_ext_add_patch(&gen->rosetta_ext, addr,
                                              data_bytes, (int)data_len,
                                              has_mask ? mask_bytes : NULL, has_mask);
                        if (file_str && *file_str) {
                            dir_strip_quotes(file_str);
                            safe_strcpy(gen->rosetta_ext.patches.output_file,
                                        file_str, sizeof(gen->rosetta_ext.patches.output_file));
                        }
                        if (gen->listing_on) {
                            printf("; ROMPATCH: $%06X <- (%zu bytes) at $%06X\n",
                                   addr, data_len, gen->pc);
                        }
                    } else {
                        printf("; ROMPATCH: invalid data at $%06X\n", gen->pc);
                    }
                } else {
                    printf("; ROMPATCH: invalid syntax at $%06X\n", gen->pc);
                }
            }
            break;
        }

        case DIR_TOOLBOX_VALIDATE: {
            /* TOOLBOX_VALIDATE tool_num,func_num[,version] - Validate toolbox call
             *
             * Verifies that a toolbox call is valid at assembly time:
             *   tool_num - Tool set number (1-255)
             *   func_num - Function number within tool
             *   version  - Optional minimum tool version
             *
             * This helps catch:
             *   1. Invalid tool/function combinations
             *   2. Calls requiring newer tool versions
             *   3. Deprecated or removed functions
             */
            if (gen->pass == 2 && operand && *operand) {
                char buf[64];
                safe_strcpy(buf, operand, sizeof(buf));
                char *tool_str = buf;
                char *func_str = strchr(buf, ',');
                char *ver_str = NULL;

                if (func_str) {
                    *func_str++ = '\0';
                    ver_str = strchr(func_str, ',');
                    if (ver_str) *ver_str++ = '\0';
                }

                int tool_num = (int)strtol(tool_str, NULL, 0);
                int func_num = func_str ? (int)strtol(func_str, NULL, 0) : -1;
                int version = ver_str ? (int)strtol(ver_str, NULL, 0) : 0x0100;

                /* Known tool ranges (IIgs Toolbox Reference) */
                static const struct { int num; const char *name; int max_func; } tools[] = {
                    {1, "Tool Locator", 0x1A}, {2, "Memory Manager", 0x2E},
                    {3, "Misc Tool", 0x36}, {4, "QuickDraw II", 0xC6},
                    {5, "Desk Manager", 0x14}, {6, "Event Manager", 0x1E},
                    {7, "Scheduler", 0x06}, {8, "Sound Manager", 0x16},
                    {9, "ADB Manager", 0x14}, {10, "SANE", 0x2E},
                    {11, "Int Math", 0x0E}, {12, "Text Tool", 0x26},
                    {14, "Window Manager", 0x74}, {15, "Menu Manager", 0x42},
                    {16, "Control Manager", 0x3C}, {18, "QuickDraw Aux", 0x24},
                    {19, "Print Manager", 0x22}, {20, "LineEdit", 0x16},
                    {21, "Dialog Manager", 0x2A}, {22, "Scrap Manager", 0x0E},
                    {23, "Std File", 0x10}, {25, "Note Synth", 0x08},
                    {26, "Note Seq", 0x16}, {27, "Font Manager", 0x26},
                    {28, "List Manager", 0x1E}, {29, "ACE", 0x0C},
                    {30, "Resource Manager", 0x36}, {32, "MIDI Tools", 0x2C},
                    {34, "TextEdit", 0x42}, {0, NULL, 0}
                };

                const char *tool_name = "Unknown";
                int max_func = 0x100;
                for (int i = 0; tools[i].name; i++) {
                    if (tools[i].num == tool_num) {
                        tool_name = tools[i].name;
                        max_func = tools[i].max_func;
                        break;
                    }
                }

                if (func_num > max_func) {
                    printf("; WARNING: TOOLBOX_VALIDATE: %s ($%02X) func $%04X may be invalid (max ~$%04X)\n",
                           tool_name, tool_num, func_num, max_func);
                } else {
                    printf("; TOOLBOX_VALIDATE: %s ($%02X) func $%04X ver $%04X OK\n",
                           tool_name, tool_num, func_num, version);
                }
            }
            break;
        }

        case DIR_TOOL: {
            /* C-TOOL: _TOOL Mgr:Func in:(...) out:(...) err:Label
             * Desugars to the toolglue.aii pea/pha/ldx/jsl/pla frame. Runs on
             * BOTH passes (it emits real instructions, so PC/labels must track
             * identically pass 1 == pass 2). DEFAULT-OFF behind gen->tool_emit. */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number,
                    "_TOOL requires 'Mgr:Func in:(...) out:(...) err:Label'");
                gen->strict_errors++;
                break;
            }
            if (!gen->tool_emit) {
                /* Emit gate OFF. _TOOL is a NEW keyword unreachable from any
                 * owned boot file, so this fail-loud path never fires on the
                 * golden corpus (byte-identity holds by construction). */
                codegen_error(gen, line->line_number,
                    "_TOOL is a Rosetta enhanced-syntax statement; enable it with "
                    "--tool-emit / ROSETTA_TOOL_EMIT (or --dialect-orca)");
                gen->strict_errors++;
                break;
            }

            char work[512];
            safe_strcpy(work, operand, sizeof(work));

            /* Locate the section keywords first (they delimit the call name). */
            char *in_sec  = ctool_find_section(work, "in:");
            char *out_sec = ctool_find_section(work, "out:");
            char *err_sec = ctool_find_section(work, "err:");

            /* The call name is everything before the first section keyword. */
            char *name_end = work + strlen(work);
            if (in_sec  && in_sec  - 3 < name_end) name_end = in_sec  - 3;
            if (out_sec && out_sec - 4 < name_end) name_end = out_sec - 4;
            if (err_sec && err_sec - 4 < name_end) name_end = err_sec - 4;
            char namebuf[128];
            size_t nlen = (size_t)(name_end - work);
            if (nlen >= sizeof(namebuf)) nlen = sizeof(namebuf) - 1;
            memcpy(namebuf, work, nlen);
            namebuf[nlen] = '\0';
            /* Trim + strip an optional "Mgr:" prefix (resolve the bare Func). */
            {
                char *s = namebuf;
                while (*s == ' ' || *s == '\t') s++;
                char *e = s + strlen(s);
                while (e > s && (e[-1] == ' ' || e[-1] == '\t')) e--;
                *e = '\0';
                char *colon = strrchr(s, ':');
                char *fn = colon ? colon + 1 : s;
                memmove(namebuf, fn, strlen(fn) + 1);
            }

            const sig_tool_t *tool = sigdb_find_tool(namebuf);
            if (!tool) {
                codegen_error(gen, line->line_number,
                    "_TOOL: unknown toolbox call '%s' (not in the signature DB)",
                    namebuf);
                gen->strict_errors++;
                break;
            }

            /* Carve the section operand text (NUL-terminate each section at the
             * start of the next). Sections may appear in any order. */
            char *in_txt = NULL, *out_txt = NULL, *err_txt = NULL;
            /* Determine each section's end = the earliest other-section start
             * that is greater than it. We copy into local buffers to be safe. */
            char inbuf[256] = {0}, outbuf[256] = {0}, errbuf[128] = {0};
            char *starts[3] = { in_sec, out_sec, err_sec };
            char *bufs[3]   = { inbuf, outbuf, errbuf };
            size_t bufsz[3] = { sizeof(inbuf), sizeof(outbuf), sizeof(errbuf) };
            for (int i = 0; i < 3; i++) {
                if (!starts[i]) continue;
                char *end = work + strlen(work);
                for (int j = 0; j < 3; j++) {
                    if (j == i || !starts[j]) continue;
                    /* the other section's keyword start (keyword length: in:=3,
                     * out:/err:=4); we already have the post-colon pointer. */
                    char *kw = starts[j] - ((j == 0) ? 3 : 4);
                    if (kw > starts[i] && kw < end) end = kw;
                }
                size_t len = (size_t)(end - starts[i]);
                if (len >= bufsz[i]) len = bufsz[i] - 1;
                memcpy(bufs[i], starts[i], len);
                bufs[i][len] = '\0';
            }
            in_txt  = in_sec  ? inbuf  : NULL;
            out_txt = out_sec ? outbuf : NULL;
            err_txt = err_sec ? errbuf : NULL;

            /* Parse in:() and out:() lists. */
            char *in_toks[16];  int n_in  = in_txt  ? ctool_split_list(in_txt,  in_toks,  16) : 0;
            char *out_toks[16]; int n_out = out_txt ? ctool_split_list(out_txt, out_toks, 16) : 0;

            /* err: label (trim whitespace). */
            char errlabel[128] = {0};
            if (err_txt) {
                char *s = err_txt;
                while (*s == ' ' || *s == '\t') s++;
                char *e = s + strlen(s);
                while (e > s && (e[-1] == ' ' || e[-1] == '\t')) e--;
                *e = '\0';
                safe_strcpy(errlabel, s, sizeof(errlabel));
            }

            /* ---- TYPE-CHECK: argument count vs the DB (FAIL-LOUD). ---- */
            if (n_in != (int)tool->nparams) {
                codegen_error(gen, line->line_number,
                    "_TOOL %s: expected %d input argument(s), got %d",
                    namebuf, (int)tool->nparams, n_in);
                gen->strict_errors++;
                break;
            }
            int ret_words = sigdb_kind_words(tool->ret);
            if (tool->ret == SIG_VOID && n_out != 0) {
                codegen_error(gen, line->line_number,
                    "_TOOL %s: call returns no value but out:() has %d symbol(s)",
                    namebuf, n_out);
                gen->strict_errors++;
                break;
            }

            /* ---- R2-8 (diagnose-only): warn on an out:() word-count mismatch. ----
             * Valid shapes the emit handles correctly: n_out==0 (discard),
             * n_out==1 (single symbol receives all ret_words, low/high), and
             * n_out==ret_words (one symbol per result word). Any OTHER multi-symbol
             * count silently mis-stores (a symbol gets a partial word, or extra
             * symbols get nothing). Warn but do NOT change the existing emit, so
             * every valid call is byte-identical (golden-neutral). */
            if (gen->pass == 2 && n_out > 1 && n_out != ret_words) {
                codegen_warning(gen, line->line_number,
                    "_TOOL %s: out:() names %d symbol(s) but the call returns %d "
                    "result word(s); result words may be mis-stored",
                    namebuf, n_out, ret_words);
            }

            char ln[256];

            /* ---- (a) reserve result space: one `pha` per result word. ---- */
            for (int w = 0; w < ret_words; w++) {
                ctool_emit(gen, "         pha");
            }

            /* ---- (b) push inputs in Pascal L->R order, by DB kind. ---- */
            for (int i = 0; i < n_in; i++) {
                sig_kind_t k = tool->params ? tool->params[i] : SIG_W2;
                int words = sigdb_kind_words(k);
                if (words >= 2) {
                    /* 4-byte: push hi word (bank/^) then lo word (offset),
                     * matching toolglue's "LDA #^x / PHA ; LDA #x / PHA". */
                    snprintf(ln, sizeof(ln), "         pea  ^%s", in_toks[i]);
                    ctool_emit(gen, ln);
                    snprintf(ln, sizeof(ln), "         pea  %s", in_toks[i]);
                    ctool_emit(gen, ln);
                } else {
                    /* 2-byte word. */
                    snprintf(ln, sizeof(ln), "         pea  %s", in_toks[i]);
                    ctool_emit(gen, ln);
                }
            }

            /* ---- (c) LDX #callnum ; JSL $E10000. ---- */
            snprintf(ln, sizeof(ln), "         ldx  #$%04X", (unsigned)tool->callnum);
            ctool_emit(gen, ln);
            ctool_emit(gen, "         jsl  $E10000");

            /* ---- (d) err: -> BCS Label (carry set = toolbox error). ---- */
            if (errlabel[0]) {
                snprintf(ln, sizeof(ln), "         bcs  %s", errlabel);
                ctool_emit(gen, ln);
            }

            /* ---- (e) pull results into out:() symbols (low word first). ----
             * The toolbox pushes results in reverse, so the first out: symbol
             * (the call's primary/leftmost result) is pulled first. A 4-byte
             * result occupies two out: words? No — a single out: symbol of a
             * 4-byte result is stored low then high (sym, sym+2). Here each
             * out: token names ONE result word; a 4-byte result is named once
             * and we emit the two-word pull. We size the pull by ret_words and
             * map out: tokens positionally (1 token per result *value*). */
            {
                int pulled = 0;
                int oi = 0;
                /* Single-result calls (the common toolglue shape): one out:
                 * symbol receives all ret_words. Multi-word result -> sym/sym+2. */
                if (n_out == 1 && ret_words >= 1) {
                    for (int w = 0; w < ret_words; w++) {
                        ctool_emit(gen, "         pla");
                        if (w == 0)
                            snprintf(ln, sizeof(ln), "         sta  %s", out_toks[0]);
                        else
                            snprintf(ln, sizeof(ln), "         sta  %s+%d", out_toks[0], w * 2);
                        ctool_emit(gen, ln);
                    }
                    pulled = ret_words;
                } else {
                    /* Each out: token = one result word, pulled in order. */
                    for (; pulled < ret_words; pulled++) {
                        ctool_emit(gen, "         pla");
                        if (oi < n_out) {
                            snprintf(ln, sizeof(ln), "         sta  %s", out_toks[oi++]);
                            ctool_emit(gen, ln);
                        }
                        /* extra result words with no symbol are discarded by the
                         * bare pla (matches a hand-rolled "pla ; (drop)"). */
                    }
                }
                (void)pulled;
            }
            break;
        }

        case DIR_GSOSREC:
        case DIR_GSOSCALL: {
            /* C-GSOSREC (master-plan item C-GSOSREC, pain-8 "the dc i4'Label'
             * bug"). Two enhanced-syntax statements, default-OFF behind the same
             * gate as _TOOL (gen->tool_emit) so a source not using them is
             * byte-unchanged (the 20 boot files + golden 8F4CD989 hold).
             *
             *   blk  _GSOSREC RecType field:val, @ptrfield:label, ...
             *        builds the class-1 GS/OS param-block named `blk` over the
             *        C-SIGDB struct `RecType`: each named field is laid at its DB
             *        offset/width; the whole RecType.size is emitted (gaps zero-
             *        filled). A field tagged `@` (or whose value starts with `@`)
             *        is a POINTER: it is emitted as a RELOCATABLE longword
             *        (`dc a4'label'` -> a cRELOC), NOT a bare `dc i4'label'`
             *        (which omits the fixup -> the loaded image points wrong).
             *
             *   _GSOSCALL CallName, blk [err:Label]
             *        emits the class-1 dispatch:
             *          jsl  $E100A8
             *          dc   i2'callnum'      ; inline class-1 selector (0x20NN)
             *          dc   a4'blk'          ; inline param-block ptr -> ALSO a
             *                                ;   cRELOC (the call-side @ptr)
             *          [bcs Label]           ; carry set on a GS/OS error
             *
             * Re-uses the toolglue re-emit path (ctool_emit -> process_line), so
             * the bytes are produced by the SAME assembler the golden corpus uses
             * (`dc a4` already emits the reloc — see dir_data.c is_address path).
             * Runs on BOTH passes (it emits real bytes; PC/labels must track). */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number,
                    (dir == DIR_GSOSREC)
                      ? "_GSOSREC requires 'RecType field:val, @ptr:label, ...'"
                      : "_GSOSCALL requires 'CallName, blockLabel [err:Label]'");
                gen->strict_errors++;
                break;
            }
            if (!gen->tool_emit) {
                /* Emit gate OFF. NEW keywords unreachable from any owned boot
                 * file, so this fail-loud path never fires on the golden corpus
                 * (byte-identity holds by construction). */
                codegen_error(gen, line->line_number,
                    "%s is a Rosetta enhanced-syntax statement; enable it with "
                    "--tool-emit / ROSETTA_TOOL_EMIT (or --dialect-orca)",
                    (dir == DIR_GSOSREC) ? "_GSOSREC" : "_GSOSCALL");
                gen->strict_errors++;
                break;
            }

            char gwork[512];
            safe_strcpy(gwork, operand, sizeof(gwork));
            char gln[256];

            if (dir == DIR_GSOSCALL) {
                /* ---- _GSOSCALL CallName, blockLabel [err:Label] ---- */
                char *err_sec = ctool_find_section(gwork, "err:");
                char errlabel[128] = {0};
                if (err_sec) {
                    char *s = err_sec;
                    while (*s == ' ' || *s == '\t') s++;
                    char *e = s + strlen(s);
                    while (e > s && (e[-1]==' '||e[-1]=='\t')) e--;
                    *e = '\0';
                    safe_strcpy(errlabel, s, sizeof(errlabel));
                    /* clip the err: section off the head (keep CallName,blk) */
                    char *kw = err_sec - 4;
                    while (kw > gwork && (kw[-1]==' '||kw[-1]=='\t')) kw--;
                    *kw = '\0';
                }
                /* split "CallName, blockLabel" on the first comma */
                char *comma = strchr(gwork, ',');
                if (!comma) {
                    codegen_error(gen, line->line_number,
                        "_GSOSCALL: expected 'CallName, blockLabel'");
                    gen->strict_errors++;
                    break;
                }
                *comma = '\0';
                char callname[128], blklabel[128];
                { char *s=gwork; while(*s==' '||*s=='\t')s++;
                  char *e=s+strlen(s); while(e>s&&(e[-1]==' '||e[-1]=='\t'))e--; *e='\0';
                  safe_strcpy(callname, s, sizeof(callname)); }
                { char *s=comma+1; while(*s==' '||*s=='\t')s++;
                  char *e=s+strlen(s); while(e>s&&(e[-1]==' '||e[-1]=='\t'))e--; *e='\0';
                  safe_strcpy(blklabel, s, sizeof(blklabel)); }

                const sig_gsos_t *g = sigdb_find_gsos(callname);
                if (!g) {
                    codegen_error(gen, line->line_number,
                        "_GSOSCALL: unknown class-1 GS/OS call '%s' (not in the "
                        "signature DB)", callname);
                    gen->strict_errors++;
                    break;
                }
                /* jsl <dispatcher> ; dc i2'callnum' ; dc a4'blk' [; bcs err] */
                snprintf(gln, sizeof(gln), "         jsl  $%06lX",
                         (unsigned long)g->dispatcher);
                ctool_emit(gen, gln);
                snprintf(gln, sizeof(gln), "         dc   i2'$%04X'",
                         (unsigned)g->callnum);
                ctool_emit(gen, gln);
                /* The inline param-block pointer: a4 (address) -> RELOCATABLE.
                 * This is the call-side instance of the pain-8 @ptr fixup. */
                snprintf(gln, sizeof(gln), "         dc   a4'%s'", blklabel);
                ctool_emit(gen, gln);
                if (errlabel[0]) {
                    snprintf(gln, sizeof(gln), "         bcs  %s", errlabel);
                    ctool_emit(gen, gln);
                }
                break;
            }

            /* ---- _GSOSREC RecType field:val, @ptr:label, ... ---- */
            /* Parse the record type (first whitespace-delimited token). */
            char *p = gwork;
            while (*p==' '||*p=='\t') p++;
            char rectype[128];
            { char *s=p; while(*p && *p!=' ' && *p!='\t') p++;
              size_t n=(size_t)(p-s); if(n>=sizeof(rectype))n=sizeof(rectype)-1;
              memcpy(rectype,s,n); rectype[n]='\0'; }

            const sig_struct_t *st = sigdb_find_struct(rectype);
            if (!st) {
                codegen_error(gen, line->line_number,
                    "_GSOSREC: unknown record type '%s' (not in the signature DB)",
                    rectype);
                gen->strict_errors++;
                break;
            }

            /* Plan: for each named field, resolve its DB offset/width, whether it
             * is a pointer (the `@` tag), and its value text. We then emit the
             * whole RecType.size in offset order, zero-filling gaps. */
            gsosrec_field_t plan[64];
            int nplan = 0;
            bool perr = false;

            char *flist = p;   /* remainder after the record type */
            char *toks[64];
            /* split on top-level commas (honour nested parens in an expression) */
            int ntok = 0;
            { char *q = flist;
              while (*q && ntok < 64) {
                while (*q==' '||*q=='\t'||*q==',') q++;
                if (!*q) break;
                char *start = q; int depth = 0;
                while (*q && (depth>0 || *q!=',')) {
                    if (*q=='(') depth++; else if (*q==')') depth--;
                    q++;
                }
                char *end = q; while (end>start && (end[-1]==' '||end[-1]=='\t')) end--;
                char saved = *end; *end='\0';
                if (*start) toks[ntok++] = start;
                if (saved) q = end+1; else q = end;
                if (*q==',') q++;
              }
            }

            for (int t = 0; t < ntok; t++) {
                char *tk = toks[t];
                while (*tk==' '||*tk=='\t') tk++;
                bool tag_ptr = false;
                if (*tk == '@' || *tk == '^') { tag_ptr = true; tk++; }
                /* field:value */
                char *colon = strchr(tk, ':');
                if (!colon) {
                    codegen_error(gen, line->line_number,
                        "_GSOSREC %s: field '%s' must be 'name:value'", rectype, tk);
                    gen->strict_errors++; perr = true; break;
                }
                *colon = '\0';
                char fname[128];
                { char *s=tk; char *e=s+strlen(s);
                  while(e>s&&(e[-1]==' '||e[-1]=='\t')) e--;
                  *e='\0';
                  safe_strcpy(fname, s, sizeof(fname)); }
                char *fval = colon+1;
                while (*fval==' '||*fval=='\t') fval++;
                /* trailing trim */
                { char *e=fval+strlen(fval); while(e>fval&&(e[-1]==' '||e[-1]=='\t'))e--; *e='\0'; }
                /* value may also carry a leading @/^ (pointer tag on the value). */
                if (*fval == '@' || *fval == '^') { tag_ptr = true; fval++; while(*fval==' '||*fval=='\t')fval++; }

                /* Resolve the field in the DB. */
                const sig_field_t *fld = NULL;
                for (int i = 0; i < st->nfields; i++) {
                    if (strcmp(st->fields[i].name, fname) == 0) { fld = &st->fields[i]; break; }
                }
                if (!fld) {
                    codegen_error(gen, line->line_number,
                        "_GSOSREC %s: no field '%s' in the record (DB shape)",
                        rectype, fname);
                    gen->strict_errors++; perr = true; break;
                }
                /* A pointer field MUST be 4 bytes wide; tagging a non-4-byte
                 * field @ptr is a type error (fail loud). */
                if (tag_ptr && fld->width != 4) {
                    codegen_error(gen, line->line_number,
                        "_GSOSREC %s: field '%s' is %u bytes wide; an @ptr field "
                        "must be a 4-byte pointer", rectype, fname, fld->width);
                    gen->strict_errors++; perr = true; break;
                }
                if (fld->width == 0) {
                    /* zero-width DB artifact (overlapping union member, e.g.
                     * TimeRec createDateTime) — not directly emittable. */
                    codegen_error(gen, line->line_number,
                        "_GSOSREC %s: field '%s' has zero width (a union/overlay "
                        "artifact); address it via an adjacent typed field",
                        rectype, fname);
                    gen->strict_errors++; perr = true; break;
                }
                if (nplan >= 64) { perr = true; break; }
                plan[nplan].off = fld->offset;
                plan[nplan].width = fld->width;
                plan[nplan].is_ptr = tag_ptr;
                safe_strcpy(plan[nplan].val, fval, sizeof(plan[nplan].val));
                nplan++;
            }
            if (perr) break;

            /* Sort the plan by offset (simple insertion sort; <=64 fields). */
            for (int i = 1; i < nplan; i++) {
                int j = i;
                while (j > 0 && plan[j-1].off > plan[j].off) {
                    gsosrec_field_t tmp = plan[j-1]; plan[j-1]=plan[j]; plan[j]=tmp; j--;
                }
            }
            /* Overlap / out-of-bounds guard. */
            for (int i = 0; i < nplan; i++) {
                if ((uint32_t)plan[i].off + plan[i].width > st->size) {
                    codegen_error(gen, line->line_number,
                        "_GSOSREC %s: field at offset %u width %u exceeds record "
                        "size %u", rectype, plan[i].off, plan[i].width, st->size);
                    gen->strict_errors++; perr = true; break;
                }
                if (i > 0 && plan[i].off < plan[i-1].off + plan[i-1].width) {
                    codegen_error(gen, line->line_number,
                        "_GSOSREC %s: fields overlap at offset %u",
                        rectype, plan[i].off);
                    gen->strict_errors++; perr = true; break;
                }
            }
            if (perr) break;

            /* Emit the block in offset order, zero-filling gaps with ds.b, so the
             * whole RecType.size is laid down byte-exact to the DB shape. */
            uint32_t cur = 0;
            for (int i = 0; i < nplan; i++) {
                if (plan[i].off > cur) {
                    snprintf(gln, sizeof(gln), "         ds.b %u", plan[i].off - cur);
                    ctool_emit(gen, gln);
                    cur = plan[i].off;
                }
                if (plan[i].is_ptr) {
                    /* RELOCATABLE pointer field: dc a4 -> a cRELOC, NOT dc i4. */
                    snprintf(gln, sizeof(gln), "         dc   a4'%s'", plan[i].val);
                } else {
                    /* Plain typed value at the DB width (1/2/4 bytes). */
                    const char *ty = (plan[i].width==1) ? "i1" :
                                     (plan[i].width==2) ? "i2" :
                                     (plan[i].width==4) ? "i4" : "i2";
                    snprintf(gln, sizeof(gln), "         dc   %s'%s'", ty, plan[i].val);
                }
                ctool_emit(gen, gln);
                cur += plan[i].width;
            }
            /* trailing zero-fill to RecType.size */
            if (cur < st->size) {
                snprintf(gln, sizeof(gln), "         ds.b %u", st->size - cur);
                ctool_emit(gen, gln);
            }
            break;
        }

        case DIR_MLIWARN: {
            /* MLIWARN call_num[,message] - MLI compatibility warning
             *
             * Warns when code uses ProDOS 8 MLI calls that may have
             * compatibility issues on the IIgs:
             *   call_num - ProDOS MLI call number ($40-$D1)
             *   message  - Optional warning message
             *
             * Known compatibility issues:
             *   - Some calls behave differently under GS/OS
             *   - Slot-based calls may conflict with IIgs hardware
             *   - Memory calls may conflict with IIgs memory model
             */
            if (gen->pass == 2 && operand && *operand) {
                char buf[128];
                safe_strcpy(buf, operand, sizeof(buf));
                char *call_str = buf;
                char *msg_str = strchr(buf, ',');
                if (msg_str) *msg_str++ = '\0';

                expr_evaluate(call_str, expr_ctx, &expr_result);
                int call_num = (int)expr_result.value;

                const char *warning = mli_get_warning((uint8_t)call_num);
                const char *name = mli_get_name((uint8_t)call_num);

                if (warning) {
                    printf("; MLIWARN: %s ($%02X) - %s\n", name, call_num, warning);
                } else if (msg_str && *msg_str) {
                    printf("; MLIWARN: %s ($%02X) - %s\n", name, call_num, msg_str);
                } else {
                    printf("; MLIWARN: %s ($%02X) noted at $%06X\n", name, call_num, gen->pc);
                }
            }
            break;
        }

        case DIR_PALETTE: {
            /* PALETTE index,r,g,b[,count] - Define color palette entry/entries
             *
             * Defines Super Hi-Res palette data:
             *   index - Palette entry (0-15 for single, 0-255 for SCB)
             *   r,g,b - Color components (0-15 each for IIgs)
             *   count - Optional: generate gradient of 'count' entries
             *
             * Emits palette data in IIgs format:
             *   Each entry is 2 bytes: $0RGB (4 bits each, big-endian)
             */
            if (operand && *operand) {
                char buf[64];
                safe_strcpy(buf, operand, sizeof(buf));

                /* Parse: index,r,g,b[,count] */
                char *p = buf;
                int index = (int)strtol(p, &p, 0);
                int r = 0, g = 0, b = 0, count = 1;

                if (*p == ',') { p++; r = (int)strtol(p, &p, 0); }
                if (*p == ',') { p++; g = (int)strtol(p, &p, 0); }
                if (*p == ',') { p++; b = (int)strtol(p, &p, 0); }
                if (*p == ',') { p++; count = (int)strtol(p, &p, 0); }
                if (count < 0) count = 0;
                if (count > 4096) count = 4096;

                /* Clamp to 4-bit values */
                r &= 0x0F; g &= 0x0F; b &= 0x0F;

                if (gen->pass == 2) {
                    printf("; PALETTE[%d]: RGB(%d,%d,%d)", index, r, g, b);
                    if (count > 1) printf(" x%d gradient", count);
                    printf("\n");
                }

                /* Emit palette data */
                for (int i = 0; i < count; i++) {
                    uint16_t color = ((r & 0x0F) << 8) | ((g & 0x0F) << 4) | (b & 0x0F);
                    emit_byte(gen, color & 0xFF);
                    emit_byte(gen, (color >> 8) & 0xFF);
                }
            }
            break;
        }

        case DIR_DISKIMAGE: {
            /* DISKIMAGE format,filename[,options] - Define disk image output
             *
             * Specifies that the output should be written to a disk image:
             *   format   - Image format: 2IMG, PO, DO, WOZ, DSK
             *   filename - Output filename
             *   options  - Optional: BOOT, PRODOS, VOLUME=name
             *
             * This is metadata for build tools - no code is emitted.
             * The assembler records the request for external tools.
             */
            if (gen->pass == 2 && operand && *operand) {
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));
                char *format_str = buf;
                char *file_str = strchr(buf, ',');
                char *opts_str = NULL;

                if (file_str) {
                    *file_str++ = '\0';
                    opts_str = strchr(file_str, ',');
                    if (opts_str) *opts_str++ = '\0';
                }

                /* Validate format */
                int valid_format = 0;
                disk_format_t fmt = DISK_FMT_PO;
                static const char *formats[] = {"2IMG", "PO", "DO", "WOZ", "DSK", "HDV", NULL};
                for (int i = 0; formats[i]; i++) {
                    if (strcasecmp(format_str, formats[i]) == 0) {
                        valid_format = 1;
                        if (strcasecmp(format_str, "2IMG") == 0) fmt = DISK_FMT_2IMG;
                        else if (strcasecmp(format_str, "PO") == 0) fmt = DISK_FMT_PO;
                        else if (strcasecmp(format_str, "DO") == 0) fmt = DISK_FMT_DO;
                        else if (strcasecmp(format_str, "WOZ") == 0) fmt = DISK_FMT_WOZ;
                        else if (strcasecmp(format_str, "DSK") == 0) fmt = DISK_FMT_DSK;
                        else if (strcasecmp(format_str, "HDV") == 0) fmt = DISK_FMT_HDV;
                        break;
                    }
                }

                if (!valid_format) {
                    printf("; WARNING: DISKIMAGE: Unknown format '%s' (use 2IMG, PO, DO, WOZ, DSK, HDV)\n", format_str);
                } else if (file_str && *file_str) {
                    dir_trim(file_str);
                    dir_strip_quotes(file_str);
                    printf("; DISKIMAGE: %s format -> '%s'", format_str, file_str);
                    if (opts_str && *opts_str) printf(" [%s]", opts_str);
                    printf("\n");

                    gen->rosetta_ext.disk_image_enabled = true;
                    gen->rosetta_ext.disk_image.format = fmt;
                    safe_strcpy(gen->rosetta_ext.disk_image.filename, file_str,
                                sizeof(gen->rosetta_ext.disk_image.filename));

                    if (opts_str && *opts_str) {
                        char opts_buf[256];
                        safe_strcpy(opts_buf, opts_str, sizeof(opts_buf));
                        char *opt = strtok(opts_buf, ",");
                        while (opt) {
                            dir_trim(opt);
                            if (strcasecmp(opt, "BOOT") == 0) {
                                gen->rosetta_ext.disk_image.bootable = true;
                            } else if (strcasecmp(opt, "PRODOS") == 0) {
                                gen->rosetta_ext.disk_image.prodos = true;
                            } else if (strncasecmp(opt, "VOLUME=", 7) == 0) {
                                safe_strcpy(gen->rosetta_ext.disk_image.volume_name,
                                            opt + 7, sizeof(gen->rosetta_ext.disk_image.volume_name));
                            } else if (strncasecmp(opt, "SIZE=", 5) == 0) {
                                gen->rosetta_ext.disk_image.size_blocks =
                                    (uint32_t)strtol(opt + 5, NULL, 0);
                            } else if (strncasecmp(opt, "FILETYPE=", 9) == 0) {
                                gen->rosetta_ext.disk_image.file_type =
                                    (uint16_t)strtol(opt + 9, NULL, 0);
                            } else if (strncasecmp(opt, "AUXTYPE=", 8) == 0) {
                                gen->rosetta_ext.disk_image.aux_type =
                                    (uint16_t)strtol(opt + 8, NULL, 0);
                            }
                            opt = strtok(NULL, ",");
                        }
                    }
                } else {
                    printf("; DISKIMAGE: %s format (no filename specified)\n", format_str);
                }
            }
            break;
        }

        case DIR_SHR_SCREEN: {
            /* SHR_SCREEN mode,width,height[,options] - Define Super Hi-Res screen
             *
             * Allocates and defines a Super Hi-Res screen buffer:
             *   mode   - Screen mode: 320, 640, 3200 (Fill mode), FILL
             *   width  - Screen width in pixels (160, 320, 640)
             *   height - Screen height in lines (1-200)
             *   options - Optional: DOUBLE (double buffer), INTERLACE
             *
             * Emits:
             *   - SCB table (1 byte per line)
             *   - Palette table (32 bytes per palette)
             *   - Screen data area reservation
             */
            if (operand && *operand) {
                char buf[128];
                safe_strcpy(buf, operand, sizeof(buf));

                /* Parse: mode,width,height[,options] */
                char *p = buf;
                char *mode_str = p;
                while (*p && *p != ',') p++;
                if (*p == ',') *p++ = '\0';

                int width = 320, height = 200;
                char *opts = NULL;

                if (*p) {
                    width = (int)strtol(p, &p, 0);
                    if (*p == ',') { p++; height = (int)strtol(p, &p, 0); }
                    if (*p == ',') { p++; opts = p; }
                }

                /* Determine mode */
                int mode = 0;  /* 0=320, 1=640, 2=3200/fill */
                if (strcasecmp(mode_str, "640") == 0) mode = 1;
                else if (strcasecmp(mode_str, "3200") == 0 ||
                         strcasecmp(mode_str, "FILL") == 0) mode = 2;

                /* Calculate sizes */
                int scb_size = height;                        /* 1 byte per line */
                int pal_size = (mode == 2) ? 200 * 32 : 32;  /* 3200 has per-line palettes */
                int screen_size = (mode == 1) ? 160 * height : 160 * height;
                int total_size = scb_size + pal_size + screen_size;

                if (gen->pass == 2) {
                    printf("; SHR_SCREEN: %s mode %dx%d", mode_str, width, height);
                    if (opts) printf(" [%s]", opts);
                    printf(" (%d bytes total)\n", total_size);
                }

                /* Emit SCB table (all lines same mode) */
                uint8_t scb_val = (mode == 1) ? 0x80 : 0x00;  /* Bit 7 = 640 mode */
                for (int i = 0; i < scb_size; i++) {
                    emit_byte(gen, scb_val);
                }

                /* Emit palette (default grayscale) */
                for (int i = 0; i < pal_size / 2; i++) {
                    int idx = i % 16;
                    int gray = idx;  /* 0-15 grayscale */
                    uint16_t color = (uint16_t)((gray << 8) | (gray << 4) | gray);
                    emit_byte(gen, color & 0xFF);
                    emit_byte(gen, (color >> 8) & 0xFF);
                }

                /* Reserve screen data area (DS equivalent) */
                for (int i = 0; i < screen_size; i++) {
                    emit_byte(gen, 0x00);
                }
            }
            break;
        }

        case DIR_DEBUG_SYMBOLS: {
            /* DEBUG_SYMBOLS filename[,format] - Output debug symbol file
             *
             * Generates a debug symbol file for use with emulators/debuggers:
             *   filename - Output filename for symbols
             *   format   - Optional format: ROSETTA (default), GSBug, ORCA, JSON
             *
             * Supported formats:
             *   ROSETTA - Binary format with type info
             *   GSBUG   - Apple IIgs System Debugger format
             *   ORCA    - ORCA/APW-compatible .sym format
             *   JSON    - JSON export for modern tools
             *   MAME    - MAME debugger .sym format
             */
            if (gen->pass == 2 && operand && *operand) {
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));
                char *file_str = buf;
                char *format_str = NULL;
                while (*file_str == ' ' || *file_str == '\t') file_str++;

                /* Two spellings.  The documented one is filename[,format].
                 * The unit test 37 one is FORMAT "filename": a format word,
                 * blanks, then a quoted name.  Before, the second form kept
                 * the whole operand, quotes included, as the file name and
                 * wrote a file named ROSETTA "rosetta_directives.json". */
                {
                    char *w = file_str;
                    while (isalnum((unsigned char)*w) || *w == '_') w++;
                    char *q = w;
                    while (*q == ' ' || *q == '\t') q++;
                    if (w > file_str && q > w && (*q == '"' || *q == '\'')) {
                        *w = '\0';
                        format_str = file_str;
                        file_str = q;
                    }
                }
                if (!format_str) {
                    /* A comma outside quotes separates the format. */
                    char quote = 0;
                    for (char *c = file_str; *c; c++) {
                        if (quote) { if (*c == quote) quote = 0; }
                        else if (*c == '"' || *c == '\'') quote = *c;
                        else if (*c == ',') { *c = '\0'; format_str = c + 1; break; }
                    }
                }

                /* Trim blanks around the filename, then its quotes. */
                {
                    size_t len = strlen(file_str);
                    while (len > 0 && (file_str[len-1] == ' ' || file_str[len-1] == '\t'))
                        file_str[--len] = '\0';
                }
                if (*file_str == '"' || *file_str == '\'') {
                    char quote = *file_str++;
                    size_t len = strlen(file_str);
                    if (len > 0 && file_str[len-1] == quote) file_str[len-1] = '\0';
                }
                if (!*file_str || strpbrk(file_str, "\"'") != NULL) {
                    codegen_error(gen, line->line_number,
                        "DEBUG_SYMBOLS: malformed file name in '%s' "
                        "(use filename[,format] or FORMAT \"filename\")", operand);
                    break;
                }

                /* Trim whitespace from format */
                if (format_str) {
                    while (*format_str == ' ' || *format_str == '\t') format_str++;
                    size_t len = strlen(format_str);
                    while (len > 0 && (format_str[len-1] == ' ' || format_str[len-1] == '\t'))
                        format_str[--len] = '\0';
                }

                /* Validate and set format */
                int fmt = DEBUG_FORMAT_ROSETTA;
                debug_sym_format_t ext_fmt = DEBUG_FMT_JSON;
                bool use_ext = true;
                if (format_str && *format_str) {
                    if (strcasecmp(format_str, "JSON") == 0) {
                        ext_fmt = DEBUG_FMT_JSON;
                        use_ext = true;
                    } else if (strcasecmp(format_str, "MAME") == 0) {
                        ext_fmt = DEBUG_FMT_MAME;
                        use_ext = true;
                    } else if (strcasecmp(format_str, "ROSETTA") == 0) {
                        ext_fmt = DEBUG_FMT_JSON;
                        use_ext = true;
                    } else if (strcasecmp(format_str, "BINARY") == 0) {
                        ext_fmt = DEBUG_FMT_ROSETTA;
                        use_ext = true;
                    } else if (strcasecmp(format_str, "GSBUG") == 0 ||
                               strcasecmp(format_str, "ORCA") == 0) {
                        fmt = DEBUG_FORMAT_GSBUG;
                        use_ext = false;
                    } else {
                        codegen_warning(gen, gen->current_line,
                            "Unknown DEBUG_SYMBOLS format '%s', using ROSETTA", format_str);
                    }
                }

                /* Store debug symbol output request */
                if (use_ext) {
                    gen->debug_sym_file[0] = '\0';
                    gen->debug_sym_external = true;
                    safe_strcpy(gen->rosetta_ext.debug.debug_sym_file, file_str,
                                sizeof(gen->rosetta_ext.debug.debug_sym_file));
                    gen->rosetta_ext.debug.debug_sym_format = ext_fmt;
                    gen->rosetta_ext.debug.debug_sym_enabled = true;
                } else {
                    safe_strcpy(gen->debug_sym_file, file_str, sizeof(gen->debug_sym_file));
                    gen->debug_sym_format = fmt;
                    gen->debug_sym_external = false;
                }

                if (gen->listing_on) {
                    if (use_ext) {
                        const char *name = "JSON";
                        if (ext_fmt == DEBUG_FMT_MAME) name = "MAME";
                        else if (ext_fmt == DEBUG_FMT_ROSETTA) name = "ROSETTA_BIN";
                        printf("; DEBUG_SYMBOLS: %s format -> '%s'\n", name, file_str);
                    } else {
                        static const char *fmt_names[] = {"ROSETTA", "GSBUG", "MAME"};
                        printf("; DEBUG_SYMBOLS: %s format -> '%s'\n",
                               fmt_names[fmt % 3], file_str);
                    }
                }
            }
            break;
        }

        case DIR_INTERLEAVE: {
            /* INTERLEAVE mode,label,count - Interleave graphics data
             *
             * Rearranges graphics data for faster SHR display:
             *   mode  - Interleave pattern: LINE, BANK, WORD
             *   label - Source data label
             *   count - Number of elements
             *
             * LINE: Rearranges by scanline (for SHR)
             * BANK: Interleaves for bank-switching games
             * WORD: Swaps bytes in words (big/little endian)
             *
             * This is a post-processing directive that reorders
             * data after assembly for optimized display access.
             */
            if (gen->pass == 2 && operand && *operand) {
                char buf[128];
                safe_strcpy(buf, operand, sizeof(buf));

                char *mode_str = buf;
                char *label_str = strchr(buf, ',');
                char *count_str = NULL;

                if (label_str) {
                    *label_str++ = '\0';
                    count_str = strchr(label_str, ',');
                    if (count_str) *count_str++ = '\0';
                }

                /* Validate mode */
                int valid_mode = 0;
                static const char *modes[] = {"LINE", "BANK", "WORD", "NIBBLE", NULL};
                for (int i = 0; modes[i]; i++) {
                    if (strcasecmp(mode_str, modes[i]) == 0) {
                        valid_mode = 1;
                        break;
                    }
                }

                if (!valid_mode) {
                    printf("; WARNING: INTERLEAVE: Unknown mode '%s' (use LINE, BANK, WORD, NIBBLE)\n",
                           mode_str);
                } else if (label_str && *label_str) {
                    int count = count_str ? (int)strtol(count_str, NULL, 0) : 0;
                    printf("; INTERLEAVE: %s mode, source='%s'", mode_str, label_str);
                    if (count > 0) printf(", count=%d", count);
                    printf(" at $%06X\n", gen->pc);
                } else {
                    printf("; INTERLEAVE: missing source label\n");
                }
            }
            break;
        }

        case DIR_RESOURCE: {
            /* RESOURCE type,id[,attrs,name] - Define resource fork data
             *
             * Creates a resource entry for the IIgs resource fork:
             *   type  - 4-character resource type (e.g., rIcon, rMenu)
             *   id    - Resource ID (16-bit integer)
             *   attrs - Optional: attributes (locked, purgeable, etc.)
             *   name  - Optional: resource name string
             *
             * Common resource types:
             *   rIcon ($8001)    - Icon data
             *   rPicture ($8002) - Picture data
             *   rMenu ($8004)    - Menu template
             *   rMenuItem ($8005)- Menu item
             *   rTextEdit ($800B)- Text edit control
             *   rWindow ($800E)  - Window template
             *   rDialog ($800F)  - Dialog template
             *   rString ($8006)  - String data
             *   rStringList($8007)- String list
             *
             * Attribute flags:
             *   LOCKED (0x0001), PURGEABLE (0x0002), PRELOAD (0x0004)
             */
            if (gen->pass == 2 && operand && *operand) {
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));

                char *type_str = buf;
                char *id_str = strchr(buf, ',');
                char *attrs_str = NULL;
                char *name_str = NULL;

                if (id_str) {
                    *id_str++ = '\0';
                    attrs_str = strchr(id_str, ',');
                    if (attrs_str) {
                        *attrs_str++ = '\0';
                        name_str = strchr(attrs_str, ',');
                        if (name_str) *name_str++ = '\0';
                    }
                }

                /* Parse resource type */
                uint32_t res_type = 0;
                if (type_str[0] == '$') {
                    res_type = (uint32_t)strtol(type_str + 1, NULL, 16);
                } else if (type_str[0] == 'r') {
                    /* Look up symbolic type */
                    static const struct { const char *name; uint32_t type; } res_types[] = {
                        {"rIcon", 0x8001}, {"rPicture", 0x8002}, {"rControlList", 0x8003},
                        {"rMenu", 0x8004}, {"rMenuItem", 0x8005}, {"rString", 0x8006},
                        {"rStringList", 0x8007}, {"rText", 0x8008}, {"rCode", 0x8009},
                        {"rCtlDefProc", 0x800A}, {"rTextEdit", 0x800B}, {"rWindow", 0x800E},
                        {"rDialog", 0x800F}, {"rAlertString", 0x8015}, {"rToolStartup", 0x8016},
                        {"rVersion", 0x8029}, {"rComment", 0x802A}, {"rBundle", 0x802B},
                        {NULL, 0}
                    };
                    for (int i = 0; res_types[i].name; i++) {
                        if (strcasecmp(type_str, res_types[i].name) == 0) {
                            res_type = res_types[i].type;
                            break;
                        }
                    }
                } else {
                    /* Assume 4-character type code */
                    for (int i = 0; i < 4 && type_str[i]; i++) {
                        res_type = (res_type << 8) | (uint8_t)type_str[i];
                    }
                }

                int res_id = id_str ? (int)strtol(id_str, NULL, 0) : 1;

                /* Parse attributes - Iteration 61: hash lookup */
                uint16_t attrs = parse_resource_attrs(attrs_str);

                if (name_str) {
                    dir_trim(name_str);
                    dir_strip_quotes(name_str);
                }

                /* Auto-close prior resource if still open */
                if (gen->rosetta_ext.resources.active) {
                    rosetta_ext_resource_end(&gen->rosetta_ext);
                }

                rosetta_ext_resource_begin(&gen->rosetta_ext, res_type,
                                           (uint16_t)res_id, attrs, name_str);

                if (gen->listing_on) {
                    printf("; RESOURCE: type=$%04X id=%d attrs=$%04X",
                           res_type, res_id, attrs);
                    if (name_str && *name_str) printf(" name='%s'", name_str);
                    printf(" at $%06X\n", gen->pc);
                }
            }
            break;
        }

        case DIR_RDEF: {
            /* RDEF type,id[,name[,attrs]] - Begin resource definition (data follows) */
            if (gen->pass == 2 && operand && *operand) {
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));

                char *type_str = buf;
                char *id_str = strchr(buf, ',');
                char *name_str = NULL;
                char *attrs_str = NULL;

                if (id_str) {
                    *id_str++ = '\0';
                    name_str = strchr(id_str, ',');
                    if (name_str) {
                        *name_str++ = '\0';
                        attrs_str = strchr(name_str, ',');
                        if (attrs_str) *attrs_str++ = '\0';
                    }
                }

                uint32_t res_type = 0;
                if (type_str[0] == '$' || DIR_ISDIGIT(type_str[0])) {
                    expr_evaluate(type_str, expr_ctx, &expr_result);
                    res_type = (uint32_t)expr_result.value;
                } else if (type_str[0] == 'r') {
                    /* Use same lookup table as RESOURCE */
                    static const struct { const char *name; uint32_t type; } res_types[] = {
                        {"rIcon", 0x8001}, {"rPicture", 0x8002}, {"rControlList", 0x8003},
                        {"rMenu", 0x8004}, {"rMenuItem", 0x8005}, {"rString", 0x8006},
                        {"rStringList", 0x8007}, {"rText", 0x8008}, {"rCode", 0x8009},
                        {"rCtlDefProc", 0x800A}, {"rTextEdit", 0x800B}, {"rWindow", 0x800E},
                        {"rDialog", 0x800F}, {"rAlertString", 0x8015}, {"rToolStartup", 0x8016},
                        {"rVersion", 0x8029}, {"rComment", 0x802A}, {"rBundle", 0x802B},
                        {NULL, 0}
                    };
                    for (int i = 0; res_types[i].name; i++) {
                        if (strcasecmp(type_str, res_types[i].name) == 0) {
                            res_type = res_types[i].type;
                            break;
                        }
                    }
                }

                int res_id = id_str ? (int)strtol(id_str, NULL, 0) : 1;
                uint16_t attrs = parse_resource_attrs(attrs_str);
                if (name_str) {
                    dir_trim(name_str);
                    dir_strip_quotes(name_str);
                }

                if (gen->rosetta_ext.resources.active) {
                    rosetta_ext_resource_end(&gen->rosetta_ext);
                }

                rosetta_ext_resource_begin(&gen->rosetta_ext, res_type,
                                           (uint16_t)res_id, attrs, name_str);

                if (gen->listing_on) {
                    printf("; RDEF: type=$%04X id=%d attrs=$%04X\n",
                           res_type, res_id, attrs);
                }
            }
            break;
        }

        case DIR_REND: {
            /* REND - End resource definition */
            if (gen->pass == 2) {
                rosetta_ext_resource_end(&gen->rosetta_ext);
                if (gen->listing_on) {
                    printf("; REND at $%06X\n", gen->pc);
                }
            }
            break;
        }

        case DIR_INCRES: {
            /* INCRES 'file','type',id[,SWAP16]
             * Include raw resource data from a Mac resource fork file.
             * SWAP16 option byte-swaps each 16-bit word (big→little endian).
             *
             * Syntax: INCRES 'CQD.r','clut',4
             *         INCRES 'CQD.r','clut',4,SWAP16
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "INCRES requires 'file','type',id");
                break;
            }

            const char *p = operand;
            while (*p == ' ' || *p == '\t') p++;

            /* Parse filename */
            char res_file[512];
            size_t fn_len = 0;
            char quote = 0;
            if (*p == '\'' || *p == '"') {
                quote = *p++;
                while (*p && *p != quote && fn_len < sizeof(res_file) - 1)
                    res_file[fn_len++] = *p++;
                if (*p == quote) p++;
            } else {
                codegen_error(gen, line->line_number, "INCRES: filename must be quoted");
                break;
            }
            res_file[fn_len] = '\0';

            /* Skip comma */
            while (*p == ' ' || *p == '\t') p++;
            if (*p != ',') {
                codegen_error(gen, line->line_number, "INCRES: expected comma after filename");
                break;
            }
            p++;
            while (*p == ' ' || *p == '\t') p++;

            /* Parse resource type (4-char code) */
            char res_type[8];
            size_t type_len = 0;
            if (*p == '\'' || *p == '"') {
                quote = *p++;
                while (*p && *p != quote && type_len < 4)
                    res_type[type_len++] = *p++;
                if (*p == quote) p++;
            } else {
                codegen_error(gen, line->line_number, "INCRES: resource type must be quoted");
                break;
            }
            /* Pad to 4 chars with spaces */
            while (type_len < 4) res_type[type_len++] = ' ';
            res_type[4] = '\0';

            /* Skip comma, parse resource ID */
            while (*p == ' ' || *p == '\t') p++;
            if (*p != ',') {
                codegen_error(gen, line->line_number, "INCRES: expected comma after type");
                break;
            }
            p++;
            while (*p == ' ' || *p == '\t') p++;
            expr_evaluate(p, expr_ctx, &expr_result);
            int16_t res_id = (int16_t)expr_result.value;

            /* Check for SWAP16 option */
            bool swap16 = false;
            while (*p && *p != ',') p++;
            if (*p == ',') {
                p++;
                while (*p == ' ' || *p == '\t') p++;
                if (strncasecmp(p, "SWAP16", 6) == 0) swap16 = true;
            }

            /* Build path relative to current source file */
            char full_path[1024];
            if (res_file[0] == '/' || res_file[0] == '\\' ||
                (fn_len >= 2 && res_file[1] == ':')) {
                strncpy(full_path, res_file, sizeof(full_path) - 1);
                full_path[sizeof(full_path) - 1] = '\0';
            } else if (gen->current_file) {
                strncpy(full_path, gen->current_file, sizeof(full_path) - 1);
                full_path[sizeof(full_path) - 1] = '\0';
                char *sep = strrchr(full_path, '/');
                char *sep2 = strrchr(full_path, '\\');
                if (sep2 && (!sep || sep2 > sep)) sep = sep2;
                if (sep) {
                    sep[1] = '\0';
                    strncat(full_path, res_file, sizeof(full_path) - strlen(full_path) - 1);
                } else {
                    strncpy(full_path, res_file, sizeof(full_path) - 1);
                }
            } else {
                strncpy(full_path, res_file, sizeof(full_path) - 1);
                full_path[sizeof(full_path) - 1] = '\0';
            }

            /* Open and parse resource fork file
             * Mac resource fork format:
             *   Offset 0: 4 bytes - data offset
             *   Offset 4: 4 bytes - map offset
             *   Offset 8: 4 bytes - data length
             *   Offset 12: 4 bytes - map length
             * Resource map (at map offset):
             *   +24: 2 bytes - type list offset (relative to map start)
             *   Type list (at map + type_list_offset):
             *     +0: 2 bytes - number of types minus 1
             *     For each type:
             *       +0: 4 bytes - type code
             *       +2: 2 bytes - number of resources minus 1
             *       +4: 2 bytes - offset to reference list (relative to type list start)
             *     Reference list entry:
             *       +0: 2 bytes - resource ID
             *       +2: 2 bytes - name offset
             *       +4: 1 byte - attributes
             *       +5: 3 bytes - data offset (relative to data section start)
             * Resource data (at data offset + resource data offset):
             *   +0: 4 bytes - data length
             *   +4: data bytes
             */
            FILE *fp = fopen(full_path, "rb");
            if (!fp) {
                codegen_error(gen, line->line_number, "INCRES: cannot open '%s'", full_path);
                break;
            }

            /* R2-3: determine the file size up front so every offset taken from
             * the (untrusted) resource fork can be bounds-checked before a seek
             * or before advancing PC. Bail if the fork is unseekable. */
            long file_size_l = -1;
            if (fseek(fp, 0, SEEK_END) == 0) file_size_l = ftell(fp);
            if (file_size_l < 0) {
                fclose(fp);
                codegen_error(gen, line->line_number,
                              "INCRES: cannot determine size of '%s'", full_path);
                break;
            }
            uint32_t file_size = (uint32_t)file_size_l;
            fseek(fp, 0, SEEK_SET);

            /* Read resource fork header */
            uint8_t hdr[16];
            if (fread(hdr, 1, 16, fp) != 16) {
                fclose(fp);
                codegen_error(gen, line->line_number, "INCRES: file too small for resource fork header");
                break;
            }

            /* Big-endian 32-bit reads */
            #define BE32(b) (((uint32_t)(b)[0]<<24)|((uint32_t)(b)[1]<<16)|((uint32_t)(b)[2]<<8)|(b)[3])
            #define BE16(b) (((uint16_t)(b)[0]<<8)|(b)[1])

            uint32_t data_offset = BE32(hdr);
            uint32_t map_offset = BE32(hdr + 4);

            /* R2-3: the map offset comes from the untrusted fork. Reject if the
             * map header (+24 type-list-offset field, 2 bytes) is out of file. */
            if ((uint64_t)map_offset + 24 + 2 > file_size) {
                fclose(fp);
                codegen_error(gen, line->line_number,
                              "INCRES: map offset out of range in '%s'", full_path);
                break;
            }

            /* Read type list offset from map */
            fseek(fp, (long)(map_offset + 24), SEEK_SET);
            uint8_t tlo[2];
            if (fread(tlo, 1, 2, fp) != 2) {
                fclose(fp);
                codegen_error(gen, line->line_number, "INCRES: cannot read type list offset");
                break;
            }
            uint32_t type_list_abs = map_offset + BE16(tlo);

            /* R2-3: bound the type-list base (+2 for the count word). */
            if ((uint64_t)type_list_abs + 2 > file_size) {
                fclose(fp);
                codegen_error(gen, line->line_number,
                              "INCRES: type list out of range in '%s'", full_path);
                break;
            }

            /* Read number of types */
            fseek(fp, (long)type_list_abs, SEEK_SET);
            uint8_t ntb[2];
            if (fread(ntb, 1, 2, fp) != 2) { fclose(fp); break; }
            int num_types = BE16(ntb) + 1;

            /* Search for matching type */
            bool found = false;
            for (int t = 0; t < num_types && !found; t++) {
                uint8_t te[8];
                fseek(fp, (long)(type_list_abs + 2 + t * 8), SEEK_SET);
                if (fread(te, 1, 8, fp) != 8) break;

                if (memcmp(te, res_type, 4) != 0) continue;

                int num_res = BE16(te + 4) + 1;
                uint16_t ref_offset = BE16(te + 6);
                uint32_t ref_abs = type_list_abs + ref_offset;

                for (int r = 0; r < num_res; r++) {
                    uint8_t re[12];
                    fseek(fp, (long)(ref_abs + r * 12), SEEK_SET);
                    if (fread(re, 1, 12, fp) != 12) break;

                    int16_t rid = (int16_t)BE16(re);
                    if (rid != res_id) continue;

                    /* Found the resource - get data offset (3 bytes at re+5) */
                    uint32_t res_data_off = ((uint32_t)re[5] << 16) | ((uint32_t)re[6] << 8) | re[7];
                    uint32_t abs_data_pos = data_offset + res_data_off;

                    /* R2-3: bound the data position (+4 length prefix) inside the
                     * file BEFORE reading data_len and advancing PC. */
                    if ((uint64_t)abs_data_pos + 4 > file_size) {
                        codegen_error(gen, line->line_number,
                                      "INCRES: resource data offset out of range in '%s'",
                                      full_path);
                        found = true;
                        break;
                    }

                    /* Read resource data length */
                    fseek(fp, (long)abs_data_pos, SEEK_SET);
                    uint8_t dlb[4];
                    if (fread(dlb, 1, 4, fp) != 4) break;
                    uint32_t data_len = BE32(dlb);

                    /* R2-3: clamp data_len to what actually remains in the file so
                     * a crafted/truncated BE32 length (e.g. 0xFFFFFFFF) can neither
                     * corrupt PC nor spin the emit loop ~4 GB. */
                    {
                        uint32_t avail = file_size - (abs_data_pos + 4);
                        if (data_len > avail) {
                            codegen_error(gen, line->line_number,
                                "INCRES: resource data length %u exceeds file "
                                "(%u bytes available) in '%s'",
                                data_len, avail, full_path);
                            data_len = avail;
                        }
                    }

                    if (gen->pass == 2 && data_len > 0) {
                        uint8_t buf[4096];
                        uint32_t remaining = data_len;
                        while (remaining > 0) {
                            size_t chunk = (remaining > sizeof(buf)) ? sizeof(buf) : remaining;
                            size_t got = fread(buf, 1, chunk, fp);
                            if (got == 0) break;
                            if (swap16) {
                                /* Byte-swap each 16-bit word */
                                for (size_t i = 0; i + 1 < got; i += 2) {
                                    uint8_t tmp = buf[i];
                                    buf[i] = buf[i + 1];
                                    buf[i + 1] = tmp;
                                }
                            }
                            codegen_emit(gen, buf, got);
                            remaining -= (uint32_t)got;
                        }
                    }
                    gen->pc += data_len;
                    found = true;
                    break;
                }
            }

            #undef BE32
            #undef BE16

            fclose(fp);
            if (!found) {
                codegen_error(gen, line->line_number, "INCRES: resource '%s' ID %d not found in '%s'",
                              res_type, res_id, res_file);
            }
            break;
        }

        default:
            return -1;
    }
    return 0;
}
