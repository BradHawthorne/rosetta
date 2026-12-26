/**
 * @file ollama.c
 * @brief Ollama LLM API Client Implementation
 *
 * Uses libcurl for HTTP communication when available.
 * Falls back to WinHTTP on Windows when compiled without HAVE_LIBCURL.
 * Returns stubs on other platforms without libcurl.
 *
 * Part of Sprint 8.1 - AI-Assisted Decompilation
 */

#include "ollama.h"
#include "platform_compat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef HAVE_LIBCURL
#include <curl/curl.h>
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#endif

/*===========================================================================
 * Global State
 *===========================================================================*/

static struct {
    bool initialized;
    char *host;
    char *model;
    float temperature;
    int max_tokens;
    int timeout_seconds;
    bool verbose;
#ifdef HAVE_LIBCURL
    CURL *curl;
#elif defined(_WIN32)
    HINTERNET session;
#endif
} g_ollama = {0};

/*===========================================================================
 * Response Buffer
 *===========================================================================*/

typedef struct {
    char *data;
    size_t size;
    size_t capacity;
} response_buffer_t;

#if defined(HAVE_LIBCURL) || defined(_WIN32)
/* Used by the libcurl and WinHTTP request paths only. */
static void response_buffer_init(response_buffer_t *buf, size_t initial_capacity) {
    buf->data = malloc(initial_capacity);
    buf->size = 0;
    buf->capacity = initial_capacity;
    if (buf->data) buf->data[0] = '\0';
}

static bool response_buffer_append(response_buffer_t *buf, const void *data, size_t len) {
    if (!buf->data) return false;
    if (buf->size + len + 1 > buf->capacity) {
        size_t new_capacity = buf->capacity * 2;
        if (new_capacity < buf->size + len + 1) {
            new_capacity = buf->size + len + 1 + 4096;
        }
        char *new_data = realloc(buf->data, new_capacity);
        if (!new_data) return false;
        buf->data = new_data;
        buf->capacity = new_capacity;
    }
    memcpy(buf->data + buf->size, data, len);
    buf->size += len;
    buf->data[buf->size] = '\0';
    return true;
}

#ifdef HAVE_LIBCURL
static size_t write_callback(void *contents, size_t size, size_t nmemb, void *userp) {
    size_t realsize = size * nmemb;
    response_buffer_t *buf = (response_buffer_t *)userp;
    return response_buffer_append(buf, contents, realsize) ? realsize : 0;
}
#endif

/*===========================================================================
 * JSON Helpers (shared by all backends)
 *===========================================================================*/

static char *json_get_string(const char *json, const char *key) {
    char search[256];
    snprintf(search, sizeof(search), "\"%s\"", key);

    const char *pos = strstr(json, search);
    if (!pos) return NULL;

    pos += strlen(search);
    while (*pos && (*pos == ' ' || *pos == ':' || *pos == '\t' || *pos == '\n')) pos++;

    if (*pos != '"') return NULL;
    pos++;

    const char *end = pos;
    while (*end && *end != '"') {
        if (*end == '\\' && *(end+1)) end += 2;
        else end++;
    }

    size_t len = end - pos;
    char *result = malloc(len + 1);
    if (!result) return NULL;

    /* Copy and unescape */
    size_t j = 0;
    for (size_t i = 0; i < len; i++) {
        if (pos[i] == '\\' && i + 1 < len) {
            i++;
            switch (pos[i]) {
                case 'n': result[j++] = '\n'; break;
                case 't': result[j++] = '\t'; break;
                case 'r': result[j++] = '\r'; break;
                case '"': result[j++] = '"'; break;
                case '\\': result[j++] = '\\'; break;
                default: result[j++] = pos[i]; break;
            }
        } else {
            result[j++] = pos[i];
        }
    }
    result[j] = '\0';
    return result;
}

static double json_get_number(const char *json, const char *key) {
    char search[256];
    snprintf(search, sizeof(search), "\"%s\"", key);

    const char *pos = strstr(json, search);
    if (!pos) return 0.0;

    pos += strlen(search);
    while (*pos && (*pos == ' ' || *pos == ':' || *pos == '\t')) pos++;
    return atof(pos);
}

static char *json_escape(const char *str) {
    if (!str) return strdup("");

    size_t len = 0;
    for (const char *p = str; *p; p++) {
        switch (*p) {
            case '"': case '\\': case '\n': case '\r': case '\t':
                len += 2; break;
            default:
                if ((unsigned char)*p < 32) len += 6;
                else len += 1;
        }
    }

    char *result = malloc(len + 1);
    if (!result) return NULL;

    char *out = result;
    for (const char *p = str; *p; p++) {
        switch (*p) {
            case '"':  *out++ = '\\'; *out++ = '"'; break;
            case '\\': *out++ = '\\'; *out++ = '\\'; break;
            case '\n': *out++ = '\\'; *out++ = 'n'; break;
            case '\r': *out++ = '\\'; *out++ = 'r'; break;
            case '\t': *out++ = '\\'; *out++ = 't'; break;
            default:
                if ((unsigned char)*p < 32) {
                    out += snprintf(out, 7, "\\u%04x", (unsigned char)*p);
                } else {
                    *out++ = *p;
                }
        }
    }
    *out = '\0';
    return result;
}

/*===========================================================================
 * WinHTTP Backend (Windows without libcurl)
 *===========================================================================*/

#endif /* HAVE_LIBCURL || _WIN32 */

#if defined(_WIN32) && !defined(HAVE_LIBCURL)

/**
 * Parse a URL into host, port, and path components.
 * Handles http://host:port/path format.
 */
static bool parse_url(const char *url, wchar_t *host_out, size_t host_len,
                      INTERNET_PORT *port_out, wchar_t *path_out, size_t path_len,
                      bool *use_ssl) {
    *use_ssl = false;
    *port_out = 80;

    const char *p = url;
    if (strncmp(p, "https://", 8) == 0) {
        *use_ssl = true;
        *port_out = 443;
        p += 8;
    } else if (strncmp(p, "http://", 7) == 0) {
        p += 7;
    }

    /* Extract host */
    const char *host_start = p;
    while (*p && *p != ':' && *p != '/') p++;

    size_t hlen = p - host_start;
    if (hlen >= host_len) return false;

    /* Convert to wide string */
    for (size_t i = 0; i < hlen; i++) {
        host_out[i] = (wchar_t)host_start[i];
    }
    host_out[hlen] = L'\0';

    /* Extract port if present */
    if (*p == ':') {
        p++;
        *port_out = (INTERNET_PORT)atoi(p);
        while (*p && *p != '/') p++;
    }

    /* Extract path */
    if (*p == '/') {
        size_t plen = strlen(p);
        if (plen >= path_len) return false;
        for (size_t i = 0; i <= plen; i++) {
            path_out[i] = (wchar_t)p[i];
        }
    } else {
        path_out[0] = L'/';
        path_out[1] = L'\0';
    }

    return true;
}

/**
 * Perform an HTTP request using WinHTTP.
 * @param method L"GET" or L"POST"
 * @param url Full URL string
 * @param body POST body (NULL for GET)
 * @param body_len Length of body
 * @param timeout_secs Timeout in seconds
 * @param response_out Response buffer (caller inits)
 * @return true on success (HTTP 200)
 */
static bool winhttp_request(const wchar_t *method, const char *url,
                            const char *body, size_t body_len,
                            int timeout_secs, response_buffer_t *response_out) {
    if (!g_ollama.session) return false;

    wchar_t host[256];
    wchar_t path[1024];
    INTERNET_PORT port;
    bool use_ssl;

    if (!parse_url(url, host, 256, &port, path, 1024, &use_ssl)) {
        if (g_ollama.verbose) {
            fprintf(stderr, "[ollama] Failed to parse URL: %s\n", url);
        }
        return false;
    }

    HINTERNET connect = WinHttpConnect(g_ollama.session, host, port, 0);
    if (!connect) {
        if (g_ollama.verbose) {
            fprintf(stderr, "[ollama] WinHttpConnect failed: %lu\n", GetLastError());
        }
        return false;
    }

    DWORD flags = use_ssl ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connect, method, path,
                                            NULL, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!request) {
        WinHttpCloseHandle(connect);
        return false;
    }

    /* Set timeouts */
    int timeout_ms = timeout_secs * 1000;
    WinHttpSetTimeouts(request, timeout_ms, timeout_ms, timeout_ms, timeout_ms);

    /* Add Content-Type header for POST */
    if (body) {
        WinHttpAddRequestHeaders(request,
            L"Content-Type: application/json\r\n",
            (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
    }

    /* Send request */
    BOOL sent = WinHttpSendRequest(request,
        WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        body ? (LPVOID)body : WINHTTP_NO_REQUEST_DATA,
        body ? (DWORD)body_len : 0,
        body ? (DWORD)body_len : 0,
        0);

    if (!sent) {
        if (g_ollama.verbose) {
            fprintf(stderr, "[ollama] WinHttpSendRequest failed: %lu\n", GetLastError());
        }
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        return false;
    }

    /* Receive response */
    if (!WinHttpReceiveResponse(request, NULL)) {
        if (g_ollama.verbose) {
            fprintf(stderr, "[ollama] WinHttpReceiveResponse failed: %lu\n", GetLastError());
        }
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        return false;
    }

    /* Check status code */
    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    WinHttpQueryHeaders(request,
        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status_code, &status_size, WINHTTP_NO_HEADER_INDEX);

    /* Read response body */
    DWORD available = 0;
    while (WinHttpQueryDataAvailable(request, &available) && available > 0) {
        char *chunk = malloc(available + 1);
        if (!chunk) break;

        DWORD read = 0;
        if (WinHttpReadData(request, chunk, available, &read)) {
            response_buffer_append(response_out, chunk, read);
        }
        free(chunk);
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);

    return (status_code == 200);
}

#endif /* _WIN32 && !HAVE_LIBCURL */

/*===========================================================================
 * Lifecycle
 *===========================================================================*/

ollama_config_t ollama_default_config(void) {
    ollama_config_t config = {
        .host = NULL,
        .model = NULL,
        .temperature = 0.3f,
        .max_tokens = 2048,
        .timeout_seconds = OLLAMA_TIMEOUT_SECONDS,
        .verbose = false
    };
    return config;
}

bool ollama_init(const ollama_config_t *config) {
    if (g_ollama.initialized) {
        ollama_cleanup();
    }

#ifdef HAVE_LIBCURL
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        return false;
    }

    g_ollama.curl = curl_easy_init();
    if (!g_ollama.curl) {
        curl_global_cleanup();
        return false;
    }
#elif defined(_WIN32)
    g_ollama.session = WinHttpOpen(L"DeAsmIIgs/2.0",
                                    WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (!g_ollama.session) {
        if (config && config->verbose) {
            fprintf(stderr, "[ollama] WinHttpOpen failed: %lu\n", GetLastError());
        }
        return false;
    }
#endif

    if (config) {
        g_ollama.host = strdup(config->host ? config->host : OLLAMA_DEFAULT_HOST);
        g_ollama.model = strdup(config->model ? config->model : OLLAMA_DEFAULT_MODEL);
        g_ollama.temperature = config->temperature;
        g_ollama.max_tokens = config->max_tokens;
        g_ollama.timeout_seconds = config->timeout_seconds;
        g_ollama.verbose = config->verbose;
    } else {
        g_ollama.host = strdup(OLLAMA_DEFAULT_HOST);
        g_ollama.model = strdup(OLLAMA_DEFAULT_MODEL);
        g_ollama.temperature = 0.3f;
        g_ollama.max_tokens = 2048;
        g_ollama.timeout_seconds = OLLAMA_TIMEOUT_SECONDS;
        g_ollama.verbose = false;
    }

    g_ollama.initialized = true;

    if (g_ollama.verbose) {
        fprintf(stderr, "[ollama] Initialized: host=%s model=%s\n",
                g_ollama.host, g_ollama.model);
    }

    return true;
}

void ollama_cleanup(void) {
#ifdef HAVE_LIBCURL
    if (g_ollama.curl) {
        curl_easy_cleanup(g_ollama.curl);
        g_ollama.curl = NULL;
    }
    if (g_ollama.initialized) {
        curl_global_cleanup();
    }
#elif defined(_WIN32)
    if (g_ollama.session) {
        WinHttpCloseHandle(g_ollama.session);
        g_ollama.session = NULL;
    }
#endif

    free(g_ollama.host);
    free(g_ollama.model);
    g_ollama.host = NULL;
    g_ollama.model = NULL;
    g_ollama.initialized = false;
}

bool ollama_is_available(void) {
    return ollama_check_available(5);
}

bool ollama_check_available(long timeout_secs) {
#ifdef HAVE_LIBCURL
    if (!g_ollama.initialized) return false;

    char url[512];
    snprintf(url, sizeof(url), "%s/api/tags", g_ollama.host);

    response_buffer_t buf;
    response_buffer_init(&buf, 4096);
    if (!buf.data) return false;

    curl_easy_reset(g_ollama.curl);
    curl_easy_setopt(g_ollama.curl, CURLOPT_URL, url);
    curl_easy_setopt(g_ollama.curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(g_ollama.curl, CURLOPT_WRITEDATA, &buf);
    curl_easy_setopt(g_ollama.curl, CURLOPT_TIMEOUT, timeout_secs);
    curl_easy_setopt(g_ollama.curl, CURLOPT_CONNECTTIMEOUT, timeout_secs > 3 ? 3L : timeout_secs);

    CURLcode res = curl_easy_perform(g_ollama.curl);
    bool available = (res == CURLE_OK);

    if (available && buf.data) {
        /* Check if our model name appears in the response */
        available = (strstr(buf.data, g_ollama.model) != NULL);
        if (!available && g_ollama.verbose) {
            fprintf(stderr, "[ollama] Model '%s' not found\n", g_ollama.model);
        }
    } else if (res != CURLE_OK && g_ollama.verbose) {
        fprintf(stderr, "[ollama] Connection failed: %s\n", curl_easy_strerror(res));
    }

    free(buf.data);
    return available;

#elif defined(_WIN32)
    if (!g_ollama.initialized || !g_ollama.session) return false;

    char url[512];
    snprintf(url, sizeof(url), "%s/api/tags", g_ollama.host);

    response_buffer_t buf;
    response_buffer_init(&buf, 4096);
    if (!buf.data) return false;

    bool ok = winhttp_request(L"GET", url, NULL, 0, (int)timeout_secs, &buf);
    bool available = false;

    if (ok && buf.data) {
        available = (strstr(buf.data, g_ollama.model) != NULL);
        if (!available && g_ollama.verbose) {
            fprintf(stderr, "[ollama] Model '%s' not found in response\n", g_ollama.model);
        }
    } else if (!ok && g_ollama.verbose) {
        fprintf(stderr, "[ollama] Connection failed (WinHTTP)\n");
    }

    free(buf.data);
    return available;

#else
    (void)timeout_secs;
    return false;
#endif
}

/*===========================================================================
 * Query Functions
 *===========================================================================*/

ollama_response_t ollama_query(const char *prompt) {
    return ollama_query_with_system(NULL, prompt);
}

ollama_response_t ollama_query_with_system(const char *system_prompt,
                                            const char *user_prompt) {
    ollama_response_t response = {0};

#if defined(HAVE_LIBCURL) || defined(_WIN32)
    if (!g_ollama.initialized) {
        response.error = strdup("Ollama not initialized");
        return response;
    }

    if (!user_prompt) {
        response.error = strdup("No prompt provided");
        return response;
    }

    /* Quick availability check */
    if (!ollama_check_available(2)) {
        response.error = strdup("Ollama server not responding");
        return response;
    }

    if (g_ollama.verbose) {
        fprintf(stderr, "[ollama] Query (timeout: %ds)...\n", g_ollama.timeout_seconds);
    }

    char *escaped_user = json_escape(user_prompt);
    char *escaped_system = system_prompt ? json_escape(system_prompt) : NULL;

    if (!escaped_user) {
        response.error = strdup("Memory allocation failed");
        return response;
    }

    /* Build JSON request */
    size_t json_size = strlen(escaped_user) +
                       (escaped_system ? strlen(escaped_system) : 0) +
                       strlen(g_ollama.model) + 512;
    char *json_body = malloc(json_size);
    if (!json_body) {
        free(escaped_user);
        free(escaped_system);
        response.error = strdup("Memory allocation failed");
        return response;
    }

    if (escaped_system) {
        snprintf(json_body, json_size,
            "{\"model\":\"%s\",\"prompt\":\"%s\",\"system\":\"%s\","
            "\"stream\":false,\"options\":{\"temperature\":%.2f,\"num_predict\":%d}}",
            g_ollama.model, escaped_user, escaped_system,
            g_ollama.temperature, g_ollama.max_tokens);
    } else {
        snprintf(json_body, json_size,
            "{\"model\":\"%s\",\"prompt\":\"%s\","
            "\"stream\":false,\"options\":{\"temperature\":%.2f,\"num_predict\":%d}}",
            g_ollama.model, escaped_user,
            g_ollama.temperature, g_ollama.max_tokens);
    }

    free(escaped_user);
    free(escaped_system);

    char url[512];
    snprintf(url, sizeof(url), "%s/api/generate", g_ollama.host);

#ifdef HAVE_LIBCURL
    response_buffer_t buf;
    response_buffer_init(&buf, OLLAMA_MAX_RESPONSE);
    if (!buf.data) {
        free(json_body);
        response.error = strdup("Memory allocation failed");
        return response;
    }

    struct curl_slist *headers = NULL;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_reset(g_ollama.curl);
    curl_easy_setopt(g_ollama.curl, CURLOPT_URL, url);
    curl_easy_setopt(g_ollama.curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(g_ollama.curl, CURLOPT_POSTFIELDS, json_body);
    curl_easy_setopt(g_ollama.curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(g_ollama.curl, CURLOPT_WRITEDATA, &buf);
    curl_easy_setopt(g_ollama.curl, CURLOPT_TIMEOUT, (long)g_ollama.timeout_seconds);

    CURLcode res = curl_easy_perform(g_ollama.curl);

    curl_slist_free_all(headers);
    free(json_body);

    if (res != CURLE_OK) {
        free(buf.data);
        response.error = strdup(curl_easy_strerror(res));
        return response;
    }

#else /* _WIN32 WinHTTP */
    response_buffer_t buf;
    response_buffer_init(&buf, OLLAMA_MAX_RESPONSE);
    if (!buf.data) {
        free(json_body);
        response.error = strdup("Memory allocation failed");
        return response;
    }

    bool ok = winhttp_request(L"POST", url, json_body, strlen(json_body),
                              g_ollama.timeout_seconds, &buf);
    free(json_body);

    if (!ok) {
        free(buf.data);
        response.error = strdup("HTTP request failed (WinHTTP)");
        return response;
    }
#endif

    if (g_ollama.verbose) {
        fprintf(stderr, "[ollama] Response received (%zu bytes)\n", buf.size);
    }

    response.content = json_get_string(buf.data, "response");
    if (response.content) {
        response.content_len = strlen(response.content);
        response.success = true;
    } else {
        response.error = json_get_string(buf.data, "error");
        if (!response.error) {
            response.error = strdup("Unknown error");
        }
    }

    response.tokens_used = (int)json_get_number(buf.data, "eval_count");
    response.duration_ms = (float)(json_get_number(buf.data, "total_duration") / 1000000.0);

    free(buf.data);
    return response;

#else
    (void)system_prompt;
    (void)user_prompt;
    response.error = strdup("AI features not available (no HTTP backend)");
    return response;
#endif
}

void ollama_free_response(ollama_response_t *response) {
    if (response) {
        free(response->content);
        free(response->error);
        response->content = NULL;
        response->error = NULL;
        response->content_len = 0;
    }
}

/*===========================================================================
 * Specialized Queries
 *===========================================================================*/

/* Apple IIgs-specific system prompt for function naming */
static const char *SYSTEM_FUNCTION_NAME =
    "You are an expert Apple IIgs reverse engineer specializing in 65816 assembly.\n\n"
    "You will receive a structured analysis context (calling convention, call graph,\n"
    "loops, I/O subsystems, patterns, register usage, stack frame) followed by the\n"
    "disassembled function listing. Use ALL of this context to infer the best name.\n\n"
    "NAMING STRATEGY:\n"
    "- If the function accesses specific I/O subsystems, name after the subsystem action\n"
    "- If it calls known Toolbox functions, name after its orchestration role\n"
    "- If it has loops over data, name after the data processing pattern\n"
    "- If it's a leaf function with register manipulation, name after the computation\n\n"
    "NAMING CONVENTIONS (from Apple IIgs System 6.0.1 source):\n"
    "- CamelCase for public APIs: GetMenuBar, SetMItemFlag, DrawControl\n"
    "- lowercase_snake_case for internal: draw_menu, calc_vis, do_dispose\n"
    "- Single lowercase word for short helpers: dispatch, cache, setup\n\n"
    "COMMON VERBS: Get, Set, Do, Draw, End, Open, Close, Check, Init, Read, Start, Find\n"
    "COMMON NOUNS: Wind, Menu, Ctrl, Rgn, Rect, Port, Handle, Ptr, List\n\n"
    "NEVER use hex suffixes (sub_1234) or generic names (Function1).\n"
    "Respond with ONLY the function name - no quotes, no explanation.";

/* System prompt for function descriptions */
static const char *SYSTEM_DESCRIBE =
    "You are an expert Apple IIgs reverse engineer.\n\n"
    "You will receive structured analysis context (calling convention, call graph,\n"
    "loops, I/O subsystems, patterns, register usage) and a disassembled listing.\n\n"
    "DESCRIBE THE 'WHY', NOT THE 'WHAT':\n"
    "- Explain the function's PURPOSE and DESIGN INTENT\n"
    "- Why does this code exist? What problem does it solve?\n"
    "- What role does it play in the larger system?\n"
    "- Do NOT repeat structural facts already in the analysis context\n"
    "- Do NOT describe individual instructions\n\n"
    "GOOD: \"Initializes the SHR palette for the title screen, using a fade-in\n"
    "       effect to avoid visual glitches during mode transition.\"\n"
    "BAD:  \"Pushes registers, calls SetColorTable, loops 16 times, returns.\"\n\n"
    "Write 1-2 sentences maximum. Use domain terms: window, menu, control,\n"
    "grafPort, tool dispatch, interrupt handler, DMA transfer.\n";

char *ollama_suggest_function_name(const char *asm_code, const char *context) {
    if (!asm_code) return NULL;

    size_t prompt_size = strlen(asm_code) + (context ? strlen(context) : 0) + 1024;
    char *prompt = malloc(prompt_size);
    if (!prompt) return NULL;

    snprintf(prompt, prompt_size,
        "Analyze this Apple IIgs 65816 assembly function and suggest a name.\n"
        "%s%s%s"
        "Assembly:\n%s\n\n"
        "Respond with ONLY the function name.",
        context ? "Context: " : "",
        context ? context : "",
        context ? "\n\n" : "",
        asm_code);

    ollama_response_t resp = ollama_query_with_system(SYSTEM_FUNCTION_NAME, prompt);
    free(prompt);

    if (!resp.success) {
        ollama_free_response(&resp);
        return NULL;
    }

    char *raw = resp.content;
    resp.content = NULL;
    ollama_free_response(&resp);

    if (!raw || !*raw) {
        free(raw);
        return NULL;
    }

    /* Extract a valid C identifier from possibly verbose LLM response.
     * Strategy: look for backtick-quoted name, then first-line short name,
     * then first valid identifier in the response. */
    char *result = NULL;

    /* Try backtick-quoted: `function_name` */
    char *bt = strchr(raw, '`');
    if (bt) {
        bt++;
        char *bt_end = strchr(bt, '`');
        if (bt_end && (bt_end - bt) >= 3 && (bt_end - bt) <= 64) {
            /* Validate it's a C identifier */
            bool valid = (isalpha((unsigned char)*bt) || *bt == '_');
            for (char *p = bt + 1; valid && p < bt_end; p++) {
                if (!isalnum((unsigned char)*p) && *p != '_') valid = false;
            }
            if (valid) {
                result = malloc((size_t)(bt_end - bt) + 1);
                if (result) {
                    memcpy(result, bt, (size_t)(bt_end - bt));
                    result[bt_end - bt] = '\0';
                }
            }
        }
    }

    /* Try first line if short and looks like an identifier */
    if (!result) {
        char *nl = strchr(raw, '\n');
        size_t first_line_len = nl ? (size_t)(nl - raw) : strlen(raw);
        /* Trim leading/trailing whitespace and quotes */
        char *start = raw;
        while (*start && (*start == ' ' || *start == '"' || *start == '\'')) start++;
        char *end = start + strlen(start) - 1;
        while (end > start && (*end == ' ' || *end == '\n' || *end == '"' || *end == '\'')) end--;
        size_t trimmed_len = (size_t)(end - start) + 1;

        if (trimmed_len >= 3 && trimmed_len <= 64 && first_line_len <= 80) {
            bool valid = (isalpha((unsigned char)*start) || *start == '_');
            for (char *p = start + 1; valid && p <= end; p++) {
                if (!isalnum((unsigned char)*p) && *p != '_') valid = false;
            }
            if (valid) {
                result = malloc(trimmed_len + 1);
                if (result) {
                    memcpy(result, start, trimmed_len);
                    result[trimmed_len] = '\0';
                }
            }
        }
    }

    /* Last resort: find first C identifier >= 3 chars in the response */
    if (!result) {
        char *p = raw;
        while (*p) {
            if (isalpha((unsigned char)*p) || *p == '_') {
                char *id_start = p;
                while (*p && (isalnum((unsigned char)*p) || *p == '_')) p++;
                size_t id_len = (size_t)(p - id_start);
                if (id_len >= 3 && id_len <= 64) {
                    result = malloc(id_len + 1);
                    if (result) {
                        memcpy(result, id_start, id_len);
                        result[id_len] = '\0';
                    }
                    break;
                }
            } else {
                p++;
            }
        }
    }

    free(raw);
    return result;
}

char *ollama_describe_function(const char *asm_code, const char *func_name) {
    if (!asm_code) return NULL;

    size_t prompt_size = strlen(asm_code) + (func_name ? strlen(func_name) : 0) + 512;
    char *prompt = malloc(prompt_size);
    if (!prompt) return NULL;

    snprintf(prompt, prompt_size,
        "Describe the purpose of this Apple IIgs 65816 function%s%s%s.\n\n"
        "Assembly:\n%s\n\n"
        "Provide a brief (1-2 sentence) description.",
        func_name ? " named '" : "",
        func_name ? func_name : "",
        func_name ? "'" : "",
        asm_code);

    ollama_response_t resp = ollama_query_with_system(SYSTEM_DESCRIBE, prompt);
    free(prompt);

    if (!resp.success) {
        ollama_free_response(&resp);
        return NULL;
    }

    char *raw = resp.content;
    resp.content = NULL;
    ollama_free_response(&resp);

    if (!raw || !*raw) {
        free(raw);
        return NULL;
    }

    /* Extract a concise description (first 1-2 sentences, max 200 chars) */
    char *start = raw;
    while (*start && (*start == ' ' || *start == '\n' || *start == '\t')) start++;

    /* Skip markdown headers or bullet points */
    if (*start == '#' || *start == '*' || *start == '-') {
        char *nl = strchr(start, '\n');
        if (nl) { start = nl + 1; }
        while (*start && (*start == ' ' || *start == '\n' || *start == '\t')) start++;
    }

    /* Find end of first 1-2 sentences */
    char *end = start;
    int sentences = 0;
    while (*end && sentences < 2) {
        if (*end == '.' || *end == '!' || *end == '?') {
            sentences++;
            if (sentences >= 2) { end++; break; }
        }
        end++;
        if ((size_t)(end - start) >= 200) break;
    }

    size_t len = (size_t)(end - start);
    if (len < 3) { free(raw); return NULL; }

    char *result = malloc(len + 1);
    if (result) {
        memcpy(result, start, len);
        result[len] = '\0';
        /* Trim trailing whitespace */
        while (len > 0 && (result[len-1] == ' ' || result[len-1] == '\n')) {
            result[--len] = '\0';
        }
    }

    free(raw);
    return result;
}

char *ollama_identify_pattern(const char *asm_code) {
    if (!asm_code) return NULL;

    size_t prompt_size = strlen(asm_code) + 512;
    char *prompt = malloc(prompt_size);
    if (!prompt) return NULL;

    snprintf(prompt, prompt_size,
        "Identify patterns in this Apple IIgs 65816 assembly code.\n\n"
        "Assembly:\n%s\n\n"
        "List recognized patterns (loop, switch, stack frame, toolbox call, etc.).",
        asm_code);

    const char *system =
        "Identify 65816 patterns:\n"
        "- Toolbox call: PHx/PEA + JSL $E1xxxx\n"
        "- Stack frame: PHD + TSC + SEC + SBC + TCS + TCD\n"
        "- Switch/dispatch: ASL A + TAX + JMP (table,X)\n"
        "- Loop: DEX/DEY + BNE\n"
        "Be specific about the pattern and its purpose.";

    ollama_response_t resp = ollama_query_with_system(system, prompt);
    free(prompt);

    if (!resp.success) {
        ollama_free_response(&resp);
        return NULL;
    }

    char *pattern = resp.content;
    resp.content = NULL;
    ollama_free_response(&resp);
    return pattern;
}

char *ollama_generate_comments(const char *asm_code) {
    if (!asm_code) return NULL;

    size_t prompt_size = strlen(asm_code) + 512;
    char *prompt = malloc(prompt_size);
    if (!prompt) return NULL;

    snprintf(prompt, prompt_size,
        "Add inline comments to this Apple IIgs 65816 assembly code.\n\n"
        "Assembly:\n%s\n\n"
        "Add brief comments explaining purpose, not implementation. "
        "Don't over-comment obvious instructions.",
        asm_code);

    const char *system =
        "Add helpful comments to 65816 assembly:\n"
        "- Explain WHY, not WHAT\n"
        "- Comment toolbox calls, hardware I/O, control flow\n"
        "- Don't comment obvious instructions\n"
        "- Use ; for comments\n"
        "- Keep comments SHORT (under 40 chars)\n"
        "Output the same code with comments added.";

    ollama_response_t resp = ollama_query_with_system(system, prompt);
    free(prompt);

    if (!resp.success) {
        ollama_free_response(&resp);
        return NULL;
    }

    char *commented = resp.content;
    resp.content = NULL;
    ollama_free_response(&resp);
    return commented;
}

char *ollama_detect_data_region(const char *hex_dump, const char *asm_code,
                                const char *context) {
    if (!hex_dump && !asm_code) return NULL;

    size_t prompt_size = (hex_dump ? strlen(hex_dump) : 0) +
                         (asm_code ? strlen(asm_code) : 0) +
                         (context ? strlen(context) : 0) + 512;
    char *prompt = malloc(prompt_size);
    if (!prompt) return NULL;

    snprintf(prompt, prompt_size,
        "Analyze this memory region to determine if it's CODE or DATA.\n\n"
        "%s%s%s"
        "Hex bytes:\n%s\n\n"
        "%s%s%s"
        "Respond with: CODE, DATA, STRING, TABLE, or PADDING",
        context ? "Context: " : "",
        context ? context : "",
        context ? "\n\n" : "",
        hex_dump ? hex_dump : "(none)",
        asm_code ? "Disassembly:\n" : "",
        asm_code ? asm_code : "",
        asm_code ? "\n\n" : "");

    const char *system =
        "Classify 65816 memory regions:\n"
        "DATA indicators: Multiple $00, after RTS/RTL, no valid sequence\n"
        "CODE indicators: Valid 65816 sequences, PHx/PLx, JSL/RTS\n"
        "STRING: $20-$7F or $A0-$FF sequences (ASCII)\n"
        "TABLE: Repeated address patterns\n"
        "First word must be CODE/DATA/STRING/TABLE/PADDING.";

    ollama_response_t resp = ollama_query_with_system(system, prompt);
    free(prompt);

    if (!resp.success) {
        ollama_free_response(&resp);
        return NULL;
    }

    char *result = resp.content;
    resp.content = NULL;
    ollama_free_response(&resp);
    return result;
}
