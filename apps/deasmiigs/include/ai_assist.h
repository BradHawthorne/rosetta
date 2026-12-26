/**
 * @file ai_assist.h
 * @brief AI-Assisted Analysis for Decompilation
 *
 * Provides LLM integration for function naming, comment generation,
 * and pattern analysis. Uses Ollama backend.
 *
 * Part of Sprint 8.1 - AI-Assisted Decompilation
 */

#ifndef AI_ASSIST_H
#define AI_ASSIST_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Configuration
 *===========================================================================*/

typedef struct {
    /* Backend selection */
    const char *backend;          /* "ollama" or "none" */
    const char *model;            /* Model name for Ollama */
    const char *host;             /* Ollama server URL */

    /* Analysis options */
    bool enable_function_naming;  /* AI-assisted function naming */
    bool enable_comments;         /* AI-generated inline comments */
    bool enable_data_detection;   /* AI-assisted data region detection */

    /* Performance tuning */
    int max_functions_per_batch;  /* Functions per AI call */
    int timeout_seconds;          /* Timeout per request */
    float temperature;            /* LLM temperature (0.0-1.0) */

    /* Output */
    bool verbose;                 /* Print progress info */
} ai_config_t;

/*===========================================================================
 * Context
 *===========================================================================*/

typedef struct {
    ai_config_t config;
    bool initialized;
    bool available;               /* Backend is reachable */

    /* Statistics */
    size_t functions_named;
    size_t comments_generated;
    size_t data_regions_detected;
    size_t api_calls_made;
    float total_time_ms;

    /* Circuit breaker */
    int consecutive_failures;
} ai_context_t;

/*===========================================================================
 * Function Naming Results
 *===========================================================================*/

typedef struct {
    uint32_t address;             /* Function entry address */
    char *original_name;          /* Original/hex name */
    char *suggested_name;         /* AI-suggested name */
    char *description;            /* Brief description */
    float confidence;             /* Confidence score (0.0-1.0) */
} ai_function_name_t;

typedef struct {
    ai_function_name_t *names;
    size_t count;
    size_t capacity;
} ai_naming_result_t;

/*===========================================================================
 * Lifecycle
 *===========================================================================*/

/**
 * Get default AI configuration
 */
void ai_default_config(ai_config_t *config);

/**
 * Initialize AI analysis context
 * @param config Configuration (NULL for defaults)
 * @return AI context, or NULL on failure
 */
ai_context_t *ai_init(const ai_config_t *config);

/**
 * Check if AI backend is available
 */
bool ai_is_available(const ai_context_t *ctx);

/**
 * Quick availability check (2 second timeout)
 */
bool ai_quick_check(ai_context_t *ctx);

/**
 * Shutdown AI context
 */
void ai_shutdown(ai_context_t *ctx);

/*===========================================================================
 * Analysis Functions
 *===========================================================================*/

/**
 * Suggest name for a single function
 * @param ctx AI context
 * @param asm_listing Assembly code listing
 * @param context Additional context
 * @return Suggested name (caller must free), or NULL
 */
char *ai_suggest_function_name(ai_context_t *ctx,
                               const char *asm_listing,
                               const char *context);

/**
 * Generate description for a function
 * @param ctx AI context
 * @param asm_listing Assembly code listing
 * @param func_name Function name if known
 * @return Description (caller must free), or NULL
 */
char *ai_describe_function(ai_context_t *ctx,
                           const char *asm_listing,
                           const char *func_name);

/**
 * Detect if a region is code or data
 * @param ctx AI context
 * @param hex_bytes Hex dump of region
 * @param asm_code Disassembled code
 * @param context Location context
 * @return "CODE", "DATA", "STRING", "TABLE", or "PADDING"
 */
char *ai_classify_region(ai_context_t *ctx,
                         const char *hex_bytes,
                         const char *asm_code,
                         const char *context);

/**
 * Generate inline comments for code
 * @param ctx AI context
 * @param asm_code Assembly listing
 * @return Commented code (caller must free), or NULL
 */
char *ai_generate_comments(ai_context_t *ctx, const char *asm_code);

/*===========================================================================
 * Batch Processing
 *===========================================================================*/

/**
 * Function info for batch naming
 */
typedef struct {
    uint32_t addr;
    uint32_t size;
    const char *current_name;
} ai_function_info_t;

/**
 * Process multiple functions for naming
 * @param ctx AI context
 * @param functions Array of function info
 * @param count Number of functions
 * @param code Raw code bytes
 * @param code_size Code size
 * @param base_addr Code base address
 * @return Naming results
 */
ai_naming_result_t *ai_batch_name_functions(ai_context_t *ctx,
                                             const ai_function_info_t *functions,
                                             size_t count,
                                             const uint8_t *code,
                                             size_t code_size,
                                             uint32_t base_addr);

/*===========================================================================
 * Result Management
 *===========================================================================*/

/**
 * Free naming result
 */
void ai_free_naming_result(ai_naming_result_t *result);

/*===========================================================================
 * Multi-Pass Enrichment (requires full disasm context)
 *===========================================================================*/

/* Forward declaration - full definition in disasm_internal.h */
struct disasm_context_s;
typedef struct disasm_context_s disasm_context_t;

/**
 * Build rich analysis context string for a function.
 * Includes calling convention, call graph, loops, I/O, patterns, etc.
 * @param ctx Disassembly context (with completed analysis)
 * @param func_addr Function entry address
 * @param func_size Function size in bytes
 * @return malloc'd context string, caller frees. NULL on failure.
 */
char *ai_build_function_context(disasm_context_t *ctx,
                                uint32_t func_addr, uint32_t func_size);

/**
 * Format disassembled listing for a function from instruction cache.
 * Includes labels, mnemonics, and symbolic operands.
 * @param ctx Disassembly context
 * @param func_addr Function entry address
 * @param func_size Function size in bytes
 * @return malloc'd listing string, caller frees. NULL on failure.
 */
char *ai_format_function_listing(disasm_context_t *ctx,
                                 uint32_t func_addr, uint32_t func_size);

/**
 * Multi-pass AI enrichment using full disassembly context.
 * Pass 1: Name functions with analysis context
 * Pass 2: Describe function purpose with callee names from Pass 1
 * Results stored in ctx->ai_func_names[] and ctx->ai_func_descriptions[]
 * @param ai AI context (must be available)
 * @param ctx Disassembly context (analysis complete)
 * @param name_mode Enable function naming pass
 * @param describe_mode Enable description pass
 * @return 0 on success, -1 on failure
 */
int ai_enrich_functions(ai_context_t *ai, disasm_context_t *ctx,
                        bool name_mode, bool describe_mode);

/*===========================================================================
 * Statistics
 *===========================================================================*/

/**
 * Get AI analysis statistics
 */
void ai_get_stats(const ai_context_t *ctx,
                  size_t *out_functions_named,
                  size_t *out_api_calls,
                  float *out_total_time_ms);

/**
 * Print AI analysis summary
 */
void ai_print_summary(const ai_context_t *ctx);

/**
 * Set progress callback for long operations
 */
void ai_set_progress_callback(ai_context_t *ctx,
                              void (*callback)(const char *msg, int current, int total));

#ifdef __cplusplus
}
#endif

#endif /* AI_ASSIST_H */
