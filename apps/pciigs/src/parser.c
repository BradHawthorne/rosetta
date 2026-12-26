/**
 * @file parser.c
 * @brief pciigs Recursive Descent Pascal Parser
 *
 * Parses ISO 7185 Standard Pascal with ORCA-compatible extensions into an AST.
 *
 * Grammar outline:
 *   program = PROGRAM ident (file_list)? ; block .
 *   block   = [label_decl] [const_decl] [type_decl] [var_decl]
 *             {proc_or_func_decl} compound_stmt
 *   statement = assign | proc_call | compound | if | while | repeat |
 *               for | case | with | goto | (empty)
 *   expression = simple_expr [relop simple_expr]
 *   simple_expr = [sign] term {addop term}
 *   term = factor {mulop factor}
 *   factor = literal | ident | call | (expr) | NOT factor | set_ctor | @var
 */

#include "pc_internal.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif
#ifdef _MSC_VER
/* MSVC has no strndup. */
static char *pc_strndup_msvc(const char *s, size_t n)
{
    size_t len = 0;
    char *out;
    while (len < n && s[len]) len++;
    out = (char *)malloc(len + 1);
    if (!out) return NULL;
    memcpy(out, s, len);
    out[len] = '\0';
    return out;
}
#define strndup pc_strndup_msvc
#endif

/*===========================================================================
 * Parser State
 *===========================================================================*/

struct pc_parser {
    pc_scanner_t *scanner;
    pc_token_t current;
    int error_count;
    char error_msg[512];
    pc_symtab_t *symtab;
    int expr_depth;             /* Expression nesting depth (stack overflow guard) */
    const char *sym_search_paths[PC_MAX_SYM_SEARCH]; /* All -I dirs (Iteration 2) */
    int sym_search_count;
    const char *source_filename; /* Source file path (for .sym search fallback) */
    bool next_packed;            /* PC-packed: the ARRAY/RECORD being parsed follows PACKED */
};

/* Forward declarations */
static pc_ast_t *parse_block(pc_parser_t *p);
static pc_ast_t *parse_statement(pc_parser_t *p);
static pc_ast_t *parse_expression(pc_parser_t *p);
static pc_ast_t *parse_compound_stmt(pc_parser_t *p);
static pc_type_t *parse_type(pc_parser_t *p);
static void parse_param_list(pc_parser_t *p, pc_type_t *proc_type);
static pc_ast_t *parse_simple_expr(pc_parser_t *p);
static pc_ast_t *parse_term(pc_parser_t *p);
static pc_ast_t *parse_factor(pc_parser_t *p);
static pc_ast_t *parse_designator(pc_parser_t *p);
static pc_ast_t *parse_uses_clause(pc_parser_t *p);

/*===========================================================================
 * Helpers
 *===========================================================================*/

static void next_token(pc_parser_t *p) {
    p->current = pc_scan(p->scanner);
}

static pc_token_type_t peek_type(pc_parser_t *p) {
    return pc_peek(p->scanner).type;
}

static bool check(pc_parser_t *p, pc_token_type_t type) {
    return p->current.type == type;
}

static bool match(pc_parser_t *p, pc_token_type_t type) {
    if (p->current.type == type) {
        next_token(p);
        return true;
    }
    return false;
}

static void error(pc_parser_t *p, const char *msg) {
    if (p->error_count < 20) {
        fprintf(stderr, "%s:%d:%d: error: %s (got %s)\n",
                p->current.file, p->current.line, p->current.col,
                msg, pc_token_name(p->current.type));
    }
    p->error_count++;
}

/* Enter a declaration from the source.  A name the source already declared
 * in this region is refused, as ISO 7185 6.2.2.7 requires and as ORCA/Pascal
 * reports with error 30; the symbol is entered anyway, as ORCA does, so the
 * parse continues.  Builtins, unit imports and forward placeholders are not
 * source declarations and may be redefined (ledger PC-22). */
static pc_symbol_t *declare(pc_parser_t *p, const char *name,
                            pc_sym_kind_t kind, pc_type_t *type) {
    pc_symbol_t *prior = name ? pc_symtab_lookup_local(p->symtab, name) : NULL;
    if (prior && prior->is_source_decl) {
        char msg[192];
        snprintf(msg, sizeof(msg), "identifier declared twice: '%s'", name);
        error(p, msg);
    }
    pc_symbol_t *sym = pc_symtab_add(p->symtab, name, kind, type);
    if (sym) sym->is_source_decl = true;
    return sym;
}

static bool expect(pc_parser_t *p, pc_token_type_t type) {
    if (p->current.type == type) {
        next_token(p);
        return true;
    }
    char buf[128];
    snprintf(buf, sizeof(buf), "expected %s", pc_token_name(type));
    error(p, buf);
    return false;
}

static char *save_name(pc_parser_t *p) {
    return pc_token_text(&p->current);
}

/* Case-insensitive comparison of the current token's raw text against
   a literal keyword.  Used for APW/MPW keyword-like identifiers that
   the scanner doesn't give a dedicated token for (UNIV, EXTERNAL,
   INLINE-after-decl), so we avoid allocating a heap copy on hot paths. */
static bool current_text_is(pc_parser_t *p, const char *kw) {
    if (!p->current.start) return false;
    size_t len = strlen(kw);
    if ((size_t)p->current.length != len) return false;
    for (size_t i = 0; i < len; i++) {
        char a = p->current.start[i];
        char b = kw[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

/* Consume trailing proc/func declaration modifiers that Apple's APW
   Pascal uses after the declaration's first semicolon:

     PROCEDURE Foo; INLINE $xx, $yy, '_toolErr';  — tool-call binding
     PROCEDURE Foo; C;                             — C calling convention
     PROCEDURE Foo; PASCAL;                        — Pascal calling convention
     PROCEDURE Foo; EXTERNAL;                      — external linkage
     PROCEDURE Foo; FORWARD;                       — forward declaration

   Each modifier is a single token (or INLINE + list) followed by its
   own trailing ';'.  Multiple modifiers may chain (rare). */
/* Consume trailing proc/func modifiers AND mark the owning symbol.
   Passing a non-NULL sym lets this function record the binding (tool,
   prodos, extern, inline) so downstream sema validation knows the
   interface decl has an external implementation. */
/* Ledger PC-tool-num.  `TOOL ($func, $toolset)` (or `TOOL func, toolset`),
   the TOOL token already consumed, through its ';'.  The Tool Locator reads
   the toolset from X's low byte and the function from its high byte: Apple's
   FindFile calls OpenResourceFile ($0A of toolset $1E) with LDX #$0A1E, and
   data/sigdb.tsv records callnum 0x0A1E.  pciigs stored (toolset << 8) | func,
   so every tool call it compiled had the two bytes swapped. */
static int parse_tool_operands(pc_parser_t *p) {
    bool has_paren = match(p, PC_TOK_LPAREN);
    int func_num = 0, toolset_num = 0;
    if (check(p, PC_TOK_INT_LIT)) {
        func_num = (int)p->current.val.int_val;
        next_token(p);
    } else {
        error(p, "TOOL expects the function number, then the tool set number");
    }
    expect(p, PC_TOK_COMMA);
    if (check(p, PC_TOK_INT_LIT)) {
        toolset_num = (int)p->current.val.int_val;
        next_token(p);
    } else {
        error(p, "TOOL expects the tool set number after the function number");
    }
    if (has_paren) expect(p, PC_TOK_RPAREN);
    expect(p, PC_TOK_SEMICOLON);
    return ((func_num & 0xFF) << 8) | (toolset_num & 0xFF);
}

/* `PRODOS ($num)` / `PRODOS num`, the PRODOS token consumed, through its ';'. */
static int parse_prodos_operand(pc_parser_t *p) {
    bool has_paren = match(p, PC_TOK_LPAREN);
    int call_num = 0;
    if (check(p, PC_TOK_INT_LIT)) {
        call_num = (int)p->current.val.int_val;
        next_token(p);
    } else {
        error(p, "PRODOS expects the GS/OS call number");
    }
    if (has_paren) expect(p, PC_TOK_RPAREN);
    expect(p, PC_TOK_SEMICOLON);
    return call_num;
}

/* Ledger PC-inline.  MPW IIGS Pascal `INLINE op, op, ...;` (INLINE already
   consumed): each `$` constant is as many little-endian bytes as its hex
   digits say (`$020AA2` = A2 0A 02; `$0000A9` = A9 00 00: leading zeros
   count), and a quoted name is its 3-byte address (`$8F,'_toolErr'` = STA
   >_toolErr).  Returns the bytes as asm text for cg_emit_asm, or NULL after
   an error.  The list was skipped and the routine made external: every use
   was `JSL name` against a symbol nothing defines. */
static char *parse_inline_operands(pc_parser_t *p) {
    size_t cap = 256, len = 0;
    char *out = malloc(cap);
    if (!out) return NULL;
    out[0] = '\0';
    bool ok = true;
    for (;;) {
        char line[300];
        line[0] = '\0';
        if (check(p, PC_TOK_INT_LIT) && p->current.length > 1 && p->current.start[0] == '$') {
            int digits = p->current.length - 1;
            uint64_t v = (uint64_t)p->current.val.int_val;
            int nbytes = (digits + 1) / 2;
            if (nbytes > 4) {
                error(p, "an INLINE constant is at most 4 bytes (8 hex digits)");
                ok = false;
            }
            size_t at = 0;
            for (int i = 0; ok && i < nbytes; i++)
                at += (size_t)snprintf(line + at, sizeof(line) - at, "        dcb $%02X\n",
                                       (unsigned)((v >> (8 * i)) & 0xFF));
            next_token(p);
        } else if (check(p, PC_TOK_STRING_LIT) || check(p, PC_TOK_CHAR_LIT)) {
            const char *s = p->current.val.str.data;
            int n = p->current.val.str.length;
            if (check(p, PC_TOK_CHAR_LIT) || !s || n <= 0 || n > 200) {
                error(p, "an INLINE name operand must be a quoted symbol name");
                ok = false;
            } else {
                snprintf(line, sizeof(line), "        DC I3'%.*s'\n", n, s);
            }
            /* The quoted name's text is a scan_string copy used only here. */
            if (check(p, PC_TOK_STRING_LIT)) free((void *)s);
            next_token(p);
        } else {
            error(p, "an INLINE operand is a $ constant or a quoted symbol name");
            ok = false;
            while (!check(p, PC_TOK_SEMICOLON) && !check(p, PC_TOK_EOF)) next_token(p);
        }
        size_t add = strlen(line);
        if (len + add + 1 > cap) {
            while (len + add + 1 > cap) cap *= 2;
            char *grown = realloc(out, cap);
            if (!grown) { free(out); return NULL; }
            out = grown;
        }
        memcpy(out + len, line, add + 1);
        len += add;
        if (!ok || !match(p, PC_TOK_COMMA)) break;
    }
    if (!ok) {
        while (!check(p, PC_TOK_SEMICOLON) && !check(p, PC_TOK_EOF)) next_token(p);
    }
    match(p, PC_TOK_SEMICOLON);
    if (!ok) { free(out); return NULL; }
    return out;
}

static void try_skip_decl_modifiers(pc_parser_t *p, pc_symbol_t *sym) {
    for (;;) {
        if (check(p, PC_TOK_INLINE)) {
            next_token(p);
            char *code = parse_inline_operands(p);   /* PC-inline */
            if (sym) {
                sym->inline_asm = code;
                sym->is_extern = false;
                sym->is_defined = true;
            } else {
                free(code);
            }
            continue;
        }
        /* TOOL func, toolset; / TOOL ($func, $toolset);  Ledger PC-tool-num:
           a unit's interface (this path) recorded no number, so its calls
           were LDX #$0000. */
        if (check(p, PC_TOK_TOOL)) {
            next_token(p);
            int num = parse_tool_operands(p);
            if (sym) {
                sym->is_tool = true;
                sym->tool_num = num;
            }
            continue;
        }
        /* PRODOS num; / PRODOS ($num); */
        if (check(p, PC_TOK_PRODOS)) {
            next_token(p);
            int num = parse_prodos_operand(p);
            if (sym) {
                sym->is_prodos = true;
                sym->prodos_num = num;
            }
            continue;
        }
        if (check(p, PC_TOK_EXTERN)) {
            next_token(p);
            match(p, PC_TOK_SEMICOLON);
            if (sym) sym->is_extern = true;
            continue;
        }
        if (check(p, PC_TOK_FORWARD)) {
            next_token(p);
            match(p, PC_TOK_SEMICOLON);
            if (sym) sym->is_forward = true;
            continue;
        }
        if (check(p, PC_TOK_IDENT) &&
            (current_text_is(p, "C") ||
             current_text_is(p, "PASCAL") ||
             current_text_is(p, "EXTENDED"))) {
            next_token(p);
            match(p, PC_TOK_SEMICOLON);
            continue;  /* pure calling-convention tag — no symbol flag */
        }
        if (check(p, PC_TOK_IDENT) &&
            (current_text_is(p, "EXTERNAL") ||
             current_text_is(p, "FORWARD"))) {
            bool is_fwd = current_text_is(p, "FORWARD");
            next_token(p);
            match(p, PC_TOK_SEMICOLON);
            if (sym) {
                if (is_fwd) sym->is_forward = true;
                else sym->is_extern = true;
            }
            continue;
        }
        break;
    }
}

/*===========================================================================
 * AST Node Allocation
 *===========================================================================*/

pc_ast_t *pc_ast_alloc(pc_ast_kind_t kind) {
    pc_ast_t *n = calloc(1, sizeof(pc_ast_t));
    if (!n) {
        /* Callers immediately do n->kind = x / n->left = y without a
           NULL check — converting silent NULL-deref on OOM into a loud
           fatal exit keeps diagnostics honest (Iteration 1). */
        fprintf(stderr, "pciigs: fatal: out of memory allocating AST node\n");
        exit(2);
    }
    n->kind = kind;
    return n;
}

void pc_ast_free(pc_ast_t *node) {
    if (!node) return;
    pc_ast_free(node->left);
    pc_ast_free(node->right);
    pc_ast_free(node->cond);
    pc_ast_free(node->body);
    pc_ast_free(node->else_part);
    pc_ast_free(node->fmt_width);
    pc_ast_free(node->fmt_prec);
    pc_ast_free(node->init);
    pc_ast_free(node->limit);
    pc_ast_free(node->impl_block);
    pc_ast_free(node->next);
    for (int i = 0; i < node->child_count; i++)
        pc_ast_free(node->children[i]);
    free(node->children);
    /* CI sanitizers (LeakSanitizer, 2026-11-23): every node->name the parser
     * stores is a heap copy (save_name/pc_token_text, strdup, or malloc) that
     * the symbol table only borrows, and nothing freed it.  The two places
     * that used to break that rule -- the literal "otherwise" and the unit
     * init name shared by two nodes -- now store their own copies. */
    free((char *)node->name);
    /* String/char literal text is a malloc'd copy made by the scanner
     * (scan_string) and kept in the node (or a CONST declaration). */
    if (node->kind == PC_AST_STRING_LIT ||
        (node->kind == PC_AST_CONST_DECL && node->type &&
         node->type->kind == PC_TYPE_STRING))
        free((char *)node->val.str_val);
    free(node);
}

static void add_child(pc_ast_t *parent, pc_ast_t *child) {
    pc_ast_t **tmp = realloc(parent->children,
                              sizeof(pc_ast_t*) * (parent->child_count + 1));
    if (!tmp) return;
    parent->children = tmp;
    parent->children[parent->child_count++] = child;
}

/*===========================================================================
 * Constant Value Parsing (for bounds, const decls)
 *===========================================================================*/

/* Parse a compile-time constant value: integer literal, char literal,
 * negated literal, constant identifier, or simple constant expression.
 * Returns the value and sets *host to the base type (integer or char). */
static int32_t parse_const_value(pc_parser_t *p, pc_type_t **host) {
    *host = pc_type_integer();

    /* Negative literal */
    if (check(p, PC_TOK_MINUS)) {
        next_token(p);
        if (check(p, PC_TOK_INT_LIT)) {
            int32_t val = -(int32_t)p->current.val.int_val;
            next_token(p);
            return val;
        }
        /* Negative const ident */
        if (check(p, PC_TOK_IDENT)) {
            char *name = save_name(p);
            next_token(p);
            pc_symbol_t *sym = pc_symtab_lookup(p->symtab, name);
            free(name);
            if (sym && (sym->kind == PC_SYM_CONSTANT || sym->kind == PC_SYM_ENUM_CONST))
                return -(int32_t)sym->const_value;
        }
        error(p, "expected constant after '-'");
        return 0;
    }

    /* Positive literal */
    if (check(p, PC_TOK_PLUS)) {
        next_token(p);
    }

    if (check(p, PC_TOK_INT_LIT)) {
        int32_t val = (int32_t)p->current.val.int_val;
        next_token(p);
        return val;
    }

    if (check(p, PC_TOK_CHAR_LIT)) {
        int32_t val = (int32_t)p->current.val.char_val;
        *host = pc_type_char();
        next_token(p);
        return val;
    }

    /* Boolean literals as ordinal constants — ISO 7185 + Apple Pascal idiom
       like `ARRAY[FALSE..TRUE] OF T` (a 2-element boolean-indexed array). */
    if (check(p, PC_TOK_FALSE)) {
        *host = pc_type_boolean();
        next_token(p);
        return 0;
    }
    if (check(p, PC_TOK_TRUE)) {
        *host = pc_type_boolean();
        next_token(p);
        return 1;
    }

    /* Constant identifier, enum constant, or type-name-as-index.
       "array [char] of T" etc. resolve char/boolean via the symtab
       (they're builtin type-symbols, not scanner keywords). */
    if (check(p, PC_TOK_IDENT)) {
        char *name = save_name(p);
        next_token(p);
        pc_symbol_t *sym = pc_symtab_lookup(p->symtab, name);
        free(name);
        if (sym) {
            if (sym->kind == PC_SYM_CONSTANT || sym->kind == PC_SYM_ENUM_CONST) {
                if (sym->type) *host = sym->type;
                return (int32_t)sym->const_value;
            }
            if (sym->kind == PC_SYM_TYPE && sym->type) {
                /* Type name as array index: enum → 0..enum_count-1;
                   char → 0..255; boolean → 0..1.  Returns sentinel -1
                   so the caller synthesizes the full ordinal range. */
                *host = sym->type;
                return -1;
            }
        }
        return 0;
    }

    error(p, "expected constant value");
    return 0;
}

/*===========================================================================
 * Type Parsing
 *===========================================================================*/

static pc_type_t *parse_type(pc_parser_t *p) {
    /* Procedural type:
     *   PROCEDURE [ ( params ) ]
     *   FUNCTION  [ ( params ) ] : rettype
     * Used in TYPE aliases (`type IntFun = function(a,b: integer): integer`)
     * and in VAR slots / param positions where a typedef'd proc type is
     * referenced.  Produces a PC_TYPE_PROCEDURE node identical to the one
     * built by parse_param_list's inline procedural-param branch — the
     * downstream ABI machinery (4-byte address arg, indirect call via
     * ~CALLIND) is shared. */
    if (check(p, PC_TOK_PROCEDURE) || check(p, PC_TOK_FUNCTION)) {
        bool pt_is_func = check(p, PC_TOK_FUNCTION);
        next_token(p);
        pc_type_t *pt = pc_type_proc(
            pt_is_func ? pc_type_integer() : NULL);
        if (check(p, PC_TOK_LPAREN)) {
            /* Push a temp scope so inner formal-param names don't leak
             * into the enclosing scope (only the type signature matters
             * for the ABI; the inner names are positional). */
            pc_symtab_push_scope(p->symtab);
            parse_param_list(p, pt);
            pc_symtab_pop_scope(p->symtab);
        }
        if (pt_is_func) {
            expect(p, PC_TOK_COLON);
            pt->return_type = parse_type(p);
        }
        return pt;
    }

    /* Simple types: identifier, INTEGER, CHAR, BOOLEAN, REAL, STRING */
    if (check(p, PC_TOK_IDENT)) {
        char *name = save_name(p);
        char saved[64];
        snprintf(saved, sizeof saved, "%s", name ? name : "?");
        next_token(p);
        /* Look up type name */
        pc_symbol_t *sym = pc_symtab_lookup(p->symtab, name);
        free(name);
        if (sym && sym->kind == PC_SYM_TYPE) {
            /* Ledger PC-forward-use.  Only `^T` may name a T declared later in the TYPE
             * section.  A T that is still the placeholder `^T` registered (VOID, size 0,
             * tagged with its own name) is used before its declaration: the field got size
             * 0.  The generated Types.p declared PointPtr = ^Point, then Rect with
             * topLeft/botRight: Point, then Point -- both fields landed at offset 0. */
            pc_type_t *ft = sym->type;
            if (ft && ft->kind == PC_TYPE_VOID && ft->size == 0 && ft->tag &&
                strcasecmp(ft->tag, saved) == 0) {
                char msg[256];   /* EXT-07 */
                snprintf(msg, sizeof msg, "type '%s' is used before its declaration"
                         " (only ^%s may refer ahead)", saved, saved);
                error(p, msg);
            }
            return sym->type;
        }
        /* Ledger PC-18.  An identifier in type position that is not a type
         * name used to become INTEGER, silently.  A misspelt type, a type
         * declared after its use, or -- as a Pascal program can easily do,
         * the language being case-insensitive -- a VARIABLE that shadows a
         * type of the same name, all produced a two-byte integer where the
         * source asked for something else.  `function mk : Rec` then returned
         * an integer, the caller took the word-sized return path, and a
         * six-byte record arrived as two bytes of address with no diagnostic.
         *
         * Forward references inside a TYPE block do not come here: they are
         * registered as a VOID placeholder by the branch above and resolved by
         * mutation, so this really is the unknown-name case. */
        {
            char msg[160];
            snprintf(msg, sizeof msg,
                     "'%s' is not a type name%s", saved,
                     sym ? " (a variable or routine of that name is in scope;"
                           " Pascal identifiers are case-insensitive)" : "");
            error(p, msg);
        }
        return pc_type_integer(); /* recovery: keep parsing */
    }

    /* Built-in type keywords */
    if (match(p, PC_TOK_STRING)) {
        int max_len = 255;
        if (match(p, PC_TOK_LBRACKET)) {
            if (check(p, PC_TOK_INT_LIT)) {
                max_len = (int)p->current.val.int_val;
                next_token(p);
            } else if (check(p, PC_TOK_IDENT)) {
                /* Const-identifier in length position (APW convention):
                   "sig : STRING[SigDigLen]" where SigDigLen is a
                   previously-declared CONST.  Resolve via the symtab;
                   unknown idents fall back to the default 255 so a
                   downstream missing-symbol error still fires. */
                char *nm = save_name(p);
                pc_symbol_t *s = pc_symtab_lookup(p->symtab, nm);
                free(nm);
                if (s && s->kind == PC_SYM_CONSTANT) {
                    max_len = (int)s->const_value;
                }
                next_token(p);
            }
            expect(p, PC_TOK_RBRACKET);
        }
        return pc_type_string(max_len);
    }

    /* ORCA-compatible extended numeric types */
    if (match(p, PC_TOK_DOUBLE))   return pc_type_double();
    if (match(p, PC_TOK_EXTENDED)) return pc_type_extended();
    if (match(p, PC_TOK_COMP))     return pc_type_comp();

    /* ^type (pointer) */
    if (match(p, PC_TOK_CARET)) {
        /* Phase 10 — cross-decl forward type ref.  If we see `^IDENT`
         * where IDENT isn't yet a known TYPE, allocate a VOID placeholder
         * and register it in the current scope.  parse_type_decl's
         * lookup_local check (parser.c:924) will find this placeholder
         * when it later sees `IDENT = ...` and mutate it in place — so
         * the pointer we return here ends up pointing at the resolved
         * type without needing relinking.
         *
         * Safety rules learned from the prior CDEVMgr.pii regression:
         *   - Only allocate placeholder in the CURRENT scope (use
         *     pc_symtab_lookup_local), never inject into enclosing
         *     program/unit scopes where it could collide with imported
         *     types whose .sym file hasn't been read yet.
         *   - If the name is ALREADY in the current scope (TYPE, VAR,
         *     or anything else), don't shadow it — fall through to
         *     normal parse_type recursion which uses the existing
         *     integer fallback.
         *   - The prior failure (stack overflow on CDEVMgr.pii) came
         *     from placeholder leakage across units; Phase 3's fix to
         *     pull TYPE entries from .sym files (parser.c:2282-2360)
         *     means unit-imported types are now registered eagerly
         *     and the global lookup at TYPE resolution finds them. */
        if (check(p, PC_TOK_IDENT)) {
            char *name = save_name(p);
            /* Check if IDENT is already a known TYPE anywhere — if so,
             * use it directly (current behavior).  Don't allocate a
             * placeholder. */
            pc_symbol_t *sym = pc_symtab_lookup(p->symtab, name);
            if (sym && sym->kind == PC_SYM_TYPE) {
                next_token(p);
                free(name);
                return pc_type_pointer(sym->type);
            }
            /* IDENT not a known TYPE.  Check local scope to avoid
             * shadowing a non-TYPE local (rare but defensive). */
            pc_symbol_t *local = pc_symtab_lookup_local(p->symtab, name);
            if (local) {
                /* Local conflict — fall back to default integer pointer
                 * to avoid shadowing.  Consumes IDENT to advance parser. */
                next_token(p);
                free(name);
                return pc_type_pointer(pc_type_integer());
            }
            /* Free path: allocate VOID placeholder and register in
             * current LOCAL scope.  Subsequent TYPE-decl loop iteration
             * for the same name will reuse this placeholder via the
             * existing prior-lookup branch at parse_type_decl:924. */
            next_token(p);
            pc_type_t *placeholder = pc_type_alloc();
            if (placeholder) {
                placeholder->kind = PC_TYPE_VOID;
                placeholder->tag = name;  /* placeholder owns the name */
                pc_symtab_add(p->symtab, name, PC_SYM_TYPE, placeholder);
                return pc_type_pointer(placeholder);
            }
            free(name);
            return pc_type_pointer(pc_type_integer());
        }
        /* ^complex-type (^^Node, ^array of int, etc.) — recurse */
        pc_type_t *base = parse_type(p);
        return pc_type_pointer(base);
    }

    /* ARRAY[index] OF type */
    if (match(p, PC_TOK_ARRAY)) {
        bool packed = p->next_packed;   /* PC-packed: this array's elements only */
        p->next_packed = false;
        expect(p, PC_TOK_LBRACKET);
        /* Parse first dimension index type (subrange, enum type,
           or a type keyword like CHAR / BOOLEAN used as a full-range
           index). */
        pc_type_t *host = NULL;
        int32_t lo = parse_const_value(p, &host);
        int32_t hi = lo;
        if (lo == -1 && host) {
            if (host->kind == PC_TYPE_ENUM) {
                lo = 0;
                hi = host->enum_count > 0 ? host->enum_count - 1 : 0;
            } else if (host->kind == PC_TYPE_CHAR) {
                lo = 0;
                hi = 255;
            } else if (host->kind == PC_TYPE_BOOLEAN) {
                lo = 0;
                hi = 1;
            } else if (host->kind == PC_TYPE_SUBRANGE) {
                /* User-defined subrange type used as an index, e.g.
                   `TYPE TBLOCKRG = 0..511; ... ARRAY[TBLOCKRG] OF CHAR`.
                   Inherit the bounds from the named subrange.  Common
                   in vintage UCSD Pascal and ISO 7185. */
                lo = host->low_bound;
                hi = host->high_bound;
            } else {
                /* Unknown sentinel host; fall through to subrange. */
                expect(p, PC_TOK_DOTDOT);
                hi = parse_const_value(p, &host);
            }
        } else {
            expect(p, PC_TOK_DOTDOT);
            hi = parse_const_value(p, &host);
        }
        pc_type_t *idx = pc_type_subrange(host, lo, hi);
        pc_type_t *result = NULL;

        /* Multi-dimensional: array[a..b, c..d] shorthand */
        if (match(p, PC_TOK_COMMA)) {
            pc_type_t *host2 = NULL;
            int32_t lo2 = parse_const_value(p, &host2);
            int32_t hi2 = lo2;
            if (lo2 == -1 && host2) {
                if (host2->kind == PC_TYPE_ENUM) {
                    lo2 = 0;
                    hi2 = host2->enum_count > 0 ? host2->enum_count - 1 : 0;
                } else if (host2->kind == PC_TYPE_CHAR) {
                    lo2 = 0; hi2 = 255;
                } else if (host2->kind == PC_TYPE_BOOLEAN) {
                    lo2 = 0; hi2 = 1;
                } else if (host2->kind == PC_TYPE_SUBRANGE) {
                    lo2 = host2->low_bound;
                    hi2 = host2->high_bound;
                } else {
                    expect(p, PC_TOK_DOTDOT);
                    hi2 = parse_const_value(p, &host2);
                }
            } else {
                expect(p, PC_TOK_DOTDOT);
                hi2 = parse_const_value(p, &host2);
            }
            expect(p, PC_TOK_RBRACKET);
            expect(p, PC_TOK_OF);
            pc_type_t *elem = parse_type(p);
            if (packed) elem = pc_type_packed(elem);
            pc_type_t *idx2 = pc_type_subrange(host2, lo2, hi2);
            pc_type_t *inner = pc_type_array(idx2, elem);
            result = pc_type_array(idx, inner);
        } else {
            expect(p, PC_TOK_RBRACKET);
            expect(p, PC_TOK_OF);
            pc_type_t *elem = parse_type(p);
            if (packed) elem = pc_type_packed(elem);
            result = pc_type_array(idx, elem);
        }
        return result;
    }

    /* PACKED ARRAY */
    if (match(p, PC_TOK_PACKED)) {
        /* Ledger PC-packed.  PACKED was recorded only AFTER the structure was laid out, so
         * it changed nothing: `packed record a, b: Byte end` was 4 bytes.  The flag is now
         * set first; the ARRAY / RECORD branch consumes it (for its own elements or fields
         * only) and lays a byte-range subrange out in one byte (types.c pc_type_packed). */
        if (check(p, PC_TOK_ARRAY) || check(p, PC_TOK_RECORD)) {
            p->next_packed = true;
            pc_type_t *t = parse_type(p);
            p->next_packed = false;
            if (t) t->is_packed = true;
            return t;
        }
        error(p, "expected ARRAY or RECORD after PACKED");
        return pc_type_integer();
    }

    /* RECORD ... END (with optional variant section) */
    if (match(p, PC_TOK_RECORD)) {
        pc_type_t *rec = pc_type_record(NULL);
        if (rec) rec->is_packed = p->next_packed;   /* PC-packed: before any field */
        p->next_packed = false;
        while (!check(p, PC_TOK_END) && !check(p, PC_TOK_EOF)) {
            /* Variant part: CASE [tag_ident :] tag_type OF
                                const-list: (field-list);
                                ... END is the enclosing RECORD's END */
            if (match(p, PC_TOK_CASE)) {
                /* Optional "tag : type" form.  If we see IDENT followed
                   by COLON, consume the tag name; otherwise the IDENT
                   is itself the tag type. */
                if (check(p, PC_TOK_IDENT) && peek_type(p) == PC_TOK_COLON) {
                    next_token(p);  /* consume tag ident */
                    next_token(p);  /* consume ':' */
                }
                /* Tag type — identifier (INTEGER, Boolean, etc.) */
                if (check(p, PC_TOK_IDENT)) {
                    next_token(p);
                }
                expect(p, PC_TOK_OF);
                /* Phase 5 — variant overlay: ISO 7185 variant records
                 * lay all arms at the SAME starting offset (the common
                 * portion's size), with the record's total size being
                 * the MAX over all arms.  Previously each arm's fields
                 * were appended via pc_type_add_field which unconditionally
                 * bumps rec->size, so arms stacked sequentially and a
                 * `case op of 1:(a:integer); 2:(b:integer) end` allocated
                 * 4 bytes (a@offset 0, b@offset 2) instead of overlaying
                 * at offset 0 (size 2).  Fix: save the baseline size at
                 * variant entry, reset rec->size before each arm so
                 * pc_type_add_field starts each arm at the baseline,
                 * track max size across arms, restore as max at exit. */
                int variant_base_size = rec->size;
                int variant_max_size  = variant_base_size;
                while (!check(p, PC_TOK_END) && !check(p, PC_TOK_EOF)) {
                    /* Skip constant list up to ':' */
                    while (!check(p, PC_TOK_COLON) && !check(p, PC_TOK_END) &&
                           !check(p, PC_TOK_EOF)) {
                        next_token(p);
                    }
                    if (!match(p, PC_TOK_COLON)) break;
                    if (!match(p, PC_TOK_LPAREN)) break;
                    /* Phase 5 — variant overlay: reset rec->size so this
                     * arm's fields start at the variant baseline.  After
                     * the arm closes (RPAREN below), update max. */
                    rec->size = variant_base_size;
                    /* Parse field list inside (...) — may include nested
                       CASE for a variant-in-a-variant (InitIntfPDOS's
                       P16ParamBlk: outer variant by operation, each
                       variant then nests its own variant). */
                    int nested_case_depth = 0;
                    /* Overlay discipline for a nested CASE (variant-in-variant):
                     * its sibling arms must share a base offset, just like the
                     * outer arms do.  Set on entering the first nested CASE. */
                    int nested_base_size = rec->size;
                    int nested_max_size = rec->size;
                    while (!check(p, PC_TOK_RPAREN) && !check(p, PC_TOK_EOF)) {
                        if (match(p, PC_TOK_CASE)) {
                            /* Nested CASE: skip optional tag : type, consume
                               tag type identifier, OF. */
                            if (check(p, PC_TOK_IDENT) && peek_type(p) == PC_TOK_COLON) {
                                next_token(p);
                                next_token(p);
                            }
                            if (check(p, PC_TOK_IDENT)) next_token(p);
                            match(p, PC_TOK_OF);
                            if (nested_case_depth == 0) {
                                /* Nested fields overlay starting at the current
                                 * offset (after any fixed fields in this arm). */
                                nested_base_size = rec->size;
                                nested_max_size = rec->size;
                            }
                            nested_case_depth++;
                            continue;
                        }
                        /* Nested-CASE constant label: "0:" or "identConst:"
                           — when depth > 0, consume constant list up to ':'
                           then a ( field-list ).  Constants can be INT_LIT,
                           comma-separated, or identifiers. */
                        if (nested_case_depth > 0 &&
                            (check(p, PC_TOK_INT_LIT) ||
                             (check(p, PC_TOK_IDENT) && peek_type(p) == PC_TOK_COLON) ||
                             (check(p, PC_TOK_IDENT) && peek_type(p) == PC_TOK_COMMA))) {
                            /* Skip constant list up to ':' */
                            while (!check(p, PC_TOK_COLON) &&
                                   !check(p, PC_TOK_RPAREN) &&
                                   !check(p, PC_TOK_EOF)) {
                                next_token(p);
                            }
                            if (!match(p, PC_TOK_COLON)) break;
                            /* Each nested arm overlays the others — reset to the
                             * nested baseline so its fields start there. */
                            rec->size = nested_base_size;
                            if (match(p, PC_TOK_LPAREN)) {
                                /* Parse nested-variant field list */
                                while (!check(p, PC_TOK_RPAREN) &&
                                       !check(p, PC_TOK_EOF)) {
                                    if (check(p, PC_TOK_IDENT)) {
                                        const char *nv[256];
                                        int nc = 0;
                                        nv[nc++] = save_name(p);
                                        next_token(p);
                                        while (match(p, PC_TOK_COMMA)) {
                                            if (!check(p, PC_TOK_IDENT)) break;
                                            if (nc >= 256) {
                                                error(p, "too many names in nested "
                                                         "variant field list (limit 256)");
                                                next_token(p);
                                                continue;
                                            }
                                            nv[nc++] = save_name(p);
                                            next_token(p);
                                        }
                                        if (check(p, PC_TOK_COLON)) {
                                            next_token(p);
                                            pc_type_t *nt = parse_type(p);
                                            for (int i = 0; i < nc; i++) {
                                                pc_type_add_field(rec, nv[i], nt);
                                            }
                                        }
                                    } else {
                                        next_token(p);
                                    }
                                    if (!match(p, PC_TOK_SEMICOLON)) break;
                                }
                                match(p, PC_TOK_RPAREN);
                            }
                            /* This nested arm is done — track the overlay max
                             * and leave rec->size at it so the enclosing arm's
                             * size accounts for the largest nested arm. */
                            if (rec->size > nested_max_size)
                                nested_max_size = rec->size;
                            rec->size = nested_max_size;
                            if (!match(p, PC_TOK_SEMICOLON)) break;
                            continue;
                        }
                        if (check(p, PC_TOK_IDENT)) {
                            const char *vf_names[256];
                            int vf_count = 0;
                            vf_names[vf_count++] = save_name(p);
                            next_token(p);
                            while (match(p, PC_TOK_COMMA)) {
                                if (!check(p, PC_TOK_IDENT)) break;
                                if (vf_count >= 256) {
                                    error(p, "too many names in variant field list (limit 256)");
                                    next_token(p);
                                    continue;
                                }
                                vf_names[vf_count++] = save_name(p);
                                next_token(p);
                            }
                            if (check(p, PC_TOK_COLON)) {
                                next_token(p);
                                pc_type_t *vft = parse_type(p);
                                for (int i = 0; i < vf_count; i++) {
                                    pc_type_add_field(rec, vf_names[i], vft);
                                }
                            }
                        } else {
                            /* Unknown token; advance so we don't spin. */
                            next_token(p);
                        }
                        if (!match(p, PC_TOK_SEMICOLON)) break;
                    }
                    match(p, PC_TOK_RPAREN);
                    /* Phase 5 — variant overlay: this arm's accumulated
                     * size is now in rec->size; track the max across
                     * all arms. */
                    if (rec->size > variant_max_size)
                        variant_max_size = rec->size;
                    /* Optional trailing ';' between variant cases */
                    if (!match(p, PC_TOK_SEMICOLON)) break;
                }
                /* Phase 5 — variant overlay: total record size = baseline
                 * (common portion) + largest arm. */
                rec->size = variant_max_size;
                /* Variant consumed; fall through to the RECORD's END */
                break;
            }
            if (check(p, PC_TOK_IDENT)) {
                /* field_name {, field_name} : type */
                const char *field_names[256];
                int name_count = 0;
                field_names[name_count++] = save_name(p);
                next_token(p);
                while (match(p, PC_TOK_COMMA)) {
                    if (!check(p, PC_TOK_IDENT)) break;
                    if (name_count >= 256) {
                        error(p, "too many names in record field group (limit 256)");
                        next_token(p);
                        continue;
                    }
                    field_names[name_count++] = save_name(p);
                    next_token(p);
                }
                expect(p, PC_TOK_COLON);
                pc_type_t *ft = parse_type(p);
                for (int i = 0; i < name_count; i++)
                    pc_type_add_field(rec, field_names[i], ft);
            }
            if (!match(p, PC_TOK_SEMICOLON))
                break;
        }
        expect(p, PC_TOK_END);
        return rec;
    }

    /* SET OF ordinal_type */
    if (match(p, PC_TOK_SET)) {
        expect(p, PC_TOK_OF);
        pc_type_t *base = parse_type(p);
        return pc_type_set(base);
    }

    /* FILE [OF type] — bare FILE is an untyped file variable
       (APW "PASCALFILE = FILE;"), handled as a file-of-char. */
    if (match(p, PC_TOK_FILE)) {
        if (match(p, PC_TOK_OF)) {
            pc_type_t *comp = parse_type(p);
            return pc_type_file(comp);
        }
        return pc_type_file(pc_type_char());
    }

    /* Subrange: lo..hi (starting with integer, char, negative, or '+') */
    if (check(p, PC_TOK_INT_LIT) || check(p, PC_TOK_CHAR_LIT) ||
        check(p, PC_TOK_MINUS) || check(p, PC_TOK_PLUS)) {
        pc_type_t *host = NULL;
        int32_t lo = parse_const_value(p, &host);
        if (match(p, PC_TOK_DOTDOT)) {
            pc_type_t *host2 = NULL;
            int32_t hi = parse_const_value(p, &host2);
            return pc_type_subrange(host, lo, hi);
        }
        /* Just an integer type used as subrange low? Unusual, fallback */
        return pc_type_integer();
    }

    /* Enum: (name1, name2, ...) */
    if (match(p, PC_TOK_LPAREN)) {
        pc_type_t *en = pc_type_enum(NULL);
        int val = 0;
        while (check(p, PC_TOK_IDENT)) {
            char *name = save_name(p);
            next_token(p);
            /* Register as enum constant in symbol table */
            pc_symbol_t *sym = declare(p, name,
                                              PC_SYM_ENUM_CONST, en);
            if (sym) sym->const_value = val++;
            /* The symbol table keeps its own copy; nothing else refers to
             * this one (LeakSanitizer: enum constant names leaked). */
            free(name);
            if (en->enum_count >= PC_MAX_MEMBERS) {
                error(p, "enum has too many members (limit PC_MAX_MEMBERS)");
                break;
            }
            en->enum_count++;
            if (!match(p, PC_TOK_COMMA)) break;
        }
        expect(p, PC_TOK_RPAREN);
        return en;
    }

    error(p, "expected type");
    return pc_type_integer(); /* Fallback */
}

/*===========================================================================
 * Declaration Parsing
 *===========================================================================*/

static void parse_label_decl(pc_parser_t *p, pc_ast_t *block) {
    /* LABEL n1, n2, ... ; */
    (void)block;
    if (!match(p, PC_TOK_LABEL)) return;
    while (check(p, PC_TOK_INT_LIT)) {
        int label_num = (int)p->current.val.int_val;
        next_token(p);
        char lbl[32];
        snprintf(lbl, sizeof(lbl), "%d", label_num);
        pc_symtab_add(p->symtab, lbl, PC_SYM_LABEL, NULL);
        if (!match(p, PC_TOK_COMMA)) break;
    }
    expect(p, PC_TOK_SEMICOLON);
}

/* Evaluate a parsed expression as a compile-time integer constant.
 * Supports: literals, idents (const/enum), unary -, binary +,-,*,div,mod,and,or,xor,shl,shr */
static int64_t eval_const_ast(pc_parser_t *p, pc_ast_t *expr) {
    if (!expr) return 0;
    switch (expr->kind) {
        case PC_AST_INT_LIT:  return expr->val.int_val;
        case PC_AST_CHAR_LIT: return expr->val.char_val;
        case PC_AST_BOOL_LIT: return expr->val.bool_val ? 1 : 0;
        case PC_AST_IDENT:
            if (expr->sym && (expr->sym->kind == PC_SYM_CONSTANT ||
                              expr->sym->kind == PC_SYM_ENUM_CONST))
                return expr->sym->const_value;
            error(p, "non-constant identifier in constant expression");
            return 0;
        case PC_AST_UNARY: {
            int64_t v = eval_const_ast(p, expr->left);
            if (expr->op == PC_TOK_MINUS) return -v;
            if (expr->op == PC_TOK_NOT)   return !v;
            return v;
        }
        case PC_AST_BINARY: {
            int64_t l = eval_const_ast(p, expr->left);
            int64_t r = eval_const_ast(p, expr->right);
            switch (expr->op) {
                case PC_TOK_PLUS:  return l + r;
                case PC_TOK_MINUS: return l - r;
                case PC_TOK_STAR:  return l * r;
                case PC_TOK_DIV:   return r ? l / r : 0;
                case PC_TOK_MOD:   return r ? l % r : 0;
                case PC_TOK_AND:   return l & r;
                case PC_TOK_OR:    return l | r;
                case PC_TOK_XOR:   return l ^ r;
                case PC_TOK_SHL:   return l << r;
                case PC_TOK_SHR:   return (uint64_t)l >> r;
                case PC_TOK_EQ:    return l == r;
                case PC_TOK_NE:    return l != r;
                case PC_TOK_LT:    return l < r;
                case PC_TOK_GT:    return l > r;
                case PC_TOK_LE:    return l <= r;
                case PC_TOK_GE:    return l >= r;
                default: break;
            }
            return 0;
        }
        default:
            error(p, "unsupported expression in constant context");
            return 0;
    }
}

static void parse_const_decl(pc_parser_t *p, pc_ast_t *block) {
    /* CONST name = value; ... */
    if (!match(p, PC_TOK_CONST)) return;
    while (check(p, PC_TOK_IDENT)) {
        char *name = save_name(p);
        next_token(p);
        expect(p, PC_TOK_EQ);

        pc_ast_t *decl = pc_ast_alloc(PC_AST_CONST_DECL);
        decl->name = name;
        decl->tok = p->current;

        /* String constants can't be expressions, handle first */
        if (check(p, PC_TOK_STRING_LIT)) {
            decl->val.str_val = p->current.val.str.data;
            decl->type = pc_type_string(p->current.val.str.length);
            pc_symbol_t *sym = declare(p, name,
                                              PC_SYM_CONSTANT,
                                              pc_type_string(p->current.val.str.length));
            if (sym) sym->const_str = p->current.val.str.data;
            next_token(p);
        } else if (check(p, PC_TOK_REAL_LIT)) {
            decl->val.real_val = p->current.val.real_val;
            decl->type = pc_type_real();
            pc_symbol_t *sym = declare(p, name,
                                              PC_SYM_CONSTANT, pc_type_real());
            if (sym) sym->const_real = p->current.val.real_val;
            next_token(p);
        } else if (check(p, PC_TOK_MINUS) && peek_type(p) == PC_TOK_REAL_LIT) {
            next_token(p); /* consume minus */
            decl->val.real_val = -p->current.val.real_val;
            decl->type = pc_type_real();
            pc_symbol_t *sym = declare(p, name,
                                              PC_SYM_CONSTANT, pc_type_real());
            if (sym) sym->const_real = decl->val.real_val;
            next_token(p);
        } else {
            /* Parse as expression and evaluate at compile time */
            pc_ast_t *expr = parse_expression(p);
            int64_t val = eval_const_ast(p, expr);
            /* The constant's value is copied out; the expression tree itself
             * is not kept (it leaked, with its operand names). */
            /* Determine type from expression (before the tree is freed) */
            pc_type_t *ctype = pc_type_integer();
            if (expr && expr->type) {
                if (expr->type->kind == PC_TYPE_CHAR)
                    ctype = pc_type_char();
                else if (expr->type->kind == PC_TYPE_BOOLEAN)
                    ctype = pc_type_boolean();
                else if (expr->type->kind == PC_TYPE_LONGINT)
                    ctype = pc_type_longint();
            }
            pc_ast_free(expr);
            /* Promote to longint if value exceeds 16-bit range */
            if (ctype->kind == PC_TYPE_INTEGER &&
                (val > 32767 || val < -32768))
                ctype = pc_type_longint();

            decl->val.int_val = val;
            decl->type = ctype;
            pc_symbol_t *sym = declare(p, name,
                                              PC_SYM_CONSTANT, ctype);
            if (sym) sym->const_value = val;
        }

        add_child(block, decl);
        expect(p, PC_TOK_SEMICOLON);
    }
}

static void parse_type_decl(pc_parser_t *p, pc_ast_t *block) {
    /* TYPE name = type; ... */
    if (!match(p, PC_TOK_TYPE)) return;
    while (check(p, PC_TOK_IDENT)) {
        char *name = save_name(p);
        next_token(p);
        expect(p, PC_TOK_EQ);

        /* Register a placeholder type up-front, so a later forward ref
         * within this same TYPE block (`^Name`) can resolve to this
         * symbol before its definition is parsed.  Required for
         * recursive types like
         *     Node    = record val: integer; next: NodePtr end;
         *     NodePtr = ^Node;
         * and the more common UCSD/Pascal idiom
         *     NodePtr = ^Node;
         *     Node    = record … next: NodePtr end;
         * where Node is referenced inside its own field list.  We
         * mutate the placeholder's contents in-place after parse_type
         * returns, so any pointer that already captured the placeholder
         * address sees the resolved type. */
        /* Reuse an existing forward-placeholder if a prior `^Name`
         * reference already registered one within the current local
         * scope.  Look up in the LOCAL scope only — using the global
         * lookup risks matching unit-imported types whose kind happens
         * to be VOID in some edge case, corrupting them via the later
         * mutation.  Forward type refs only appear in the same TYPE
         * block and thus the same local scope. */
        pc_symbol_t *prior = pc_symtab_lookup_local(p->symtab, name);
        pc_type_t *placeholder = NULL;
        pc_symbol_t *type_sym = NULL;
        if (prior && prior->kind == PC_SYM_TYPE && prior->type &&
            prior->type->kind == PC_TYPE_VOID && !prior->is_source_decl) {
            /* The `^Name` placeholder becomes this declaration. */
            placeholder = prior->type;
            type_sym = prior;
            type_sym->is_source_decl = true;
        } else {
            placeholder = pc_type_alloc();
            if (placeholder) {
                placeholder->kind = PC_TYPE_VOID;
                placeholder->tag = strdup(name);  /* pool-owned copy */
            }
            type_sym = declare(p, name,
                                     PC_SYM_TYPE, placeholder);
        }

        pc_type_t *t = parse_type(p);

        if (placeholder && t && t != placeholder) {
            /* Mutate placeholder so prior forward refs see the resolved
             * type without needing relinking.  Preserve the name tag. */
            const char *saved_tag = placeholder->tag;
            *placeholder = *t;
            placeholder->tag = saved_tag ? saved_tag : strdup(name);
            /* Ledger PC-17.  The copy leaves anything registered against `t`
             * during parse_type -- the enum constants, above all -- holding a
             * different object from the one variables of this type will hold.
             * Re-point them so one declared type is one object, which is what
             * lets pc_same_type use identity for the nominal kinds. */
            pc_symtab_retype(p->symtab, t, placeholder);
        } else if (!placeholder) {
            /* Allocator failure path: fall back to swapping the symbol's
             * type pointer (no forward refs would have been made). */
            if (type_sym) type_sym->type = t;
            if (t) t->tag = strdup(name);
        }

        pc_ast_t *decl = pc_ast_alloc(PC_AST_TYPE_DECL);
        decl->name = name;
        decl->type = placeholder ? placeholder : t;
        add_child(block, decl);
        expect(p, PC_TOK_SEMICOLON);
    }
}

static void parse_var_decl(pc_parser_t *p, pc_ast_t *block) {
    /* VAR name {, name} : type; ... */
    if (!match(p, PC_TOK_VAR)) return;
    while (check(p, PC_TOK_IDENT)) {
        /* UCSD/Apple Pascal: a SEGMENT PROCEDURE/FUNCTION at the start of
         * the next decl group looks like a fresh `IDENT :` to the naive
         * loop (SEGMENT is a contextual identifier, not a reserved word).
         * Break out so the surrounding parse_block can dispatch it. */
        if (current_text_is(p, "SEGMENT")) {
            pc_token_type_t nt = peek_type(p);
            if (nt == PC_TOK_PROCEDURE || nt == PC_TOK_FUNCTION) break;
        }

        const char *names[256];
        bool ext[256];          /* PC-J: {$J+} in force at the name */
        int name_count = 0;

        ext[name_count] = p->scanner->j_extern;
        names[name_count++] = save_name(p);
        next_token(p);
        while (match(p, PC_TOK_COMMA)) {
            if (!check(p, PC_TOK_IDENT)) break;
            if (name_count >= 256) {
                error(p, "too many names in VAR declaration group (limit 256)");
                next_token(p);
                continue;
            }
            ext[name_count] = p->scanner->j_extern;
            names[name_count++] = save_name(p);
            next_token(p);
        }
        expect(p, PC_TOK_COLON);
        pc_type_t *t = parse_type(p);

        for (int i = 0; i < name_count; i++) {
            pc_ast_t *decl = pc_ast_alloc(PC_AST_VAR_DECL);
            decl->name = names[i];
            decl->type = t;
            decl->sym = declare(p, names[i], PC_SYM_VARIABLE, t);
            if (decl->sym && ext[i])
                decl->sym->is_extern = true;
            add_child(block, decl);
        }
        expect(p, PC_TOK_SEMICOLON);
    }
}

static void parse_param_list(pc_parser_t *p, pc_type_t *proc_type) {
    /* ( [VAR] name {, name} : type {; ...} ) */
    if (!match(p, PC_TOK_LPAREN)) return;
    if (check(p, PC_TOK_RPAREN)) {
        next_token(p);
        return;
    }

    while (!check(p, PC_TOK_RPAREN) && !check(p, PC_TOK_EOF)) {
        /* Procedural parameter: `procedure name(args)` or
         * `function name(args): rettype` appearing in a param-group slot.
         * ISO 7185 / ORCA-P feature.  The whole sub-declaration becomes
         * a single parameter named `name` whose type is a procedure
         * pointer (PC_TYPE_PROCEDURE).  At call sites the caller pushes
         * the function's address (4 bytes); inside the body, calls
         * through `name(...)` resolve to indirect calls (PC_CUI).
         * This branch must be checked BEFORE the regular var/value
         * param branch so we don't try to parse "function" as an ident. */
        if (check(p, PC_TOK_PROCEDURE) || check(p, PC_TOK_FUNCTION)) {
            bool pp_is_func = check(p, PC_TOK_FUNCTION);
            next_token(p);
            char *pp_name = NULL;
            if (check(p, PC_TOK_IDENT)) {
                pp_name = save_name(p);
                next_token(p);
            } else {
                error(p, "expected procedural-param name");
                pp_name = strdup("?");
            }
            pc_type_t *pp_type = pc_type_proc(
                pp_is_func ? pc_type_integer() : NULL);
            /* Push a temp scope so the inner param names don't leak out;
             * we discard them after the procedure type is built (only
             * the count and types matter for ABI). */
            pc_symtab_push_scope(p->symtab);
            parse_param_list(p, pp_type);
            if (pp_is_func && match(p, PC_TOK_COLON)) {
                pp_type->return_type = parse_type(p);
            }
            pc_symtab_pop_scope(p->symtab);

            /* Register the procedural param itself in the outer scope. */
            pc_symbol_t *psym = declare(p, pp_name,
                                              PC_SYM_PARAM, pp_type);
            if (proc_type) {
                if (proc_type->param_count >= PC_MAX_PARAMS) {
                    error(p, "too many parameters (limit PC_MAX_PARAMS)");
                } else {
                    int idx = proc_type->param_count++;
                    proc_type->params[idx].name = pp_name;
                    proc_type->params[idx].type = pp_type;
                    proc_type->params[idx].is_var = false;
                    proc_type->params[idx].sym = psym;
                }
            }
            if (!match(p, PC_TOK_SEMICOLON)) {
                if (check(p, PC_TOK_VAR) || check(p, PC_TOK_IDENT) ||
                    check(p, PC_TOK_CONST) || check(p, PC_TOK_PROCEDURE) ||
                    check(p, PC_TOK_FUNCTION))
                    continue;
                break;
            }
            continue;
        }

        bool is_var = match(p, PC_TOK_VAR);
        /* APW extension: "static" param modifier on non-VAR params
           (Utils.pii: "procedure DoAlert(static prompt, prompt2 :
           str255);").  Accepted and ignored — we treat it as a
           regular value param. */
        if (check(p, PC_TOK_IDENT) && current_text_is(p, "STATIC")) {
            next_token(p);
        }

        const char *names[128];
        int name_count = 0;
        if (check(p, PC_TOK_IDENT)) {
            names[name_count++] = save_name(p);
            next_token(p);
            while (match(p, PC_TOK_COMMA)) {
                if (!check(p, PC_TOK_IDENT)) break;
                if (name_count >= 128) {
                    error(p, "too many names in parameter group (limit 128)");
                    next_token(p);
                    continue;
                }
                names[name_count++] = save_name(p);
                next_token(p);
            }
        }
        expect(p, PC_TOK_COLON);
        /* APW Pascal: "name : UNIV type" — UNIV is a type-universal
           qualifier (accepts any type) used in toolbox parameters.
           Skip it; treat the actual type normally. */
        if (check(p, PC_TOK_IDENT) && current_text_is(p, "UNIV")) {
            next_token(p);
        }
        pc_type_t *t = parse_type(p);

        for (int i = 0; i < name_count; i++) {
            pc_symbol_t *psym = declare(p, names[i],
                          is_var ? PC_SYM_VAR_PARAM : PC_SYM_PARAM, t);
            if (proc_type) {
                if (proc_type->param_count >= PC_MAX_PARAMS) {
                    error(p, "too many parameters (limit PC_MAX_PARAMS)");
                    break;
                }
                int idx = proc_type->param_count++;
                proc_type->params[idx].name = names[i];
                proc_type->params[idx].type = t;
                proc_type->params[idx].is_var = is_var;
                proc_type->params[idx].sym = psym;
            }
        }

        if (!match(p, PC_TOK_SEMICOLON)) {
            /* APW Pascal source occasionally omits the ';' separator
               between param groups (InitIntfProc.pii has
               "ItemID: Integer  VAR ItemBox: Rect");
               Apple's compiler tolerated it.  If we see another
               param-group opener (VAR, IDENT, CONST for const params),
               continue without requiring the ';'. */
            if (check(p, PC_TOK_VAR) || check(p, PC_TOK_IDENT) ||
                check(p, PC_TOK_CONST)) {
                continue;
            }
            break;
        }
    }
    expect(p, PC_TOK_RPAREN);
}

static void parse_proc_or_func_decl(pc_parser_t *p, pc_ast_t *block) {
    while (check(p, PC_TOK_PROCEDURE) || check(p, PC_TOK_FUNCTION)) {
        bool is_func = check(p, PC_TOK_FUNCTION);
        next_token(p);

        char *name = NULL;
        if (check(p, PC_TOK_IDENT)) {
            name = save_name(p);
            next_token(p);
        } else {
            error(p, "expected procedure/function name");
            name = strdup("?");
        }

        pc_type_t *proc_type = pc_type_proc(is_func ? pc_type_integer() : NULL);

        /* Check if this proc/func was already forward-declared (interface or FORWARD).
         * If so, reuse that symbol instead of creating a duplicate. */
        pc_symbol_t *sym = pc_symtab_lookup(p->symtab, name);
        bool is_forward_impl = false;
        if (sym && (sym->is_forward || sym->is_extern) &&
            (sym->kind == PC_SYM_FUNCTION || sym->kind == PC_SYM_PROCEDURE)) {
            /* Reuse existing forward-declared symbol; update its type if needed */
            if (!sym->type->return_type && proc_type->return_type)
                sym->type->return_type = proc_type->return_type;
            /* Reuse the forward's proc_type so the implementation inherits
             * its parameter list — Pascal allows the impl to omit params. */
            if (sym->is_forward) {
                proc_type = sym->type;
                is_forward_impl = true;
            }
        } else {
            /* Register in current (outer) scope BEFORE pushing param scope,
             * so the symbol survives pop_scope and remains visible to callers.
             * This also allows recursive calls and TOOL/EXTERN attributes. */
            sym = declare(p, name,
                                is_func ? PC_SYM_FUNCTION : PC_SYM_PROCEDURE,
                                proc_type);
        }

        /* Enter scope for parameters and local decls */
        pc_symtab_push_scope(p->symtab);

        /* For a forward implementation, re-register the forward's params
         * in the current scope so the body can resolve them by name.
         * Pascal allows (and conventionally requires) the impl to omit
         * the param list, so parse_param_list won't add anything below. */
        /* Ledger PC-05, found while serialising signatures into `.sym`.
         * A unit implementation conventionally REPEATS the interface's
         * parameter list, and `parse_param_list` APPENDS -- so the shared
         * proc_type ended up with every parameter twice. `procedure mix(a :
         * integer; var b : integer)` reported `param_count = 4` and
         * `param_bytes = 12` for a 6-byte call. Call sites survived it only
         * because the duplication preserves order, so params[0..n-1] are still
         * the right ones; the recorded byte count did not.
         *
         * If the implementation states a parameter list, it REPLACES what the
         * forward declaration recorded. If it omits one (which Pascal permits),
         * the forward's list stands and its names are re-registered below so the
         * body can resolve them. */
        bool impl_repeats_params = is_forward_impl && check(p, PC_TOK_LPAREN);
        if (impl_repeats_params) {
            /* The repeated list replaces the interface's names; the symbol
             * table holds its own copies (LeakSanitizer: interface
             * parameter names leaked when a unit repeats them). */
            for (int i = 0; i < proc_type->param_count && i < PC_MAX_PARAMS; i++) {
                free((void *)proc_type->params[i].name);
                proc_type->params[i].name = NULL;
            }
            proc_type->param_count = 0;
        }

        if (is_forward_impl && !impl_repeats_params) {
            for (int i = 0; i < proc_type->param_count; i++) {
                if (proc_type->params[i].name) {
                    pc_symbol_t *psym = declare(p,
                        proc_type->params[i].name,
                        proc_type->params[i].is_var
                            ? PC_SYM_VAR_PARAM : PC_SYM_PARAM,
                        proc_type->params[i].type);
                    proc_type->params[i].sym = psym;
                }
            }
        }

        parse_param_list(p, proc_type);

        /* Function return type */
        if (is_func && match(p, PC_TOK_COLON)) {
            proc_type->return_type = parse_type(p);
        }
        expect(p, PC_TOK_SEMICOLON);

        /* APW calling-convention tags that may precede a real directive
           (TOOL/PRODOS/EXTERN/FORWARD) or a body: "C;", "PASCAL;",
           "EXTENDED;".  Consume them in a loop so forms like
           "Function pause; C; External;" parse as extern with C ABI. */
        for (;;) {
            if (check(p, PC_TOK_IDENT) &&
                (current_text_is(p, "C") ||
                 current_text_is(p, "PASCAL") ||
                 current_text_is(p, "EXTENDED"))) {
                next_token(p);
                match(p, PC_TOK_SEMICOLON);
                continue;
            }
            break;
        }

        pc_ast_t *decl = pc_ast_alloc(is_func ? PC_AST_FUNC_DECL : PC_AST_PROC_DECL);
        decl->name = name;
        decl->type = proc_type;
        decl->sym = sym;
        decl->tok = p->current;

        /* ORCA / APW directives: TOOL, PRODOS, EXTERN, FORWARD, INLINE */
        if (match(p, PC_TOK_TOOL)) {
            /* TOOL accepts both forms:
                 TOOL ($func, $toolset);    ORCA
                 TOOL func, toolset;        APW (no parens) */
            int num = parse_tool_operands(p);   /* PC-tool-num */
            if (sym) {
                sym->is_tool = true;
                sym->tool_num = num;
            }
        } else if (match(p, PC_TOK_PRODOS)) {
            /* PRODOS accepts both forms:
                 PRODOS ($call_num);   ORCA
                 PRODOS call_num;      APW (no parens) */
            int call_num = parse_prodos_operand(p);
            if (sym) {
                sym->is_prodos = true;
                sym->prodos_num = call_num;
            }
        } else if (match(p, PC_TOK_INLINE)) {
            /* INLINE $xx [, $yy, 'name', ...] ;  Ledger PC-inline: the
               operand bytes are emitted at each call. */
            char *code = parse_inline_operands(p);
            if (sym) {
                sym->inline_asm = code;
                sym->is_defined = true;
            } else {
                free(code);
            }
        } else if (match(p, PC_TOK_EXTERN) ||
                   (check(p, PC_TOK_IDENT) && current_text_is(p, "EXTERNAL")
                     && (next_token(p), true))) {
            /* EXTERN / External — external linkage, no body.  APW uses
               the spelling "External;" (not a dedicated scanner keyword
               so record fields named "external" still parse). */
            expect(p, PC_TOK_SEMICOLON);
            if (sym) sym->is_extern = true;
        } else if (match(p, PC_TOK_FORWARD)) {
            expect(p, PC_TOK_SEMICOLON);
            if (sym) sym->is_forward = true;
        } else {
            /* Parse the block (nested decls + compound stmt) */
            decl->body = parse_block(p);
            expect(p, PC_TOK_SEMICOLON);
            if (sym) sym->is_defined = true;
        }

        pc_symtab_pop_scope(p->symtab);
        add_child(block, decl);
    }
}

/*===========================================================================
 * Expression Parsing
 *===========================================================================*/

static pc_ast_t *parse_factor_inner(pc_parser_t *p);

static pc_ast_t *parse_factor(pc_parser_t *p) {
    /* Ledger PC-15.  The depth guard used to live ONLY in the parenthesis
     * branch below, so `NOT factor`, `@ factor` and parse_type's `^type`
     * recursion had none: 6000 nested parentheses gave a clean "expression
     * nesting too deep" with rc=1, while 6000 chained `not` aborted the process
     * with rc=127 and no diagnostic.  Guarding at ENTRY covers every recursive
     * path through this function at once, which is the point -- enumerating the
     * prefix operators would leave the next one that gets added unguarded.
     *
     * The decrement is in a single exit wrapper below, because the old code
     * skipped it on the error return and LEAKED depth: a file with several
     * deep-but-legal expressions would eventually refuse a shallow one. */
    if (++p->expr_depth > 256) {
        p->expr_depth--;
        error(p, "expression nesting too deep");
        return pc_ast_alloc(PC_AST_INT_LIT);
    }
    pc_ast_t *pf_result = parse_factor_inner(p);
    p->expr_depth--;
    return pf_result;
}

static pc_ast_t *parse_factor_inner(pc_parser_t *p) {
    /* Integer literal */
    if (check(p, PC_TOK_INT_LIT)) {
        pc_ast_t *n = pc_ast_alloc(PC_AST_INT_LIT);
        n->val.int_val = p->current.val.int_val;
        n->type = (n->val.int_val >= -32768 && n->val.int_val <= 32767)
                  ? pc_type_integer() : pc_type_longint();
        n->tok = p->current;
        next_token(p);
        return n;
    }

    /* Real literal */
    if (check(p, PC_TOK_REAL_LIT)) {
        pc_ast_t *n = pc_ast_alloc(PC_AST_REAL_LIT);
        n->val.real_val = p->current.val.real_val;
        n->type = pc_type_real();
        n->tok = p->current;
        next_token(p);
        return n;
    }

    /* String literal */
    if (check(p, PC_TOK_STRING_LIT)) {
        pc_ast_t *n = pc_ast_alloc(PC_AST_STRING_LIT);
        n->val.str_val = p->current.val.str.data;
        n->type = pc_type_string(p->current.val.str.length);
        n->tok = p->current;
        next_token(p);
        return n;
    }

    /* Char literal */
    if (check(p, PC_TOK_CHAR_LIT)) {
        pc_ast_t *n = pc_ast_alloc(PC_AST_CHAR_LIT);
        n->val.char_val = p->current.val.char_val;
        n->type = pc_type_char();
        n->tok = p->current;
        next_token(p);
        return n;
    }

    /* Boolean literals */
    if (check(p, PC_TOK_TRUE) || check(p, PC_TOK_FALSE)) {
        pc_ast_t *n = pc_ast_alloc(PC_AST_BOOL_LIT);
        n->val.bool_val = check(p, PC_TOK_TRUE);
        n->type = pc_type_boolean();
        n->tok = p->current;
        next_token(p);
        return n;
    }

    /* NIL */
    if (match(p, PC_TOK_NIL)) {
        pc_ast_t *n = pc_ast_alloc(PC_AST_NIL_LIT);
        n->type = pc_type_pointer(pc_type_void());
        return n;
    }

    /* NOT factor */
    if (check(p, PC_TOK_NOT)) {
        pc_token_t op_tok = p->current;
        next_token(p);
        pc_ast_t *n = pc_ast_alloc(PC_AST_UNARY);
        n->op = PC_TOK_NOT;
        n->left = parse_factor(p);
        /* NOT is boolean only on boolean operands; bitwise on integers */
        n->type = (n->left && n->left->type &&
                   n->left->type->kind == PC_TYPE_BOOLEAN)
                  ? pc_type_boolean()
                  : (n->left ? n->left->type : pc_type_integer());
        n->tok = op_tok;
        return n;
    }

    /* @ (address-of) */
    if (check(p, PC_TOK_AT)) {
        pc_token_t op_tok = p->current;
        next_token(p);
        pc_ast_t *n = pc_ast_alloc(PC_AST_ADDR_OF);
        n->left = parse_factor(p);
        n->type = pc_type_pointer(n->left ? n->left->type : pc_type_void());
        n->tok = op_tok;
        return n;
    }

    /* Set constructor: [elem1, lo..hi, ...] */
    if (match(p, PC_TOK_LBRACKET)) {
        pc_ast_t *n = pc_ast_alloc(PC_AST_SET_CTOR);
        n->type = pc_type_set(pc_type_integer());
        if (!check(p, PC_TOK_RBRACKET)) {
            do {
                pc_ast_t *elem = parse_expression(p);
                if (check(p, PC_TOK_DOTDOT)) {
                    /* Range: lo..hi */
                    next_token(p);
                    pc_ast_t *range = pc_ast_alloc(PC_AST_BINARY);
                    range->op = PC_TOK_DOTDOT;
                    range->left = elem;
                    range->right = parse_expression(p);
                    add_child(n, range);
                } else {
                    add_child(n, elem);
                }
            } while (match(p, PC_TOK_COMMA));
        }
        expect(p, PC_TOK_RBRACKET);
        return n;
    }

    /* Parenthesized expression */
    if (match(p, PC_TOK_LPAREN)) {
        pc_ast_t *n = parse_expression(p);
        expect(p, PC_TOK_RPAREN);
        return n;
    }

    /* Identifier (variable, constant, function call) */
    if (check(p, PC_TOK_IDENT)) {
        return parse_designator(p);
    }

    error(p, "expected expression");
    next_token(p);
    return pc_ast_alloc(PC_AST_EMPTY);
}

static pc_ast_t *parse_designator(pc_parser_t *p) {
    char *name = save_name(p);
    pc_token_t id_tok = p->current;
    next_token(p);

    pc_symbol_t *sym = pc_symtab_lookup(p->symtab, name);

    pc_ast_t *n = pc_ast_alloc(PC_AST_IDENT);
    n->name = name;
    n->tok = id_tok;
    n->sym = sym;
    if (sym) n->type = sym->type;

    /* Type cast: typename(expr) — ORCA-compatible extension */
    if (sym && sym->kind == PC_SYM_TYPE && check(p, PC_TOK_LPAREN)) {
        next_token(p); /* consume ( */
        pc_ast_t *cast = pc_ast_alloc(PC_AST_TYPE_CAST);
        cast->left = parse_expression(p);
        cast->type = sym->type;
        cast->tok = id_tok;
        expect(p, PC_TOK_RPAREN);
        /* The type-name identifier node is replaced by the cast. */
        free((char *)n->name);
        free(n);
        n = cast;
        /* Fall through to suffix loop for ptr^, .field, etc. */
    }

    /* Suffixes: call (args), [index], .field, ^ */
    for (;;) {
        if (check(p, PC_TOK_LPAREN)) {
            /* Function/procedure call */
            next_token(p);
            pc_ast_t *call = pc_ast_alloc(PC_AST_CALL);
            call->left = n;
            call->tok = id_tok;
            if (sym && sym->type && sym->type->return_type)
                call->type = sym->type->return_type;
            else
                call->type = pc_type_void();

            if (!check(p, PC_TOK_RPAREN)) {
                do {
                    add_child(call, parse_expression(p));
                    /* write/writeln field-width: value:width[:precision].
                     * Attach the specifiers to the value node, NOT as extra
                     * call arguments — otherwise the write loop emits each
                     * specifier as its own printed value (`write(x:5)` would
                     * print x then 5, and `write(r:8:2)` would print three). */
                    if (check(p, PC_TOK_COLON)) {
                        pc_ast_t *val = call->child_count > 0
                            ? call->children[call->child_count - 1] : NULL;
                        next_token(p);
                        pc_ast_t *w = parse_expression(p);
                        if (val) val->fmt_width = w; else pc_ast_free(w);
                        if (check(p, PC_TOK_COLON)) {
                            next_token(p);
                            pc_ast_t *pr = parse_expression(p);
                            if (val) val->fmt_prec = pr; else pc_ast_free(pr);
                        }
                    }
                } while (match(p, PC_TOK_COMMA));
            }
            expect(p, PC_TOK_RPAREN);
            /* abs()/sqr()/succ()/pred() are type-preserving: result type =
             * argument type (real→real, char→char, longint→longint), not the
             * fixed ordinal return type the symbol is registered with.  Without
             * this, write dispatch and arithmetic treat e.g. succ(char) as an
             * integer (printing its ordinal instead of the character). */
            if (sym && sym->name && call->child_count >= 1 &&
                call->children[0] && call->children[0]->type &&
                (strcmp(sym->name, "abs") == 0 || strcmp(sym->name, "sqr") == 0 ||
                 strcmp(sym->name, "succ") == 0 || strcmp(sym->name, "pred") == 0))
                call->type = call->children[0]->type;
            n = call;
        } else if (match(p, PC_TOK_LBRACKET)) {
            /* Array index — supports a[i,j] as shorthand for a[i][j].
             * For strings, the element type is char (not base, since
             * pc_type_string doesn't set base). */
            pc_ast_t *idx = pc_ast_alloc(PC_AST_INDEX);
            idx->left = n;
            idx->right = parse_expression(p);
            idx->tok = p->current;
            if (n->type && n->type->base)
                idx->type = n->type->base;
            else if (n->type && n->type->kind == PC_TYPE_STRING)
                idx->type = pc_type_char();
            /* Multi-dimensional: a[i,j] → nested index */
            while (match(p, PC_TOK_COMMA)) {
                pc_ast_t *idx2 = pc_ast_alloc(PC_AST_INDEX);
                idx2->left = idx;
                idx2->right = parse_expression(p);
                idx2->tok = p->current;
                if (idx->type && idx->type->base)
                    idx2->type = idx->type->base;
                idx = idx2;
            }
            expect(p, PC_TOK_RBRACKET);
            n = idx;
        } else if (match(p, PC_TOK_DOT)) {
            /* Record field */
            pc_ast_t *field = pc_ast_alloc(PC_AST_FIELD);
            field->left = n;
            field->tok = p->current;
            if (check(p, PC_TOK_IDENT)) {
                field->name = save_name(p);
                /* Resolve field type */
                if (n->type && (n->type->kind == PC_TYPE_RECORD)) {
                    pc_field_t *f = pc_type_find_field(n->type, field->name);
                    if (f) field->type = f->type;
                }
                next_token(p);
            }
            n = field;
        } else if (match(p, PC_TOK_CARET)) {
            /* Pointer dereference */
            pc_ast_t *deref = pc_ast_alloc(PC_AST_DEREF);
            deref->left = n;
            if (n->type && n->type->kind == PC_TYPE_POINTER)
                deref->type = n->type->base;
            n = deref;
        } else {
            break;
        }
    }

    return n;
}

static pc_ast_t *parse_term(pc_parser_t *p) {
    pc_ast_t *left = parse_factor(p);

    while (check(p, PC_TOK_STAR) || check(p, PC_TOK_SLASH) ||
           check(p, PC_TOK_DIV) || check(p, PC_TOK_MOD) ||
           check(p, PC_TOK_AND) || check(p, PC_TOK_SHL) ||
           check(p, PC_TOK_SHR)) {
        pc_token_t op_tok = p->current;
        pc_token_type_t op = p->current.type;
        next_token(p);
        pc_ast_t *right = parse_factor(p);

        pc_ast_t *bin = pc_ast_alloc(PC_AST_BINARY);
        bin->op = op;
        bin->left = left;
        bin->right = right;
        bin->tok = op_tok;

        /* Result type */
        if (op == PC_TOK_SLASH)
            bin->type = pc_type_real();
        else if (op == PC_TOK_AND) {
            /* AND is boolean only if both operands are boolean */
            bool both_bool = left && left->type &&
                             left->type->kind == PC_TYPE_BOOLEAN &&
                             right && right->type &&
                             right->type->kind == PC_TYPE_BOOLEAN;
            bin->type = both_bool ? pc_type_boolean()
                                  : (left ? left->type : pc_type_integer());
        } else
            bin->type = left ? left->type : pc_type_integer();

        left = bin;
    }

    return left;
}

static pc_ast_t *parse_simple_expr(pc_parser_t *p) {
    /* Optional leading sign */
    bool negate = false;
    if (check(p, PC_TOK_PLUS)) {
        next_token(p);
    } else if (check(p, PC_TOK_MINUS)) {
        negate = true;
        next_token(p);
    }

    pc_ast_t *left = parse_term(p);

    if (negate && left) {
        pc_ast_t *neg = pc_ast_alloc(PC_AST_UNARY);
        neg->op = PC_TOK_MINUS;
        neg->left = left;
        neg->type = left->type;
        left = neg;
    }

    while (check(p, PC_TOK_PLUS) || check(p, PC_TOK_MINUS) ||
           check(p, PC_TOK_OR) || check(p, PC_TOK_XOR)) {
        pc_token_t op_tok = p->current;
        pc_token_type_t op = p->current.type;
        next_token(p);
        pc_ast_t *right = parse_term(p);

        pc_ast_t *bin = pc_ast_alloc(PC_AST_BINARY);
        bin->op = op;
        bin->left = left;
        bin->right = right;
        bin->tok = op_tok;

        if (op == PC_TOK_OR) {
            bool both_bool = left && left->type &&
                             left->type->kind == PC_TYPE_BOOLEAN &&
                             right && right->type &&
                             right->type->kind == PC_TYPE_BOOLEAN;
            bin->type = both_bool ? pc_type_boolean()
                                  : (left ? left->type : pc_type_integer());
        } else if (op == PC_TOK_XOR)
            bin->type = left ? left->type : pc_type_integer();
        else
            bin->type = left ? left->type : pc_type_integer();

        left = bin;
    }

    return left;
}

static pc_ast_t *parse_expression(pc_parser_t *p) {
    pc_ast_t *left = parse_simple_expr(p);

    /* Relational operators */
    if (check(p, PC_TOK_EQ) || check(p, PC_TOK_NE) ||
        check(p, PC_TOK_LT) || check(p, PC_TOK_GT) ||
        check(p, PC_TOK_LE) || check(p, PC_TOK_GE) ||
        check(p, PC_TOK_IN)) {
        pc_token_t op_tok = p->current;
        pc_token_type_t op = p->current.type;
        next_token(p);
        pc_ast_t *right = parse_simple_expr(p);

        if (op == PC_TOK_IN) {
            pc_ast_t *in_expr = pc_ast_alloc(PC_AST_IN_EXPR);
            in_expr->left = left;
            in_expr->right = right;
            in_expr->type = pc_type_boolean();
            in_expr->tok = op_tok;
            return in_expr;
        }

        pc_ast_t *bin = pc_ast_alloc(PC_AST_BINARY);
        bin->op = op;
        bin->left = left;
        bin->right = right;
        bin->type = pc_type_boolean();
        bin->tok = op_tok;
        return bin;
    }

    return left;
}

/*===========================================================================
 * Statement Parsing
 *===========================================================================*/

static pc_ast_t *parse_compound_stmt(pc_parser_t *p) {
    expect(p, PC_TOK_BEGIN);
    pc_ast_t *comp = pc_ast_alloc(PC_AST_COMPOUND);
    comp->tok = p->current;

    while (!check(p, PC_TOK_END) && !check(p, PC_TOK_EOF)) {
        add_child(comp, parse_statement(p));
        if (!match(p, PC_TOK_SEMICOLON)) break;
    }
    expect(p, PC_TOK_END);
    return comp;
}

static pc_ast_t *parse_if_stmt(pc_parser_t *p) {
    expect(p, PC_TOK_IF);
    pc_ast_t *n = pc_ast_alloc(PC_AST_IF);
    n->tok = p->current;
    n->cond = parse_expression(p);
    expect(p, PC_TOK_THEN);
    n->body = parse_statement(p);
    if (match(p, PC_TOK_ELSE)) {
        n->else_part = parse_statement(p);
    }
    return n;
}

static pc_ast_t *parse_while_stmt(pc_parser_t *p) {
    expect(p, PC_TOK_WHILE);
    pc_ast_t *n = pc_ast_alloc(PC_AST_WHILE);
    n->tok = p->current;
    n->cond = parse_expression(p);
    expect(p, PC_TOK_DO);
    n->body = parse_statement(p);
    return n;
}

static pc_ast_t *parse_repeat_stmt(pc_parser_t *p) {
    expect(p, PC_TOK_REPEAT);
    pc_ast_t *n = pc_ast_alloc(PC_AST_REPEAT);
    n->tok = p->current;

    pc_ast_t *comp = pc_ast_alloc(PC_AST_COMPOUND);
    while (!check(p, PC_TOK_UNTIL) && !check(p, PC_TOK_EOF)) {
        add_child(comp, parse_statement(p));
        if (!match(p, PC_TOK_SEMICOLON)) break;
    }
    n->body = comp;
    expect(p, PC_TOK_UNTIL);
    n->cond = parse_expression(p);
    return n;
}

static pc_ast_t *parse_for_stmt(pc_parser_t *p) {
    expect(p, PC_TOK_FOR);
    pc_ast_t *n = pc_ast_alloc(PC_AST_FOR);
    n->tok = p->current;

    /* Loop variable */
    if (check(p, PC_TOK_IDENT)) {
        n->name = save_name(p);
        n->sym = pc_symtab_lookup(p->symtab, n->name);
        next_token(p);
    }
    expect(p, PC_TOK_ASSIGN);
    n->init = parse_expression(p);

    n->for_downto = check(p, PC_TOK_DOWNTO);
    if (!match(p, PC_TOK_TO) && !match(p, PC_TOK_DOWNTO)) {
        error(p, "expected TO or DOWNTO");
    }

    n->limit = parse_expression(p);
    expect(p, PC_TOK_DO);
    n->body = parse_statement(p);
    return n;
}

static pc_ast_t *parse_case_stmt(pc_parser_t *p) {
    expect(p, PC_TOK_CASE);
    pc_ast_t *n = pc_ast_alloc(PC_AST_CASE);
    n->tok = p->current;
    n->left = parse_expression(p);
    expect(p, PC_TOK_OF);

    /* Case arms */
    while (!check(p, PC_TOK_END) && !check(p, PC_TOK_OTHERWISE) &&
           !check(p, PC_TOK_ELSE) && !check(p, PC_TOK_EOF)) {
        pc_ast_t *arm = pc_ast_alloc(PC_AST_CASE_ARM);
        arm->tok = p->current;

        /* Case labels: value {, value} : statement */
        do {
            pc_ast_t *val = parse_expression(p);
            if (check(p, PC_TOK_DOTDOT)) {
                /* Range case */
                next_token(p);
                pc_ast_t *range = pc_ast_alloc(PC_AST_BINARY);
                range->op = PC_TOK_DOTDOT;
                range->left = val;
                range->right = parse_expression(p);
                add_child(arm, range);
            } else {
                add_child(arm, val);
            }
        } while (match(p, PC_TOK_COMMA));

        expect(p, PC_TOK_COLON);
        arm->body = parse_statement(p);
        add_child(n, arm);

        if (!match(p, PC_TOK_SEMICOLON)) break;
    }

    /* OTHERWISE / ELSE (default).  ORCA-P uses OTHERWISE; Apple Pascal
     * 1.1 / Turbo / Borland / Free Pascal use ELSE.  Accept both. */
    if (match(p, PC_TOK_OTHERWISE) || match(p, PC_TOK_ELSE)) {
        if (match(p, PC_TOK_COLON)) { /* optional colon after OTHERWISE/ELSE */ }
        pc_ast_t *def_arm = pc_ast_alloc(PC_AST_CASE_ARM);
        def_arm->name = strdup("otherwise");
        def_arm->body = parse_statement(p);
        n->else_part = def_arm;
        match(p, PC_TOK_SEMICOLON);
    }

    expect(p, PC_TOK_END);
    return n;
}

static pc_ast_t *parse_with_stmt(pc_parser_t *p) {
    expect(p, PC_TOK_WITH);
    pc_ast_t *n = pc_ast_alloc(PC_AST_WITH);
    n->tok = p->current;
    n->left = parse_designator(p);

    /* Inject record fields into scope so bare field names resolve.
       ISO 7185 and APW Pascal both allow a comma-separated list of
       record designators in one WITH:
           with rec1, rec2, rec3 do <stmt>
       which is equivalent to nested WITH statements.  Accumulate all
       listed records into the same pushed scope. */
    int scope_pushes = 0;
    {
        pc_type_t *rec_type = n->left ? n->left->type : NULL;
        if (rec_type && rec_type->kind == PC_TYPE_RECORD) {
            pc_symtab_push_scope(p->symtab);
            scope_pushes++;
            for (int i = 0; i < rec_type->field_count; i++) {
                pc_symbol_t *fs = pc_symtab_add(p->symtab,
                    rec_type->fields[i].name, PC_SYM_FIELD,
                    rec_type->fields[i].type);
                if (fs) fs->field_offset = rec_type->fields[i].offset;
            }
        }
    }
    while (match(p, PC_TOK_COMMA)) {
        pc_ast_t *extra = parse_designator(p);
        pc_type_t *rec_type = extra ? extra->type : NULL;
        if (rec_type && rec_type->kind == PC_TYPE_RECORD) {
            pc_symtab_push_scope(p->symtab);
            scope_pushes++;
            for (int i = 0; i < rec_type->field_count; i++) {
                pc_symbol_t *fs = pc_symtab_add(p->symtab,
                    rec_type->fields[i].name, PC_SYM_FIELD,
                    rec_type->fields[i].type);
                if (fs) fs->field_offset = rec_type->fields[i].offset;
            }
        }
        /* Phase 7 — P2: store the extra designator on the AST so sema
         * can resolve its fields against the right record base.  Pre-fix
         * extras were parsed and discarded; sema only saw n->left and
         * routed ALL field accesses through it. */
        if (extra) add_child(n, extra);
    }

    expect(p, PC_TOK_DO);
    n->body = parse_statement(p);

    while (scope_pushes-- > 0) {
        pc_symtab_pop_scope(p->symtab);
    }
    return n;
}

static pc_ast_t *parse_statement(pc_parser_t *p) {
    /* Empty statement before END, ELSE, UNTIL, etc. */
    if (check(p, PC_TOK_END) || check(p, PC_TOK_ELSE) ||
        check(p, PC_TOK_UNTIL) || check(p, PC_TOK_SEMICOLON) ||
        check(p, PC_TOK_DOT) || check(p, PC_TOK_EOF))
        return pc_ast_alloc(PC_AST_EMPTY);

    /* Numeric label prefix: 123 : statement */
    if (check(p, PC_TOK_INT_LIT)) {
        pc_token_t lbl_tok = p->current;
        int64_t lbl_num = p->current.val.int_val;
        next_token(p);
        if (match(p, PC_TOK_COLON)) {
            /* This is a label: parse the labeled statement */
            pc_ast_t *n = pc_ast_alloc(PC_AST_GOTO);
            n->tok = lbl_tok;
            char lbl[32];
            snprintf(lbl, sizeof(lbl), "%lld", (long long)lbl_num);
            n->name = strdup(lbl);
            n->kind = PC_AST_LABEL_DECL; /* Reuse as label marker */
            n->body = parse_statement(p);
            return n;
        }
        /* Fallback: was actually an expression (shouldn't happen in Pascal) */
        error(p, "unexpected integer in statement context");
        return pc_ast_alloc(PC_AST_EMPTY);
    }

    /* Compound statement */
    if (check(p, PC_TOK_BEGIN))
        return parse_compound_stmt(p);

    /* Control flow */
    if (check(p, PC_TOK_IF))     return parse_if_stmt(p);
    if (check(p, PC_TOK_WHILE))  return parse_while_stmt(p);
    if (check(p, PC_TOK_REPEAT)) return parse_repeat_stmt(p);
    if (check(p, PC_TOK_FOR))    return parse_for_stmt(p);
    if (check(p, PC_TOK_CASE))   return parse_case_stmt(p);
    if (check(p, PC_TOK_WITH))   return parse_with_stmt(p);

    /* GOTO */
    if (match(p, PC_TOK_GOTO)) {
        pc_ast_t *n = pc_ast_alloc(PC_AST_GOTO);
        n->tok = p->current;
        if (check(p, PC_TOK_INT_LIT)) {
            char lbl[32];
            snprintf(lbl, sizeof(lbl), "%lld", (long long)p->current.val.int_val);
            n->name = strdup(lbl);
            next_token(p);
        } else if (check(p, PC_TOK_IDENT)) {
            n->name = save_name(p);
            next_token(p);
        }
        return n;
    }

    /* Assignment or procedure call starting with identifier */
    if (check(p, PC_TOK_IDENT)) {
        pc_ast_t *desig = parse_designator(p);

        if (match(p, PC_TOK_ASSIGN)) {
            pc_ast_t *n = pc_ast_alloc(PC_AST_ASSIGN);
            n->left = desig;
            n->right = parse_expression(p);
            n->tok = desig->tok;
            return n;
        }

        /* If it was parsed as a call already, it's a procedure call */
        if (desig->kind == PC_AST_CALL) {
            pc_ast_t *n = pc_ast_alloc(PC_AST_PROC_CALL);
            n->left = desig;
            n->tok = desig->tok;
            return n;
        }

        /* Bare identifier = procedure call with no args */
        if (desig->kind == PC_AST_IDENT && desig->sym &&
            (desig->sym->kind == PC_SYM_PROCEDURE ||
             desig->sym->kind == PC_SYM_FUNCTION)) {
            pc_ast_t *call = pc_ast_alloc(PC_AST_CALL);
            call->left = desig;
            call->tok = desig->tok;
            call->type = pc_type_void();
            pc_ast_t *n = pc_ast_alloc(PC_AST_PROC_CALL);
            n->left = call;
            n->tok = desig->tok;
            return n;
        }

        /* Standalone expression (shouldn't normally happen) */
        return desig;
    }

    error(p, "expected statement");
    next_token(p);
    return pc_ast_alloc(PC_AST_EMPTY);
}

/*===========================================================================
 * Block and Program Parsing
 *===========================================================================*/

static pc_ast_t *parse_block(pc_parser_t *p) {
    pc_ast_t *block = pc_ast_alloc(PC_AST_BLOCK);
    block->tok = p->current;

    /* Declaration sections — allow in any order, repeated (ORCA-compatible extension) */
    for (;;) {
        if (check(p, PC_TOK_LABEL))       parse_label_decl(p, block);
        else if (check(p, PC_TOK_CONST))  parse_const_decl(p, block);
        else if (check(p, PC_TOK_TYPE))   parse_type_decl(p, block);
        else if (check(p, PC_TOK_VAR))    parse_var_decl(p, block);
        else if (check(p, PC_TOK_PROCEDURE) || check(p, PC_TOK_FUNCTION))
            parse_proc_or_func_decl(p, block);
        else if (check(p, PC_TOK_IDENT) && current_text_is(p, "SEGMENT")) {
            /* UCSD: SEGMENT PROCEDURE / SEGMENT FUNCTION — accepted as
             * an optional prefix before PROCEDURE/FUNCTION.  Recognised
             * contextually because real Apple Pascal lets "segment" be
             * an ordinary identifier (variable name, field name).  The
             * original UCSD semantics (load procedure into its own
             * swappable segment) drops; ORCA-P's segmentation is
             * linker-level. */
            next_token(p);
            if (check(p, PC_TOK_PROCEDURE) || check(p, PC_TOK_FUNCTION))
                parse_proc_or_func_decl(p, block);
            else {
                error(p, "expected PROCEDURE or FUNCTION after SEGMENT");
                break;
            }
        }
        else break;
    }

    /* Body: compound statement */
    block->body = parse_compound_stmt(p);
    return block;
}

/*===========================================================================
 * Interface-only Declarations (for UNIT interface sections)
 *===========================================================================*/

static pc_ast_t *parse_interface_decls(pc_parser_t *p) {
    pc_ast_t *block = pc_ast_alloc(PC_AST_BLOCK);
    block->tok = p->current;

    /* Declaration sections — stop at IMPLEMENTATION, END (for
       APW interface-only units whose trailer is just "END."), or EOF. */
    for (;;) {
        if (check(p, PC_TOK_IMPLEMENTATION) || check(p, PC_TOK_END) ||
            check(p, PC_TOK_EOF))
            break;
        if (check(p, PC_TOK_CONST))  { parse_const_decl(p, block); continue; }
        if (check(p, PC_TOK_TYPE))   { parse_type_decl(p, block); continue; }
        if (check(p, PC_TOK_VAR))    { parse_var_decl(p, block); continue; }
        if (check(p, PC_TOK_PROCEDURE) || check(p, PC_TOK_FUNCTION)) {
            /* Interface proc/func: header only, no body */
            bool is_func = check(p, PC_TOK_FUNCTION);
            next_token(p);

            char *name = NULL;
            if (check(p, PC_TOK_IDENT)) {
                name = save_name(p);
                next_token(p);
            } else {
                error(p, "expected procedure/function name");
                name = strdup("?");
            }

            pc_type_t *proc_type = pc_type_proc(is_func ? pc_type_integer() : NULL);
            pc_symbol_t *sym = declare(p, name,
                                              is_func ? PC_SYM_FUNCTION : PC_SYM_PROCEDURE,
                                              proc_type);

            pc_symtab_push_scope(p->symtab);
            parse_param_list(p, proc_type);
            if (is_func && match(p, PC_TOK_COLON))
                proc_type->return_type = parse_type(p);
            expect(p, PC_TOK_SEMICOLON);
            /* APW Pascal: PROCEDURE Foo; INLINE $xx, $yy, '_toolErr';
               binds the Pascal symbol to an inline toolbox call.  The
               directive appears after the first ';' of the declaration. */
            try_skip_decl_modifiers(p, sym);
            pc_symtab_pop_scope(p->symtab);

            pc_ast_t *decl = pc_ast_alloc(is_func ? PC_AST_FUNC_DECL : PC_AST_PROC_DECL);
            decl->name = name;
            decl->type = proc_type;
            decl->sym = sym;
            decl->tok = p->current;
            if (sym) sym->is_forward = true;
            add_child(block, decl);
            continue;
        }
        /* Unexpected token in interface section */
        error(p, "unexpected token in interface section");
        next_token(p);
    }

    return block;
}

/*===========================================================================
 * Unit Parsing
 *===========================================================================*/

static pc_ast_t *parse_impl_decls(pc_parser_t *p) {
    /* Like parse_block() but no compound statement at the end.
     * Implementation section contains only declarations (with bodies). */
    pc_ast_t *block = pc_ast_alloc(PC_AST_BLOCK);
    block->tok = p->current;

    for (;;) {
        /* Stop at END (final unit terminator), EOF, or BEGIN.
         * BEGIN signals the optional unit-initialization block — caller
         * (parse_unit) parses that as a synthetic <unit>_init procedure. */
        if (check(p, PC_TOK_END) || check(p, PC_TOK_EOF) ||
            check(p, PC_TOK_BEGIN))
            break;
        if (check(p, PC_TOK_LABEL))       { parse_label_decl(p, block); continue; }
        if (check(p, PC_TOK_CONST))        { parse_const_decl(p, block); continue; }
        if (check(p, PC_TOK_TYPE))         { parse_type_decl(p, block); continue; }
        if (check(p, PC_TOK_VAR))          { parse_var_decl(p, block); continue; }
        if (check(p, PC_TOK_PROCEDURE) || check(p, PC_TOK_FUNCTION)) {
            parse_proc_or_func_decl(p, block);
            continue;
        }
        if (check(p, PC_TOK_IDENT) && current_text_is(p, "SEGMENT")) {
            next_token(p);
            if (check(p, PC_TOK_PROCEDURE) || check(p, PC_TOK_FUNCTION))
                parse_proc_or_func_decl(p, block);
            else {
                error(p, "expected PROCEDURE or FUNCTION after SEGMENT");
                break;
            }
            continue;
        }
        error(p, "unexpected token in implementation section");
        next_token(p);
    }

    return block;
}

static pc_ast_t *parse_unit(pc_parser_t *p) {
    pc_ast_t *unit = pc_ast_alloc(PC_AST_UNIT);
    unit->tok = p->current;

    /* UNIT name ; — caller (pc_parse) has already verified the
       contextual UNIT keyword by raw text; consume it.  We then accept
       any identifier-shaped token for the name (incl. keywords that
       collide with unit names: PRODOS is tokenized as a Pascal
       calling-convention keyword, but APW ships a unit literally named
       PRODOS).  We read the raw token text so reserved-word collisions
       don't block unit parsing. */
    next_token(p);  /* consume UNIT */
    if (p->current.start && p->current.length > 0 &&
        !check(p, PC_TOK_SEMICOLON) && !check(p, PC_TOK_EOF)) {
        unit->name = save_name(p);
        next_token(p);
    } else {
        error(p, "expected unit name");
    }
    expect(p, PC_TOK_SEMICOLON);

    /* INTERFACE section — keyword is optional in some Apple dialects;
       NewInterface.pii, InitIntfProc.pii, ListMgr.pii start with
       "unit X; uses ...;" with no INTERFACE keyword.  Match it if
       present; otherwise assume we're already in the interface
       region.  A subsequent IMPLEMENTATION closes the section. */
    match(p, PC_TOK_INTERFACE);
    pc_ast_t *uses = parse_uses_clause(p);
    if (uses) add_child(unit, uses);
    unit->body = parse_interface_decls(p);

    /* IMPLEMENTATION section — optional.  APW's PasLibIntf.p is a
       pure interface unit with no body: its trailer is just "END."
       directly after the last interface declaration. */
    bool init_block_consumed_end = false;
    if (match(p, PC_TOK_IMPLEMENTATION)) {
        unit->impl_block = parse_impl_decls(p);

        /* Optional unit-initialization block: BEGIN ... END appears
         * after the last implementation declaration.  In ORCA-P /
         * ISO 7185 style this BEGIN ... END pair *replaces* the unit's
         * own trailing END — the syntax is `... begin <stmts> end.`
         * Synthesize a procedure named `<unitname>_init` so it lands
         * in the OMF and is callable by the host program (or by a
         * future crt0 that walks unit init lists automatically). */
        if (check(p, PC_TOK_BEGIN) && unit->impl_block) {
            pc_ast_t *body_compound = parse_compound_stmt(p);
            init_block_consumed_end = true;

            /* Compose the init proc name "<unitname>_init" */
            const char *uname = unit->name ? unit->name : "unit";
            size_t nlen = strlen(uname);
            char *init_name = (char *)malloc(nlen + 6);
            if (init_name) {
                memcpy(init_name, uname, nlen);
                memcpy(init_name + nlen, "_init", 6);
            }

            pc_type_t *init_type = pc_type_proc(NULL);  /* void, no params */
            pc_symbol_t *init_sym = pc_symtab_add(p->symtab,
                                                   init_name ? init_name : "_init",
                                                   PC_SYM_PROCEDURE, init_type);
            if (init_sym) init_sym->is_defined = true;

            pc_ast_t *init_decl = pc_ast_alloc(PC_AST_PROC_DECL);
            init_decl->name = init_name;
            init_decl->type = init_type;
            init_decl->sym = init_sym;
            init_decl->tok = p->current;
            pc_ast_t *init_body = pc_ast_alloc(PC_AST_BLOCK);
            init_body->body = body_compound;
            init_decl->body = init_body;
            add_child(unit->impl_block, init_decl);

            /* Also surface a forward declaration in the interface so the
             * .sym file exports `<unitname>_init` and host programs can
             * resolve and call it via `uses <unitname>`.  Without this,
             * the init proc would be a dead export.  Future work: have
             * crt0 walk a registry of unit init procs and call them
             * automatically before main. */
            if (unit->body) {
                pc_ast_t *iface_decl = pc_ast_alloc(PC_AST_PROC_DECL);
                /* Its own copy: pc_ast_free frees each node's name. */
                iface_decl->name = init_name ? strdup(init_name) : NULL;
                iface_decl->type = init_type;
                iface_decl->sym = init_sym;
                iface_decl->tok = p->current;
                add_child(unit->body, iface_decl);
            }
        }
    }

    /* END . — but the unit-init block's END already closes the unit
     * in ORCA-P style, leaving only DOT to consume. */
    if (!init_block_consumed_end) expect(p, PC_TOK_END);
    expect(p, PC_TOK_DOT);
    return unit;
}

/*===========================================================================
 * Symbol File Import (for uses clause)
 *===========================================================================*/

/* Iteration 10: unit-alias resolver consolidated into symbols.c —
   see pc_resolve_unit_alias().  Both parser.c and sema.c share the
   single canonical alias table. */

static FILE *try_open_sym(pc_parser_t *p, const char *unit_name,
                          char *path_buf, size_t path_buf_sz) {
    FILE *f = NULL;

    /* Try current directory */
    snprintf(path_buf, path_buf_sz, "%s.sym", unit_name);
    f = fopen(path_buf, "r");

    /* Iterate every -I path.  Previously only one was honored. */
    for (int i = 0; !f && i < p->sym_search_count; i++) {
        if (!p->sym_search_paths[i]) continue;
        snprintf(path_buf, path_buf_sz, "%s/%s.sym",
                 p->sym_search_paths[i], unit_name);
        f = fopen(path_buf, "r");
    }

    /* Try source file directory */
    if (!f && p->source_filename) {
        const char *slash = strrchr(p->source_filename, '/');
        const char *bslash = strrchr(p->source_filename, '\\');
        const char *sep = slash > bslash ? slash : bslash;
        if (sep) {
            int dir_len = (int)(sep - p->source_filename);
            snprintf(path_buf, path_buf_sz, "%.*s/%s.sym",
                     dir_len, p->source_filename, unit_name);
            f = fopen(path_buf, "r");
        }
    }
    return f;
}

/* Parse `tag:size:var[,tag:size:var]...` into ft->params[]; empty means no
 * parameters. */
static void pc_parse_signature(pc_type_t *ft, const char *sig) {
    if (!ft || !sig) return;
    while (*sig && ft->param_count < PC_MAX_PARAMS) {
        char tag[32];
        int size = 0, isvar = 0, n = 0;
        if (sscanf(sig, "%31[^:]:%d:%d%n", tag, &size, &isvar, &n) < 3) break;
        ft->params[ft->param_count].name = NULL;
        ft->params[ft->param_count].type = pc_type_from_tag(tag, size);
        ft->params[ft->param_count].is_var = (isvar != 0);
        ft->params[ft->param_count].sym = NULL;
        ft->param_count++;
        sig += n;
        if (*sig == ',') sig++;
        else break;
    }
}

/* A record the reader cannot interpret is an error naming the unit and the line,
 * not a silently skipped declaration: with the format versioned there is no
 * older writer whose records could legitimately look different. */
static void sym_bad_record(pc_parser_t *p, const char *unit_name, const char *line) {
    fprintf(stderr, "%s: error: malformed record in %s.sym: %.160s\n",
            p->source_filename ? p->source_filename : "pciigs", unit_name, line);
    p->error_count++;
}

/* Ledger PC-unit-source.  MPW IIgs Pascal compiles a used unit's interface from its source:
 * SetStart `uses ..., CDEVIntF` and its makefile never compiles CDevIntf.p, which sits beside
 * SetStart.p.  pciigs resolved `uses` through .sym files only, so the unit's constants were
 * undeclared.  When no .sym is found, a file <unit>.p or <unit>.pas (any letter case) in the
 * source's directory is compiled, by this same pciigs with the same -I paths, into the unit
 * directory the driver gave (the output's directory, already on the search path), and the
 * .sym it writes is read.  PCIIGS_UNIT_DEPTH bounds a chain of such units. */
static const char *g_self_exe, *g_unit_dir;

void pc_parser_set_unit_builder(const char *self_exe, const char *unit_dir) {
    g_self_exe = self_exe;
    g_unit_dir = unit_dir;
}

static char *quote_arg(const char *s) {
#ifdef _WIN32
    /* _spawnv joins its arguments into one command line unquoted */
    if (*s && !strpbrk(s, " \t\"")) return strdup(s);
    size_t n = strlen(s);
    char *q = malloc(n * 2 + 3), *o = q;
    if (!q) return NULL;
    *o++ = '"';
    for (const char *c = s; *c; c++) {
        if (*c == '"') *o++ = '\\';
        *o++ = *c;
    }
    *o++ = '"';
    *o = '\0';
    return q;
#else
    return strdup(s);
#endif
}

static bool build_unit_from_source(pc_parser_t *p, const char *unit_name) {
    if (!g_self_exe || !g_unit_dir || !p->source_filename) return false;
    const char *d = getenv("PCIIGS_UNIT_DEPTH");
    int depth = d ? atoi(d) : 0;
    if (depth >= 8) return false;
    const char *slash = strrchr(p->source_filename, '/');
    const char *bslash = strrchr(p->source_filename, '\\');
    const char *sep = slash > bslash ? slash : bslash;
    char dir[512];
    if (sep) snprintf(dir, sizeof dir, "%.*s", (int)(sep - p->source_filename), p->source_filename);
    else snprintf(dir, sizeof dir, ".");
    char src[1024] = "";
    DIR *dh = opendir(dir);
    if (!dh) return false;
    struct dirent *e;
    while ((e = readdir(dh)) != NULL) {
        static const char *const exts[] = { ".p", ".pas" };
        size_t un = strlen(unit_name);
        for (size_t k = 0; k < sizeof exts / sizeof exts[0]; k++) {
            if (strlen(e->d_name) == un + strlen(exts[k]) &&
                strncasecmp(e->d_name, unit_name, un) == 0 &&
                strcasecmp(e->d_name + un, exts[k]) == 0) {
                snprintf(src, sizeof src, "%s/%s", dir, e->d_name);
                break;
            }
        }
        if (*src) break;
    }
    closedir(dh);
    if (!*src) return false;

    char out[1024];
    snprintf(out, sizeof out, "%s/%s.unit.s", g_unit_dir, unit_name);
    const char *args[2 * PC_MAX_SYM_SEARCH + 6];
    int n = 0;
    args[n++] = g_self_exe;
    for (int i = 0; i < p->sym_search_count; i++) {
        if (!p->sym_search_paths[i]) continue;
        args[n++] = "-I";
        args[n++] = p->sym_search_paths[i];
    }
    args[n++] = "-o";
    args[n++] = out;
    args[n++] = src;
    char *qv[2 * PC_MAX_SYM_SEARCH + 6];
    for (int i = 0; i < n; i++) qv[i] = quote_arg(args[i]);
    qv[n] = NULL;

    static char env[64];   /* putenv keeps the pointer */
    snprintf(env, sizeof env, "PCIIGS_UNIT_DEPTH=%d", depth + 1);
    putenv(env);
    int rc;
#ifdef _WIN32
    rc = (int)_spawnvp(_P_WAIT, g_self_exe, (const char *const *)qv);
#else
    pid_t pid = fork();
    if (pid == 0) { execvp(g_self_exe, qv); _exit(127); }
    int st = 0;
    rc = (pid > 0 && waitpid(pid, &st, 0) == pid && WIFEXITED(st)) ? WEXITSTATUS(st) : 1;
#endif
    snprintf(env, sizeof env, "PCIIGS_UNIT_DEPTH=%d", depth);
    putenv(env);
    for (int i = 0; i < n; i++) free(qv[i]);
    return rc == 0;
}

static void import_sym_file(pc_parser_t *p, const char *unit_name) {
    char sym_path[512];
    FILE *f = try_open_sym(p, unit_name, sym_path, sizeof(sym_path));
    if (!f && build_unit_from_source(p, unit_name))   /* PC-unit-source */
        f = try_open_sym(p, unit_name, sym_path, sizeof(sym_path));

    /* If the literal unit name didn't resolve, try an APW alias. */
    if (!f) {
        const char *alias = pc_resolve_unit_alias(unit_name);
        if (alias) {
            f = try_open_sym(p, alias, sym_path, sizeof(sym_path));
        }
    }

    if (!f) {
        /* Warning only — unit may not have a .sym file yet */
        return;
    }

    {
        char err[768];
        if (!pc_sym_check_header(f, unit_name, sym_path, err, sizeof err)) {
            fprintf(stderr, "%s: error: %s\n",
                    p->source_filename ? p->source_filename : "pciigs", err);
            p->error_count++;
            fclose(f);
            return;
        }
    }

    char *line = NULL;
    size_t line_cap = 0;
    /* TYPE base references, bound after the whole file is read. */
    struct { pc_type_t *t; char *ref; } *pend = NULL;
    size_t npend = 0, cap_pend = 0;
    while (pc_sym_read_line(f, &line, &line_cap)) {
        if (strncmp(line, "PROC;", 5) == 0) {
            char name[256];
            const char *sig = "";   /* rest of the line, unbounded */
            int param_bytes = 0, at = 0;
            if (sscanf(line + 5, "%255[^;];%d;%n",
                       name, &param_bytes, &at) >= 1) {
                if (at > 0) sig = line + 5 + at;
                pc_type_t *proc_type = pc_type_proc(NULL);
                pc_parse_signature(proc_type, sig);   /* ledger PC-05 */
                pc_symbol_t *sym = pc_symtab_add(p->symtab, name,
                                                  PC_SYM_PROCEDURE, proc_type);
                if (sym) {
                    sym->is_extern = true;
                    sym->scope_level = 0;
                }
            }
        } else if (strncmp(line, "FUNC;", 5) == 0) {
            char name[256];
            char ret_tag[32];
            const char *sig = "";   /* rest of the line, unbounded */
            int ret_size = 2, param_bytes = 0, at = 0;
            ret_tag[0] = 0;
            int nf = sscanf(line + 5, "%255[^;];%d;%d;%31[^;];%n",
                            name, &ret_size, &param_bytes, ret_tag, &at);
            if (nf >= 4 && at > 0) sig = line + 5 + at;
            pc_type_t *ret_type = (nf >= 4) ? pc_type_from_tag(ret_tag, ret_size)
                                            : NULL;
            if (!ret_type) {
                sym_bad_record(p, unit_name, line);
            } else {
                pc_type_t *func_type = pc_type_proc(ret_type);
                pc_parse_signature(func_type, sig);
                pc_symbol_t *sym = pc_symtab_add(p->symtab, name,
                                                  PC_SYM_FUNCTION, func_type);
                if (sym) {
                    sym->is_extern = true;
                    sym->scope_level = 0;
                }
            }
        } else if (strncmp(line, "TOOL;", 5) == 0 || strncmp(line, "PRODOS;", 7) == 0) {
            /* Ledger PC-sym-tool (format 5): TOOL;name;$tsfn or
             * PRODOS;name;$20NN after the routine's PROC/FUNC record.  The
             * call is a toolbox / GS/OS dispatch, not a JSL to the name. */
            bool tool = line[0] == 'T';
            char name[256];
            unsigned num = 0;
            pc_symbol_t *sym = NULL;
            if (sscanf(line + (tool ? 5 : 7), "%255[^;];$%x", name, &num) == 2)
                sym = pc_symtab_lookup(p->symtab, name);
            if (!sym || (sym->kind != PC_SYM_PROCEDURE && sym->kind != PC_SYM_FUNCTION)) {
                sym_bad_record(p, unit_name, line);
            } else if (tool) {
                sym->is_tool = true;
                sym->tool_num = (int)num;
                sym->is_extern = false;
            } else {
                sym->is_prodos = true;
                sym->prodos_num = (int)num;
                sym->is_extern = false;
            }
        } else if (strncmp(line, "VAR;", 4) == 0) {
            /* VAR;name;size;typeref (format 3): the declared type as a
             * reference (kind tag, size, declared name, inline structure of an
             * anonymous array/pointer/set); see pc_sym_parse_typeref. */
            char name[256];
            int size = 0, at = 0;
            pc_type_t *var_type = NULL;
            if (sscanf(line + 4, "%255[^;];%d;%n", name, &size, &at) >= 2 && at > 0 &&
                !pc_sym_parse_typeref(p->symtab, line + 4 + at,
                                      strlen(line + 4 + at), &var_type))
                var_type = NULL;
            if (!var_type) {
                sym_bad_record(p, unit_name, line);
            } else {
                pc_symbol_t *sym = pc_symtab_add(p->symtab, name,
                                                  PC_SYM_VARIABLE, var_type);
                if (sym) {
                    sym->is_extern = true;
                    sym->scope_level = 0;
                }
            }
        } else if (strncmp(line, "CONST;", 6) == 0) {
            char name[256];
            long long value = 0;
            if (sscanf(line + 6, "%255[^;];%lld", name, &value) >= 1) {
                pc_type_t *const_type = (value < -32768 || value > 32767)
                                        ? pc_type_longint() : pc_type_integer();
                pc_symbol_t *sym = pc_symtab_add(p->symtab, name,
                                                  PC_SYM_CONSTANT, const_type);
                if (sym) {
                    sym->const_value = (int64_t)value;
                    sym->scope_level = 0;
                }
            }
        } else if (strncmp(line, "TYPE;", 5) == 0) {
            /* TYPE;name;kindtag;size;base;low;high (format 3).  base is the
             * type reference of the pointee / element / set base; it is bound
             * after the whole file is read, because a pointer may name a type
             * declared after it (`PNode = ^Node`).  low..high are the array
             * bounds.  Record fields come from the REC record that follows. */
            char name[256], tag[32];
            int size = 0, at = 0;
            pc_type_kind_t kind;
            if (sscanf(line + 5, "%255[^;];%31[^;];%d;%n", name, tag, &size, &at) < 3 ||
                at <= 0 || !pc_kind_from_tag(tag, &kind)) {
                sym_bad_record(p, unit_name, line);
                continue;
            }
            const char *base = line + 5 + at;
            const char *base_end = strchr(base, ';');
            int lo = 0, hi = 0;
            if (!base_end || sscanf(base_end + 1, "%d;%d", &lo, &hi) != 2) {
                sym_bad_record(p, unit_name, line);
                continue;
            }
            pc_type_t *t = pc_type_alloc();
            if (!t) continue;
            t->kind = kind;
            t->size = size;
            t->tag = strdup(name);
            t->low_bound = lo;
            t->high_bound = hi;
            if (kind == PC_TYPE_ARRAY)
                t->index_type = pc_type_subrange(pc_type_integer(), lo, hi);
            if (base_end > base) {
                if (npend == cap_pend) {
                    cap_pend = cap_pend ? cap_pend * 2 : 32;
                    pend = realloc(pend, cap_pend * sizeof *pend);
                }
                pend[npend].t = t;
                pend[npend].ref = strndup(base, (size_t)(base_end - base));
                npend++;
            }
            pc_symbol_t *sym = pc_symtab_add(p->symtab, name,
                                              PC_SYM_TYPE, t);
            if (sym) sym->scope_level = 0;
        } else if (strncmp(line, "REC;", 4) == 0) {
            /* REC;<name>;<field1>:<size>;<field2>:<size>;...
               Look up the record type by name (registered by TYPE;
               line above) and append fields using the explicit per-field
               size from the .sym line.

               Previously: passed NULL as ftype to pc_type_add_field, but
               pc_type_add_field's `f->offset = rec->size; rec->size +=
               ftype ? ftype->size : 0;` then captured the record's
               pre-existing size (set from the TYPE; line) as every
               field's offset and never grew it.  Result: all fields
               landed at the same offset (= total record size), one past
               the end.  Field reads/writes from a `uses`-imported record
               type silently corrupted adjacent memory.

               Fix: reset rec->size to 0 before populating fields, then
               build per-field placeholder types with the explicit size
               (size 1 → char, 2 → integer, 4 → longint, else integer
               fallback) so pc_type_add_field accumulates offsets and
               size correctly.  When the import then completes, rec->size
               should equal the original size from the TYPE; line (sanity
               check). */
            char name[256];
            if (sscanf(line + 4, "%255[^;]", name) == 1) {
                pc_symbol_t *s = pc_symtab_lookup(p->symtab, name);
                if (s && s->type && s->type->kind == PC_TYPE_RECORD) {
                    int original_size = s->type->size;
                    int rec_end = 0;   /* the furthest field end: variant arms overlap */
                    s->type->size = 0;
                    s->type->field_count = 0;
                    const char *rest = line + 4 + strlen(name);
                    while (*rest == ';') rest++;
                    while (*rest) {
                        /* field entry: name@offset:kindtag:size:typename, up to ';'
                         * (format 4, PC-packed: the offset keeps variant arms overlapping) */
                        char fname[128];
                        const char *colon = strchr(rest, ':');
                        const char *semi = strchr(rest, ';');
                        size_t flen = colon ? (size_t)(colon - rest) : 0;
                        pc_type_t *ftype = NULL;
                        if (!colon || (semi && semi < colon) || flen == 0 ||
                            flen >= sizeof fname) {
                            sym_bad_record(p, unit_name, line);
                            break;
                        }
                        memcpy(fname, rest, flen);
                        fname[flen] = '\0';
                        char *at = strchr(fname, '@');
                        long foff = -1;
                        if (at) {
                            char *e;
                            foff = strtol(at + 1, &e, 10);
                            if (e == at + 1 || *e || foff < 0) {
                                sym_bad_record(p, unit_name, line);
                                break;
                            }
                            *at = '\0';
                        }
                        size_t elen = semi ? (size_t)(semi - colon - 1) : strlen(colon + 1);
                        if (!pc_sym_parse_typeref(p->symtab, colon + 1, elen, &ftype) ||
                            !ftype) {
                            sym_bad_record(p, unit_name, line);
                            break;
                        }
                        {
                            int n = (int)(colon + 1 + elen - rest);
                            if (foff >= 0) s->type->size = (int)foff;   /* lay it at its offset */
                            pc_type_add_field(s->type, strdup(fname), ftype);
                            if (s->type->size > rec_end) rec_end = s->type->size;
                            rest += n;
                            if (*rest == ';') rest++;
                        }
                    }
                    /* Sanity: if the .sym format claimed a different total
                     * size than the field accumulation produced (e.g.
                     * padding, variant records), trust the original. */
                    s->type->size = rec_end;
                    if (s->type->size < original_size)
                        s->type->size = original_size;
                }
            }
        }
    }

    for (size_t i = 0; i < npend; i++) {
        pc_type_t *b = NULL;
        if (pc_sym_parse_typeref(p->symtab, pend[i].ref, strlen(pend[i].ref), &b))
            pend[i].t->base = b;
        else
            sym_bad_record(p, unit_name, pend[i].ref);
        free(pend[i].ref);
    }
    free(pend);
    free(line);
    fclose(f);
}

static pc_ast_t *parse_uses_clause(pc_parser_t *p) {
    if (!match(p, PC_TOK_USES)) return NULL;
    pc_ast_t *uses = pc_ast_alloc(PC_AST_USES_DECL);
    uses->tok = p->current;
    do {
        /* Accept any identifier-shaped token, including scanner-
           promoted keywords that double as unit names (e.g. ProDOS
           is scanner keyword PC_TOK_PRODOS but APW's "USES Types,
           GSOS, ProDOS, ...;" uses it as a unit identifier). */
        if (p->current.start && p->current.length > 0 &&
            !check(p, PC_TOK_SEMICOLON) && !check(p, PC_TOK_COMMA) &&
            !check(p, PC_TOK_EOF)) {
            pc_ast_t *name_node = pc_ast_alloc(PC_AST_IDENT);
            name_node->name = save_name(p);
            next_token(p);
            add_child(uses, name_node);
            /* Import symbols from .sym file into parser symtab */
            import_sym_file(p, name_node->name);
        }
    } while (match(p, PC_TOK_COMMA));
    expect(p, PC_TOK_SEMICOLON);
    pc_sym_rebind(p->symtab);   /* PC-uses-order: any order of the units named */
    return uses;
}

pc_ast_t *pc_parse(pc_parser_t *p) {
    next_token(p);

    /* Branch on top-level keyword: UNIT or PROGRAM.  UNIT is contextual
     * (not a scanner keyword) so we match by raw text — see the comment
     * in scanner.c keywords[] for why. */
    if (check(p, PC_TOK_IDENT) && current_text_is(p, "UNIT"))
        return parse_unit(p);

    pc_ast_t *program = pc_ast_alloc(PC_AST_PROGRAM);
    program->tok = p->current;

    /* PROGRAM name [(file_list)] ; */
    expect(p, PC_TOK_PROGRAM);
    if (check(p, PC_TOK_IDENT)) {
        program->name = save_name(p);
        next_token(p);
    }
    /* Optional file list */
    if (match(p, PC_TOK_LPAREN)) {
        while (!check(p, PC_TOK_RPAREN) && !check(p, PC_TOK_EOF)) {
            if (check(p, PC_TOK_IDENT)) next_token(p);
            if (!match(p, PC_TOK_COMMA)) break;
        }
        expect(p, PC_TOK_RPAREN);
    }
    expect(p, PC_TOK_SEMICOLON);

    /* Optional USES clause */
    pc_ast_t *uses = parse_uses_clause(p);
    if (uses) add_child(program, uses);

    /* Block */
    program->body = parse_block(p);

    /* Final dot */
    expect(p, PC_TOK_DOT);
    return program;
}

/*===========================================================================
 * Parser Lifecycle
 *===========================================================================*/

pc_parser_t *pc_parser_create(pc_scanner_t *scanner) {
    pc_parser_t *p = calloc(1, sizeof(pc_parser_t));
    if (!p) return NULL;
    p->scanner = scanner;
    p->error_count = 0;
    p->symtab = pc_symtab_create();

    /* Register built-in types */
    pc_symtab_add(p->symtab, "integer",  PC_SYM_TYPE, pc_type_integer());
    pc_symtab_add(p->symtab, "longint",  PC_SYM_TYPE, pc_type_longint());
    pc_symtab_add(p->symtab, "real",     PC_SYM_TYPE, pc_type_real());
    pc_symtab_add(p->symtab, "char",     PC_SYM_TYPE, pc_type_char());
    pc_symtab_add(p->symtab, "boolean",  PC_SYM_TYPE, pc_type_boolean());
    pc_symtab_add(p->symtab, "text",     PC_SYM_TYPE, pc_type_text());

    /* Built-in predefined constants.  maxint is standard ISO 7185
       (largest representable Integer); Apple's APW Pascal also
       pre-defines it. */
    {
        pc_symbol_t *mi = pc_symtab_add(p->symtab, "maxint",
                                        PC_SYM_CONSTANT, pc_type_integer());
        if (mi) mi->const_value = 32767;
        pc_symbol_t *mip = pc_symtab_add(p->symtab, "MaxInt",
                                         PC_SYM_CONSTANT, pc_type_integer());
        if (mip) mip->const_value = 32767;
    }

    /* Standard procedures/functions */
    pc_type_t *write_type = pc_type_proc(NULL);
    pc_symtab_add(p->symtab, "write",    PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "writeln",  PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "read",     PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "readln",   PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "new",      PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "dispose",  PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "halt",     PC_SYM_PROCEDURE, write_type);

    pc_type_t *ord_type = pc_type_proc(pc_type_integer());
    pc_symtab_add(p->symtab, "ord",      PC_SYM_FUNCTION, ord_type);
    pc_symtab_add(p->symtab, "chr",      PC_SYM_FUNCTION, pc_type_proc(pc_type_char()));
    pc_symtab_add(p->symtab, "abs",      PC_SYM_FUNCTION, ord_type);
    pc_symtab_add(p->symtab, "sqr",      PC_SYM_FUNCTION, ord_type);
    pc_symtab_add(p->symtab, "succ",     PC_SYM_FUNCTION, ord_type);
    pc_symtab_add(p->symtab, "pred",     PC_SYM_FUNCTION, ord_type);
    pc_symtab_add(p->symtab, "odd",      PC_SYM_FUNCTION, pc_type_proc(pc_type_boolean()));
    /* Ledger PC-mpw-builtins: MPW Pascal's LongInt bit built-ins and ORD4
     * (Teach, FindFileGS).  BAnd/BOr/BXor(a, b: LongInt): LongInt,
     * BNot(a: LongInt): LongInt, ORD4(x): LongInt. */
    pc_type_t *long_fn = pc_type_proc(pc_type_longint());
    pc_symtab_add(p->symtab, "BAnd",     PC_SYM_FUNCTION, long_fn);
    pc_symtab_add(p->symtab, "BOr",      PC_SYM_FUNCTION, long_fn);
    /* Ledger PC-band4: Teach's bAND4 and bOR4, the same two on LongInt. */
    pc_symtab_add(p->symtab, "bAND4",    PC_SYM_FUNCTION, long_fn);
    pc_symtab_add(p->symtab, "bOR4",     PC_SYM_FUNCTION, long_fn);
    pc_symtab_add(p->symtab, "BXor",     PC_SYM_FUNCTION, long_fn);
    pc_symtab_add(p->symtab, "BNot",     PC_SYM_FUNCTION, long_fn);
    pc_symtab_add(p->symtab, "ORD4",     PC_SYM_FUNCTION, long_fn);
    pc_symtab_add(p->symtab, "length",   PC_SYM_FUNCTION, ord_type);
    pc_symtab_add(p->symtab, "sizeof",   PC_SYM_FUNCTION, ord_type);

    /* String functions (Tier 1) */
    pc_type_t *str_type = pc_type_proc(pc_type_string(255));
    pc_symtab_add(p->symtab, "concat",   PC_SYM_FUNCTION, str_type);
    pc_symtab_add(p->symtab, "copy",     PC_SYM_FUNCTION, str_type);
    pc_symtab_add(p->symtab, "pos",      PC_SYM_FUNCTION, ord_type);
    pc_symtab_add(p->symtab, "insert",   PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "delete",   PC_SYM_PROCEDURE, write_type);

    /* Memory operations (Tier 1) */
    pc_symtab_add(p->symtab, "moveleft",  PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "moveright", PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "fillchar",  PC_SYM_PROCEDURE, write_type);

    /* Utility built-ins (Tier 1 + 2) */
    pc_symtab_add(p->symtab, "exit",      PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "inc",       PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "dec",       PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "random",    PC_SYM_FUNCTION, ord_type);
    pc_symtab_add(p->symtab, "randomize", PC_SYM_PROCEDURE, write_type);

    /* File I/O (Tier 1) */
    pc_symtab_add(p->symtab, "assign",    PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "reset",     PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "rewrite",   PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "close",     PC_SYM_PROCEDURE, write_type);
    pc_symtab_add(p->symtab, "eof",       PC_SYM_FUNCTION, pc_type_proc(pc_type_boolean()));
    pc_symtab_add(p->symtab, "eoln",      PC_SYM_FUNCTION, pc_type_proc(pc_type_boolean()));
    pc_symtab_add(p->symtab, "ioresult",  PC_SYM_FUNCTION, ord_type);

    /* Ledger PC-13.  These eight had NO symbol-table entry, so a call kept the
     * void type and `pascal_to_cg_type(VOID)` fell through to CG_TYPE_WORD.
     * `n := trunc(r)` therefore pushed a 4-byte long, the assignment saw
     * word-to-word, emitted no conversion, and stored with a single PLA --
     * leaking two bytes per call.  `write(sqrt(x))` dispatched to the INTEGER
     * writer, and `q := sqrt(x)` inserted a bogus word-to-extended conversion.
     *
     * `trunc` and `round` return integer (ISO 7185); the six transcendentals
     * return real, which is 80-bit SANE Extended here (see PC-01). */
    pc_type_t *real_type = pc_type_proc(pc_type_real());
    /* `trunc` goes through ~FTOL, which leaves FOUR bytes on the stack, so it
     * is typed longint here; ISO 7185 calls it integer, but typing it that way
     * makes the assignment pop two of the four and leak the rest.  `round`
     * goes through ~Round, which leaves two, so it stays integer. */
    pc_symtab_add(p->symtab, "trunc",     PC_SYM_FUNCTION,
                  pc_type_proc(pc_type_longint()));
    pc_symtab_add(p->symtab, "round",     PC_SYM_FUNCTION, ord_type);
    pc_symtab_add(p->symtab, "sin",       PC_SYM_FUNCTION, real_type);
    pc_symtab_add(p->symtab, "cos",       PC_SYM_FUNCTION, real_type);
    pc_symtab_add(p->symtab, "sqrt",      PC_SYM_FUNCTION, real_type);
    pc_symtab_add(p->symtab, "exp",       PC_SYM_FUNCTION, real_type);
    pc_symtab_add(p->symtab, "ln",        PC_SYM_FUNCTION, real_type);
    pc_symtab_add(p->symtab, "arctan",    PC_SYM_FUNCTION, real_type);

    return p;
}

void pc_parser_set_sym_search_path(pc_parser_t *p, const char *path) {
    /* Back-compat shim: reset array and append single path. */
    if (!p) return;
    p->sym_search_count = 0;
    if (path) {
        p->sym_search_paths[p->sym_search_count++] = path;
    }
}

void pc_parser_add_sym_search_path(pc_parser_t *p, const char *path) {
    if (!p || !path) return;
    if (p->sym_search_count >= PC_MAX_SYM_SEARCH) {
        fprintf(stderr, "pciigs: fatal: too many -I paths in parser "
                "(limit %d)\n", PC_MAX_SYM_SEARCH);
        exit(2);
    }
    p->sym_search_paths[p->sym_search_count++] = path;
}

void pc_parser_set_source_filename(pc_parser_t *p, const char *path) {
    if (p) p->source_filename = path;
}

void pc_parser_free(pc_parser_t *p) {
    if (!p) return;
    pc_type_pool_free();
    pc_symtab_free(p->symtab);
    free(p);
}

int pc_parser_errors(const pc_parser_t *p) {
    return p->error_count;
}
