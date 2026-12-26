/**
 * @file ai_assist.c
 * @brief AI-Assisted Analysis Implementation
 *
 * Bridges the analysis pipeline with AI backends (Ollama).
 *
 * Part of Sprint 8.1 - AI-Assisted Decompilation
 */

#include "ai_assist.h"
#include "disasm_internal.h"
#include "ollama.h"
#include "platform_compat.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*===========================================================================
 * Circuit Breaker
 *===========================================================================*/

#define AI_MAX_CONSECUTIVE_FAILURES 3

static void (*g_ai_progress_callback)(const char *msg, int current, int total) = NULL;

static void ai_reset_circuit_breaker(ai_context_t *ctx) {
    if (ctx) ctx->consecutive_failures = 0;
}

static bool ai_circuit_breaker_tripped(const ai_context_t *ctx) {
    return ctx && ctx->consecutive_failures >= AI_MAX_CONSECUTIVE_FAILURES;
}

static void ai_record_failure(ai_context_t *ctx) {
    if (!ctx) return;
    ctx->consecutive_failures++;
    if (ctx->consecutive_failures >= AI_MAX_CONSECUTIVE_FAILURES) {
        if (ctx->config.verbose) {
            fprintf(stderr, "[AI] Circuit breaker tripped - disabling AI\n");
        }
        ctx->available = false;
    }
}

/*===========================================================================
 * Configuration
 *===========================================================================*/

void ai_default_config(ai_config_t *config) {
    if (!config) return;

    memset(config, 0, sizeof(*config));
    config->backend = "ollama";
    config->model = NULL;
    config->host = NULL;
    config->enable_function_naming = true;
    config->enable_comments = false;
    config->enable_data_detection = true;
    config->max_functions_per_batch = 10;
    config->timeout_seconds = 120;
    config->temperature = 0.3f;
    config->verbose = false;
}

/*===========================================================================
 * Lifecycle
 *===========================================================================*/

ai_context_t *ai_init(const ai_config_t *config) {
    ai_context_t *ctx = calloc(1, sizeof(ai_context_t));
    if (!ctx) return NULL;

    if (config) {
        ctx->config = *config;
    } else {
        ai_default_config(&ctx->config);
    }

    if (ctx->config.verbose) {
        fprintf(stderr, "[AI] Initializing backend '%s'...\n", ctx->config.backend);
    }

    /* Initialize Ollama backend */
    ollama_config_t ollama_cfg = ollama_default_config();

    if (ctx->config.model) {
        ollama_cfg.model = strdup(ctx->config.model);
    }
    if (ctx->config.host) {
        ollama_cfg.host = strdup(ctx->config.host);
    }
    ollama_cfg.timeout_seconds = ctx->config.timeout_seconds;
    ollama_cfg.temperature = ctx->config.temperature;
    ollama_cfg.verbose = ctx->config.verbose;

    if (ollama_init(&ollama_cfg)) {
        if (ctx->config.verbose) {
            fprintf(stderr, "[AI] Testing Ollama connection...\n");
        }
        ctx->available = ollama_is_available();
        ctx->initialized = true;

        if (!ctx->available && ctx->config.verbose) {
            fprintf(stderr, "[AI] Ollama server not responding - AI disabled\n");
        }
    } else {
        if (ctx->config.verbose) {
            fprintf(stderr, "[AI] Failed to initialize Ollama client\n");
        }
        ctx->available = false;
        ctx->initialized = true;
    }

    /* Free temporary strings */
    free(ollama_cfg.model);
    free(ollama_cfg.host);

    if (ctx->config.verbose) {
        fprintf(stderr, "[AI] Initialization complete: available=%s\n",
                ctx->available ? "yes" : "no");
    }

    return ctx;
}

bool ai_is_available(const ai_context_t *ctx) {
    return ctx && ctx->available;
}

bool ai_quick_check(ai_context_t *ctx) {
    if (!ctx || !ctx->initialized || !ctx->available) return false;

    bool still_available = ollama_check_available(2);
    if (!still_available) {
        if (ctx->config.verbose) {
            fprintf(stderr, "[AI] Quick check failed - disabling AI\n");
        }
        ctx->available = false;
    }
    return still_available;
}

void ai_shutdown(ai_context_t *ctx) {
    if (!ctx) return;

    if (ctx->initialized) {
        ollama_cleanup();
    }

    free(ctx);
}

/*===========================================================================
 * Analysis Functions
 *===========================================================================*/

char *ai_suggest_function_name(ai_context_t *ctx,
                               const char *asm_listing,
                               const char *context) {
    if (!ctx || !ctx->available || !asm_listing) return NULL;
    if (ai_circuit_breaker_tripped(ctx)) return NULL;

    if (ctx->config.verbose) {
        fprintf(stderr, "[AI] Requesting function name...\n");
    }

    char *result = ollama_suggest_function_name(asm_listing, context);

    if (result) {
        ctx->functions_named++;
        ctx->api_calls_made++;
        ai_reset_circuit_breaker(ctx);
        if (ctx->config.verbose) {
            fprintf(stderr, "[AI] Suggestion: %s\n", result);
        }
    } else {
        ai_record_failure(ctx);
    }

    return result;
}

char *ai_describe_function(ai_context_t *ctx,
                           const char *asm_listing,
                           const char *func_name) {
    if (!ctx || !ctx->available || !asm_listing) return NULL;
    if (ai_circuit_breaker_tripped(ctx)) return NULL;

    if (ctx->config.verbose) {
        fprintf(stderr, "[AI] Requesting description for '%s'...\n",
                func_name ? func_name : "(unnamed)");
    }

    char *result = ollama_describe_function(asm_listing, func_name);

    if (result) {
        ctx->api_calls_made++;
        ai_reset_circuit_breaker(ctx);
    } else {
        ai_record_failure(ctx);
    }

    return result;
}

char *ai_classify_region(ai_context_t *ctx,
                         const char *hex_bytes,
                         const char *asm_code,
                         const char *context) {
    if (!ctx || !ctx->available) return NULL;
    if (ai_circuit_breaker_tripped(ctx)) return NULL;

    if (ctx->config.verbose) {
        fprintf(stderr, "[AI] Classifying region...\n");
    }

    char *result = ollama_detect_data_region(hex_bytes, asm_code, context);

    if (result) {
        ctx->data_regions_detected++;
        ctx->api_calls_made++;
        ai_reset_circuit_breaker(ctx);
        if (ctx->config.verbose) {
            fprintf(stderr, "[AI] Classification: %s\n", result);
        }
    } else {
        ai_record_failure(ctx);
    }

    return result;
}

char *ai_generate_comments(ai_context_t *ctx, const char *asm_code) {
    if (!ctx || !ctx->available || !asm_code) return NULL;
    if (ai_circuit_breaker_tripped(ctx)) return NULL;

    if (ctx->config.verbose) {
        fprintf(stderr, "[AI] Generating comments...\n");
    }

    char *result = ollama_generate_comments(asm_code);

    if (result) {
        ctx->comments_generated++;
        ctx->api_calls_made++;
        ai_reset_circuit_breaker(ctx);
    } else {
        ai_record_failure(ctx);
    }

    return result;
}

/*===========================================================================
 * Batch Processing
 *===========================================================================*/

ai_naming_result_t *ai_batch_name_functions(ai_context_t *ctx,
                                             const ai_function_info_t *functions,
                                             size_t count,
                                             const uint8_t *code,
                                             size_t code_size,
                                             uint32_t base_addr) {
    if (!ctx || !ctx->available || !functions || count == 0 || !code) {
        return NULL;
    }

    if (ctx->config.verbose) {
        fprintf(stderr, "[AI] Batch naming %zu functions...\n", count);
    }

    ai_naming_result_t *result = calloc(1, sizeof(ai_naming_result_t));
    if (!result) return NULL;

    result->capacity = count;
    result->names = calloc(count, sizeof(ai_function_name_t));
    if (!result->names) {
        free(result);
        return NULL;
    }

    for (size_t i = 0; i < count && ctx->available; i++) {
        /* Progress callback */
        if (g_ai_progress_callback) {
            char msg[64];
            snprintf(msg, sizeof(msg), "Naming function %zu/%zu", i + 1, count);
            g_ai_progress_callback(msg, (int)(i + 1), (int)count);
        } else if (ctx->config.verbose && (i % 10 == 0 || i == count - 1)) {
            fprintf(stderr, "[AI] Progress: %zu/%zu\n", i + 1, count);
        }

        uint32_t func_offset = functions[i].addr - base_addr;
        uint32_t func_size = functions[i].size;

        if (func_offset >= code_size) continue;
        if (func_offset + func_size > code_size) {
            func_size = (uint32_t)(code_size - func_offset);
        }

        /* Build simple listing (first ~20 instructions) */
        char listing[2048];
        char *p = listing;
        size_t remaining = sizeof(listing);
        size_t bytes = 0;
        size_t max_bytes = func_size < 100 ? func_size : 100;

        p += snprintf(p, remaining, "; Function at $%04X, %u bytes\n",
                      functions[i].addr, func_size);
        remaining = sizeof(listing) - (p - listing);

        /* Simple hex dump for context */
        while (bytes < max_bytes && remaining > 20) {
            int n = snprintf(p, remaining, "%02X ",
                            code[func_offset + bytes]);
            if (n > 0 && (size_t)n < remaining) {
                p += n;
                remaining -= n;
            }
            bytes++;
            if (bytes % 16 == 0 && remaining > 2) {
                *p++ = '\n';
                remaining--;
            }
        }

        /* Build context */
        char context[256];
        snprintf(context, sizeof(context), "Current name: %s, Size: %u bytes",
                 functions[i].current_name ? functions[i].current_name : "unknown",
                 func_size);

        char *suggested = ai_suggest_function_name(ctx, listing, context);

        if (suggested) {
            ai_function_name_t *name = &result->names[result->count++];
            name->address = functions[i].addr;
            name->original_name = functions[i].current_name ?
                                  strdup(functions[i].current_name) : NULL;
            name->suggested_name = suggested;
            name->confidence = 0.7f;
        }
    }

    if (ctx->config.verbose) {
        fprintf(stderr, "[AI] Batch complete: %zu/%zu named\n", result->count, count);
    }

    return result;
}

/*===========================================================================
 * Result Management
 *===========================================================================*/

void ai_free_naming_result(ai_naming_result_t *result) {
    if (!result) return;

    for (size_t i = 0; i < result->count; i++) {
        free(result->names[i].original_name);
        free(result->names[i].suggested_name);
        free(result->names[i].description);
    }
    free(result->names);
    free(result);
}

/*===========================================================================
 * Statistics
 *===========================================================================*/

void ai_get_stats(const ai_context_t *ctx,
                  size_t *out_functions_named,
                  size_t *out_api_calls,
                  float *out_total_time_ms) {
    if (!ctx) return;

    if (out_functions_named) *out_functions_named = ctx->functions_named;
    if (out_api_calls) *out_api_calls = ctx->api_calls_made;
    if (out_total_time_ms) *out_total_time_ms = ctx->total_time_ms;
}

void ai_print_summary(const ai_context_t *ctx) {
    if (!ctx) return;

    fprintf(stderr, "\n=== AI Analysis Summary ===\n");
    fprintf(stderr, "Backend: %s (%s)\n",
            ctx->config.backend,
            ctx->available ? "available" : "unavailable");
    fprintf(stderr, "Functions named: %zu\n", ctx->functions_named);
    fprintf(stderr, "Comments generated: %zu\n", ctx->comments_generated);
    fprintf(stderr, "Data regions detected: %zu\n", ctx->data_regions_detected);
    fprintf(stderr, "API calls: %zu\n", ctx->api_calls_made);
    if (ctx->total_time_ms > 0) {
        fprintf(stderr, "Total time: %.1f ms\n", ctx->total_time_ms);
    }
}

void ai_set_progress_callback(ai_context_t *ctx,
                              void (*callback)(const char *msg, int current, int total)) {
    (void)ctx;
    g_ai_progress_callback = callback;
}

/*===========================================================================
 * Multi-Pass AI Enrichment
 *===========================================================================*/

/**
 * Build rich analysis context string for a function.
 * Gathers calling convention, call graph, loops, I/O, patterns, stack
 * analysis, liveness, and function signature data.
 */
char *ai_build_function_context(disasm_context_t *ctx,
                                uint32_t func_addr, uint32_t func_size) {
    if (!ctx) return NULL;

    /* Allocate working buffer */
    size_t buf_size = 4096;
    char *buf = malloc(buf_size);
    if (!buf) return NULL;

    char *p = buf;
    size_t remaining = buf_size;
    int n;

    /* Header */
    n = snprintf(p, remaining, "Function: $%06X, %u bytes\n", func_addr, func_size);
    if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }

    /* Find func_info for this function */
    const func_info_t *fi = NULL;
    for (size_t i = 0; i < ctx->func_info_count; i++) {
        if (ctx->func_info[i].entry == func_addr) {
            fi = &ctx->func_info[i];
            break;
        }
    }

    /* Calling convention */
    if (fi && fi->call_conv != CALL_CONV_UNKNOWN) {
        const char *conv = NULL;
        switch ((call_conv_t)fi->call_conv) {
            case CALL_CONV_C:        conv = "C-style (caller cleans stack)"; break;
            case CALL_CONV_PASCAL:   conv = "Pascal (callee cleans stack)"; break;
            case CALL_CONV_REGISTER: conv = "Register-based"; break;
            case CALL_CONV_TOOLBOX:  conv = "IIgs Toolbox"; break;
            case CALL_CONV_INTERRUPT: conv = "Interrupt handler"; break;
            default: break;
        }
        if (conv) {
            n = snprintf(p, remaining, "Calling convention: %s\n", conv);
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
        }
    }

    /* Leaf function */
    if (fi && fi->is_leaf) {
        n = snprintf(p, remaining, "Type: Leaf function (no calls)\n");
        if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
    }

    /* Stack frame info */
    frame_info_t *frame = get_stack_frame(ctx, func_addr);
    if (frame && frame->type != FRAME_NONE) {
        n = snprintf(p, remaining, "Stack frame: %d bytes locals",
                     frame->local_size);
        if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
        if (frame->param_size > 0) {
            n = snprintf(p, remaining, ", %d bytes params", frame->param_size);
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
        }
        n = snprintf(p, remaining, "\n");
        if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
    }

    /* Function signature */
    func_signature_t *sig = get_func_signature(ctx, func_addr);
    if (sig && sig->confidence >= 50) {
        char proto[256];
        generate_func_prototype(sig, proto, sizeof(proto));
        n = snprintf(p, remaining, "Signature: %s\n", proto);
        if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
    }

    /* Callees (what this function calls) */
    bool has_callees = false;
    for (size_t i = 0; i < ctx->call_edge_count && remaining > 64; i++) {
        if (ctx->call_edges[i].caller == func_addr ||
            (ctx->call_edges[i].caller >= func_addr &&
             ctx->call_edges[i].caller < func_addr + func_size)) {
            if (!has_callees) {
                n = snprintf(p, remaining, "Calls:");
                if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
                has_callees = true;
            }
            uint32_t callee = ctx->call_edges[i].callee;
            /* Check for AI name from Pass 1 */
            const char *callee_name = NULL;
            if (ctx->ai_func_names) {
                for (size_t j = 0; j < ctx->func_info_count; j++) {
                    if (ctx->func_info[j].entry == callee && ctx->ai_func_names[j]) {
                        callee_name = ctx->ai_func_names[j];
                        break;
                    }
                }
            }
            /* Check for symbol name */
            if (!callee_name && ctx->symbols) {
                callee_name = symtab_name_for_value(ctx->symbols, callee);
            }
            if (callee_name) {
                n = snprintf(p, remaining, " %s($%06X)", callee_name, callee);
            } else {
                /* Check if it's a toolbox call */
                bool is_toolbox = (callee >= 0xE10000 && callee <= 0xE1FFFF);
                n = snprintf(p, remaining, " $%06X%s", callee,
                            is_toolbox ? " [Toolbox]" : "");
            }
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
        }
    }
    if (has_callees) {
        n = snprintf(p, remaining, "\n");
        if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
    }

    /* Callers (who calls this function) */
    bool has_callers = false;
    for (size_t i = 0; i < ctx->call_edge_count && remaining > 64; i++) {
        if (ctx->call_edges[i].callee == func_addr) {
            if (!has_callers) {
                n = snprintf(p, remaining, "Called by:");
                if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
                has_callers = true;
            }
            uint32_t caller = ctx->call_edges[i].caller;
            const char *caller_name = NULL;
            if (ctx->ai_func_names) {
                for (size_t j = 0; j < ctx->func_info_count; j++) {
                    if (caller >= ctx->func_info[j].entry &&
                        caller <= ctx->func_info[j].end &&
                        ctx->ai_func_names[j]) {
                        caller_name = ctx->ai_func_names[j];
                        break;
                    }
                }
            }
            if (!caller_name && ctx->symbols) {
                caller_name = symtab_name_for_value(ctx->symbols, caller);
            }
            if (caller_name) {
                n = snprintf(p, remaining, " %s", caller_name);
            } else {
                n = snprintf(p, remaining, " $%06X", caller);
            }
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
        }
    }
    if (has_callers) {
        n = snprintf(p, remaining, "\n");
        if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
    }

    /* Loops */
    if (ctx->loops && ctx->loop_count > 0) {
        int loop_count = 0;
        for (size_t i = 0; i < ctx->loop_count; i++) {
            if (ctx->loops[i].header_addr >= func_addr &&
                ctx->loops[i].header_addr < func_addr + func_size) {
                loop_count++;
            }
        }
        if (loop_count > 0) {
            n = snprintf(p, remaining, "Loops: %d", loop_count);
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
            /* Detail first loop */
            for (size_t i = 0; i < ctx->loop_count && remaining > 64; i++) {
                if (ctx->loops[i].header_addr >= func_addr &&
                    ctx->loops[i].header_addr < func_addr + func_size) {
                    const char *ltype = "unknown";
                    switch (ctx->loops[i].type) {
                        case LOOP_WHILE: ltype = "WHILE"; break;
                        case LOOP_DO_WHILE: ltype = "DO-WHILE"; break;
                        case LOOP_FOR: ltype = "FOR"; break;
                        case LOOP_COUNTED: ltype = "COUNTED"; break;
                        default: break;
                    }
                    n = snprintf(p, remaining, " (%s", ltype);
                    if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
                    if (ctx->loops[i].has_counter && ctx->loops[i].counter.name[0]) {
                        n = snprintf(p, remaining, ", var=%s", ctx->loops[i].counter.name);
                        if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
                    }
                    if (ctx->loops[i].iteration_count > 0) {
                        n = snprintf(p, remaining, ", ~%zu iters",
                                    ctx->loops[i].iteration_count);
                        if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
                    }
                    n = snprintf(p, remaining, ")");
                    if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
                    break; /* Just detail the first one */
                }
            }
            n = snprintf(p, remaining, "\n");
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
        }
    }

    /* I/O subsystems accessed */
    if ((ctx->hw_context.total_io_reads + ctx->hw_context.total_io_writes) > 0) {
        bool has_io = false;
        for (int s = 1; s < IIGS_SUBSYS_COUNT && remaining > 64; s++) {
            if (hwctx_get_subsys_count(&ctx->hw_context, (iigs_subsystem_t)s) > 0) {
                /* Check if any I/O access is within this function */
                /* Simplified: just report subsystems from hw_context */
                if (!has_io) {
                    n = snprintf(p, remaining, "I/O subsystems:");
                    if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
                    has_io = true;
                }
                n = snprintf(p, remaining, " %s",
                            iigs_subsystem_name((iigs_subsystem_t)s));
                if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
            }
        }
        if (has_io) {
            n = snprintf(p, remaining, "\n");
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
        }
    }

    /* Patterns */
    if (ctx->patterns && ctx->pattern_count > 0) {
        bool has_patterns = false;
        for (size_t i = 0; i < ctx->pattern_count && remaining > 64; i++) {
            if (ctx->patterns[i].start_addr >= func_addr &&
                ctx->patterns[i].start_addr < func_addr + func_size) {
                if (!has_patterns) {
                    n = snprintf(p, remaining, "Patterns:");
                    if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
                    has_patterns = true;
                }
                n = snprintf(p, remaining, " %s", ctx->patterns[i].description);
                if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
            }
        }
        if (has_patterns) {
            n = snprintf(p, remaining, "\n");
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
        }
    }

    /* Liveness (registers used/preserved) */
    liveness_result_t *liveness = get_liveness_result(ctx, func_addr);
    if (liveness && liveness->is_converged) {
        n = snprintf(p, remaining, "Registers: Uses ");
        if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
        if (liveness->clobbered & 0x01) { n = snprintf(p, remaining, "A"); if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; } }
        if (liveness->clobbered & 0x02) { n = snprintf(p, remaining, "X"); if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; } }
        if (liveness->clobbered & 0x04) { n = snprintf(p, remaining, "Y"); if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; } }
        if (liveness->preserved) {
            n = snprintf(p, remaining, "; Preserves ");
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
            if (liveness->preserved & 0x01) { n = snprintf(p, remaining, "A"); if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; } }
            if (liveness->preserved & 0x02) { n = snprintf(p, remaining, "X"); if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; } }
            if (liveness->preserved & 0x04) { n = snprintf(p, remaining, "Y"); if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; } }
        }
        n = snprintf(p, remaining, "\n");
        if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
    }

    /* Stack balance */
    if (ctx->stack_analyses) {
        for (size_t i = 0; i < ctx->stack_analysis_count; i++) {
            if (ctx->stack_analyses[i].func_addr == func_addr) {
                const stack_analysis_t *sa = &ctx->stack_analyses[i];
                n = snprintf(p, remaining, "Stack: max_depth=%d, balanced=%s\n",
                            sa->max_depth, sa->is_balanced ? "yes" : "no");
                if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
                break;
            }
        }
    }

    *p = '\0';
    return buf;
}

/**
 * Format disassembled listing for a function from instruction cache.
 * Uses cached instructions to produce human-readable assembly.
 */
char *ai_format_function_listing(disasm_context_t *ctx,
                                 uint32_t func_addr, uint32_t func_size) {
    if (!ctx || !ctx->instr_cache) return NULL;

    /* Allocate generous buffer for listing */
    size_t buf_size = 8192;
    char *buf = malloc(buf_size);
    if (!buf) return NULL;

    char *p = buf;
    size_t remaining = buf_size;
    int n;
    int instr_count = 0;
    const int max_instrs = 60; /* Limit to keep prompt reasonable */

    uint32_t func_end = func_addr + func_size;

    for (size_t i = 0; i < ctx->instr_cache_count && remaining > 80; i++) {
        disasm_instr_t *instr = &ctx->instr_cache[i];
        if (instr->address < func_addr || instr->address >= func_end) continue;

        instr_count++;
        if (instr_count > max_instrs) {
            n = snprintf(p, remaining, "            ... (%u more bytes)\n",
                        (unsigned)(func_end - instr->address));
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
            break;
        }

        /* Label */
        if (instr->label) {
            n = snprintf(p, remaining, "%s:\n", instr->label);
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
        }

        /* Instruction mnemonic + operand from text field */
        n = snprintf(p, remaining, "            %s", instr->text);
        if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }

        /* Add inline comment if present */
        if (instr->comment) {
            n = snprintf(p, remaining, "  ; %s", instr->comment);
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
        }

        n = snprintf(p, remaining, "\n");
        if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
    }

    /* If no instructions found in cache, fall back to hex */
    if (instr_count == 0) {
        size_t max_bytes = func_size < 100 ? func_size : 100;
        uint32_t offset = func_addr - ctx->base_address;
        if (offset < ctx->data_size) {
            n = snprintf(p, remaining, "; Raw bytes (no cache): ");
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
            for (size_t b = 0; b < max_bytes && offset + b < ctx->data_size && remaining > 4; b++) {
                n = snprintf(p, remaining, "%02X ", ctx->data[offset + b]);
                if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
            }
            n = snprintf(p, remaining, "\n");
            if (n > 0 && (size_t)n < remaining) { p += n; remaining -= n; }
        }
    }

    *p = '\0';
    return buf;
}

/**
 * Multi-pass AI enrichment using full disassembly context.
 * Pass 1: Name functions with analysis context
 * Pass 2: Describe function purpose with callee names from Pass 1
 */
int ai_enrich_functions(ai_context_t *ai, disasm_context_t *ctx,
                        bool name_mode, bool describe_mode) {
    if (!ai || !ctx || !ai->available) return -1;
    if (!ctx->func_sigs || ctx->func_sig_count == 0) return -1;

    size_t func_count = ctx->func_sig_count;

    /* Allocate result arrays */
    if (name_mode && !ctx->ai_func_names) {
        ctx->ai_func_names = calloc(func_count, sizeof(char *));
        if (!ctx->ai_func_names) return -1;
    }
    if (describe_mode && !ctx->ai_func_descriptions) {
        ctx->ai_func_descriptions = calloc(func_count, sizeof(char *));
        if (!ctx->ai_func_descriptions) return -1;
    }

    if (ai->config.verbose) {
        fprintf(stderr, "[AI] Multi-pass enrichment: %zu functions\n", func_count);
    }

    /* === Pass 1: Name functions === */
    if (name_mode) {
        /* Count unnamed functions (sub_ prefix = not yet named by pattern inference) */
        size_t unnamed_count = 0;
        for (size_t i = 0; i < func_count; i++) {
            const char *cur = symtab_name_for_value(ctx->symbols, ctx->func_sigs[i].entry_addr);
            if (cur && strncmp(cur, "sub_", 4) == 0) unnamed_count++;
        }

        if (ai->config.verbose) {
            fprintf(stderr, "[AI] Pass 1: Naming %zu unnamed functions (of %zu total)...\n",
                    unnamed_count, func_count);
        }

        size_t ai_progress = 0;
        for (size_t i = 0; i < func_count && ai->available; i++) {
            func_signature_t *fs = &ctx->func_sigs[i];
            uint32_t fsize = fs->end_addr > fs->entry_addr ?
                             fs->end_addr - fs->entry_addr + 1 : 1;

            /* Skip very small functions */
            if (fsize < 3) continue;

            /* Skip functions already named by pattern-based inference.
             * Only use AI for functions still carrying auto-generated sub_ names. */
            const char *current_name = symtab_name_for_value(ctx->symbols, fs->entry_addr);
            if (!current_name || strncmp(current_name, "sub_", 4) != 0) {
                continue;
            }

            ai_progress++;

            /* Progress */
            if (g_ai_progress_callback) {
                char msg[64];
                snprintf(msg, sizeof(msg), "AI Naming %zu/%zu", ai_progress, unnamed_count);
                g_ai_progress_callback(msg, (int)ai_progress, (int)unnamed_count);
            } else if (ai->config.verbose) {
                fprintf(stderr, "[AI] Naming %s (%zu/%zu)...\n",
                        current_name, ai_progress, unnamed_count);
            }

            /* Build context and listing */
            char *context = ai_build_function_context(ctx, fs->entry_addr, fsize);
            char *listing = ai_format_function_listing(ctx, fs->entry_addr, fsize);

            if (listing) {
                /* Combine context + listing for the prompt */
                size_t prompt_size = (context ? strlen(context) : 0) +
                                     strlen(listing) + 256;
                char *combined = malloc(prompt_size);
                if (combined) {
                    snprintf(combined, prompt_size,
                        "%s%s\nAssembly listing:\n%s",
                        context ? context : "",
                        context ? "\n" : "",
                        listing);

                    char *name = ai_suggest_function_name(ai, combined, NULL);
                    if (name) {
                        ctx->ai_func_names[i] = name;

                        /* Apply AI name to symbol table.
                         * Copy old name first (symtab_rename frees it). */
                        char old_name[64];
                        strncpy(old_name, current_name, sizeof(old_name) - 1);
                        old_name[sizeof(old_name) - 1] = '\0';

                        /* Deduplicate: append _2, _3, etc. if name exists */
                        char final_name[64];
                        strncpy(final_name, name, sizeof(final_name) - 1);
                        final_name[sizeof(final_name) - 1] = '\0';
                        {
                            /* Ledger DSM-11: the `suffix < 100` bound left the
                             * LAST (still-taken) candidate in place, so the
                             * emitted source defined the same label twice. */
                            unsigned suffix = 2;
                            while (symtab_lookup(ctx->symbols, final_name) != NULL &&
                                   suffix < 1000000u) {
                                int n = snprintf(final_name, sizeof(final_name),
                                                 "%s_%u", name, suffix++);
                                if (n < 0 || (size_t)n >= sizeof(final_name)) break;
                            }
                        }

                        if (symtab_rename(ctx->symbols, old_name, final_name)) {
                            if (ai->config.verbose) {
                                fprintf(stderr, "[AI] Renamed %s -> %s\n", old_name, final_name);
                            }
                        } else {
                            /* DSM-11: symtab_rename refuses a collision.  Keep the
                             * unique auto-label rather than emit a duplicate. */
                            fprintf(stderr,
                                    "warning: AI name %s collides; keeping %s\n",
                                    final_name, old_name);
                        }
                    }
                    free(combined);
                }
            }

            free(context);
            free(listing);
        }

        if (ai->config.verbose) {
            size_t named = 0;
            for (size_t i = 0; i < func_count; i++) {
                if (ctx->ai_func_names[i]) named++;
            }
            fprintf(stderr, "[AI] Pass 1 complete: %zu/%zu AI-named (of %zu unnamed)\n",
                    named, unnamed_count, func_count);
        }
    }

    /* === Pass 2: Describe function purpose === */
    if (describe_mode) {
        if (ai->config.verbose) {
            fprintf(stderr, "[AI] Pass 2: Describing functions...\n");
        }

        for (size_t i = 0; i < func_count && ai->available; i++) {
            func_signature_t *fs = &ctx->func_sigs[i];
            uint32_t fsize = fs->end_addr > fs->entry_addr ?
                             fs->end_addr - fs->entry_addr + 1 : 1;

            /* Skip very small functions */
            if (fsize < 3) continue;

            /* Progress */
            if (g_ai_progress_callback) {
                char msg[64];
                snprintf(msg, sizeof(msg), "Describing %zu/%zu", i + 1, func_count);
                g_ai_progress_callback(msg, (int)(i + 1), (int)func_count);
            } else if (ai->config.verbose && (i % 5 == 0)) {
                fprintf(stderr, "[AI] Pass 2: %zu/%zu\n", i + 1, func_count);
            }

            /* Rebuild context with Pass 1 names available */
            char *context = ai_build_function_context(ctx, fs->entry_addr, fsize);
            char *listing = ai_format_function_listing(ctx, fs->entry_addr, fsize);

            if (listing) {
                size_t prompt_size = (context ? strlen(context) : 0) +
                                     strlen(listing) + 256;
                char *combined = malloc(prompt_size);
                if (combined) {
                    const char *func_name = ctx->ai_func_names ?
                                            ctx->ai_func_names[i] : NULL;
                    snprintf(combined, prompt_size,
                        "%s%s\nAssembly listing:\n%s",
                        context ? context : "",
                        context ? "\n" : "",
                        listing);

                    char *desc = ai_describe_function(ai, combined, func_name);
                    if (desc) {
                        ctx->ai_func_descriptions[i] = desc;
                    }
                    free(combined);
                }
            }

            free(context);
            free(listing);
        }

        if (ai->config.verbose) {
            size_t described = 0;
            for (size_t i = 0; i < func_count; i++) {
                if (ctx->ai_func_descriptions[i]) described++;
            }
            fprintf(stderr, "[AI] Pass 2 complete: %zu/%zu described\n",
                    described, func_count);
        }
    }

    return 0;
}
