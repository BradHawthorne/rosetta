/**
 * @file ollama.h
 * @brief Ollama LLM API Client for AI-assisted decompilation
 *
 * Provides integration with local Ollama server for code analysis,
 * function naming, and comment generation.
 *
 * Requires libcurl for HTTP communication. If compiled without
 * HAVE_LIBCURL, all functions return NULL/false gracefully.
 *
 * Part of Sprint 8.1 - AI-Assisted Decompilation
 */

#ifndef OLLAMA_H
#define OLLAMA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Configuration
 *===========================================================================*/

#define OLLAMA_DEFAULT_HOST     "http://localhost:11434"
#define OLLAMA_DEFAULT_MODEL    "codellama:7b"
#define OLLAMA_MAX_RESPONSE     65536   /* 64KB max response */
#define OLLAMA_TIMEOUT_SECONDS  120     /* 2 minute timeout */

/**
 * Ollama client configuration
 */
typedef struct {
    char *host;                 /* Ollama server URL */
    char *model;                /* Model name */
    float temperature;          /* Sampling temperature (0.0-1.0) */
    int max_tokens;             /* Max tokens in response */
    int timeout_seconds;        /* Request timeout */
    bool verbose;               /* Print debug info */
} ollama_config_t;

/**
 * Ollama response structure
 */
typedef struct {
    char *content;              /* Response text (caller must free) */
    size_t content_len;         /* Response length */
    int tokens_used;            /* Tokens in response */
    float duration_ms;          /* Generation time in ms */
    bool success;               /* True if successful */
    char *error;                /* Error message if failed */
} ollama_response_t;

/*===========================================================================
 * Lifecycle
 *===========================================================================*/

/**
 * Initialize Ollama client with default configuration
 * @return Configuration with defaults set
 */
ollama_config_t ollama_default_config(void);

/**
 * Initialize the Ollama client
 * @param config Configuration (can be NULL for defaults)
 * @return true on success
 */
bool ollama_init(const ollama_config_t *config);

/**
 * Cleanup Ollama client resources
 */
void ollama_cleanup(void);

/**
 * Check if Ollama server is available
 * @return true if server is reachable and model is loaded
 */
bool ollama_is_available(void);

/**
 * Check availability with custom timeout
 * @param timeout_secs Maximum time for the request
 * @return true if server is reachable
 */
bool ollama_check_available(long timeout_secs);

/*===========================================================================
 * Query Functions
 *===========================================================================*/

/**
 * Send a prompt to the LLM and get response
 * @param prompt The prompt text
 * @return Response structure (caller must free with ollama_free_response)
 */
ollama_response_t ollama_query(const char *prompt);

/**
 * Send a prompt with system context
 * @param system_prompt System/context prompt
 * @param user_prompt User prompt
 * @return Response structure
 */
ollama_response_t ollama_query_with_system(const char *system_prompt,
                                            const char *user_prompt);

/**
 * Free response resources
 * @param response Response to free
 */
void ollama_free_response(ollama_response_t *response);

/*===========================================================================
 * Specialized Queries for Decompilation
 *===========================================================================*/

/**
 * Suggest a function name based on assembly code
 * @param asm_code Assembly listing
 * @param context Additional context
 * @return Suggested name (caller must free), or NULL
 */
char *ollama_suggest_function_name(const char *asm_code, const char *context);

/**
 * Generate a description for a function
 * @param asm_code Assembly listing
 * @param func_name Function name if known
 * @return Description (caller must free), or NULL
 */
char *ollama_describe_function(const char *asm_code, const char *func_name);

/**
 * Identify patterns in assembly code
 * @param asm_code Assembly listing
 * @return Pattern description (caller must free), or NULL
 */
char *ollama_identify_pattern(const char *asm_code);

/**
 * Generate inline comments for assembly
 * @param asm_code Assembly listing
 * @return Commented code (caller must free), or NULL
 */
char *ollama_generate_comments(const char *asm_code);

/**
 * Detect if a region is code or data
 * @param hex_dump Hex dump of region
 * @param asm_code Disassembled code
 * @param context Location context
 * @return "CODE", "DATA", "STRING", "TABLE", or "PADDING"
 */
char *ollama_detect_data_region(const char *hex_dump, const char *asm_code,
                                const char *context);

#ifdef __cplusplus
}
#endif

#endif /* OLLAMA_H */
