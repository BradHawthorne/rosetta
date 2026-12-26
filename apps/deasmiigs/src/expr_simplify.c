/*
 * expr_simplify.c - Expression Simplification
 *
 * Part of Project Rosetta v2.0.0
 * Apple IIgs 65816 Disassembler
 *
 * Simplifies decompiled expressions to more readable forms.
 * Examples:
 *   A + 0  ->  A
 *   A * 1  ->  A
 *   A - A  ->  0
 *   A << 1 ->  A * 2
 *   (A + B) - B  ->  A
 */

#include "disasm_internal.h"
#include <stdlib.h>
#include <string.h>

/*===========================================================================
 * Context Management
 *===========================================================================*/

/**
 * Create an expression simplification context
 */
expr_simplify_ctx_t *expr_simplify_create(void) {
    expr_simplify_ctx_t *ctx = calloc(1, sizeof(expr_simplify_ctx_t));
    if (!ctx) return NULL;

    ctx->capacity = 256;
    ctx->nodes = calloc(ctx->capacity, sizeof(expr_node_t *));
    if (!ctx->nodes) {
        free(ctx);
        return NULL;
    }

    return ctx;
}

/**
 * Destroy expression simplification context
 */
void expr_simplify_destroy(expr_simplify_ctx_t *ctx) {
    if (!ctx) return;

    for (size_t i = 0; i < ctx->node_count; i++) {
        free(ctx->nodes[i]);
    }
    free(ctx->nodes);
    free(ctx);
}

/**
 * Reset expression simplification context for reuse
 */
void expr_simplify_reset(expr_simplify_ctx_t *ctx) {
    if (!ctx) return;

    for (size_t i = 0; i < ctx->node_count; i++) {
        free(ctx->nodes[i]);
        ctx->nodes[i] = NULL;
    }
    ctx->node_count = 0;
    ctx->simplifications = 0;
    ctx->identities_applied = 0;
    ctx->strength_reductions = 0;
}

/*===========================================================================
 * Node Allocation
 *===========================================================================*/

/**
 * Allocate a new expression node
 */
expr_node_t *expr_alloc(expr_simplify_ctx_t *ctx, expr_type_t type) {
    if (!ctx) return NULL;

    if (ctx->node_count >= ctx->capacity) {
        size_t new_cap = ctx->capacity * 2;
        expr_node_t **new_nodes = realloc(ctx->nodes, new_cap * sizeof(expr_node_t *));
        if (!new_nodes) return NULL;
        ctx->nodes = new_nodes;
        ctx->capacity = new_cap;
    }

    expr_node_t *node = calloc(1, sizeof(expr_node_t));
    if (!node) return NULL;

    node->type = type;
    node->is_simplified = false;
    ctx->nodes[ctx->node_count++] = node;

    return node;
}

/**
 * Create a constant expression
 */
expr_node_t *expr_const(expr_simplify_ctx_t *ctx, uint32_t value) {
    expr_node_t *node = expr_alloc(ctx, EXPR_CONST);
    if (node) node->data.const_val = value;
    return node;
}

/**
 * Create a register expression
 */
expr_node_t *expr_reg(expr_simplify_ctx_t *ctx, uint8_t reg_id) {
    expr_node_t *node = expr_alloc(ctx, EXPR_REG);
    if (node) node->data.reg_id = reg_id;
    return node;
}

/**
 * Create a memory reference expression
 */
expr_node_t *expr_mem(expr_simplify_ctx_t *ctx, uint32_t addr) {
    expr_node_t *node = expr_alloc(ctx, EXPR_MEM);
    if (node) node->data.mem_addr = addr;
    return node;
}

/**
 * Create a binary expression
 */
expr_node_t *expr_binary(expr_simplify_ctx_t *ctx, expr_type_t op,
                         expr_node_t *left, expr_node_t *right) {
    expr_node_t *node = expr_alloc(ctx, op);
    if (node) {
        node->data.binary.left = left;
        node->data.binary.right = right;
    }
    return node;
}

/**
 * Create a unary expression
 */
expr_node_t *expr_unary(expr_simplify_ctx_t *ctx, expr_type_t op,
                        expr_node_t *operand) {
    expr_node_t *node = expr_alloc(ctx, op);
    if (node) {
        node->data.unary = operand;
    }
    return node;
}

/*===========================================================================
 * Expression Comparison
 *===========================================================================*/

/**
 * Check if two expressions are equivalent
 */
bool expr_equiv(const expr_node_t *a, const expr_node_t *b) {
    if (!a || !b) return false;
    if (a->type != b->type) return false;

    switch (a->type) {
        case EXPR_CONST:
            return a->data.const_val == b->data.const_val;
        case EXPR_REG:
            return a->data.reg_id == b->data.reg_id;
        case EXPR_MEM:
            return a->data.mem_addr == b->data.mem_addr;
        case EXPR_NEG:
        case EXPR_NOT:
            return expr_equiv(a->data.unary, b->data.unary);
        default:
            return expr_equiv(a->data.binary.left, b->data.binary.left) &&
                   expr_equiv(a->data.binary.right, b->data.binary.right);
    }
}

/**
 * Check if expression is a constant with given value
 */
bool expr_is_const(const expr_node_t *e, uint32_t value) {
    return e && e->type == EXPR_CONST && e->data.const_val == value;
}

/**
 * Check if expression is a constant (any value)
 */
bool expr_is_const_any(const expr_node_t *e) {
    return e && e->type == EXPR_CONST;
}

/**
 * Check if expression is a register
 */
bool expr_is_reg(const expr_node_t *e, uint8_t reg_id) {
    return e && e->type == EXPR_REG && e->data.reg_id == reg_id;
}

/*===========================================================================
 * Expression Simplification
 *===========================================================================*/

/**
 * Simplify an expression tree
 */
expr_node_t *expr_simplify(expr_simplify_ctx_t *ctx, expr_node_t *expr) {
    if (!ctx || !expr || expr->is_simplified) return expr;

    /* First, simplify children */
    switch (expr->type) {
        case EXPR_CONST:
        case EXPR_REG:
        case EXPR_MEM:
            expr->is_simplified = true;
            return expr;

        case EXPR_NEG:
        case EXPR_NOT:
            expr->data.unary = expr_simplify(ctx, expr->data.unary);
            break;

        default:
            expr->data.binary.left = expr_simplify(ctx, expr->data.binary.left);
            expr->data.binary.right = expr_simplify(ctx, expr->data.binary.right);
            break;
    }

    expr_node_t *left = expr->data.binary.left;
    expr_node_t *right = expr->data.binary.right;

    /* Apply simplification rules */
    switch (expr->type) {
        case EXPR_ADD:
            /* x + 0 = x */
            if (expr_is_const(right, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            /* 0 + x = x */
            if (expr_is_const(left, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return right;
            }
            /* Constant folding */
            if (left->type == EXPR_CONST && right->type == EXPR_CONST) {
                left->data.const_val += right->data.const_val;
                ctx->simplifications++;
                return left;
            }
            break;

        case EXPR_SUB:
            /* x - 0 = x */
            if (expr_is_const(right, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            /* x - x = 0 */
            if (expr_equiv(left, right)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return expr_const(ctx, 0);
            }
            /* Constant folding */
            if (left->type == EXPR_CONST && right->type == EXPR_CONST) {
                left->data.const_val -= right->data.const_val;
                ctx->simplifications++;
                return left;
            }
            break;

        case EXPR_MUL:
            /* x * 0 = 0 */
            if (expr_is_const(right, 0) || expr_is_const(left, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return expr_const(ctx, 0);
            }
            /* x * 1 = x */
            if (expr_is_const(right, 1)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            /* 1 * x = x */
            if (expr_is_const(left, 1)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return right;
            }
            /* x * 2 = x << 1 (strength reduction) */
            if (right->type == EXPR_CONST &&
                (right->data.const_val & (right->data.const_val - 1)) == 0 &&
                right->data.const_val > 1) {
                /* Power of 2 - convert to shift */
                uint32_t shift = 0;
                uint32_t val = right->data.const_val;
                while (val > 1) { shift++; val >>= 1; }
                expr->type = EXPR_SHL;
                right->data.const_val = shift;
                ctx->strength_reductions++;
                ctx->simplifications++;
            }
            /* Constant folding */
            if (left->type == EXPR_CONST && right->type == EXPR_CONST) {
                left->data.const_val *= right->data.const_val;
                ctx->simplifications++;
                return left;
            }
            break;

        case EXPR_DIV:
            /* x / 1 = x */
            if (expr_is_const(right, 1)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            /* 0 / x = 0 */
            if (expr_is_const(left, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            /* x / x = 1 (when x != 0) */
            if (expr_equiv(left, right) && !expr_is_const(left, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return expr_const(ctx, 1);
            }
            break;

        case EXPR_AND:
            /* x & 0 = 0 */
            if (expr_is_const(right, 0) || expr_is_const(left, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return expr_const(ctx, 0);
            }
            /* x & 0xFFFF = x (for 16-bit) */
            if (expr_is_const(right, 0xFFFF)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            /* x & x = x */
            if (expr_equiv(left, right)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            break;

        case EXPR_OR:
            /* x | 0 = x */
            if (expr_is_const(right, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            if (expr_is_const(left, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return right;
            }
            /* x | x = x */
            if (expr_equiv(left, right)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            break;

        case EXPR_XOR:
            /* x ^ 0 = x */
            if (expr_is_const(right, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            if (expr_is_const(left, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return right;
            }
            /* x ^ x = 0 */
            if (expr_equiv(left, right)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return expr_const(ctx, 0);
            }
            break;

        case EXPR_SHL:
            /* x << 0 = x */
            if (expr_is_const(right, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            /* 0 << n = 0 */
            if (expr_is_const(left, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            break;

        case EXPR_SHR:
            /* x >> 0 = x */
            if (expr_is_const(right, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            /* 0 >> n = 0 */
            if (expr_is_const(left, 0)) {
                ctx->identities_applied++;
                ctx->simplifications++;
                return left;
            }
            break;

        default:
            break;
    }

    expr->is_simplified = true;
    return expr;
}

/*===========================================================================
 * Statistics and Reporting
 *===========================================================================*/

/**
 * Get expression simplification statistics
 */
void expr_simplify_get_stats(const expr_simplify_ctx_t *ctx,
                             size_t *nodes, size_t *simplifications,
                             size_t *identities, size_t *strength_reductions) {
    if (!ctx) {
        if (nodes) *nodes = 0;
        if (simplifications) *simplifications = 0;
        if (identities) *identities = 0;
        if (strength_reductions) *strength_reductions = 0;
        return;
    }

    if (nodes) *nodes = ctx->node_count;
    if (simplifications) *simplifications = ctx->simplifications;
    if (identities) *identities = ctx->identities_applied;
    if (strength_reductions) *strength_reductions = ctx->strength_reductions;
}

/**
 * Get expression type name
 */
const char* expr_type_name(expr_type_t type) {
    switch (type) {
        case EXPR_CONST: return "CONST";
        case EXPR_REG:   return "REG";
        case EXPR_MEM:   return "MEM";
        case EXPR_ADD:   return "ADD";
        case EXPR_SUB:   return "SUB";
        case EXPR_MUL:   return "MUL";
        case EXPR_DIV:   return "DIV";
        case EXPR_AND:   return "AND";
        case EXPR_OR:    return "OR";
        case EXPR_XOR:   return "XOR";
        case EXPR_SHL:   return "SHL";
        case EXPR_SHR:   return "SHR";
        case EXPR_NEG:   return "NEG";
        case EXPR_NOT:   return "NOT";
        default:         return "UNKNOWN";
    }
}

/**
 * Print expression simplification report
 */
void expr_simplify_print(const expr_simplify_ctx_t *ctx, FILE *fp) {
    if (!ctx || !fp) return;

    fprintf(fp, "\n; Expression Simplification Report\n");
    fprintf(fp, "; =================================\n");
    fprintf(fp, "; Total nodes: %zu\n", ctx->node_count);
    fprintf(fp, "; Simplifications: %zu\n", ctx->simplifications);
    fprintf(fp, ";   Identity rules (x+0, x*1, etc.): %zu\n", ctx->identities_applied);
    fprintf(fp, ";   Strength reductions (x*2->x<<1): %zu\n", ctx->strength_reductions);
}

/*===========================================================================
 * Expression Formatting
 *===========================================================================*/

static const char *reg_name(uint8_t reg_id) {
    switch (reg_id) {
        case 0: return "A";
        case 1: return "X";
        case 2: return "Y";
        case 3: return "S";
        default: return "?";
    }
}

static const char *op_str(expr_type_t type) {
    switch (type) {
        case EXPR_ADD: return "+";
        case EXPR_SUB: return "-";
        case EXPR_MUL: return "*";
        case EXPR_AND: return "&";
        case EXPR_OR:  return "|";
        case EXPR_XOR: return "^";
        case EXPR_SHL: return "<<";
        case EXPR_SHR: return ">>";
        default: return "?";
    }
}

/**
 * Format an expression node as a human-readable string.
 * Examples: "A", "$C034", "A+5", "X<<1", "~A"
 */
int expr_format_node(const expr_node_t *node, char *buf, size_t buflen) {
    if (!node || !buf || buflen == 0) return 0;

    int written = 0;

    switch (node->type) {
        case EXPR_CONST:
            if (node->data.const_val <= 0xFF) {
                written = snprintf(buf, buflen, "$%02X", node->data.const_val);
            } else if (node->data.const_val <= 0xFFFF) {
                written = snprintf(buf, buflen, "$%04X", node->data.const_val);
            } else {
                written = snprintf(buf, buflen, "$%06X", node->data.const_val);
            }
            break;

        case EXPR_REG:
            written = snprintf(buf, buflen, "%s", reg_name(node->data.reg_id));
            break;

        case EXPR_MEM:
            if (node->data.mem_addr <= 0xFFFF) {
                written = snprintf(buf, buflen, "[$%04X]", node->data.mem_addr);
            } else {
                written = snprintf(buf, buflen, "[$%06X]", node->data.mem_addr);
            }
            break;

        case EXPR_NEG: {
            char sub[64];
            expr_format_node(node->data.unary, sub, sizeof(sub));
            written = snprintf(buf, buflen, "-%s", sub);
            break;
        }

        case EXPR_NOT: {
            char sub[64];
            expr_format_node(node->data.unary, sub, sizeof(sub));
            written = snprintf(buf, buflen, "~%s", sub);
            break;
        }

        default: {
            /* Binary operation */
            char lbuf[64], rbuf[64];
            expr_format_node(node->data.binary.left, lbuf, sizeof(lbuf));
            expr_format_node(node->data.binary.right, rbuf, sizeof(rbuf));

            /* Use parentheses for nested binary ops on left side */
            bool need_parens = node->data.binary.left &&
                               node->data.binary.left->type > EXPR_MEM;
            if (need_parens) {
                written = snprintf(buf, buflen, "(%s)%s%s", lbuf,
                                   op_str(node->type), rbuf);
            } else {
                written = snprintf(buf, buflen, "%s%s%s", lbuf,
                                   op_str(node->type), rbuf);
            }
            break;
        }
    }

    return (written > 0 && (size_t)written < buflen) ? written : 0;
}
