/**
 * @file luma_idioms.c
 * @brief LUMA Idiom Recognition Implementation
 *
 * Combines LUMA pattern matching with semantic analysis to recognize
 * high-level code idioms and generate C-like representations.
 *
 * Part of Rosetta v2 Phase 4: LUMA Database Port (Sprint 4.3)
 */

#include "luma_idioms.h"
#include "luma_patterns.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* MSVC compatibility */
#ifdef _MSC_VER
#define snprintf _snprintf
#endif

/*===========================================================================
 * Constants
 *===========================================================================*/

#define INITIAL_CAPACITY 64

/*===========================================================================
 * Idiom Type Names
 *===========================================================================*/

static const char *idiom_names[] = {
    [IDIOM_NONE]            = "none",
    [IDIOM_FUNC_ENTRY]      = "function_entry",
    [IDIOM_FUNC_EXIT]       = "function_exit",
    [IDIOM_FUNC_LEAF]       = "leaf_function",
    [IDIOM_FUNC_RECURSIVE]  = "recursive_function",
    [IDIOM_FRAME_SETUP]     = "frame_setup",
    [IDIOM_FRAME_TEARDOWN]  = "frame_teardown",
    [IDIOM_LOCAL_ACCESS]    = "local_access",
    [IDIOM_PARAM_ACCESS]    = "param_access",
    [IDIOM_LOOP_FOR]        = "for_loop",
    [IDIOM_LOOP_WHILE]      = "while_loop",
    [IDIOM_LOOP_DO_WHILE]   = "do_while_loop",
    [IDIOM_LOOP_MEMCPY]     = "memcpy_loop",
    [IDIOM_LOOP_MEMSET]     = "memset_loop",
    [IDIOM_LOOP_STRLEN]     = "strlen_loop",
    [IDIOM_IF_THEN]         = "if_then",
    [IDIOM_IF_ELSE]         = "if_else",
    [IDIOM_SWITCH]          = "switch",
    [IDIOM_TERNARY]         = "ternary",
    [IDIOM_ARRAY_INDEX]     = "array_index",
    [IDIOM_STRUCT_FIELD]    = "struct_field",
    [IDIOM_POINTER_DEREF]   = "pointer_deref",
    [IDIOM_STRING_OP]       = "string_op",
    [IDIOM_TOOLBOX_CALL]    = "toolbox_call",
    [IDIOM_GSOS_CALL]       = "gsos_call",
    [IDIOM_PRODOS_CALL]     = "prodos_call",
    [IDIOM_IO_READ]         = "io_read",
    [IDIOM_IO_WRITE]        = "io_write",
    [IDIOM_SOFTSWITCH]      = "softswitch",
    [IDIOM_WAIT_LOOP]       = "wait_loop",
    [IDIOM_MULTIPLY]        = "multiply",
    [IDIOM_DIVIDE]          = "divide",
    [IDIOM_SIGN_EXTEND]     = "sign_extend",
    [IDIOM_ZERO_EXTEND]     = "zero_extend",
};

const char *idiom_type_name(idiom_type_t type) {
    if (type >= 0 && type < IDIOM_COUNT) {
        return idiom_names[type];
    }
    return "unknown";
}

/*===========================================================================
 * Context Management
 *===========================================================================*/

idiom_context_t *idiom_create(void) {
    idiom_context_t *ctx = (idiom_context_t*)calloc(1, sizeof(idiom_context_t));
    if (!ctx) return NULL;

    ctx->idiom_capacity = INITIAL_CAPACITY;
    ctx->idioms = (idiom_match_t*)calloc(ctx->idiom_capacity, sizeof(idiom_match_t));
    if (!ctx->idioms) {
        free(ctx);
        return NULL;
    }

    return ctx;
}

void idiom_destroy(idiom_context_t *ctx) {
    if (!ctx) return;
    free(ctx->idioms);
    free(ctx);
}

void idiom_reset(idiom_context_t *ctx) {
    if (!ctx) return;
    ctx->idiom_count = 0;
    ctx->func_idioms = 0;
    ctx->loop_idioms = 0;
    ctx->control_idioms = 0;
    ctx->data_idioms = 0;
    ctx->syscall_idioms = 0;
    ctx->hw_idioms = 0;
}

/*===========================================================================
 * Internal: Add Idiom to Context
 *===========================================================================*/

static bool add_idiom(idiom_context_t *ctx, const idiom_match_t *match) {
    if (!ctx || !match) return false;

    /* Grow array if needed */
    if (ctx->idiom_count >= ctx->idiom_capacity) {
        size_t new_cap = ctx->idiom_capacity * 2;
        idiom_match_t *new_arr = (idiom_match_t*)realloc(
            ctx->idioms, new_cap * sizeof(idiom_match_t));
        if (!new_arr) return false;
        ctx->idioms = new_arr;
        ctx->idiom_capacity = new_cap;
    }

    ctx->idioms[ctx->idiom_count++] = *match;

    /* Update category counts */
    switch (match->type) {
        case IDIOM_FUNC_ENTRY:
        case IDIOM_FUNC_EXIT:
        case IDIOM_FUNC_LEAF:
        case IDIOM_FUNC_RECURSIVE:
        case IDIOM_FRAME_SETUP:
        case IDIOM_FRAME_TEARDOWN:
        case IDIOM_LOCAL_ACCESS:
        case IDIOM_PARAM_ACCESS:
            ctx->func_idioms++;
            break;
        case IDIOM_LOOP_FOR:
        case IDIOM_LOOP_WHILE:
        case IDIOM_LOOP_DO_WHILE:
        case IDIOM_LOOP_MEMCPY:
        case IDIOM_LOOP_MEMSET:
        case IDIOM_LOOP_STRLEN:
            ctx->loop_idioms++;
            break;
        case IDIOM_IF_THEN:
        case IDIOM_IF_ELSE:
        case IDIOM_SWITCH:
        case IDIOM_TERNARY:
            ctx->control_idioms++;
            break;
        case IDIOM_ARRAY_INDEX:
        case IDIOM_STRUCT_FIELD:
        case IDIOM_POINTER_DEREF:
        case IDIOM_STRING_OP:
            ctx->data_idioms++;
            break;
        case IDIOM_TOOLBOX_CALL:
        case IDIOM_GSOS_CALL:
        case IDIOM_PRODOS_CALL:
            ctx->syscall_idioms++;
            break;
        case IDIOM_IO_READ:
        case IDIOM_IO_WRITE:
        case IDIOM_SOFTSWITCH:
        case IDIOM_WAIT_LOOP:
            ctx->hw_idioms++;
            break;
        default:
            break;
    }

    return true;
}

/*===========================================================================
 * Function Entry Detection
 *===========================================================================*/

bool idiom_detect_func_entry(const uint8_t *data, size_t size,
                              uint32_t addr, idiom_match_t *match) {
    if (!data || !match || size < 2) return false;

    memset(match, 0, sizeof(*match));

    /* Use LUMA pattern for entry detection */
    int confidence = luma_is_function_entry(data, size);
    if (confidence < 50) return false;

    match->type = IDIOM_FUNC_ENTRY;
    match->start_addr = addr;
    match->confidence = (uint8_t)confidence;

    /* Detect frame size from prologue */
    uint16_t frame_size = luma_estimate_frame_size(data, size);
    match->detail.func.frame_size = frame_size;

    /* Check for interrupt handler (PHB; PHK; PLB or RTI nearby) */
    if (data[0] == 0x8B && size >= 3 &&
        data[1] == 0x4B && data[2] == 0xAB) {
        match->detail.func.is_interrupt = true;
    }

    /* Calculate end address based on prologue length */
    size_t prologue_len = 2;  /* Minimum */
    if (data[0] == 0x0B && size >= 2 && data[1] == 0x3B) {
        prologue_len = 2;  /* PHD; TSC */
        if (size >= 6 && data[2] == 0x38 && data[3] == 0xE9) {
            prologue_len = 6;  /* PHD; TSC; SEC; SBC #n */
            if (size >= 7 && data[6] == 0x1B) {
                prologue_len = 7;  /* + TCS */
                if (size >= 8 && data[7] == 0x5B) {
                    prologue_len = 8;  /* + TCD */
                }
            }
        }
    }
    match->end_addr = addr + (uint32_t)prologue_len;

    /* Generate C code representation */
    if (match->detail.func.is_interrupt) {
        snprintf(match->c_code, sizeof(match->c_code),
                "void interrupt_handler(void) {");
    } else if (frame_size > 0) {
        snprintf(match->c_code, sizeof(match->c_code),
                "void func(void) {  // frame: %d bytes", frame_size);
    } else {
        snprintf(match->c_code, sizeof(match->c_code),
                "void func(void) {");
    }

    snprintf(match->description, sizeof(match->description),
            "Function entry%s",
            match->detail.func.is_interrupt ? " (interrupt)" : "");

    return true;
}

/*===========================================================================
 * Function Exit Detection
 *===========================================================================*/

bool idiom_detect_func_exit(const uint8_t *data, size_t size,
                             uint32_t addr, idiom_match_t *match) {
    if (!data || !match || size < 1) return false;

    memset(match, 0, sizeof(*match));

    int confidence = luma_is_function_exit(data, size);
    if (confidence < 50) return false;

    match->type = IDIOM_FUNC_EXIT;
    match->start_addr = addr;
    match->confidence = (uint8_t)confidence;

    /* Detect return type */
    const char *ret_type = "return";
    size_t epilogue_len = 1;

    switch (data[0]) {
        case 0x60:  /* RTS */
            ret_type = "return (RTS)";
            break;
        case 0x6B:  /* RTL */
            ret_type = "return (RTL)";
            break;
        case 0x40:  /* RTI */
            ret_type = "return from interrupt";
            match->detail.func.is_interrupt = true;
            break;
        case 0x1B:  /* TCS - part of epilogue */
            if (size >= 2 && data[1] == 0x2B) {  /* PLD */
                epilogue_len = 2;
                if (size >= 3 && (data[2] == 0x6B || data[2] == 0x60)) {
                    epilogue_len = 3;
                }
            }
            break;
    }

    match->end_addr = addr + (uint32_t)epilogue_len;

    snprintf(match->c_code, sizeof(match->c_code), "}");
    snprintf(match->description, sizeof(match->description), "%s", ret_type);

    return true;
}

/*===========================================================================
 * Loop Detection
 *===========================================================================*/

bool idiom_detect_loop(const uint8_t *data, size_t size,
                        uint32_t addr, idiom_match_t *match) {
    if (!data || !match || size < 2) return false;

    memset(match, 0, sizeof(*match));

    const char *loop_type = NULL;
    int confidence = luma_is_loop_pattern(data, size, &loop_type);
    if (confidence < 50) return false;

    /* Determine loop idiom type */
    match->start_addr = addr;
    match->confidence = (uint8_t)confidence;

    /* Detect counted loop: DEX/DEY -> BNE */
    if (data[0] == 0xCA || data[0] == 0x88 || data[0] == 0x3A) {
        /* DEX/DEY/DEC A */
        match->type = IDIOM_LOOP_FOR;
        match->detail.loop.index_var = (data[0] == 0xCA) ? 'X' :
                                        (data[0] == 0x88) ? 'Y' : 'A';
        match->detail.loop.step = -1;
        match->detail.loop.final_value = 0;
        match->end_addr = addr + 2;

        snprintf(match->c_code, sizeof(match->c_code),
                "for (%c = n; %c > 0; %c--)",
                match->detail.loop.index_var,
                match->detail.loop.index_var,
                match->detail.loop.index_var);
        snprintf(match->description, sizeof(match->description),
                "Counted loop (decrement %c)", match->detail.loop.index_var);
    }
    /* Detect increment loop: INX/INY; CPX/CPY #n; BNE */
    else if (data[0] == 0xE8 || data[0] == 0xC8 || data[0] == 0x1A) {
        /* INX/INY/INC A */
        match->type = IDIOM_LOOP_FOR;
        match->detail.loop.index_var = (data[0] == 0xE8) ? 'X' :
                                        (data[0] == 0xC8) ? 'Y' : 'A';
        match->detail.loop.step = 1;
        match->end_addr = addr + 2;

        snprintf(match->c_code, sizeof(match->c_code),
                "for (%c = 0; %c < n; %c++)",
                match->detail.loop.index_var,
                match->detail.loop.index_var,
                match->detail.loop.index_var);
        snprintf(match->description, sizeof(match->description),
                "Counted loop (increment %c)", match->detail.loop.index_var);
    }
    /* Memory copy loop: LDA (src),Y; STA (dst),Y */
    else if (data[0] == 0xB1 && size >= 4 && data[2] == 0x91) {
        match->type = IDIOM_LOOP_MEMCPY;
        match->detail.loop.index_var = 'Y';
        match->end_addr = addr + 4;

        snprintf(match->c_code, sizeof(match->c_code),
                "memcpy(dst, src, len)");
        snprintf(match->description, sizeof(match->description),
                "Memory copy loop");
    }
    /* Memory fill loop: STA (dp),Y */
    else if (data[0] == 0x91) {
        match->type = IDIOM_LOOP_MEMSET;
        match->detail.loop.index_var = 'Y';
        match->end_addr = addr + 2;

        snprintf(match->c_code, sizeof(match->c_code),
                "memset(dst, val, len)");
        snprintf(match->description, sizeof(match->description),
                "Memory fill loop");
    }
    /* Backward branch: while/do-while */
    else if ((data[0] & 0x1F) == 0x10) {  /* Branch opcodes */
        int8_t offset = (int8_t)data[1];
        if (offset < 0) {
            match->type = IDIOM_LOOP_DO_WHILE;
            match->detail.loop.body_addr = addr + offset + 2;
        } else {
            match->type = IDIOM_LOOP_WHILE;
        }
        match->end_addr = addr + 2;

        snprintf(match->c_code, sizeof(match->c_code),
                match->type == IDIOM_LOOP_DO_WHILE ?
                "} while (cond);" : "while (cond) {");
        snprintf(match->description, sizeof(match->description),
                match->type == IDIOM_LOOP_DO_WHILE ?
                "do-while loop" : "while loop");
    }
    else {
        /* Generic loop pattern */
        match->type = IDIOM_LOOP_WHILE;
        match->end_addr = addr + 2;
        snprintf(match->c_code, sizeof(match->c_code), "while (...) {");
        snprintf(match->description, sizeof(match->description),
                "Loop pattern: %s", loop_type ? loop_type : "unknown");
    }

    return true;
}

/*===========================================================================
 * Stack Frame Detection
 *===========================================================================*/

bool idiom_detect_frame(const uint8_t *data, size_t size,
                         uint32_t addr, idiom_match_t *match) {
    if (!data || !match || size < 5) return false;

    memset(match, 0, sizeof(*match));

    /* Look for TSC; SEC; SBC #size; TCS pattern */
    if (data[0] == 0x3B && data[1] == 0x38 && data[2] == 0xE9 && size >= 6) {
        uint16_t frame_size = data[3] | (data[4] << 8);

        match->type = IDIOM_FRAME_SETUP;
        match->start_addr = addr;
        match->detail.func.frame_size = frame_size;
        match->confidence = 95;

        /* Check for TCS and TCD */
        if (data[5] == 0x1B) {  /* TCS */
            match->end_addr = addr + 6;
            if (size >= 7 && data[6] == 0x5B) {  /* TCD */
                match->end_addr = addr + 7;
            }
        } else {
            match->end_addr = addr + 5;
        }

        snprintf(match->c_code, sizeof(match->c_code),
                "// Stack frame: %d bytes for locals", frame_size);
        snprintf(match->description, sizeof(match->description),
                "Stack frame allocation: %d bytes", frame_size);

        return true;
    }

    /* Look for frame teardown: TSC; CLC; ADC #size; TCS */
    if (data[0] == 0x3B && data[1] == 0x18 && data[2] == 0x69 && size >= 6) {
        uint16_t frame_size = data[3] | (data[4] << 8);

        match->type = IDIOM_FRAME_TEARDOWN;
        match->start_addr = addr;
        match->detail.func.frame_size = frame_size;
        match->confidence = 95;
        match->end_addr = addr + 6;

        snprintf(match->c_code, sizeof(match->c_code),
                "// Release %d bytes from stack", frame_size);
        snprintf(match->description, sizeof(match->description),
                "Stack frame deallocation: %d bytes", frame_size);

        return true;
    }

    return false;
}

/*===========================================================================
 * System Call Detection
 *===========================================================================*/

bool idiom_detect_syscall(const uint8_t *data, size_t size,
                           uint32_t addr, idiom_match_t *match) {
    if (!data || !match || size < 4) return false;

    memset(match, 0, sizeof(*match));

    /* JSL $E10000 - Toolbox call */
    if (data[0] == 0x22 && size >= 4) {
        uint32_t target = data[1] | (data[2] << 8) | (data[3] << 16);

        if (target == 0xE10000) {
            match->type = IDIOM_TOOLBOX_CALL;
            match->start_addr = addr;
            match->end_addr = addr + 4;
            match->confidence = 100;

            /* Try to get tool number from preceding LDX #imm */
            /* This requires context we don't have here, so leave generic */
            snprintf(match->c_code, sizeof(match->c_code),
                    "_ToolboxCall(tool_num)");
            snprintf(match->description, sizeof(match->description),
                    "IIgs Toolbox call");
            return true;
        }

        if (target == 0xE100A8) {
            match->type = IDIOM_GSOS_CALL;
            match->start_addr = addr;
            match->confidence = 100;

            /* GS/OS inline: call_num and param_ptr follow JSL */
            if (size >= 8) {
                uint16_t call_num = data[4] | (data[5] << 8);
                match->detail.syscall.call_number = call_num;
                match->end_addr = addr + 8;

                snprintf(match->c_code, sizeof(match->c_code),
                        "_GSOSCall($%04X, &params)", call_num);
                snprintf(match->description, sizeof(match->description),
                        "GS/OS call $%04X", call_num);
            } else {
                match->end_addr = addr + 4;
                snprintf(match->c_code, sizeof(match->c_code),
                        "_GSOSCall(...)");
                snprintf(match->description, sizeof(match->description),
                        "GS/OS call");
            }
            return true;
        }
    }

    /* JSR $BF00 - ProDOS MLI call */
    if (data[0] == 0x20 && size >= 6) {
        uint16_t target = data[1] | (data[2] << 8);

        if (target == 0xBF00) {
            uint8_t cmd = data[3];

            match->type = IDIOM_PRODOS_CALL;
            match->start_addr = addr;
            match->end_addr = addr + 6;
            match->confidence = 100;
            match->detail.syscall.call_number = cmd;

            snprintf(match->c_code, sizeof(match->c_code),
                    "_ProDOSCall($%02X, &params)", cmd);
            snprintf(match->description, sizeof(match->description),
                    "ProDOS MLI call $%02X", cmd);
            return true;
        }
    }

    return false;
}

/*===========================================================================
 * Data Access Detection
 *===========================================================================*/

bool idiom_detect_data_access(const uint8_t *data, size_t size,
                               uint32_t addr, idiom_match_t *match) {
    if (!data || !match || size < 2) return false;

    memset(match, 0, sizeof(*match));

    uint8_t op = data[0];

    /* Array access: LDA abs,X or LDA abs,Y */
    if ((op == 0xBD || op == 0xB9) && size >= 3) {
        uint16_t base = data[1] | (data[2] << 8);

        match->type = IDIOM_ARRAY_INDEX;
        match->start_addr = addr;
        match->end_addr = addr + 3;
        match->confidence = 80;
        match->detail.data.base_addr = base;
        match->detail.data.element_size = 1;

        snprintf(match->c_code, sizeof(match->c_code),
                "A = array[$%04X + %c]", base, (op == 0xBD) ? 'X' : 'Y');
        snprintf(match->description, sizeof(match->description),
                "Array access at $%04X", base);
        return true;
    }

    /* Indirect indexed: LDA (dp),Y - pointer dereference with offset */
    if (op == 0xB1 && size >= 2) {
        uint8_t dp = data[1];

        match->type = IDIOM_POINTER_DEREF;
        match->start_addr = addr;
        match->end_addr = addr + 2;
        match->confidence = 75;
        match->detail.data.base_addr = dp;

        snprintf(match->c_code, sizeof(match->c_code),
                "A = ptr[$%02X][Y]", dp);
        snprintf(match->description, sizeof(match->description),
                "Indirect indexed access via DP $%02X", dp);
        return true;
    }

    /* Direct page indexed: LDA dp,X - structure field or small array */
    if (op == 0xB5 && size >= 2) {
        uint8_t dp = data[1];

        match->type = IDIOM_STRUCT_FIELD;
        match->start_addr = addr;
        match->end_addr = addr + 2;
        match->confidence = 70;
        match->detail.data.base_addr = dp;

        snprintf(match->c_code, sizeof(match->c_code),
                "A = struct[$%02X].field[X]", dp);
        snprintf(match->description, sizeof(match->description),
                "DP indexed access at $%02X", dp);
        return true;
    }

    /* Stack relative: LDA sr,S - local variable or parameter */
    if (op == 0xA3 && size >= 2) {
        uint8_t offset = data[1];

        match->type = (offset > 4) ? IDIOM_LOCAL_ACCESS : IDIOM_PARAM_ACCESS;
        match->start_addr = addr;
        match->end_addr = addr + 2;
        match->confidence = 85;
        match->detail.data.offset = offset;

        snprintf(match->c_code, sizeof(match->c_code),
                "A = %s[%d]", (offset > 4) ? "local" : "param", offset);
        snprintf(match->description, sizeof(match->description),
                "Stack-relative access at offset %d", offset);
        return true;
    }

    return false;
}

/*===========================================================================
 * Main Detection Function
 *===========================================================================*/

size_t idiom_detect(idiom_context_t *ctx, const uint8_t *data, size_t size,
                    uint32_t base_addr) {
    if (!ctx || !data || size == 0) return 0;

    idiom_reset(ctx);
    size_t count = 0;
    idiom_match_t match;

    for (size_t offset = 0; offset < size; offset++) {
        uint32_t addr = base_addr + (uint32_t)offset;
        const uint8_t *ptr = data + offset;
        size_t remaining = size - offset;

        /* Try each idiom detector */
        if (idiom_detect_func_entry(ptr, remaining, addr, &match)) {
            add_idiom(ctx, &match);
            count++;
        }

        if (idiom_detect_func_exit(ptr, remaining, addr, &match)) {
            add_idiom(ctx, &match);
            count++;
        }

        if (idiom_detect_frame(ptr, remaining, addr, &match)) {
            add_idiom(ctx, &match);
            count++;
        }

        if (idiom_detect_loop(ptr, remaining, addr, &match)) {
            add_idiom(ctx, &match);
            count++;
        }

        if (idiom_detect_syscall(ptr, remaining, addr, &match)) {
            add_idiom(ctx, &match);
            count++;
        }

        if (idiom_detect_data_access(ptr, remaining, addr, &match)) {
            add_idiom(ctx, &match);
            count++;
        }
    }

    return count;
}

/*===========================================================================
 * Lookup Functions
 *===========================================================================*/

const idiom_match_t *idiom_at_addr(const idiom_context_t *ctx, uint32_t addr) {
    if (!ctx) return NULL;

    for (size_t i = 0; i < ctx->idiom_count; i++) {
        if (ctx->idioms[i].start_addr <= addr &&
            ctx->idioms[i].end_addr > addr) {
            return &ctx->idioms[i];
        }
    }
    return NULL;
}

size_t idiom_find_by_type(const idiom_context_t *ctx, idiom_type_t type,
                          const idiom_match_t **matches, size_t max_matches) {
    if (!ctx || !matches) return 0;

    size_t found = 0;
    for (size_t i = 0; i < ctx->idiom_count && found < max_matches; i++) {
        if (ctx->idioms[i].type == type) {
            matches[found++] = &ctx->idioms[i];
        }
    }
    return found;
}

/*===========================================================================
 * Code Generation
 *===========================================================================*/

int idiom_to_c_code(const idiom_match_t *match, char *buf, size_t buf_size) {
    if (!match || !buf || buf_size == 0) return 0;
    return snprintf(buf, buf_size, "%s", match->c_code);
}

int idiom_to_description(const idiom_match_t *match, char *buf, size_t buf_size) {
    if (!match || !buf || buf_size == 0) return 0;
    return snprintf(buf, buf_size, "%s", match->description);
}

/*===========================================================================
 * Statistics and Output
 *===========================================================================*/

void idiom_get_stats(const idiom_context_t *ctx,
                     size_t *total, size_t *by_category[6]) {
    if (!ctx) return;

    if (total) *total = ctx->idiom_count;
    if (by_category) {
        *by_category[0] = ctx->func_idioms;
        *by_category[1] = ctx->loop_idioms;
        *by_category[2] = ctx->control_idioms;
        *by_category[3] = ctx->data_idioms;
        *by_category[4] = ctx->syscall_idioms;
        *by_category[5] = ctx->hw_idioms;
    }
}

void idiom_print(const idiom_context_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    fprintf(fp, "=== Idiom Analysis ===\n");
    fprintf(fp, "Total idioms: %zu\n", ctx->idiom_count);
    fprintf(fp, "  Function:  %zu\n", ctx->func_idioms);
    fprintf(fp, "  Loop:      %zu\n", ctx->loop_idioms);
    fprintf(fp, "  Control:   %zu\n", ctx->control_idioms);
    fprintf(fp, "  Data:      %zu\n", ctx->data_idioms);
    fprintf(fp, "  System:    %zu\n", ctx->syscall_idioms);
    fprintf(fp, "  Hardware:  %zu\n", ctx->hw_idioms);
    fprintf(fp, "\n");

    for (size_t i = 0; i < ctx->idiom_count && i < 50; i++) {
        const idiom_match_t *m = &ctx->idioms[i];
        fprintf(fp, "$%06X: [%s] %s\n",
                m->start_addr, idiom_type_name(m->type), m->description);
    }

    if (ctx->idiom_count > 50) {
        fprintf(fp, "  ... and %zu more idioms\n", ctx->idiom_count - 50);
    }
}

void idiom_print_verbose(const idiom_context_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    fprintf(fp, "=== Detailed Idiom Analysis ===\n\n");

    for (size_t i = 0; i < ctx->idiom_count; i++) {
        const idiom_match_t *m = &ctx->idioms[i];
        fprintf(fp, "Idiom #%zu:\n", i + 1);
        fprintf(fp, "  Type:        %s\n", idiom_type_name(m->type));
        fprintf(fp, "  Address:     $%06X - $%06X\n", m->start_addr, m->end_addr);
        fprintf(fp, "  Confidence:  %d%%\n", m->confidence);
        fprintf(fp, "  Description: %s\n", m->description);
        fprintf(fp, "  C code:      %s\n", m->c_code);
        fprintf(fp, "\n");
    }
}
