/**
 * @file main.c
 * @brief pciigs Pascal Compiler Driver
 *
 * Entry point for the pciigs Pascal cross-compiler targeting Apple IIgs.
 * Compiles Standard Pascal (ISO 7185) with ORCA/Pascal extensions
 * through the shared libcg code generator backend.
 *
 * Pipeline: .pas → scanner → parser → AST → sema → p-code → gen → .s
 */

#include "rosetta_version.h"
#include "rosetta_build_commit.h"   /* ROS-3: --version names the commit */
#include "pc_internal.h"
#include "platform_compat.h"
#include "libcg.h"
#include "libcg_ir.h"
#include "libcg_codegen.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*===========================================================================
 * File I/O
 *===========================================================================*/

static char *read_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "pciigs: error: cannot open '%s'\n", path);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    /* Guard against ftell() failure (-1): a negative size would make
     * malloc(size + 1) allocate malloc(0) and the later buf[n] = '\0'
     * write out of bounds.  Mirror pc_read_include_file's `sz < 0` guard. */
    if (size < 0) { fclose(f); return NULL; }

    char *buf = malloc((size_t)size + 1);
    if (!buf) { fclose(f); return NULL; }

    size_t n = fread(buf, 1, size, f);
    buf[n] = '\0';
    fclose(f);

    if (out_len) *out_len = n;
    return buf;
}

/*===========================================================================
 * Argument Parsing
 *===========================================================================*/

int pc_parse_args(int argc, char **argv, pc_options_t *opts) {
    memset(opts, 0, sizeof(*opts));

    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-') {
            if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
                opts->output_file = argv[++i];
            } else if (strcmp(argv[i], "-O0") == 0) {
                opts->opt_level = 0;
            } else if (strcmp(argv[i], "-O1") == 0 || strcmp(argv[i], "-O") == 0) {
                opts->opt_level = 1;
            } else if (strcmp(argv[i], "-O2") == 0) {
                opts->opt_level = 2;
            } else if (strcmp(argv[i], "-g") == 0) {
                opts->debug_info = true;
            } else if (strcmp(argv[i], "-ffixed") == 0) {
                opts->fixed_point = true;
            } else if (strcmp(argv[i], "--interface-unit") == 0) {
                opts->interface_unit = true;
            } else if (strcmp(argv[i], "--dump-tokens") == 0) {
                opts->dump_tokens = true;
            } else if (strcmp(argv[i], "--dump-ast") == 0) {
                opts->dump_ast = true;
            } else if (strcmp(argv[i], "--dump-ir-json") == 0 && i + 1 < argc) {
                opts->dump_ir_json = argv[++i];
            } else if (strcmp(argv[i], "--dump-ir") == 0) {
                opts->dump_ir = true;
            } else if (strcmp(argv[i], "-I") == 0 && i + 1 < argc) {
                if (opts->sym_search_count >= PC_MAX_SYM_SEARCH) {
                    fprintf(stderr, "pciigs: fatal: too many -I paths "
                            "(limit %d)\n", PC_MAX_SYM_SEARCH);
                    return 2;
                }
                opts->sym_search_paths[opts->sym_search_count++] = argv[++i];
            } else if (strcmp(argv[i], "--version") == 0) {
                printf("pciigs %s (Rosetta Pascal Compiler)\n", PCIIGS_VERSION_STRING);
                printf("  using libcg %s\n", libcg_version());
                printf("commit %s\n", ROSETTA_GIT_COMMIT);
                return 1;
            } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
                printf("Usage: pciigs [options] input.pas\n");
                printf("Options:\n");
                printf("  -o file       Output assembly file (.s)\n");
                printf("  -O0/-O1/-O2   Optimization level\n");
                printf("  -g            Emit debug information\n");
                printf("  -ffixed       Use 16.16 fixed-point instead of SANE float\n");
        printf("  --interface-unit  Unit declares external routines (APW syntax compatible\n"
               "                unit): bodiless interface routines are not an error\n");
                printf("  --dump-tokens Show token stream\n");
                printf("  --dump-ast    Show parse tree\n");
                printf("  --dump-ir     Show p-code IR\n");
                printf("  -I dir        Symbol file search path (for uses clause)\n");
                printf("  --version     Show version\n");
                return 1;
            } else {
                fprintf(stderr, "pciigs: warning: unknown option '%s'\n", argv[i]);
            }
        } else {
            if (!opts->input_file)
                opts->input_file = argv[i];
        }
    }

    if (!opts->input_file) {
        fprintf(stderr, "pciigs: error: no input file\n");
        return -1;
    }

    /* Ledger P-iface.  The ORCA/MPW interface units (Types, QuickDraw, Controls ...,
     * apps/pciigs/include/orca built to .sym by scripts/build_orca_units.py) are searched
     * after the -I paths, as cciigs searches include/orca after its own: GS/OS's Pascal
     * sources `USES Types, Controls` with no -I for them.  PCIIGS_UNITS overrides it. */
    /* Ledger PC-unit-source.  A used unit with no .sym is compiled from its source beside
     * the program into the output's directory, which is searched before the system units. */
    static char unit_dir[1024];
    {
        const char *o = opts->output_file ? opts->output_file : "";
        const char *sl = strrchr(o, '/'), *bs = strrchr(o, '\\');
        const char *sep = sl > bs ? sl : bs;
        if (sep) snprintf(unit_dir, sizeof unit_dir, "%.*s", (int)(sep - o), o);
        else snprintf(unit_dir, sizeof unit_dir, ".");
    }
    if (opts->sym_search_count < PC_MAX_SYM_SEARCH)
        opts->sym_search_paths[opts->sym_search_count++] = unit_dir;
    pc_parser_set_unit_builder(argv[0], unit_dir);

    const char *units = getenv("PCIIGS_UNITS");
#ifdef PCIIGS_SYSTEM_UNIT_DIR
    if (!units || !*units) units = PCIIGS_SYSTEM_UNIT_DIR;
#endif
    if (units && *units && opts->sym_search_count < PC_MAX_SYM_SEARCH)
        opts->sym_search_paths[opts->sym_search_count++] = units;
    return 0;
}

/*===========================================================================
 * Token Dump
 *===========================================================================*/

static void dump_tokens(const char *source, size_t length, const char *filename) {
    pc_scanner_t scanner;
    pc_scanner_init(&scanner, source, length, filename);

    printf("=== Token Stream ===\n");
    for (;;) {
        pc_token_t tok = pc_scan(&scanner);
        if (tok.type == PC_TOK_EOF) break;

        char *text = pc_token_text(&tok);
        printf("  %3d:%-3d %-15s %s\n",
               tok.line, tok.col, pc_token_name(tok.type), text);
        free(text);
    }
    printf("=== End Tokens ===\n\n");
    pc_scanner_free(&scanner);
}

/*===========================================================================
 * AST Dump
 *===========================================================================*/

static void dump_ast_node(pc_ast_t *node, int indent) {
    if (!node) return;
    for (int i = 0; i < indent; i++) printf("  ");

    switch (node->kind) {
        case PC_AST_PROGRAM:
            printf("PROGRAM %s\n", node->name ? node->name : "?");
            break;
        case PC_AST_UNIT:
            printf("UNIT %s\n", node->name ? node->name : "?");
            break;
        case PC_AST_BLOCK:
            printf("BLOCK (%d decls)\n", node->child_count);
            break;
        case PC_AST_VAR_DECL:
            printf("VAR %s : %s\n", node->name ? node->name : "?",
                   pc_type_to_str(node->type));
            break;
        case PC_AST_CONST_DECL:
            printf("CONST %s\n", node->name ? node->name : "?");
            break;
        case PC_AST_TYPE_DECL:
            printf("TYPE %s = %s\n", node->name ? node->name : "?",
                   pc_type_to_str(node->type));
            break;
        case PC_AST_PROC_DECL:
            printf("PROCEDURE %s\n", node->name ? node->name : "?");
            break;
        case PC_AST_FUNC_DECL:
            printf("FUNCTION %s\n", node->name ? node->name : "?");
            break;
        case PC_AST_COMPOUND:
            printf("BEGIN..END (%d stmts)\n", node->child_count);
            break;
        case PC_AST_ASSIGN:
            printf("ASSIGN\n");
            break;
        case PC_AST_IF:
            printf("IF\n");
            break;
        case PC_AST_WHILE:
            printf("WHILE\n");
            break;
        case PC_AST_REPEAT:
            printf("REPEAT\n");
            break;
        case PC_AST_FOR:
            printf("FOR %s %s\n", node->name ? node->name : "?",
                   node->for_downto ? "DOWNTO" : "TO");
            break;
        case PC_AST_CASE:
            printf("CASE\n");
            break;
        case PC_AST_INT_LIT:
            printf("INT %lld\n", (long long)node->val.int_val);
            break;
        case PC_AST_REAL_LIT:
            printf("REAL %g\n", node->val.real_val);
            break;
        case PC_AST_STRING_LIT:
            printf("STRING \"%s\"\n", node->val.str_val ? node->val.str_val : "");
            break;
        case PC_AST_IDENT:
            printf("IDENT %s\n", node->name ? node->name : "?");
            break;
        case PC_AST_BINARY:
            printf("BINARY %s\n", pc_token_name(node->op));
            break;
        case PC_AST_UNARY:
            printf("UNARY %s\n", pc_token_name(node->op));
            break;
        case PC_AST_CALL:
            printf("CALL\n");
            break;
        case PC_AST_PROC_CALL:
            printf("PROC_CALL\n");
            break;
        default:
            printf("NODE kind=%d\n", node->kind);
            break;
    }

    /* Recurse into children */
    if (node->cond) { dump_ast_node(node->cond, indent + 1); }
    if (node->init) { dump_ast_node(node->init, indent + 1); }
    if (node->limit) { dump_ast_node(node->limit, indent + 1); }
    if (node->left) { dump_ast_node(node->left, indent + 1); }
    if (node->right) { dump_ast_node(node->right, indent + 1); }
    if (node->body) { dump_ast_node(node->body, indent + 1); }
    if (node->else_part) { dump_ast_node(node->else_part, indent + 1); }
    if (node->impl_block) { dump_ast_node(node->impl_block, indent + 1); }
    for (int i = 0; i < node->child_count; i++)
        dump_ast_node(node->children[i], indent + 1);
}

/*===========================================================================
 * Compiler Pipeline
 *===========================================================================*/

int pc_compile(const pc_options_t *opts) {
    /* Read source file */
    size_t src_len = 0;
    char *source = read_file(opts->input_file, &src_len);
    if (!source) return 1;

    /* Token dump mode */
    if (opts->dump_tokens) {
        dump_tokens(source, src_len, opts->input_file);
        free(source);
        return 0;
    }

    /* Initialize type system */
    pc_types_init();

    /* Scan + Parse */
    pc_scanner_t scanner;
    pc_scanner_init(&scanner, source, src_len, opts->input_file);

    /* Reuse -I paths for both .sym lookup (uses clause) and $I includes. */
    if (opts->sym_search_count > 0) {
        pc_scanner_set_include_dirs(&scanner, opts->sym_search_paths,
                                    opts->sym_search_count);
    }

    pc_parser_t *parser = pc_parser_create(&scanner);
    if (!parser) {
        free(source);
        return 1;
    }
    for (int si = 0; si < opts->sym_search_count; si++) {
        pc_parser_add_sym_search_path(parser, opts->sym_search_paths[si]);
    }
    pc_parser_set_source_filename(parser, opts->input_file);

    pc_ast_t *ast = pc_parse(parser);
    int parse_errors = pc_parser_errors(parser);

    if (opts->dump_ast && ast) {
        printf("=== AST ===\n");
        dump_ast_node(ast, 0);
        printf("=== End AST ===\n\n");
    }

    if (parse_errors > 0) {
        fprintf(stderr, "pciigs: %d parse error(s)\n", parse_errors);
        pc_ast_free(ast);
        pc_parser_free(parser);
        pc_scanner_free(&scanner);
        free(source);
        return 1;
    }

    /* Set up code generator */
    cg_config_t config = CG_CONFIG_DEFAULT;
    config.opt_level = opts->opt_level;
    config.optimize = opts->opt_level > 0;
    config.native_peephole = opts->opt_level > 0;
    config.debug_info = opts->debug_info;
    config.pascal_strings = true;
    config.fixed_point = opts->fixed_point;

    cg_builder_t *builder = cg_builder_create(&config);
    if (!builder) {
        pc_ast_free(ast);
        pc_parser_free(parser);
        pc_scanner_free(&scanner);
        free(source);
        return 1;
    }

    /* Compute output path early (needed by sema for .sym file generation) */
    const char *out_path = opts->output_file;
    char default_out[256];
    if (!out_path) {
        /* Replace .pas with .s */
        const char *dot = strrchr(opts->input_file, '.');
        if (dot) {
            int base_len = (int)(dot - opts->input_file);
            snprintf(default_out, sizeof(default_out), "%.*s.s",
                     base_len, opts->input_file);
        } else {
            snprintf(default_out, sizeof(default_out), "%s.s", opts->input_file);
        }
        out_path = default_out;
    }

    /* Semantic analysis and p-code emission */
    pc_sema_set_interface_unit(opts->interface_unit);
    int sema_errors = pc_sema_emit(ast, builder, opts->input_file,
                                    out_path,
                                    opts->sym_search_paths,
                                    opts->sym_search_count);

    if (opts->dump_ir_json) {
        FILE *jf = (strcmp(opts->dump_ir_json, "-") == 0)
                 ? stdout : fopen(opts->dump_ir_json, "wb");
        if (!jf) {
            fprintf(stderr, "pciigs: cannot write IR JSON to %s\n",
                    opts->dump_ir_json);
        } else {
            cg_dump_ir_json(builder, jf);
            if (jf != stdout) fclose(jf);
        }
    }
    if (opts->dump_ir) {
        printf("=== P-code IR ===\n");
        cg_dump_ir(builder, stdout);
        printf("=== End IR ===\n\n");
    }

    const char *cg_over = cg_builder_overflow(builder);
    if (cg_over) {
        /* Ledger CC-07: libcg DROPPED a declaration at a capacity limit. */
        fprintf(stderr, "pciigs: error: too many %s for the code generator\n",
                cg_over);
        sema_errors++;
    }
    if (sema_errors > 0) {
        fprintf(stderr, "pciigs: %d semantic error(s)\n", sema_errors);
        cg_builder_free(builder);
        pc_ast_free(ast);
        pc_parser_free(parser);
        pc_scanner_free(&scanner);
        free(source);
        return 1;
    }

    FILE *output = fopen(out_path, "w");
    if (!output) {
        fprintf(stderr, "pciigs: error: cannot create '%s'\n", out_path);
        cg_builder_free(builder);
        pc_ast_free(ast);
        pc_parser_free(parser);
        pc_scanner_free(&scanner);
        free(source);
        return 1;
    }

    fprintf(output, "; Generated by pciigs %s - do not edit\n",
            libcg_version());
    int gen_errors = cg_generate(builder, output);
    fclose(output);

    if (gen_errors == 0)
        printf("pciigs: %s -> %s\n", opts->input_file, out_path);
    else
        fprintf(stderr, "pciigs: %d code generation error(s)\n", gen_errors);

    /* Cleanup */
    cg_builder_free(builder);
    pc_ast_free(ast);
    pc_parser_free(parser);
    pc_scanner_free(&scanner);
    free(source);
    return gen_errors;
}

/*===========================================================================
 * Main Entry Point
 *===========================================================================*/

int main(int argc, char **argv) {
    pc_options_t opts;
    int rc = pc_parse_args(argc, argv, &opts);
    if (rc != 0) return rc < 0 ? 1 : 0;
    return pc_compile(&opts);
}
