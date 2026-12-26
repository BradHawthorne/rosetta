/*
 * dir_disabled.c - Preserved Dead Code (NOT COMPILED)
 *
 * This file contains disabled advanced directive implementations
 * that were behind #if 0 in the original monolithic directives.c.
 * They are preserved here for future reference and potential
 * re-enablement when the required codegen_t fields are added.
 *
 * Part of Project Rosetta v2.0.0 - asmiigs assembler
 */
#if 0  /* Disabled: Advanced directives require more codegen_t fields */
        case DIR_ASSUME: {
            /* ASSUME reg:value[,reg:value...] - Register assumptions
             *
             * Tells the assembler to assume certain register values for
             * optimization. Helps with:
             * - Direct page addressing (D register)
             * - Data bank addressing (B register)
             * - Accumulator/index widths (M/X flags)
             *
             * Syntax: ASSUME D:$2000           ; DP at $2000
             *         ASSUME B:$01             ; Data bank 1
             *         ASSUME M:8,X:16          ; 8-bit A, 16-bit X/Y
             *         ASSUME D:NOTHING         ; Unknown DP
             */
            if (!operand || !*operand) {
                report_error(gen, "ASSUME requires reg:value");
                break;
            }

            char *work = strdup(operand);
            char *token = strtok(work, ",");

            while (token) {
                /* Trim whitespace */
                while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                /* Parse reg:value */
                char *colon = strchr(token, ':');
                if (!colon) {
                    report_error(gen, "ASSUME: expected reg:value, got '%s'", token);
                    token = strtok(NULL, ",");
                    continue;
                }

                *colon = '\0';
                char *reg = token;
                char *value = colon + 1;

                /* Trim register name */
                while (*reg && DIR_ISSPACE(*reg)) reg++;  /* Iteration 56 */
                end = reg + strlen(reg) - 1;
                while (end > reg && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                /* Trim value */
                while (*value && DIR_ISSPACE(*value)) value++;  /* Iteration 56 */
                end = value + strlen(value) - 1;
                while (end > value && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                /* Handle each register type */
                if (strcasecmp(reg, "D") == 0 || strcasecmp(reg, "DP") == 0) {
                    /* Direct page register */
                    if (strcasecmp(value, "NOTHING") == 0 ||
                        strcasecmp(value, "UNKNOWN") == 0) {
                        gen->dp_known = false;
                        gen->dp_base = 0;
                    } else {
                        expr_evaluate(value, &expr_ctx, &expr_result);
                        gen->dp_base = expr_result.value & 0xFF00;
                        gen->dp_known = true;
                        symtab_define(gen->symbols, "__DP__", gen->dp_base,
                                     SYM_CONSTANT, 0);
                    }
                } else if (strcasecmp(reg, "B") == 0 || strcasecmp(reg, "DBR") == 0) {
                    /* Data bank register */
                    if (strcasecmp(value, "NOTHING") == 0 ||
                        strcasecmp(value, "UNKNOWN") == 0) {
                        gen->dbr_known = false;
                        gen->data_bank = 0;
                    } else {
                        expr_evaluate(value, &expr_ctx, &expr_result);
                        gen->data_bank = expr_result.value & 0xFF;
                        gen->dbr_known = true;
                        symtab_define(gen->symbols, "__DBR__", gen->data_bank,
                                     SYM_CONSTANT, 0);
                    }
                } else if (strcasecmp(reg, "M") == 0 || strcasecmp(reg, "A") == 0) {
                    /* Accumulator width */
                    if (strcmp(value, "8") == 0) {
                        gen->m_flag = true;
                    } else if (strcmp(value, "16") == 0) {
                        gen->m_flag = false;
                    } else {
                        report_error(gen, "ASSUME M: expected 8 or 16");
                    }
                } else if (strcasecmp(reg, "X") == 0 || strcasecmp(reg, "I") == 0) {
                    /* Index register width */
                    if (strcmp(value, "8") == 0) {
                        gen->x_flag = true;
                    } else if (strcmp(value, "16") == 0) {
                        gen->x_flag = false;
                    } else {
                        report_error(gen, "ASSUME X: expected 8 or 16");
                    }
                } else if (strcasecmp(reg, "P") == 0 || strcasecmp(reg, "K") == 0 ||
                           strcasecmp(reg, "PBR") == 0) {
                    /* Program bank register */
                    if (strcasecmp(value, "NOTHING") == 0 ||
                        strcasecmp(value, "UNKNOWN") == 0) {
                        gen->pbr_known = false;
                        gen->prog_bank = 0;
                    } else {
                        expr_evaluate(value, &expr_ctx, &expr_result);
                        gen->prog_bank = expr_result.value & 0xFF;
                        gen->pbr_known = true;
                        symtab_define(gen->symbols, "__PBR__", gen->prog_bank,
                                     SYM_CONSTANT, 0);
                    }
                } else {
                    report_warning(gen, "ASSUME: unknown register '%s'", reg);
                }

                *colon = ':';  /* Restore */
                token = strtok(NULL, ",");
            }

            free(work);

            if (gen->pass == 2) {
                printf("; ASSUME %s\n", operand);
            }
            break;
        }

        case DIR_SEGMENT: {
            /* SEGMENT name[,type[,attr[,align]]] - MPW-style segment definition
             *
             * Creates a new OMF segment with MPW-compatible attributes.
             * This is an enhanced version of SEG that supports full
             * MPW segment attribute specification.
             *
             * Type: CODE, DATA, INIT, DP, JUMPTABLE, PATHNAME, PRIV
             * Attr: STATIC, DYNAMIC, PRIVATE, ABSOLUTE, RELOAD, SKIP
             * Align: 0 (byte), 1 ($100), 2 ($10000 bank)
             *
             * Syntax: SEGMENT MyCode,CODE,STATIC,0
             *         SEGMENT DataSeg,DATA,DYNAMIC
             *         SEGMENT .A,CODE               ; MPW anonymous segment
             */
            if (!operand || !*operand) {
                report_error(gen, "SEGMENT requires a name");
                break;
            }

            /* Parse segment name and optional attributes */
            char seg_name[64] = {0};
            char seg_type[32] = "CODE";
            char seg_attr[64] = "";
            int seg_align = 0;

            char *work = strdup(operand);
            char *token = strtok(work, ",");
            int field = 0;

            while (token && field < 4) {
                /* Trim whitespace */
                while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                switch (field) {
                    case 0:
                        strncpy(seg_name, token, sizeof(seg_name) - 1);
                        break;
                    case 1:
                        strncpy(seg_type, token, sizeof(seg_type) - 1);
                        break;
                    case 2:
                        strncpy(seg_attr, token, sizeof(seg_attr) - 1);
                        break;
                    case 3:
                        seg_align = atoi(token);
                        break;
                }
                field++;
                token = strtok(NULL, ",");
            }
            free(work);

            /* Convert type string to KIND value - Iteration 60: hash lookup */
            uint16_t kind = lookup_kind_type(seg_type);
            if (kind == 0xFFFF) kind = 0x0000;  /* Default: CODE if unknown */

            /* Parse attributes - Iteration 61: hash lookup replaces 14 strstr() calls */
            uint16_t attr = parse_segment_attrs(seg_attr);

            /* Store segment info */
            gen->segment_kind = kind | attr;
            gen->segment_align = (seg_align < 0) ? 0 : (seg_align > 2) ? 2 : seg_align;
            strncpy(gen->segment_name, seg_name, sizeof(gen->segment_name) - 1);
            gen->in_segment = true;
            gen->func_return_kind = FUNC_RETURN_UNKNOWN;

            /* Define segment start label */
            char start_label[80];
            snprintf(start_label, sizeof(start_label), "%s__START", seg_name);
            symtab_define(gen->symbols, start_label, gen->pc, SYM_LABEL, 0);

            if (gen->pass == 2) {
                printf("; SEGMENT %s (kind=$%04X, align=%d)\n",
                       seg_name, gen->segment_kind, gen->segment_align);
            }
            break;
        }

        case DIR_ENDSEGMENT: {
            /* ENDSEGMENT [name] - End MPW-style segment
             *
             * Closes the current segment and calculates its size.
             * Optional name must match the opening SEGMENT if provided.
             */
            if (!gen->in_segment) {
                report_warning(gen, "ENDSEGMENT without matching SEGMENT");
                break;
            }

            /* Optional name validation */
            if (operand && *operand) {
                char name[64];
                strncpy(name, operand, sizeof(name) - 1);
                name[sizeof(name) - 1] = '\0';
                /* Trim */
                char *end = name + strlen(name) - 1;
                while (end > name && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                if (strcmp(name, gen->segment_name) != 0) {
                    report_warning(gen, "ENDSEGMENT name '%s' doesn't match SEGMENT '%s'",
                                  name, gen->segment_name);
                }
            }

            /* Define segment end and size symbols */
            char end_label[80], size_label[80];
            snprintf(end_label, sizeof(end_label), "%s__END", gen->segment_name);
            snprintf(size_label, sizeof(size_label), "%s__SIZE", gen->segment_name);

            uint32_t start_addr = 0;
            char start_label[80];
            snprintf(start_label, sizeof(start_label), "%s__START", gen->segment_name);
            symbol_t *start_sym = symtab_lookup(gen->symbols, start_label);
            if (start_sym) start_addr = start_sym->value;

            uint32_t seg_size = gen->pc - start_addr;

            symtab_define(gen->symbols, end_label, gen->pc, SYM_LABEL, 0);
            symtab_define(gen->symbols, size_label, seg_size, SYM_CONSTANT, 0);

            gen->in_segment = false;

            if (gen->pass == 2) {
                printf("; ENDSEGMENT %s (size=%u bytes)\n",
                       gen->segment_name, seg_size);
            }
            break;
        }

        case DIR_RDEF: {
            /* RDEF type,id[,name[,flags]] - Begin resource definition
             *
             * Defines a resource for the resource fork. The resource
             * data follows until REND. Resources are collected and
             * can be output to a resource fork file.
             *
             * Type: rIcon, rPicture, rMenu, rWindow, etc. or numeric
             * Flags: LOCKED, PROTECTED, PRELOAD, PURGEABLE, SYSHEAP
             *
             * Syntax: RDEF rIcon,$0001,"App Icon",PRELOAD
             *         RDEF $8001,$0100
             */
            if (!operand || !*operand) {
                report_error(gen, "RDEF requires type,id");
                break;
            }

            /* Parse type, id, name, flags */
            char res_type_str[32] = {0};
            uint32_t res_id = 0;
            char res_name[64] = {0};
            uint16_t res_flags = 0;

            char *work = strdup(operand);
            char *token = strtok(work, ",");
            int field = 0;

            while (token && field < 4) {
                while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                switch (field) {
                    case 0:
                        strncpy(res_type_str, token, sizeof(res_type_str) - 1);
                        break;
                    case 1: {
                        expr_evaluate(token, &expr_ctx, &expr_result);
                        res_id = expr_result.value;
                        break;
                    }
                    case 2:
                        /* Name - strip quotes if present */
                        if (*token == '"' || *token == '\'') {
                            token++;
                            char *q = strchr(token, '"');
                            if (!q) q = strchr(token, '\'');
                            if (q) *q = '\0';
                        }
                        strncpy(res_name, token, sizeof(res_name) - 1);
                        break;
                    case 3:
                        /* Parse flags - Iteration 61: hash lookup */
                        res_flags |= parse_resource_flags(token);
                        break;
                }
                field++;
                token = strtok(NULL, ",");
            }
            free(work);

            /* Convert resource type name to numeric */
            uint32_t res_type = 0;
            if (res_type_str[0] == '$' || DIR_ISDIGIT(res_type_str[0])) {  /* Iteration 56 */
                /* Numeric type */
                expr_evaluate(res_type_str, &expr_ctx, &expr_result);
                res_type = expr_result.value;
            } else {
                /* Named type - convert to IIgs resource type code */
                static const struct { const char *name; uint32_t code; } res_types[] = {
                    {"rIcon", 0x8001}, {"rPicture", 0x8002}, {"rControlList", 0x8003},
                    {"rControlTemplate", 0x8004}, {"rC1InputString", 0x8005},
                    {"rPString", 0x8006}, {"rStringList", 0x8007}, {"rMenuBar", 0x8008},
                    {"rMenu", 0x8009}, {"rMenuItem", 0x800A}, {"rTextForLETextBox2", 0x800B},
                    {"rCtlDefProc", 0x800C}, {"rCtlColorTbl", 0x800D},
                    {"rWindParam1", 0x800E}, {"rWindParam2", 0x800F},
                    {"rWindColor", 0x8010}, {"rTextBlock", 0x8011},
                    {"rStyleBlock", 0x8012}, {"rToolStartup", 0x8013},
                    {"rResName", 0x8014}, {"rAlertString", 0x8015},
                    {"rText", 0x8016}, {"rCodeResource", 0x8017},
                    {"rCDEVCode", 0x8018}, {"rCDEVFlags", 0x8019},
                    {"rTwoRects", 0x801A}, {"rFileType", 0x801B},
                    {"rListRef", 0x801C}, {"rCString", 0x801D},
                    {"rXCMD", 0x801E}, {"rXFCN", 0x801F},
                    {"rErrorString", 0x8020}, {"rKTransTable", 0x8021},
                    {"rWString", 0x8022}, {"rC1OutputString", 0x8023},
                    {"rSoundSample", 0x8024}, {"rTERuler", 0x8025},
                    {"rFSequence", 0x8026}, {"rCursor", 0x8027},
                    {"rVersion", 0x8029}, {"rComment", 0x802A},
                    {"rBundle", 0x802B}, {"rFinderPath", 0x802C},
                    {"rPaletteWindow", 0x802D}, {"rTaggedStrings", 0x802E},
                    {"rPatternList", 0x802F},
                    {NULL, 0}
                };

                for (int i = 0; res_types[i].name; i++) {
                    if (strcasecmp(res_type_str, res_types[i].name) == 0) {
                        res_type = res_types[i].code;
                        break;
                    }
                }

                if (res_type == 0) {
                    report_warning(gen, "Unknown resource type '%s', using as numeric", res_type_str);
                    res_type = 0x8000;  /* Default */
                }
            }

            /* Store resource context */
            gen->in_resource = true;
            gen->res_type = res_type;
            gen->res_id = res_id;
            strncpy(gen->res_name, res_name, sizeof(gen->res_name) - 1);
            gen->res_flags = res_flags;
            gen->res_start = gen->pc;

            if (gen->pass == 2) {
                printf("; RDEF type=$%04X id=$%04X name=\"%s\" flags=$%04X\n",
                       res_type, res_id, res_name, res_flags);
            }
            break;
        }

        case DIR_REND: {
            /* REND - End resource definition
             *
             * Closes the current resource definition and records
             * its size for resource fork generation.
             */
            if (!gen->in_resource) {
                report_error(gen, "REND without matching RDEF");
                break;
            }

            uint32_t res_size = gen->pc - gen->res_start;

            /* Store resource entry for later output */
            if (gen->res_count < 256) {
                gen->resources[gen->res_count].type = gen->res_type;
                gen->resources[gen->res_count].id = gen->res_id;
                strncpy(gen->resources[gen->res_count].name, gen->res_name,
                        sizeof(gen->resources[0].name) - 1);
                gen->resources[gen->res_count].flags = gen->res_flags;
                gen->resources[gen->res_count].offset = gen->res_start;
                gen->resources[gen->res_count].size = res_size;
                gen->res_count++;
            } else {
                report_error(gen, "Too many resources (max 256)");
            }

            gen->in_resource = false;

            if (gen->pass == 2) {
                printf("; REND (size=%u bytes, total resources=%d)\n",
                       res_size, gen->res_count);
            }
            break;
        }

        case DIR_IMPORT_WEAK: {
            /* IMPORTWEAK symbol[,symbol...] - Weak external reference
             *
             * Declares symbols as weak external references. If the symbol
             * is defined elsewhere, that definition is used. If not defined,
             * the symbol resolves to 0 without error.
             *
             * Use cases:
             * - Optional library functions
             * - Plugin/extension APIs
             * - Default implementations that can be overridden
             *
             * Syntax: IMPORTWEAK OptionalFunc
             *         IMPORTWEAK Func1,Func2,Func3
             */
            if (!operand || !*operand) {
                report_error(gen, "IMPORTWEAK requires symbol name(s)");
                break;
            }

            char *work = strdup(operand);
            char *token = strtok(work, ",");

            while (token) {
                /* Trim whitespace */
                while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                if (*token) {
                    /* Define as weak external with special flag */
                    symbol_t *sym = symtab_define(gen->symbols, token, 0, SYM_EXTERNAL, 0);
                    if (sym) {
                        sym->flags |= SYM_FLAG_WEAK;
                        sym->flags |= SYM_FLAG_OPTIONAL;
                    }

                    if (gen->pass == 2 && gen->listing) {
                        fprintf(gen->listing, "; IMPORTWEAK %s\n", token);
                    }
                }

                token = strtok(NULL, ",");
            }

            free(work);
            break;
        }

        case DIR_EXPORT_WEAK: {
            /* EXPORTWEAK symbol[,symbol...] - Weak export
             *
             * Exports symbols with weak binding. A strong definition
             * in another module will override this one.
             *
             * Use cases:
             * - Default implementations
             * - Library fallbacks
             * - Overridable handlers
             *
             * Syntax: EXPORTWEAK DefaultHandler
             *         EXPORTWEAK Func1,Func2
             */
            if (!operand || !*operand) {
                report_error(gen, "EXPORTWEAK requires symbol name(s)");
                break;
            }

            char *work = strdup(operand);
            char *token = strtok(work, ",");

            while (token) {
                /* Trim whitespace */
                while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                if (*token) {
                    /* Look up existing symbol and mark as weak export */
                    symbol_t *sym = symtab_lookup(gen->symbols, token);
                    if (sym) {
                        sym->flags |= SYM_FLAG_EXPORTED;
                        sym->flags |= SYM_FLAG_WEAK;
                    } else {
                        /* Forward declaration with weak export */
                        sym = symtab_define(gen->symbols, token, 0, SYM_LABEL, 0);
                        if (sym) {
                            sym->flags |= SYM_FLAG_EXPORTED;
                            sym->flags |= SYM_FLAG_WEAK;
                            sym->flags |= SYM_FLAG_FORWARD;
                        }
                    }

                    if (gen->pass == 2 && gen->listing) {
                        fprintf(gen->listing, "; EXPORTWEAK %s\n", token);
                    }
                }

                token = strtok(NULL, ",");
            }

            free(work);
            break;
        }

        case DIR_ALIGNFILL: {
            /* ALIGNFILL boundary,fill - Align with custom fill byte
             *
             * Aligns to the specified boundary using a custom fill byte
             * instead of the default (usually $00 or $EA for NOP).
             *
             * Syntax: ALIGNFILL $100,$EA    ; Align to page with NOPs
             *         ALIGNFILL 4,$FF       ; Align to 4 bytes with $FF
             *         ALIGNFILL 256,$00     ; Same as ALIGN $100
             *
             * The fill byte is used for all padding bytes.
             */
            if (!operand || !*operand) {
                report_error(gen, "ALIGNFILL requires boundary,fill");
                break;
            }

            /* Parse boundary and fill byte */
            uint32_t boundary = 0;
            uint8_t fill_byte = 0x00;

            char *comma = strchr(operand, ',');
            if (comma) {
                *comma = '\0';

                /* Parse boundary */
                expr_evaluate(operand, &expr_ctx, &expr_result);
                boundary = expr_result.value;

                /* Parse fill byte */
                expr_evaluate(comma + 1, &expr_ctx, &expr_result);
                fill_byte = expr_result.value & 0xFF;

                *comma = ',';  /* Restore */
            } else {
                /* Just boundary, use default fill */
                expr_evaluate(operand, &expr_ctx, &expr_result);
                boundary = expr_result.value;
            }

            if (boundary == 0 || boundary > 0x10000) {
                report_error(gen, "Invalid alignment boundary: %u", boundary);
                break;
            }

            /* Calculate padding needed */
            uint32_t remainder = gen->pc % boundary;
            if (remainder != 0) {
                uint32_t padding = boundary - remainder;

                /* Emit fill bytes */
                if (gen->pass == 2) {
                    for (uint32_t i = 0; i < padding; i++) {
                        emit_byte(gen, fill_byte);
                    }
                }
                gen->pc += padding;

                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; ALIGNFILL %u,$%02X (%u bytes padding)\n",
                            boundary, fill_byte, padding);
                }
            }
            break;
        }

        case DIR_LREF: {
            /* LREF symbol[,symbol...] - Local reference
             *
             * Marks symbols as local to the current file/segment.
             * These symbols are not exported to the linker but can
             * be used within the same file. This is useful for:
             * - Internal implementation details
             * - File-local helper functions
             * - Module-private data
             *
             * Syntax: LREF private_func
             *         LREF helper1,helper2,helper3
             *         LOCALREF internal_data
             */
            if (!operand || !*operand) {
                report_error(gen, "LREF requires symbol name(s)");
                break;
            }

            char *work = strdup(operand);
            if (!work) {
                report_error(gen, "Memory allocation failed");
                break;
            }

            char *token = strtok(work, ",");
            int count = 0;

            while (token && count < 16) {
                /* Trim whitespace */
                while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                if (*token) {
                    /* Store LREF symbol for later processing */
                    if (gen->lref_count < 16) {
                        strncpy(gen->lref_symbols[gen->lref_count], token,
                                sizeof(gen->lref_symbols[0]) - 1);
                        gen->lref_symbols[gen->lref_count][sizeof(gen->lref_symbols[0]) - 1] = '\0';
                        gen->lref_count++;
                    }

                    /* Mark existing symbol as local (not exported) */
                    symbol_t *sym = symtab_lookup(gen->symbols, token);
                    if (sym) {
                        sym->flags &= ~SYM_FLAG_EXPORTED;  /* Remove export flag */
                        sym->flags |= SYM_FLAG_LOCAL;      /* Add local flag */
                    } else {
                        /* Forward declaration as local */
                        sym = symtab_define(gen->symbols, token, 0, SYM_LABEL, 0);
                        if (sym) {
                            sym->flags |= SYM_FLAG_LOCAL;
                            sym->flags |= SYM_FLAG_FORWARD;
                        }
                    }

                    if (gen->pass == 2 && gen->listing) {
                        fprintf(gen->listing, "; LREF %s\n", token);
                    }
                    count++;
                }

                token = strtok(NULL, ",");
            }

            gen->lref_pending = (gen->lref_count > 0);
            free(work);
            break;
        }

        case DIR_REPEAT: {
            /* REPEAT count - Begin repeat block
             *
             * Repeats the following lines until ENDREP 'count' times.
             * Useful for generating lookup tables, padding, and
             * repetitive data structures.
             *
             * Syntax: REPEAT 256     ; Repeat block 256 times
             *         REPT 10        ; Repeat 10 times
             *         .REPT $80      ; Repeat 128 times
             *
             * The repeat count must be between 1 and 65536.
             * Nested REPEAT blocks are supported up to 8 levels.
             */
            if (!operand || !*operand) {
                report_error(gen, "REPEAT requires count");
                break;
            }

            if (gen->in_repeat && gen->repeat_depth >= 8) {
                report_error(gen, "REPEAT nested too deeply (max 8 levels)");
                break;
            }

            /* Parse repeat count */
            expr_evaluate(operand, &expr_ctx, &expr_result);
            int count = expr_result.value;

            if (count < 1 || count > 65536) {
                report_error(gen, "REPEAT count must be 1-65536, got %d", count);
                break;
            }

            /* Initialize repeat state */
            gen->in_repeat = true;
            gen->repeat_count = count;
            gen->repeat_total = count;
            gen->repeat_start_line = current_line;
            gen->repeat_depth++;

            /* Allocate buffer for repeated content if needed */
            if (!gen->repeat_buffer) {
                gen->repeat_buffer_cap = 4096;
                gen->repeat_buffer = (char *)malloc(gen->repeat_buffer_cap);
                if (!gen->repeat_buffer) {
                    report_error(gen, "Memory allocation failed for REPEAT buffer");
                    gen->in_repeat = false;
                    break;
                }
            }
            gen->repeat_buffer_len = 0;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; REPEAT %d\n", count);
            }
            break;
        }

        case DIR_ENDREP: {
            /* ENDREP - End repeat block
             *
             * Marks the end of a REPEAT block. The content between
             * REPEAT and ENDREP is processed 'count' times.
             *
             * Note: The actual repetition is handled by the parser/main loop
             * which buffers content and replays it. This directive just
             * marks the end and triggers the replay.
             *
             * Syntax: ENDREP
             *         ENDR
             *         ENDREPEAT
             */
            if (!gen->in_repeat) {
                report_error(gen, "ENDREP without matching REPEAT");
                break;
            }

            gen->repeat_depth--;
            if (gen->repeat_depth == 0) {
                gen->in_repeat = false;
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ENDREP (repeated %d times)\n",
                        gen->repeat_total);
            }

            /* Free buffer when done with outermost repeat */
            if (gen->repeat_depth == 0 && gen->repeat_buffer) {
                free(gen->repeat_buffer);
                gen->repeat_buffer = NULL;
                gen->repeat_buffer_len = 0;
                gen->repeat_buffer_cap = 0;
            }
            break;
        }

        case DIR_USING: {
            /* USING segment[,segment...] - Reference external segment
             *
             * Declares that this segment uses symbols from the specified
             * external segment(s). The linker will ensure these segments
             * are available and resolve cross-segment references.
             *
             * Syntax: USING DataSegment
             *         USE Globals,Constants
             *         EXTERN_SEG LibraryCode
             *
             * This generates OMF USING records for the linker.
             */
            if (!operand || !*operand) {
                report_error(gen, "USING requires segment name(s)");
                break;
            }

            char *work = strdup(operand);
            if (!work) {
                report_error(gen, "Memory allocation failed");
                break;
            }

            char *token = strtok(work, ",");
            int count = 0;

            while (token && count < 16) {
                /* Trim whitespace */
                while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                if (*token) {
                    /* Record the USING reference for OMF output */
                    if (gen->using_count < 32) {
                        strncpy(gen->using_segments[gen->using_count], token,
                                sizeof(gen->using_segments[0]) - 1);
                        gen->using_segments[gen->using_count][sizeof(gen->using_segments[0]) - 1] = '\0';
                        gen->using_count++;
                    }

                    if (gen->pass == 2 && gen->listing) {
                        fprintf(gen->listing, "; USING %s\n", token);
                    }
                    count++;
                }

                token = strtok(NULL, ",");
            }

            free(work);
            break;
        }

        case DIR_STRONG: {
            /* STRONG symbol[,symbol...] - Strong external reference
             *
             * Declares that the specified symbol(s) MUST be resolved
             * at link time. Unlike regular external references, strong
             * references cause a link error if undefined.
             *
             * Syntax: STRONG RequiredFunc
             *         REQUIRE GlobalData,InitCode
             *         STRONG_EXTERN CriticalHandler
             *
             * This generates OMF STRONG records for the linker.
             */
            if (!operand || !*operand) {
                report_error(gen, "STRONG requires symbol name(s)");
                break;
            }

            char *work = strdup(operand);
            if (!work) {
                report_error(gen, "Memory allocation failed");
                break;
            }

            char *token = strtok(work, ",");
            int count = 0;

            while (token && count < 16) {
                /* Trim whitespace */
                while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                if (*token) {
                    /* Mark symbol as strong external reference */
                    symbol_t *sym = symtab_lookup(gen->symbols, token);
                    if (!sym) {
                        /* Create forward reference with strong flag */
                        sym = symtab_define(gen->symbols, token, 0, SYM_EXTERNAL, 0);
                    }
                    if (sym) {
                        sym->flags |= SYM_FLAG_STRONG;
                        sym->flags |= SYM_FLAG_EXTERNAL;
                    }

                    if (gen->pass == 2 && gen->listing) {
                        fprintf(gen->listing, "; STRONG %s\n", token);
                    }
                    count++;
                }

                token = strtok(NULL, ",");
            }

            free(work);
            break;
        }

        case DIR_LONGA_ON:
            /* LONGA - Set 16-bit accumulator mode */
            cpu_state_set_longa(&gen->cpu_state, true);  /* LONGA ON = 16-bit (M=0) */
            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; LONGA ON (16-bit accumulator)\n");
            }
            break;

        case DIR_LONGA_OFF:
            /* SHORTA - Set 8-bit accumulator mode */
            cpu_state_set_longa(&gen->cpu_state, false);  /* LONGA OFF = 8-bit (M=1) */
            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; LONGA OFF (8-bit accumulator)\n");
            }
            break;

        case DIR_LONGI_ON:
            /* LONGI/LONGX - Set 16-bit index register mode */
            cpu_state_set_longi(&gen->cpu_state, true);  /* LONGI ON = 16-bit (X=0) */
            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; LONGI ON (16-bit index registers)\n");
            }
            break;

        case DIR_LONGI_OFF:
            /* SHORTI/SHORTX - Set 8-bit index register mode */
            cpu_state_set_longi(&gen->cpu_state, false);  /* LONGI OFF = 8-bit (X=1) */
            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; LONGI OFF (8-bit index registers)\n");
            }
            break;

        case DIR_IMPORT_TYPED: {
            /* IMPORT symbol:type[,symbol:type...]
             *
             * Import external symbols with explicit type information.
             * Types: CODE (function), DATA (variable), ENTRY (entry point),
             *        FAR (long addressing required), NEAR (16-bit addressing)
             *
             * Syntax: IMPORT MyFunc:CODE
             *         IMPORT Table:DATA,Handler:ENTRY
             *         EXTRN LongJump:FAR
             */
            if (!operand || !*operand) {
                report_error(gen, "IMPORT requires symbol:type specification(s)");
                break;
            }

            char *work = strdup(operand);
            if (!work) {
                report_error(gen, "Memory allocation failed");
                break;
            }

            char *token = strtok(work, ",");
            int count = 0;

            while (token && count < 16) {
                /* Trim whitespace */
                while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                if (*token) {
                    /* Parse symbol:type */
                    char *colon = strchr(token, ':');
                    uint8_t sym_flags = SYM_FLAG_EXTERNAL;
                    char sym_name[64];

                    if (colon) {
                        size_t name_len = colon - token;
                        if (name_len >= sizeof(sym_name)) name_len = sizeof(sym_name) - 1;
                        strncpy(sym_name, token, name_len);
                        sym_name[name_len] = '\0';

                        /* Parse type */
                        const char *type_str = colon + 1;
                        while (*type_str && DIR_ISSPACE(*type_str)) type_str++;  /* Iteration 56 */

                        if (strcasecmp(type_str, "CODE") == 0 ||
                            strcasecmp(type_str, "FUNC") == 0) {
                            sym_flags |= SYM_FLAG_CODE;
                        } else if (strcasecmp(type_str, "DATA") == 0 ||
                                   strcasecmp(type_str, "VAR") == 0) {
                            sym_flags |= SYM_FLAG_DATA;
                        } else if (strcasecmp(type_str, "ENTRY") == 0) {
                            sym_flags |= SYM_FLAG_ENTRY;
                        } else if (strcasecmp(type_str, "FAR") == 0 ||
                                   strcasecmp(type_str, "LONG") == 0) {
                            sym_flags |= SYM_FLAG_FAR;
                        } else if (strcasecmp(type_str, "NEAR") == 0 ||
                                   strcasecmp(type_str, "SHORT") == 0) {
                            sym_flags |= SYM_FLAG_NEAR;
                        } else if (strcasecmp(type_str, "WEAK") == 0) {
                            sym_flags |= SYM_FLAG_WEAK;
                        } else {
                            report_warning(gen, "Unknown import type '%s', using default", type_str);
                        }
                    } else {
                        strncpy(sym_name, token, sizeof(sym_name) - 1);
                        sym_name[sizeof(sym_name) - 1] = '\0';
                    }

                    /* Define or update symbol */
                    symbol_t *sym = symtab_lookup(gen->symbols, sym_name);
                    if (!sym) {
                        sym = symtab_define(gen->symbols, sym_name, 0, SYM_EXTERNAL, 0);
                    }
                    if (sym) {
                        sym->flags |= sym_flags;
                    }

                    if (gen->pass == 2 && gen->listing) {
                        fprintf(gen->listing, "; IMPORT %s (flags=$%02X)\n", sym_name, sym_flags);
                    }
                    count++;
                }

                token = strtok(NULL, ",");
            }

            free(work);
            break;
        }

        case DIR_EXPORT_TYPED: {
            /* EXPORT symbol:type[,symbol:type...]
             *
             * Export symbols with explicit type information for linker.
             * Types: CODE (function), DATA (variable), ENTRY (entry point),
             *        FAR (long addressing), WEAK (overridable)
             *
             * Syntax: EXPORT MyFunc:CODE
             *         EXPORT Table:DATA,Handler:ENTRY
             *         PUBLIC DefaultHandler:WEAK
             */
            if (!operand || !*operand) {
                report_error(gen, "EXPORT requires symbol:type specification(s)");
                break;
            }

            char *work = strdup(operand);
            if (!work) {
                report_error(gen, "Memory allocation failed");
                break;
            }

            char *token = strtok(work, ",");
            int count = 0;

            while (token && count < 16) {
                /* Trim whitespace */
                while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                if (*token) {
                    /* Parse symbol:type */
                    char *colon = strchr(token, ':');
                    uint8_t sym_flags = SYM_FLAG_EXPORTED;
                    char sym_name[64];

                    if (colon) {
                        size_t name_len = colon - token;
                        if (name_len >= sizeof(sym_name)) name_len = sizeof(sym_name) - 1;
                        strncpy(sym_name, token, name_len);
                        sym_name[name_len] = '\0';

                        /* Parse type */
                        const char *type_str = colon + 1;
                        while (*type_str && DIR_ISSPACE(*type_str)) type_str++;  /* Iteration 56 */

                        if (strcasecmp(type_str, "CODE") == 0 ||
                            strcasecmp(type_str, "FUNC") == 0) {
                            sym_flags |= SYM_FLAG_CODE;
                        } else if (strcasecmp(type_str, "DATA") == 0 ||
                                   strcasecmp(type_str, "VAR") == 0) {
                            sym_flags |= SYM_FLAG_DATA;
                        } else if (strcasecmp(type_str, "ENTRY") == 0) {
                            sym_flags |= SYM_FLAG_ENTRY;
                        } else if (strcasecmp(type_str, "FAR") == 0 ||
                                   strcasecmp(type_str, "LONG") == 0) {
                            sym_flags |= SYM_FLAG_FAR;
                        } else if (strcasecmp(type_str, "WEAK") == 0) {
                            sym_flags |= SYM_FLAG_WEAK;
                        } else {
                            report_warning(gen, "Unknown export type '%s', using default", type_str);
                        }
                    } else {
                        strncpy(sym_name, token, sizeof(sym_name) - 1);
                        sym_name[sizeof(sym_name) - 1] = '\0';
                    }

                    /* Define or update symbol */
                    symbol_t *sym = symtab_lookup(gen->symbols, sym_name);
                    if (!sym) {
                        /* Create forward reference */
                        sym = symtab_define(gen->symbols, sym_name, gen->pc, SYM_LABEL, 0);
                    }
                    if (sym) {
                        sym->flags |= sym_flags;
                    }

                    if (gen->pass == 2 && gen->listing) {
                        fprintf(gen->listing, "; EXPORT %s (flags=$%02X)\n", sym_name, sym_flags);
                    }
                    count++;
                }

                token = strtok(NULL, ",");
            }

            free(work);
            break;
        }

        case DIR_SETCOM: {
            /* SETCOM name,size
             *
             * Set common block size. Common blocks are shared data areas
             * that can be accessed by multiple object files. The linker
             * allocates the largest requested size.
             *
             * Syntax: SETCOM SharedBuffer,256
             *         COMSIZE GlobalData,$100
             */
            if (!operand || !*operand) {
                report_error(gen, "SETCOM requires name and size");
                break;
            }

            char name[64] = {0};
            uint32_t size = 0;

            /* Parse name,size */
            const char *comma = strchr(operand, ',');
            if (!comma) {
                report_error(gen, "SETCOM requires name,size format");
                break;
            }

            size_t name_len = comma - operand;
            if (name_len >= sizeof(name)) name_len = sizeof(name) - 1;
            strncpy(name, operand, name_len);
            name[name_len] = '\0';

            /* Trim whitespace from name */
            char *end = name + strlen(name) - 1;
            while (end >= name && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

            /* Parse size */
            const char *size_str = comma + 1;
            while (*size_str && DIR_ISSPACE(*size_str)) size_str++;  /* Iteration 56 */

            if (!parse_expression(gen, size_str, &size)) {
                report_error(gen, "Invalid size expression for SETCOM");
                break;
            }

            if (size == 0 || size > 0x10000) {
                report_error(gen, "Invalid SETCOM size: %u (must be 1-65536)", size);
                break;
            }

            /* Define common block symbol */
            symbol_t *sym = symtab_lookup(gen->symbols, name);
            if (!sym) {
                sym = symtab_define(gen->symbols, name, 0, SYM_COMMON, size);
            }
            if (sym) {
                sym->flags |= ASMDIR_SYM_COMMON;
                sym->size = size;
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; SETCOM %s size=%u bytes\n", name, size);
            }
            break;
        }

        case DIR_COMMON: {
            /* COMMON name[,size]
             *
             * Declare a common block. If size is not specified, uses
             * the size from a previous SETCOM or defaults to 0.
             * The label is set to the start of the common block.
             *
             * Syntax: COMMON SharedBuffer
             *         COMMON GlobalData,256
             */
            if (!operand || !*operand) {
                report_error(gen, "COMMON requires a name");
                break;
            }

            char name[64] = {0};
            uint32_t size = 0;

            /* Parse name[,size] */
            const char *comma = strchr(operand, ',');
            if (comma) {
                size_t name_len = comma - operand;
                if (name_len >= sizeof(name)) name_len = sizeof(name) - 1;
                strncpy(name, operand, name_len);
                name[name_len] = '\0';

                /* Parse size */
                const char *size_str = comma + 1;
                while (*size_str && DIR_ISSPACE(*size_str)) size_str++;  /* Iteration 56 */
                parse_expression(gen, size_str, &size);
            } else {
                strncpy(name, operand, sizeof(name) - 1);
                name[sizeof(name) - 1] = '\0';
            }

            /* Trim whitespace from name */
            char *end = name + strlen(name) - 1;
            while (end >= name && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

            /* Define or lookup common block symbol */
            symbol_t *sym = symtab_lookup(gen->symbols, name);
            if (!sym) {
                sym = symtab_define(gen->symbols, name, 0, SYM_COMMON, (symbol_flags_t)size);
            }
            if (sym) {
                sym->flags |= ASMDIR_SYM_COMMON | SYM_FLAG_EXTERNAL;
                /* Note: symbol_t doesn't have size field - size tracking not available */
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; COMMON %s size=%u bytes\n", name, size);
            }
            break;
        }

        case DIR_GEQU: {
            /* GEQU symbol = value
             *
             * Define a global equate (exported constant). Unlike EQU which
             * defines a local constant, GEQU creates a symbol that is
             * exported and visible to the linker. Generates OMF GEQU record.
             *
             * Syntax: GEQU MaxSize = 256
             *         GLOBALEQU Version = $0100
             *         GEQUATE BufferSize = SCREEN_WIDTH * SCREEN_HEIGHT
             */
            if (!label || !*label) {
                report_error(gen, "GEQU requires a label");
                break;
            }

            if (!operand || !*operand) {
                report_error(gen, "GEQU requires a value");
                break;
            }

            uint32_t value = 0;
            if (!parse_expression(gen, operand, &value)) {
                report_error(gen, "Invalid expression for GEQU");
                break;
            }

            /* Define symbol as exported equate */
            symbol_t *sym = symtab_lookup(gen->symbols, label);
            if (!sym) {
                sym = symtab_define(gen->symbols, label, value, SYM_EQUATE, 0);
            } else if (gen->pass == 1) {
                /* Update value on first pass */
                sym->value = value;
            }

            if (sym) {
                sym->flags |= SYM_FLAG_EXPORTED | SYM_FLAG_EQUATE;
                sym->type = SYM_EQUATE;
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; GEQU %s = $%X (exported)\n", label, value);
            }
            break;
        }

        case DIR_KINDRTN: {
            /* KINDRTN type
             *
             * Set the return type for the current function/segment.
             * This information is used by the linker and debugger.
             *
             * Types: VOID (no return), BYTE (8-bit), WORD (16-bit),
             *        LONG (24-bit), DWORD (32-bit), PTR (pointer)
             *
             * Syntax: KINDRTN VOID
             *         KINDRTN WORD
             *         RETURNTYPE PTR
             */
            if (!operand || !*operand) {
                report_error(gen, "KINDRTN requires a type");
                break;
            }

            /* Skip whitespace */
            const char *type_str = operand;
            while (*type_str && DIR_ISSPACE(*type_str)) type_str++;  /* Iteration 56 */

            /* Iteration 60: hash lookup for return type */
            bool found = false;
            uint8_t rtn_type = lookup_rtn_type(type_str, &found);
            if (!found) {
                report_warning(gen, "Unknown return type '%s', using VOID", type_str);
            }

            /* Store in current segment metadata */
            if (gen->out_seg) {
                /* Use unused field or extend structure */
                gen->out_seg->unused = (gen->out_seg->unused & 0xFF00) | rtn_type;
            }

            if (gen->pass == 2 && gen->listing) {
                const char *type_names[] = {"VOID", "BYTE", "WORD", "LONG", "DWORD", "PTR"};
                fprintf(gen->listing, "; KINDRTN %s\n",
                        rtn_type < 6 ? type_names[rtn_type] : "UNKNOWN");
            }
            break;
        }

        case DIR_PRIVATE: {
            /* PRIVATE
             *
             * Mark the current segment as private (not shared between
             * processes). Private segments are loaded separately for
             * each instance of the program.
             *
             * Syntax: PRIVATE
             */
            if (gen->out_seg) {
                gen->out_seg->kind |= OMF_ATTR_PRIVATE;
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; PRIVATE (segment not shared)\n");
            }
            break;
        }

        case DIR_DYNAMIC: {
            /* DYNAMIC
             *
             * Mark the current segment as dynamically loadable.
             * Dynamic segments can be loaded and unloaded at runtime
             * by the Memory Manager.
             *
             * Syntax: DYNAMIC
             */
            if (gen->out_seg) {
                gen->out_seg->kind |= OMF_ATTR_DYNAMIC;
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; DYNAMIC (segment loadable at runtime)\n");
            }
            break;
        }

        case DIR_BANKSIZE: {
            /* BANKSIZE size - Set bank size for memory layout
             *
             * Configures the bank size for segment placement and
             * boundary checking. Standard IIgs bank is 64KB.
             *
             * Syntax: BANKSIZE 64 | BANKSIZE $10000 | BANKSIZE 32K
             *
             * Common values:
             *   64 or $10000 - Standard 64KB bank (default)
             *   32 or $8000  - Half bank (for double-buffering)
             *   16 or $4000  - Quarter bank
             *   1 or $100    - Page size (256 bytes)
             */
            if (operand && *operand) {
                uint32_t size = 0;

                /* Parse size with K suffix support */
                char *endptr = NULL;
                char buf[64];
                safe_strcpy(buf, operand, sizeof(buf));

                /* Check for K suffix (kilobytes) */
                size_t len = strlen(buf);
                bool is_kb = false;
                if (len > 0 && (buf[len-1] == 'K' || buf[len-1] == 'k')) {
                    buf[len-1] = '\0';
                    is_kb = true;
                }

                if (buf[0] == '$') {
                    size = strtoul(buf + 1, &endptr, 16);
                } else if (buf[0] == '0' && (buf[1] == 'x' || buf[1] == 'X')) {
                    size = strtoul(buf + 2, &endptr, 16);
                } else {
                    size = strtoul(buf, &endptr, 10);
                }

                if (is_kb) {
                    size *= 1024;
                }

                /* Validate bank size */
                if (size == 0) {
                    codegen_error(gen, line->line_number, "Invalid bank size: 0");
                } else if (size > 0x10000) {
                    codegen_error(gen, line->line_number,
                                  "Bank size exceeds 64KB limit: $%X", size);
                } else if ((size & (size - 1)) != 0) {
                    codegen_warning(gen, line->line_number,
                                    "Bank size %u is not a power of 2", size);
                }

                /* Store bank size in generator context */
                gen->bank_size = size;

                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; BANKSIZE $%X (%u bytes)\n",
                            size, size);
                }
            } else {
                codegen_error(gen, line->line_number, "BANKSIZE requires size operand");
            }
            break;
        }

        case DIR_ENTRYPOINT: {
            /* ENTRYPOINT [symbol] - Declare primary entry point
             *
             * Sets the primary entry point for the current segment.
             * If no symbol is given, uses the current PC.
             * The entry point is stored in the OMF segment header.
             *
             * Syntax: ENTRYPOINT label | ENTRYPOINT (uses current PC)
             *
             * This generates an OMF ENTRY record and sets the
             * segment's displacement field.
             */
            uint32_t entry_addr = gen->pc;
            const char *entry_name = NULL;

            if (operand && *operand) {
                /* Look up symbol */
                symbol_t *sym = symbol_lookup(gen->symtab, operand);
                if (sym && sym->defined) {
                    entry_addr = sym->value;
                    entry_name = operand;
                } else if (gen->pass == 2) {
                    codegen_error(gen, line->line_number,
                                  "Undefined entry point symbol: %s", operand);
                    break;
                }
            } else if (line->has_label) {
                /* Use line label as entry point */
                entry_name = line->label;
            }

            /* Set segment entry point */
            if (gen->out_seg) {
                /* dispData holds the entry point offset within segment */
                gen->out_seg->dispData = entry_addr - gen->base_address;

                /* Also mark symbol as exported if named */
                if (entry_name) {
                    symbol_t *sym = symbol_lookup(gen->symtab, entry_name);
                    if (sym) {
                        sym->flags |= SYM_FLAG_EXPORTED | SYM_FLAG_ENTRY;
                    }
                }
            }

            if (gen->pass == 2 && gen->listing) {
                if (entry_name) {
                    fprintf(gen->listing, "; ENTRYPOINT %s ($%06X)\n",
                            entry_name, entry_addr);
                } else {
                    fprintf(gen->listing, "; ENTRYPOINT $%06X\n", entry_addr);
                }
            }
            break;
        }

        case DIR_ALIGN256: {
            /* ALIGN256 [fill] - Align to 256-byte page boundary
             *
             * Aligns the program counter to the next 256-byte boundary.
             * Optional fill byte for padding (default $00).
             *
             * Syntax: ALIGN256 | ALIGN256 $EA
             *
             * Use cases:
             *   - Page-aligned tables for indexed access
             *   - Interrupt vectors requiring page alignment
             *   - Super Hi-Res screen buffers
             */
            uint32_t alignment = 256;
            uint8_t fill_byte = 0x00;

            /* Parse optional fill byte */
            if (operand && *operand) {
                expr_evaluate(operand, &expr_ctx, &expr_result);
                fill_byte = (uint8_t)(expr_result.value & 0xFF);
            }

            /* Calculate padding needed */
            uint32_t current = gen->pc;
            uint32_t aligned = (current + alignment - 1) & ~(alignment - 1);
            uint32_t padding = aligned - current;

            if (padding > 0 && padding < alignment) {
                if (gen->pass == 2 && gen->out_seg) {
                    for (uint32_t i = 0; i < padding; i++) {
                        omf_segment_append_byte(gen->out_seg, fill_byte);
                    }
                }
                gen->pc = aligned;

                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; ALIGN256: %u bytes padding (fill=$%02X)\n",
                            padding, fill_byte);
                }
            }
            break;
        }

        case DIR_ALIGNBANK: {
            /* ALIGNBANK - Align to 64KB bank boundary
             *
             * Aligns the program counter to the next bank boundary.
             * This is primarily used for bank-switching scenarios.
             *
             * Syntax: ALIGNBANK
             *
             * WARNING: This can generate up to 64KB of padding!
             */
            uint32_t alignment = 0x10000;  /* 64KB */

            uint32_t current = gen->pc;
            uint32_t aligned = (current + alignment - 1) & ~(alignment - 1);
            uint32_t padding = aligned - current;

            if (padding > 0 && padding < alignment) {
                /* Only update PC, don't emit 64KB of zeros */
                gen->pc = aligned;

                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; ALIGNBANK: PC advanced to $%06X (%u bytes)\n",
                            aligned, padding);
                }

                /* Warn if large padding */
                if (padding > 0x1000) {
                    codegen_warning(gen, line->line_number,
                                    "ALIGNBANK: %u bytes of padding", padding);
                }
            }
            break;
        }

        case DIR_LCONST: {
            /* LCONST label=value - Define a 24-bit long constant
             *
             * Defines a symbol with a 24-bit value, typically used
             * for long addresses in the 65816 address space.
             *
             * Syntax: LCONST label=$XXYYZZ | label LCONST expression
             *
             * The label is marked as a constant (cannot be redefined).
             */
            const char *sym_name = NULL;
            uint32_t value = 0;

            if (line->has_label) {
                sym_name = line->label;
                if (operand && *operand) {
                    expr_evaluate(operand, &expr_ctx, &expr_result);
                    value = expr_result.value & 0xFFFFFF;  /* 24-bit mask */
                }
            } else if (operand && *operand) {
                /* Parse name=value format */
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));
                char *eq = strchr(buf, '=');
                if (eq) {
                    *eq++ = '\0';
                    sym_name = buf;
                    expr_evaluate(eq, &expr_ctx, &expr_result);
                    value = expr_result.value & 0xFFFFFF;
                } else {
                    codegen_error(gen, line->line_number,
                                  "LCONST requires label=value format");
                    break;
                }
            }

            if (sym_name) {
                symbol_t *sym = symbol_lookup(gen->symtab, sym_name);
                if (!sym) {
                    sym = symbol_add(gen->symtab, sym_name, value, 0);
                }
                if (sym) {
                    sym->value = value;
                    sym->defined = true;
                    sym->flags |= SYM_FLAG_CONSTANT | SYM_FLAG_LONG;
                }

                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; LCONST %s = $%06X\n", sym_name, value);
                }
            }
            break;
        }

        case DIR_DCONST: {
            /* DCONST label=value - Define a 32-bit double-word constant
             *
             * Defines a symbol with a 32-bit value, used for
             * extended addresses or 32-bit data values.
             *
             * Syntax: DCONST label=$WWXXYYZZ | label DCONST expression
             */
            const char *sym_name = NULL;
            uint32_t value = 0;

            if (line->has_label) {
                sym_name = line->label;
                if (operand && *operand) {
                    expr_evaluate(operand, &expr_ctx, &expr_result);
                    value = expr_result.value;  /* Full 32-bit */
                }
            } else if (operand && *operand) {
                /* Parse name=value format */
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));
                char *eq = strchr(buf, '=');
                if (eq) {
                    *eq++ = '\0';
                    sym_name = buf;
                    expr_evaluate(eq, &expr_ctx, &expr_result);
                    value = expr_result.value;
                } else {
                    codegen_error(gen, line->line_number,
                                  "DCONST requires label=value format");
                    break;
                }
            }

            if (sym_name) {
                symbol_t *sym = symbol_lookup(gen->symtab, sym_name);
                if (!sym) {
                    sym = symbol_add(gen->symtab, sym_name, value, 0);
                }
                if (sym) {
                    sym->value = value;
                    sym->defined = true;
                    sym->flags |= SYM_FLAG_CONSTANT | SYM_FLAG_DWORD;
                }

                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; DCONST %s = $%08X\n", sym_name, value);
                }
            }
            break;
        }

        case DIR_CHARMAP: {
            /* CHARMAP from,to - Define character mapping for encoding
             *
             * Maps source character codes to destination codes for
             * string output. Useful for custom character sets like
             * Apple II MouseText or international characters.
             *
             * Syntax: CHARMAP 'A','@'    ; Map A to @
             *         CHARMAP $41,$40    ; Same as above
             *         CHARMAP 'a','z',$C1  ; Map range a-z starting at $C1
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "CHARMAP requires parameters");
                break;
            }

            char buf[256];
            safe_strcpy(buf, operand, sizeof(buf));

            /* Parse parameters: from, to [, range_end] */
            char *p = buf;
            uint32_t from_char = 0, to_char = 0;
            bool is_range = false;
            uint32_t range_start = 0;

            /* Skip whitespace and parse first value */
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            if (*p == '\'') {
                /* Character literal */
                p++;
                from_char = (uint8_t)*p++;
                if (*p == '\'') p++;
            } else {
                /* Numeric value */
                expr_evaluate(p, &expr_ctx, &expr_result);
                from_char = expr_result.value & 0xFF;
                while (*p && *p != ',' && !DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
            }

            /* Skip to next parameter */
            while (*p && (*p == ',' || DIR_ISSPACE(*p))) p++;  /* Iteration 56 */

            if (*p == '\'') {
                p++;
                to_char = (uint8_t)*p++;
                if (*p == '\'') p++;
            } else {
                expr_evaluate(p, &expr_ctx, &expr_result);
                to_char = expr_result.value & 0xFF;
                while (*p && *p != ',' && !DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
            }

            /* Check for range mapping (third parameter) */
            while (*p && (*p == ',' || DIR_ISSPACE(*p))) p++;  /* Iteration 56 */
            if (*p) {
                is_range = true;
                range_start = to_char;
                if (*p == '\'') {
                    p++;
                    to_char = (uint8_t)*p++;
                } else {
                    expr_evaluate(p, &expr_ctx, &expr_result);
                    to_char = expr_result.value & 0xFF;
                }
            }

            /* Apply mapping */
            if (is_range) {
                /* Map range: from..to_char maps to range_start..range_start+N */
                for (uint32_t c = from_char; c <= to_char && c < 256; c++) {
                    gen->charmap[c] = (uint8_t)(range_start + (c - from_char));
                }
                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; CHARMAP $%02X..$%02X -> $%02X+\n",
                            from_char, to_char, range_start);
                }
            } else {
                /* Single character mapping */
                if (from_char < 256) {
                    gen->charmap[from_char] = (uint8_t)to_char;
                }
                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; CHARMAP $%02X -> $%02X\n",
                            from_char, to_char);
                }
            }
            break;
        }

        case DIR_CHARMAP_RESET: {
            /* CHARMAP_RESET - Reset character mapping to default (identity)
             *
             * Restores all character mappings to their default (no mapping)
             * state where each character maps to itself.
             *
             * Syntax: CHARMAP_RESET
             */
            for (int i = 0; i < 256; i++) {
                gen->charmap[i] = (uint8_t)i;
            }
            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; CHARMAP_RESET: identity mapping restored\n");
            }
            break;
        }

        case DIR_STRUCT: {
            /* STRUCT name - Begin structure definition
             *
             * Defines a data structure with named fields and automatic
             * offset calculation. Fields are defined with FIELD directive.
             * Structure size is available as name_SIZE after ENDSTRUCT.
             *
             * Syntax: STRUCT Point
             *         FIELD x,2      ; 2-byte field
             *         FIELD y,2
             *         ENDSTRUCT
             *         ; Point_SIZE = 4, Point_x = 0, Point_y = 2
             */
            const char *struct_name = NULL;

            if (line->has_label) {
                struct_name = line->label;
            } else if (operand && *operand) {
                struct_name = operand;
            }

            if (!struct_name || !*struct_name) {
                codegen_error(gen, line->line_number, "STRUCT requires a name");
                break;
            }

            /* Save current structure context */
            safe_strcpy(gen->struct_name, struct_name, sizeof(gen->struct_name));
            gen->struct_offset = 0;
            gen->in_struct = true;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; STRUCT %s\n", struct_name);
            }
            break;
        }

        case DIR_FIELD: {
            /* FIELD name,size - Define structure field
             *
             * Defines a field within a structure. Creates a symbol
             * with the current offset and advances the offset by size.
             *
             * Syntax: FIELD fieldname,size
             *         FIELD ptr,4     ; 4-byte pointer
             *         label FIELD 2   ; Alternative: label is field name
             */
            if (!gen->in_struct) {
                codegen_error(gen, line->line_number, "FIELD must be inside STRUCT");
                break;
            }

            const char *field_name = NULL;
            uint32_t field_size = 0;

            if (line->has_label) {
                field_name = line->label;
                if (operand && *operand) {
                    expr_evaluate(operand, &expr_ctx, &expr_result);
                    field_size = expr_result.value;
                }
            } else if (operand && *operand) {
                /* Parse name,size format */
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));
                char *comma = strchr(buf, ',');
                if (comma) {
                    *comma++ = '\0';
                    field_name = buf;
                    expr_evaluate(comma, &expr_ctx, &expr_result);
                    field_size = expr_result.value;
                } else {
                    codegen_error(gen, line->line_number, "FIELD requires name,size");
                    break;
                }
            }

            if (field_name && field_size > 0) {
                /* Create qualified field name: StructName_FieldName */
                char full_name[512];
                snprintf(full_name, sizeof(full_name), "%s_%s",
                         gen->struct_name, field_name);

                /* Add symbol at current offset */
                symbol_t *sym = symbol_lookup(gen->symtab, full_name);
                if (!sym) {
                    sym = symbol_add(gen->symtab, full_name, gen->struct_offset, 0);
                }
                if (sym) {
                    sym->value = gen->struct_offset;
                    sym->defined = true;
                    sym->flags |= SYM_FLAG_CONSTANT | SYM_FLAG_STRUCT_FIELD;
                }

                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, ";   FIELD %s = %u (size %u)\n",
                            full_name, gen->struct_offset, field_size);
                }

                gen->struct_offset += field_size;
            }
            break;
        }

        case DIR_ENDSTRUCT: {
            /* ENDSTRUCT - End structure definition
             *
             * Completes the structure definition and creates a _SIZE
             * symbol with the total structure size.
             *
             * Syntax: ENDSTRUCT
             */
            if (!gen->in_struct) {
                codegen_error(gen, line->line_number, "ENDSTRUCT without STRUCT");
                break;
            }

            /* Create size symbol: StructName_SIZE */
            char size_name[512];
            snprintf(size_name, sizeof(size_name), "%s_SIZE", gen->struct_name);

            symbol_t *sym = symbol_lookup(gen->symtab, size_name);
            if (!sym) {
                sym = symbol_add(gen->symtab, size_name, gen->struct_offset, 0);
            }
            if (sym) {
                sym->value = gen->struct_offset;
                sym->defined = true;
                sym->flags |= SYM_FLAG_CONSTANT;
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ENDSTRUCT %s (size = %u bytes)\n",
                        gen->struct_name, gen->struct_offset);
            }

            gen->in_struct = false;
            gen->struct_name[0] = '\0';
            gen->struct_offset = 0;
            break;
        }

        case DIR_UNION: {
            /* UNION name - Begin union definition
             *
             * Defines a union where all fields share the same starting
             * offset. The union size is the size of the largest field.
             * Can be nested inside structures.
             *
             * Syntax: UNION MyUnion
             *         FIELD byte_val,1
             *         FIELD word_val,2
             *         ENDUNION
             *         ; MyUnion_SIZE = 2 (largest field)
             */
            const char *union_name = NULL;

            if (line->has_label) {
                union_name = line->label;
            } else if (operand && *operand) {
                union_name = operand;
            }

            if (!union_name || !*union_name) {
                codegen_error(gen, line->line_number, "UNION requires a name");
                break;
            }

            /* Save current context and start union */
            safe_strcpy(gen->union_name, union_name, sizeof(gen->union_name));
            gen->union_base_offset = gen->struct_offset; /* Save current offset */
            gen->union_max_size = 0;
            gen->in_union = true;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; UNION %s (at offset %u)\n",
                        union_name, gen->union_base_offset);
            }
            break;
        }

        case DIR_ENDUNION: {
            /* ENDUNION - End union definition
             *
             * Completes the union and sets struct offset to base + max field size.
             * Creates UnionName_SIZE symbol with the union size.
             */
            if (!gen->in_union) {
                codegen_error(gen, line->line_number, "ENDUNION without UNION");
                break;
            }

            /* Create size symbol */
            char size_name[512];
            snprintf(size_name, sizeof(size_name), "%s_SIZE", gen->union_name);

            symbol_t *sym = symbol_lookup(gen->symtab, size_name);
            if (!sym) {
                sym = symbol_add(gen->symtab, size_name, gen->union_max_size, 0);
            }
            if (sym) {
                sym->value = gen->union_max_size;
                sym->defined = true;
                sym->flags |= SYM_FLAG_CONSTANT;
            }

            /* Advance struct offset by union size */
            gen->struct_offset = gen->union_base_offset + gen->union_max_size;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ENDUNION %s (size = %u bytes)\n",
                        gen->union_name, gen->union_max_size);
            }

            gen->in_union = false;
            gen->union_name[0] = '\0';
            gen->union_max_size = 0;
            break;
        }

        case DIR_ENUM: {
            /* ENUM name[,start] - Begin enumeration definition
             *
             * Defines a set of sequential constants starting from 0 or
             * specified start value. Each label in the enum block gets
             * the next value.
             *
             * Syntax: ENUM Colors
             *         Red              ; = 0
             *         Green            ; = 1
             *         Blue             ; = 2
             *         ENDENUM
             *
             *         ENUM Flags,1     ; Start from 1
             *         Flag1            ; = 1
             *         Flag2            ; = 2
             *         ENDENUM
             */
            const char *enum_name = NULL;
            uint32_t start_value = 0;

            if (line->has_label) {
                enum_name = line->label;
                if (operand && *operand) {
                    expr_evaluate(operand, &expr_ctx, &expr_result);
                    start_value = expr_result.value;
                }
            } else if (operand && *operand) {
                /* Parse name[,start] format */
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));
                char *comma = strchr(buf, ',');
                if (comma) {
                    *comma++ = '\0';
                    expr_evaluate(comma, &expr_ctx, &expr_result);
                    start_value = expr_result.value;
                }
                enum_name = buf;
            }

            if (!enum_name || !*enum_name) {
                codegen_error(gen, line->line_number, "ENUM requires a name");
                break;
            }

            safe_strcpy(gen->enum_name, enum_name, sizeof(gen->enum_name));
            gen->enum_value = start_value;
            gen->in_enum = true;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ENUM %s (starting at %u)\n",
                        enum_name, start_value);
            }
            break;
        }

        case DIR_ENUMVAL: {
            /* ENUMVAL value - Set explicit value for next enum entry
             *
             * Sets the value for the next enumeration constant.
             * Subsequent constants continue from this value + 1.
             *
             * Syntax: ENUMVAL 10
             *         Special          ; = 10
             *         Next             ; = 11
             */
            if (!gen->in_enum) {
                codegen_error(gen, line->line_number, "ENUMVAL must be inside ENUM");
                break;
            }

            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "ENUMVAL requires a value");
                break;
            }

            expr_evaluate(operand, &expr_ctx, &expr_result);
            gen->enum_value = expr_result.value;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, ";   ENUMVAL = %u\n", gen->enum_value);
            }
            break;
        }

        case DIR_ENDENUM: {
            /* ENDENUM - End enumeration definition
             *
             * Completes the enumeration and creates EnumName_COUNT symbol
             * with the number of values defined.
             */
            if (!gen->in_enum) {
                codegen_error(gen, line->line_number, "ENDENUM without ENUM");
                break;
            }

            /* Create count symbol (number of enum values) */
            char count_name[512];
            snprintf(count_name, sizeof(count_name), "%s_COUNT", gen->enum_name);

            symbol_t *sym = symbol_lookup(gen->symtab, count_name);
            if (!sym) {
                sym = symbol_add(gen->symtab, count_name, gen->enum_count, 0);
            }
            if (sym) {
                sym->value = gen->enum_count;
                sym->defined = true;
                sym->flags |= SYM_FLAG_CONSTANT;
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ENDENUM %s (count = %u)\n",
                        gen->enum_name, gen->enum_count);
            }

            gen->in_enum = false;
            gen->enum_name[0] = '\0';
            gen->enum_value = 0;
            gen->enum_count = 0;
            break;
        }

        /* ============================================================
         * Namespace Control (Iteration 34)
         * ============================================================ */

        case DIR_NAMESPACE: {
            /* NAMESPACE name - Begin a named scope for symbols
             *
             * All symbols defined within the namespace are prefixed
             * with the namespace name followed by a separator.
             * Namespaces can be nested.
             *
             * Syntax: NAMESPACE MyModule
             *         NAMESPACE Hardware::Video
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "NAMESPACE requires a name");
                break;
            }

            /* Store current namespace on stack */
            if (gen->namespace_depth >= 8) {
                codegen_error(gen, line->line_number, "Namespace nesting too deep (max 8)");
                break;
            }

            /* Push current namespace to stack */
            if (gen->namespace_depth > 0) {
                strncpy(gen->namespace_stack[gen->namespace_depth],
                        gen->current_namespace, sizeof(gen->namespace_stack[0]) - 1);
            }

            /* Build new namespace (may be nested) */
            if (gen->current_namespace[0]) {
                /* Append to existing namespace */
                char temp[512];
                snprintf(temp, sizeof(temp), "%s::%s",
                         gen->current_namespace, operand);
                strncpy(gen->current_namespace, temp, sizeof(gen->current_namespace) - 1);
            } else {
                strncpy(gen->current_namespace, operand, sizeof(gen->current_namespace) - 1);
            }

            gen->namespace_depth++;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; NAMESPACE %s (depth %u)\n",
                        gen->current_namespace, gen->namespace_depth);
            }
            break;
        }

        case DIR_ENDNAMESPACE: {
            /* ENDNAMESPACE - End current namespace scope
             *
             * Pops the current namespace and restores the previous one
             * (if any). Symbols defined after this point revert to
             * the outer namespace or global scope.
             */
            if (gen->namespace_depth == 0) {
                codegen_error(gen, line->line_number, "ENDNAMESPACE without NAMESPACE");
                break;
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ENDNAMESPACE %s\n", gen->current_namespace);
            }

            gen->namespace_depth--;

            /* Restore previous namespace */
            if (gen->namespace_depth > 0) {
                strncpy(gen->current_namespace,
                        gen->namespace_stack[gen->namespace_depth],
                        sizeof(gen->current_namespace) - 1);
            } else {
                gen->current_namespace[0] = '\0';
            }
            break;
        }

        case DIR_OFFSETOF: {
            /* OFFSETOF struct.field - Get offset of field in structure
             *
             * Returns the byte offset of a field within a structure.
             * The result can be used as a constant value.
             *
             * Syntax: LDA #OFFSETOF(MyStruct.field)
             *         OFFSETOF label, struct.field
             *
             * Requires the structure to have been defined with STRUCT/ENDSTRUCT.
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "OFFSETOF requires struct.field argument");
                break;
            }

            /* Parse struct.field format */
            char struct_name[256] = {0};
            char field_name[256] = {0};
            const char *dot = strchr(operand, '.');

            if (!dot) {
                codegen_error(gen, line->line_number,
                              "OFFSETOF requires struct.field format (e.g., MyStruct.field)");
                break;
            }

            size_t struct_len = dot - operand;
            if (struct_len >= sizeof(struct_name)) struct_len = sizeof(struct_name) - 1;
            strncpy(struct_name, operand, struct_len);
            strncpy(field_name, dot + 1, sizeof(field_name) - 1);

            /* Trim whitespace */
            while (struct_len > 0 && DIR_ISSPACE(struct_name[struct_len-1])) {  /* Iteration 56 */
                struct_name[--struct_len] = '\0';
            }
            char *fp = field_name;
            while (*fp && DIR_ISSPACE(*fp)) fp++;  /* Iteration 56 */

            /* Look up the field symbol (format: StructName.FieldName) */
            char full_field[512];
            snprintf(full_field, sizeof(full_field), "%s.%s", struct_name, fp);

            symbol_t *sym = symbol_lookup(gen->symtab, full_field);
            if (!sym) {
                /* Try with label format */
                if (label && *label) {
                    /* Define the label with the offset value */
                    char lookup_name[512];
                    snprintf(lookup_name, sizeof(lookup_name), "%s_%s", struct_name, fp);
                    sym = symbol_lookup(gen->symtab, lookup_name);
                }
            }

            if (sym) {
                /* Field found - its value is the offset */
                if (label && *label) {
                    /* Store offset in label */
                    symbol_t *label_sym = symbol_lookup(gen->symtab, label);
                    if (!label_sym) {
                        label_sym = symbol_add(gen->symtab, label, sym->value, 0);
                    }
                    if (label_sym) {
                        label_sym->value = sym->value;
                        label_sym->defined = true;
                        label_sym->flags |= SYM_FLAG_CONSTANT;
                    }
                }

                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; OFFSETOF %s.%s = $%04X (%u)\n",
                            struct_name, fp, sym->value, sym->value);
                }
            } else {
                if (gen->pass == 2) {
                    codegen_error(gen, line->line_number,
                                  "Unknown structure field: %s.%s", struct_name, fp);
                }
            }
            break;
        }

        /* ============================================================
         * Bit-Level Structures (Iteration 35)
         * ============================================================ */

        case DIR_BITFIELD: {
            /* BITFIELD name, width - Define a bit field
             *
             * Defines a named bit field within the current byte/word.
             * Fields are packed left-to-right within the container.
             * A new container is started when bits overflow.
             *
             * Syntax: BITFIELD flags, 8     ; Start 8-bit container
             *         field1   BITFIELD 3   ; 3 bits (bits 7-5)
             *         field2   BITFIELD 2   ; 2 bits (bits 4-3)
             *         field3   BITFIELD 3   ; 3 bits (bits 2-0)
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "BITFIELD requires width");
                break;
            }

            /* Parse width */
            expr_evaluate(operand, &expr_ctx, &expr_result);
            uint32_t width = expr_result.value;

            if (width < 1 || width > 32) {
                codegen_error(gen, line->line_number,
                              "BITFIELD width must be 1-32, got %u", width);
                break;
            }

            /* Track bit position within current container */
            static uint32_t bitfield_container_size = 8;  /* Default 8-bit */
            static uint32_t bitfield_bit_pos = 0;
            static uint32_t bitfield_byte_offset = 0;

            /* Check if starting a new bitfield group */
            if (!gen->in_struct && !gen->in_union) {
                /* Standalone bitfield - could start a new container */
                char *comma = strchr(operand, ',');
                if (comma) {
                    /* Has container size: BITFIELD name, size */
                    *comma = '\0';
                    expr_evaluate(comma + 1, &expr_ctx, &expr_result);
                    bitfield_container_size = expr_result.value;
                    bitfield_bit_pos = 0;
                    bitfield_byte_offset = gen->current_pc;
                }
            }

            /* Check if field fits in current container */
            if (bitfield_bit_pos + width > bitfield_container_size) {
                /* Start new container */
                bitfield_bit_pos = 0;
                bitfield_byte_offset += (bitfield_container_size + 7) / 8;
            }

            /* Create symbol for bit position and mask */
            if (label && *label) {
                /* Create symbols for position and mask */
                char pos_name[512], mask_name[512], width_name[512];
                snprintf(pos_name, sizeof(pos_name), "%s_POS", label);
                snprintf(mask_name, sizeof(mask_name), "%s_MASK", label);
                snprintf(width_name, sizeof(width_name), "%s_WIDTH", label);

                uint32_t bit_pos = bitfield_container_size - bitfield_bit_pos - width;
                uint32_t mask = ((1u << width) - 1) << bit_pos;

                /* Position symbol */
                symbol_t *pos_sym = symbol_lookup(gen->symtab, pos_name);
                if (!pos_sym) pos_sym = symbol_add(gen->symtab, pos_name, bit_pos, 0);
                if (pos_sym) {
                    pos_sym->value = bit_pos;
                    pos_sym->defined = true;
                    pos_sym->flags |= SYM_FLAG_CONSTANT;
                }

                /* Mask symbol */
                symbol_t *mask_sym = symbol_lookup(gen->symtab, mask_name);
                if (!mask_sym) mask_sym = symbol_add(gen->symtab, mask_name, mask, 0);
                if (mask_sym) {
                    mask_sym->value = mask;
                    mask_sym->defined = true;
                    mask_sym->flags |= SYM_FLAG_CONSTANT;
                }

                /* Width symbol */
                symbol_t *width_sym = symbol_lookup(gen->symtab, width_name);
                if (!width_sym) width_sym = symbol_add(gen->symtab, width_name, width, 0);
                if (width_sym) {
                    width_sym->value = width;
                    width_sym->defined = true;
                    width_sym->flags |= SYM_FLAG_CONSTANT;
                }

                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; BITFIELD %s: pos=%u, width=%u, mask=$%X\n",
                            label, bit_pos, width, mask);
                }
            }

            bitfield_bit_pos += width;
            break;
        }

        case DIR_ENDBITS: {
            /* ENDBITS - End bit field definitions
             *
             * Resets the bit field accumulator for a new group.
             */
            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ENDBITS\n");
            }
            /* Reset tracking (would need proper state management) */
            break;
        }

        case DIR_ALIAS: {
            /* ALIAS new_name = existing_name - Create symbol alias
             *
             * Creates a new symbol that refers to the same value
             * as an existing symbol. Changes to the original are
             * reflected in the alias.
             *
             * Syntax: ALIAS NewLabel = OldLabel
             *         ALIAS shortname, longfunctionname
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "ALIAS requires target symbol");
                break;
            }

            /* Parse: new = existing  OR  new, existing */
            char new_name[256] = {0};
            char target_name[256] = {0};
            const char *sep = strchr(operand, '=');
            if (!sep) sep = strchr(operand, ',');

            if (!sep) {
                /* Label-based syntax: label ALIAS target */
                if (label && *label) {
                    strncpy(new_name, label, sizeof(new_name) - 1);
                    strncpy(target_name, operand, sizeof(target_name) - 1);
                } else {
                    codegen_error(gen, line->line_number,
                                  "ALIAS requires 'new = target' or 'new, target' syntax");
                    break;
                }
            } else {
                /* Explicit syntax */
                size_t new_len = sep - operand;
                if (new_len >= sizeof(new_name)) new_len = sizeof(new_name) - 1;
                strncpy(new_name, operand, new_len);
                strncpy(target_name, sep + 1, sizeof(target_name) - 1);
            }

            /* Trim whitespace */
            char *p = new_name + strlen(new_name) - 1;
            while (p >= new_name && DIR_ISSPACE(*p)) *p-- = '\0';  /* Iteration 56 */
            p = new_name;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
            if (p != new_name) memmove(new_name, p, strlen(p) + 1);

            p = target_name;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
            if (p != target_name) memmove(target_name, p, strlen(p) + 1);
            p = target_name + strlen(target_name) - 1;
            while (p >= target_name && DIR_ISSPACE(*p)) *p-- = '\0';  /* Iteration 56 */

            /* Look up target symbol */
            symbol_t *target_sym = symbol_lookup(gen->symtab, target_name);
            if (!target_sym) {
                if (gen->pass == 2) {
                    codegen_error(gen, line->line_number,
                                  "ALIAS target '%s' not defined", target_name);
                }
                break;
            }

            /* Create alias symbol */
            symbol_t *alias_sym = symbol_lookup(gen->symtab, new_name);
            if (!alias_sym) {
                alias_sym = symbol_add(gen->symtab, new_name, target_sym->value, 0);
            }

            if (alias_sym) {
                alias_sym->value = target_sym->value;
                alias_sym->defined = true;
                alias_sym->segment = target_sym->segment;
                alias_sym->flags = target_sym->flags | SYM_FLAG_ALIAS;
                /* Store reference to original for updates */
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ALIAS %s = %s ($%04X)\n",
                        new_name, target_name, target_sym->value);
            }
            break;
        }

        case DIR_VOLATILE: {
            /* VOLATILE symbol[,symbol...] - Mark symbols as volatile
             *
             * Volatile symbols should not be optimized away or cached
             * in registers. Useful for hardware registers, shared memory.
             *
             * Syntax: VOLATILE HardwareReg
             *         VOLATILE Port1, Port2, Port3
             *         label VOLATILE  ; mark label as volatile
             */
            if (label && *label && (!operand || !*operand)) {
                /* Label form: label VOLATILE */
                symbol_t *sym = symbol_lookup(gen->symtab, label);
                if (!sym) {
                    sym = symbol_add(gen->symtab, label, gen->pc, gen->current_segment);
                }
                if (sym) {
                    sym->flags |= SYM_FLAG_VOLATILE;
                    sym->defined = true;
                }
                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; VOLATILE %s\n", label);
                }
            } else if (operand && *operand) {
                /* Symbol list form */
                char symbols[512];
                strncpy(symbols, operand, sizeof(symbols) - 1);
                symbols[sizeof(symbols) - 1] = '\0';

                char *token = strtok(symbols, ",");
                while (token) {
                    /* Trim whitespace */
                    while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                    char *end = token + strlen(token) - 1;
                    while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                    if (*token) {
                        symbol_t *sym = symbol_lookup(gen->symtab, token);
                        if (!sym && gen->pass == 2) {
                            codegen_warning(gen, line->line_number,
                                            "VOLATILE: symbol '%s' not defined", token);
                        } else if (sym) {
                            sym->flags |= SYM_FLAG_VOLATILE;
                        }
                        if (gen->pass == 2 && gen->listing) {
                            fprintf(gen->listing, "; VOLATILE %s\n", token);
                        }
                    }
                    token = strtok(NULL, ",");
                }
            } else {
                codegen_error(gen, line->line_number, "VOLATILE requires symbol name(s)");
            }
            break;
        }

        case DIR_NOVOLATILE: {
            /* NOVOLATILE symbol[,symbol...] - Clear volatile flag
             *
             * Allows optimizer to cache values in registers again.
             * Syntax: NOVOLATILE symbol
             */
            if (operand && *operand) {
                char symbols[512];
                strncpy(symbols, operand, sizeof(symbols) - 1);
                symbols[sizeof(symbols) - 1] = '\0';

                char *token = strtok(symbols, ",");
                while (token) {
                    while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                    char *end = token + strlen(token) - 1;
                    while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                    if (*token) {
                        symbol_t *sym = symbol_lookup(gen->symtab, token);
                        if (sym) {
                            sym->flags &= ~SYM_FLAG_VOLATILE;
                        }
                        if (gen->pass == 2 && gen->listing) {
                            fprintf(gen->listing, "; NOVOLATILE %s\n", token);
                        }
                    }
                    token = strtok(NULL, ",");
                }
            } else {
                codegen_error(gen, line->line_number, "NOVOLATILE requires symbol name");
            }
            break;
        }

        case DIR_LIBRARY: {
            /* LIBRARY name[,version] - Declare required library
             *
             * Informs the linker that this module requires a specific library.
             * The version is optional and can be a minimum version requirement.
             *
             * Syntax: LIBRARY "ToolLib"
             *         LIBRARY MathLib, $0100   ; version 1.0
             *         LIBRARY SoundTools, 2.0
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "LIBRARY requires library name");
                break;
            }

            char lib_name[256] = {0};
            char lib_version[64] = {0};

            /* Parse name and optional version */
            const char *comma = strchr(operand, ',');
            if (comma) {
                size_t name_len = comma - operand;
                if (name_len >= sizeof(lib_name)) name_len = sizeof(lib_name) - 1;
                strncpy(lib_name, operand, name_len);
                strncpy(lib_version, comma + 1, sizeof(lib_version) - 1);

                /* Trim version whitespace */
                char *p = lib_version;
                while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                if (p != lib_version) memmove(lib_version, p, strlen(p) + 1);
            } else {
                strncpy(lib_name, operand, sizeof(lib_name) - 1);
            }

            /* Remove quotes if present */
            if (lib_name[0] == '"' || lib_name[0] == '\'') {
                memmove(lib_name, lib_name + 1, strlen(lib_name));
                char *q = strrchr(lib_name, lib_name[0] == '"' ? '"' : '\'');
                if (q) *q = '\0';
            }

            /* Trim whitespace from name */
            char *p = lib_name + strlen(lib_name) - 1;
            while (p >= lib_name && DIR_ISSPACE(*p)) *p-- = '\0';  /* Iteration 56 */
            p = lib_name;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
            if (p != lib_name) memmove(lib_name, p, strlen(p) + 1);

            /* Store library requirement in OMF metadata */
            if (gen->pass == 1) {
                /* Could add to a library list in gen context */
            }

            if (gen->pass == 2 && gen->listing) {
                if (lib_version[0]) {
                    fprintf(gen->listing, "; LIBRARY %s (version %s)\n",
                            lib_name, lib_version);
                } else {
                    fprintf(gen->listing, "; LIBRARY %s\n", lib_name);
                }
            }

            /* Create special symbol for linker */
            char req_sym[512];
            snprintf(req_sym, sizeof(req_sym), "__REQUIRE_LIB_%s", lib_name);
            /* Convert to valid symbol (replace spaces, dots) */
            for (char *c = req_sym; *c; c++) {
                if (!DIR_ISALNUM(*c) && *c != '_') *c = '_';  /* Iteration 58 */
            }

            symbol_t *sym = symbol_lookup(gen->symtab, req_sym);
            if (!sym) {
                sym = symbol_add(gen->symtab, req_sym, 1, 0);
            }
            if (sym) {
                sym->defined = true;
                sym->flags |= SYM_FLAG_CONSTANT | SYM_FLAG_EXTERN;
            }
            break;
        }

        case DIR_LIBPATH: {
            /* LIBPATH "path" - Add library search path
             *
             * Adds a directory to the library search path for the linker.
             * Multiple paths can be specified.
             *
             * Syntax: LIBPATH "/usr/lib/iigs"
             *         LIBPATH "1/Libraries"
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "LIBPATH requires path");
                break;
            }

            char path[512];
            strncpy(path, operand, sizeof(path) - 1);
            path[sizeof(path) - 1] = '\0';

            /* Remove quotes */
            if (path[0] == '"' || path[0] == '\'') {
                char quote = path[0];
                memmove(path, path + 1, strlen(path));
                char *q = strrchr(path, quote);
                if (q) *q = '\0';
            }

            /* Trim whitespace */
            char *p = path + strlen(path) - 1;
            while (p >= path && DIR_ISSPACE(*p)) *p-- = '\0';  /* Iteration 56 */
            p = path;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
            if (p != path) memmove(path, p, strlen(p) + 1);

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; LIBPATH %s\n", path);
            }

            /* Store in special symbol for linker to read */
            static int libpath_count = 0;
            char path_sym[512];
            snprintf(path_sym, sizeof(path_sym), "__LIBPATH_%d", libpath_count++);

            /* In real implementation, would store path string in special section */
            break;
        }

        case DIR_FILL: {
            /* FILL count, value - Fill memory with repeated value
             *
             * Emits 'count' bytes of 'value'. Value can be a byte or pattern.
             *
             * Syntax: FILL 256, $00       ; Fill 256 bytes with zero
             *         FILL 32, $EA        ; Fill with NOP
             *         FILL 100, $CAFE     ; Fill with word pattern (little-endian)
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "FILL requires count, value");
                break;
            }

            char count_str[64] = {0};
            char value_str[64] = {0};

            const char *comma = strchr(operand, ',');
            if (!comma) {
                codegen_error(gen, line->line_number, "FILL requires count, value");
                break;
            }

            size_t count_len = comma - operand;
            if (count_len >= sizeof(count_str)) count_len = sizeof(count_str) - 1;
            strncpy(count_str, operand, count_len);

            const char *val = comma + 1;
            while (*val && DIR_ISSPACE(*val)) val++;  /* Iteration 56 */
            strncpy(value_str, val, sizeof(value_str) - 1);

            /* Trim whitespace */
            char *e = count_str + strlen(count_str) - 1;
            while (e >= count_str && DIR_ISSPACE(*e)) *e-- = '\0';  /* Iteration 56 */
            e = value_str + strlen(value_str) - 1;
            while (e >= value_str && DIR_ISSPACE(*e)) *e-- = '\0';  /* Iteration 56 */

            expression_result_t count_res = expression_evaluate(gen->symtab, count_str, gen->pc, gen->current_segment);
            expression_result_t value_res = expression_evaluate(gen->symtab, value_str, gen->pc, gen->current_segment);

            if (!count_res.valid || !value_res.valid) {
                if (gen->pass == 2) {
                    codegen_error(gen, line->line_number, "FILL: invalid count or value expression");
                }
                break;
            }

            uint32_t count = count_res.value;
            uint32_t fill_value = value_res.value;

            if (count > 0x10000) {
                codegen_error(gen, line->line_number, "FILL count too large (max 64KB)");
                break;
            }

            /* Determine fill pattern size */
            int pattern_size = 1;
            if (fill_value > 0xFF) pattern_size = 2;
            if (fill_value > 0xFFFF) pattern_size = 3;
            if (fill_value > 0xFFFFFF) pattern_size = 4;

            if (gen->pass == 2) {
                for (uint32_t i = 0; i < count; i++) {
                    uint8_t byte = (fill_value >> ((i % pattern_size) * 8)) & 0xFF;
                    codegen_emit_byte(gen, byte);
                }

                if (gen->listing) {
                    fprintf(gen->listing, "; FILL %u bytes with $%X\n", count, fill_value);
                }
            } else {
                gen->pc += count;
            }
            break;
        }

        case DIR_FILLTO: {
            /* FILLTO address, value - Fill to specific address
             *
             * Fills with 'value' until current address reaches 'address'.
             *
             * Syntax: FILLTO $2000, $00   ; Pad to address $2000
             *         FILLTO EndAddr, $EA ; Fill to symbol
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "FILLTO requires address, value");
                break;
            }

            char addr_str[64] = {0};
            char value_str[64] = {0};

            const char *comma = strchr(operand, ',');
            if (!comma) {
                codegen_error(gen, line->line_number, "FILLTO requires address, value");
                break;
            }

            size_t addr_len = comma - operand;
            if (addr_len >= sizeof(addr_str)) addr_len = sizeof(addr_str) - 1;
            strncpy(addr_str, operand, addr_len);

            const char *val = comma + 1;
            while (*val && DIR_ISSPACE(*val)) val++;  /* Iteration 56 */
            strncpy(value_str, val, sizeof(value_str) - 1);

            /* Trim */
            char *e = addr_str + strlen(addr_str) - 1;
            while (e >= addr_str && DIR_ISSPACE(*e)) *e-- = '\0';  /* Iteration 56 */
            e = value_str + strlen(value_str) - 1;
            while (e >= value_str && DIR_ISSPACE(*e)) *e-- = '\0';  /* Iteration 56 */

            expression_result_t addr_res = expression_evaluate(gen->symtab, addr_str, gen->pc, gen->current_segment);
            expression_result_t value_res = expression_evaluate(gen->symtab, value_str, gen->pc, gen->current_segment);

            if (!addr_res.valid || !value_res.valid) {
                if (gen->pass == 2) {
                    codegen_error(gen, line->line_number, "FILLTO: invalid address or value");
                }
                break;
            }

            uint32_t target_addr = addr_res.value;
            uint8_t fill_byte = value_res.value & 0xFF;

            if (target_addr < gen->pc) {
                if (gen->pass == 2) {
                    codegen_error(gen, line->line_number,
                                  "FILLTO: target address $%X already passed (current $%X)",
                                  target_addr, gen->pc);
                }
                break;
            }

            uint32_t fill_count = target_addr - gen->pc;

            if (fill_count > 0x10000) {
                codegen_error(gen, line->line_number, "FILLTO: would fill more than 64KB");
                break;
            }

            if (gen->pass == 2) {
                for (uint32_t i = 0; i < fill_count; i++) {
                    codegen_emit_byte(gen, fill_byte);
                }

                if (gen->listing) {
                    fprintf(gen->listing, "; FILLTO $%X with $%02X (%u bytes)\n",
                            target_addr, fill_byte, fill_count);
                }
            } else {
                gen->pc = target_addr;
            }
            break;
        }

        case DIR_ECHO: {
            /* ECHO "message" - Output message during assembly
             *
             * Displays a message to stdout during assembly (pass 2 only).
             * Useful for debugging assembly process.
             *
             * Syntax: ECHO "Building main module..."
             *         ECHO 'Value is:', VALUE_SYMBOL
             */
            if (!operand || !*operand) {
                /* Empty ECHO just prints newline */
                if (gen->pass == 2) {
                    printf("\n");
                }
                break;
            }

            if (gen->pass == 2) {
                char message[512] = {0};
                const char *p = operand;

                /* Check for quoted string */
                if (*p == '"' || *p == '\'') {
                    char quote = *p++;
                    char *m = message;
                    while (*p && *p != quote && m < message + sizeof(message) - 1) {
                        if (*p == '\\' && p[1]) {
                            p++;
                            switch (*p) {
                                case 'n': *m++ = '\n'; break;
                                case 't': *m++ = '\t'; break;
                                case 'r': *m++ = '\r'; break;
                                case '\\': *m++ = '\\'; break;
                                case '"': *m++ = '"'; break;
                                case '\'': *m++ = '\''; break;
                                default: *m++ = *p; break;
                            }
                            p++;
                        } else {
                            *m++ = *p++;
                        }
                    }
                    *m = '\0';

                    /* Check for additional expressions after the string */
                    if (*p == quote) p++;
                    while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                    if (*p == ',') {
                        p++;
                        while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                        if (*p) {
                            expression_result_t res = expression_evaluate(gen->symtab, p, gen->pc, gen->current_segment);
                            /* Iteration 47: cache message length */
                            size_t msg_len = strlen(message);
                            size_t remaining = sizeof(message) - msg_len - 1;
                            if (res.valid) {
                                snprintf(message + msg_len, remaining, "$%X", res.value);
                            } else if (remaining > 0) {
                                strncpy(message + msg_len, p, remaining);
                                message[sizeof(message) - 1] = '\0';
                            }
                        }
                    }
                } else {
                    /* Bare identifier or expression */
                    expression_result_t res = expression_evaluate(gen->symtab, operand, gen->pc, gen->current_segment);
                    if (res.valid) {
                        snprintf(message, sizeof(message), "%s = $%X (%d)", operand, res.value, res.value);
                    } else {
                        strncpy(message, operand, sizeof(message) - 1);
                    }
                }

                printf("ECHO: %s\n", message);

                if (gen->listing) {
                    fprintf(gen->listing, "; ECHO: %s\n", message);
                }
            }
            break;
        }

        case DIR_WARNING: {
            /* WARNING "message" - Emit a warning message
             *
             * Outputs a warning during assembly. Does not stop assembly.
             *
             * Syntax: WARNING "This feature is deprecated"
             *         .WARNING 'Consider using NEW_MACRO instead'
             */
            if (!operand || !*operand) {
                if (gen->pass == 2) {
                    codegen_warning(gen, line->line_number, "Empty warning directive");
                }
                break;
            }

            if (gen->pass == 2) {
                char message[512] = {0};
                const char *p = operand;

                /* Extract message from quotes */
                if (*p == '"' || *p == '\'') {
                    char quote = *p++;
                    char *m = message;
                    while (*p && *p != quote && m < message + sizeof(message) - 1) {
                        *m++ = *p++;
                    }
                    *m = '\0';
                } else {
                    strncpy(message, operand, sizeof(message) - 1);
                }

                codegen_warning(gen, line->line_number, "%s", message);
            }
            break;
        }

        case DIR_INFO: {
            /* INFO "message" - Emit an informational message
             *
             * Outputs an info message during assembly. Less prominent than warnings.
             *
             * Syntax: INFO "Processing section 3..."
             */
            if (!operand || !*operand) {
                break;
            }

            if (gen->pass == 2) {
                char message[512] = {0};
                const char *p = operand;

                /* Extract message from quotes */
                if (*p == '"' || *p == '\'') {
                    char quote = *p++;
                    char *m = message;
                    while (*p && *p != quote && m < message + sizeof(message) - 1) {
                        *m++ = *p++;
                    }
                    *m = '\0';
                } else {
                    strncpy(message, operand, sizeof(message) - 1);
                }

                /* Info messages go to stdout, not stderr */
                printf("INFO [%s:%d]: %s\n", gen->source_file, line->line_number, message);

                if (gen->listing) {
                    fprintf(gen->listing, "; INFO: %s\n", message);
                }
            }
            break;
        }

        case DIR_RADIX: {
            /* RADIX base - Set default number base
             *
             * Changes the default radix for numeric literals without prefix.
             * Valid bases: 2 (binary), 8 (octal), 10 (decimal), 16 (hex)
             *
             * Syntax: RADIX 16    ; Numbers like 1A are hex
             *         RADIX 10    ; Back to decimal (default)
             *         .RADIX 2    ; Binary mode
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "RADIX requires base (2, 8, 10, or 16)");
                break;
            }

            /* Parse base value */
            int base = 0;
            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            if (strcasecmp_portable(p, "HEX") == 0 || strcasecmp_portable(p, "HEXADECIMAL") == 0) {
                base = 16;
            } else if (strcasecmp_portable(p, "DEC") == 0 || strcasecmp_portable(p, "DECIMAL") == 0) {
                base = 10;
            } else if (strcasecmp_portable(p, "OCT") == 0 || strcasecmp_portable(p, "OCTAL") == 0) {
                base = 8;
            } else if (strcasecmp_portable(p, "BIN") == 0 || strcasecmp_portable(p, "BINARY") == 0) {
                base = 2;
            } else {
                /* Numeric value */
                base = (int)strtol(p, NULL, 10);
            }

            if (base != 2 && base != 8 && base != 10 && base != 16) {
                codegen_error(gen, line->line_number,
                              "RADIX: invalid base %d (must be 2, 8, 10, or 16)", base);
                break;
            }

            /* Store radix in codegen context for expression evaluator */
            gen->default_radix = base;

            if (gen->pass == 2 && gen->listing) {
                const char *name = base == 16 ? "hexadecimal" :
                                   base == 10 ? "decimal" :
                                   base == 8 ? "octal" : "binary";
                fprintf(gen->listing, "; RADIX set to %d (%s)\n", base, name);
            }
            break;
        }

        case DIR_STRING: {
            /* STRING - String table generation
             *
             * Generates a string table with offset labels.
             * Each string gets an auto-generated label.
             *
             * Syntax: STRING "str1", "str2", "str3"
             *         .STRING 'hello', 'world'
             *         STRTAB "item1", "item2"
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "STRING requires one or more strings");
                break;
            }

            const char *p = operand;
            int string_index = 0;
            uint32_t table_start = gen->current_addr;

            while (*p) {
                /* Skip whitespace and commas */
                while (*p && (DIR_ISSPACE(*p) || *p == ',')) p++;  /* Iteration 56 */
                if (!*p) break;

                /* Get string delimiter */
                char delim = 0;
                if (*p == '"' || *p == '\'') {
                    delim = *p++;
                } else {
                    codegen_error(gen, line->line_number,
                                  "STRING: expected quoted string at '%s'", p);
                    break;
                }

                /* Extract string content */
                char str_buf[1024];
                int len = 0;
                while (*p && *p != delim && len < (int)sizeof(str_buf) - 1) {
                    if (*p == '\\' && p[1]) {
                        /* Handle escape sequences */
                        p++;
                        switch (*p) {
                            case 'n': str_buf[len++] = '\n'; break;
                            case 't': str_buf[len++] = '\t'; break;
                            case 'r': str_buf[len++] = '\r'; break;
                            case '0': str_buf[len++] = '\0'; break;
                            case '\\': str_buf[len++] = '\\'; break;
                            case '"': str_buf[len++] = '"'; break;
                            case '\'': str_buf[len++] = '\''; break;
                            default: str_buf[len++] = *p; break;
                        }
                        p++;
                    } else {
                        str_buf[len++] = *p++;
                    }
                }
                str_buf[len] = '\0';

                if (*p == delim) p++;

                /* Generate string data */
                if (gen->pass == 2) {
                    for (int i = 0; i < len; i++) {
                        if (gen->code_size < gen->code_capacity) {
                            gen->code_buffer[gen->code_size++] = (uint8_t)str_buf[i];
                        }
                    }
                }
                gen->current_addr += len;

                /* Add string label to symbol table */
                if (gen->pass == 1 && line->label && *line->label) {
                    char sym_name[MAX_SYMBOL_NAME];
                    snprintf(sym_name, sizeof(sym_name), "%s_%d",
                             line->label, string_index);
                    /* Auto-generated label at string offset */
                }

                string_index++;
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; STRING table: %d strings, %u bytes\n",
                        string_index, gen->current_addr - table_start);
            }
            break;
        }

        case DIR_CSTR: {
            /* CSTR - C-style null-terminated string
             *
             * Outputs string followed by null terminator ($00).
             *
             * Syntax: CSTR "Hello, World!"
             *         .CSTR 'message'
             *         ASCIIZ "text"
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "CSTR requires a string");
                break;
            }

            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            char delim = 0;
            if (*p == '"' || *p == '\'') {
                delim = *p++;
            } else {
                codegen_error(gen, line->line_number, "CSTR: expected quoted string");
                break;
            }

            /* Extract and emit string */
            while (*p && *p != delim) {
                uint8_t ch;
                if (*p == '\\' && p[1]) {
                    p++;
                    switch (*p) {
                        case 'n': ch = '\n'; break;
                        case 't': ch = '\t'; break;
                        case 'r': ch = '\r'; break;
                        case '0': ch = '\0'; break;
                        case '\\': ch = '\\'; break;
                        case '"': ch = '"'; break;
                        case '\'': ch = '\''; break;
                        case 'x': case 'X':
                            /* Hex escape \xNN */
                            if (DIR_ISXDIGIT(p[1]) && DIR_ISXDIGIT(p[2])) {
                                char hex[3] = {p[1], p[2], 0};
                                ch = (uint8_t)strtol(hex, NULL, 16);
                                p += 2;
                            } else {
                                ch = 'x';
                            }
                            break;
                        default: ch = *p; break;
                    }
                    p++;
                } else {
                    ch = (uint8_t)*p++;
                }

                if (gen->pass == 2) {
                    if (gen->code_size < gen->code_capacity) {
                        gen->code_buffer[gen->code_size++] = ch;
                    }
                }
                gen->current_addr++;
            }

            /* Emit null terminator */
            if (gen->pass == 2) {
                if (gen->code_size < gen->code_capacity) {
                    gen->code_buffer[gen->code_size++] = 0x00;
                }
            }
            gen->current_addr++;
            break;
        }

        case DIR_PSTR: {
            /* PSTR - Pascal-style length-prefixed string
             *
             * Outputs length byte followed by string content.
             * Maximum string length is 255 bytes.
             *
             * Syntax: PSTR "Hello"
             *         .PSTR 'message'
             *         PSTRING "text"
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "PSTR requires a string");
                break;
            }

            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            char delim = 0;
            if (*p == '"' || *p == '\'') {
                delim = *p++;
            } else {
                codegen_error(gen, line->line_number, "PSTR: expected quoted string");
                break;
            }

            /* First pass: count length */
            const char *start = p;
            int len = 0;
            while (*p && *p != delim) {
                if (*p == '\\' && p[1]) {
                    p += 2;
                    if (p[-1] == 'x' || p[-1] == 'X') {
                        if (DIR_ISXDIGIT(*p) && DIR_ISXDIGIT(p[1])) p += 2;
                    }
                } else {
                    p++;
                }
                len++;
            }

            if (len > 255) {
                codegen_error(gen, line->line_number,
                              "PSTR: string too long (%d bytes, max 255)", len);
                break;
            }

            /* Emit length byte */
            if (gen->pass == 2) {
                if (gen->code_size < gen->code_capacity) {
                    gen->code_buffer[gen->code_size++] = (uint8_t)len;
                }
            }
            gen->current_addr++;

            /* Emit string content */
            p = start;
            while (*p && *p != delim) {
                uint8_t ch;
                if (*p == '\\' && p[1]) {
                    p++;
                    switch (*p) {
                        case 'n': ch = '\n'; break;
                        case 't': ch = '\t'; break;
                        case 'r': ch = '\r'; break;
                        case '0': ch = '\0'; break;
                        case '\\': ch = '\\'; break;
                        case '"': ch = '"'; break;
                        case '\'': ch = '\''; break;
                        case 'x': case 'X':
                            if (DIR_ISXDIGIT(p[1]) && DIR_ISXDIGIT(p[2])) {
                                char hex[3] = {p[1], p[2], 0};
                                ch = (uint8_t)strtol(hex, NULL, 16);
                                p += 2;
                            } else {
                                ch = 'x';
                            }
                            break;
                        default: ch = *p; break;
                    }
                    p++;
                } else {
                    ch = (uint8_t)*p++;
                }

                if (gen->pass == 2) {
                    if (gen->code_size < gen->code_capacity) {
                        gen->code_buffer[gen->code_size++] = ch;
                    }
                }
                gen->current_addr++;
            }
            break;
        }

        case DIR_PSTR2:  /* PSTR2/DC.P2 - Pascal string with 2-byte length (Rosetta v2.1.0) */
        case DIR_STRL: {
            /* STRL/PSTR2 - String with 16-bit length prefix
             *
             * Outputs 16-bit length (little-endian) followed by string.
             * Maximum string length is 65535 bytes.
             *
             * Syntax: STRL "long string data..."
             *         PSTR2 "Hello"   ; Outputs: 05 00 48 65 6C 6C 6F
             *         DC.P2 "text"
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "STRL/PSTR2 requires a string");
                break;
            }

            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            char delim = 0;
            if (*p == '"' || *p == '\'') {
                delim = *p++;
            } else {
                codegen_error(gen, line->line_number, "STRL: expected quoted string");
                break;
            }

            /* First pass: count length */
            const char *start = p;
            int len = 0;
            while (*p && *p != delim) {
                if (*p == '\\' && p[1]) {
                    p += 2;
                    if (p[-1] == 'x' || p[-1] == 'X') {
                        if (DIR_ISXDIGIT(*p) && DIR_ISXDIGIT(p[1])) p += 2;
                    }
                } else {
                    p++;
                }
                len++;
            }

            if (len > 65535) {
                codegen_error(gen, line->line_number,
                              "STRL: string too long (%d bytes, max 65535)", len);
                break;
            }

            /* Emit 16-bit length (little-endian) */
            if (gen->pass == 2) {
                if (gen->code_size + 1 < gen->code_capacity) {
                    gen->code_buffer[gen->code_size++] = (uint8_t)(len & 0xFF);
                    gen->code_buffer[gen->code_size++] = (uint8_t)((len >> 8) & 0xFF);
                }
            }
            gen->current_addr += 2;

            /* Emit string content */
            p = start;
            while (*p && *p != delim) {
                uint8_t ch;
                if (*p == '\\' && p[1]) {
                    p++;
                    switch (*p) {
                        case 'n': ch = '\n'; break;
                        case 't': ch = '\t'; break;
                        case 'r': ch = '\r'; break;
                        case '0': ch = '\0'; break;
                        case '\\': ch = '\\'; break;
                        case '"': ch = '"'; break;
                        case '\'': ch = '\''; break;
                        case 'x': case 'X':
                            if (DIR_ISXDIGIT(p[1]) && DIR_ISXDIGIT(p[2])) {
                                char hex[3] = {p[1], p[2], 0};
                                ch = (uint8_t)strtol(hex, NULL, 16);
                                p += 2;
                            } else {
                                ch = 'x';
                            }
                            break;
                        default: ch = *p; break;
                    }
                    p++;
                } else {
                    ch = (uint8_t)*p++;
                }

                if (gen->pass == 2) {
                    if (gen->code_size < gen->code_capacity) {
                        gen->code_buffer[gen->code_size++] = ch;
                    }
                }
                gen->current_addr++;
            }
            break;
        }

        case DIR_SETCOM: {
            /* SETCOM - Set comment character(s)
             *
             * Changes the character(s) that start a comment.
             * Default is ';' for most assemblers.
             *
             * Syntax: SETCOM '#'        ; Use # for comments
             *         .SETCOM '*'       ; Use * for comments
             *         COMMENT ';'       ; Back to default
             *         SETCOM ";*"       ; Multiple comment chars
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "SETCOM requires comment character(s)");
                break;
            }

            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            char comment_chars[16];
            int num_chars = 0;

            if (*p == '"' || *p == '\'') {
                char delim = *p++;
                while (*p && *p != delim && num_chars < (int)sizeof(comment_chars) - 1) {
                    comment_chars[num_chars++] = *p++;
                }
            } else {
                /* Single unquoted character */
                comment_chars[num_chars++] = *p;
            }
            comment_chars[num_chars] = '\0';

            if (num_chars == 0) {
                codegen_error(gen, line->line_number, "SETCOM: no comment character specified");
                break;
            }

            /* Store in codegen context */
            strncpy(gen->comment_chars, comment_chars, sizeof(gen->comment_chars) - 1);
            gen->comment_chars[sizeof(gen->comment_chars) - 1] = '\0';

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; Comment character(s) set to: %s\n", comment_chars);
            }
            break;
        }

        case DIR_SETDELIM: {
            /* SETDELIM - Set string delimiter(s)
             *
             * Changes the character(s) used to delimit strings.
             * Default is both single and double quotes.
             *
             * Syntax: SETDELIM '"'      ; Only double quotes
             *         .SETDELIM "'"     ; Only single quotes
             *         DELIM "'\""`"    ; Multiple delimiters
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "SETDELIM requires delimiter character(s)");
                break;
            }

            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            char delim_chars[16];
            int num_chars = 0;

            if (*p == '"' || *p == '\'') {
                char delim = *p++;
                while (*p && *p != delim && num_chars < (int)sizeof(delim_chars) - 1) {
                    if (*p == '\\' && p[1]) {
                        p++;
                        switch (*p) {
                            case 'n': delim_chars[num_chars++] = '\n'; break;
                            case 't': delim_chars[num_chars++] = '\t'; break;
                            case '\\': delim_chars[num_chars++] = '\\'; break;
                            case '"': delim_chars[num_chars++] = '"'; break;
                            case '\'': delim_chars[num_chars++] = '\''; break;
                            default: delim_chars[num_chars++] = *p; break;
                        }
                        p++;
                    } else {
                        delim_chars[num_chars++] = *p++;
                    }
                }
            } else {
                /* Single unquoted character */
                delim_chars[num_chars++] = *p;
            }
            delim_chars[num_chars] = '\0';

            if (num_chars == 0) {
                codegen_error(gen, line->line_number, "SETDELIM: no delimiter specified");
                break;
            }

            /* Store in codegen context */
            strncpy(gen->string_delims, delim_chars, sizeof(gen->string_delims) - 1);
            gen->string_delims[sizeof(gen->string_delims) - 1] = '\0';

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; String delimiter(s) set to: %s\n", delim_chars);
            }
            break;
        }

        case DIR_CHARMAP: {
            /* CHARMAP - Define character mapping
             *
             * Maps input characters to output bytes for string processing.
             * Useful for custom character sets, screen codes, PETSCII, etc.
             *
             * Syntax: CHARMAP 'A', $C1       ; Map 'A' to $C1
             *         .CHARMAP "az", $61     ; Map 'a'-'z' starting at $61
             *         CMAP 'A', 'Z', $41     ; Map range A-Z to $41-$5A
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "CHARMAP requires source and target");
                break;
            }

            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            /* Parse source character(s) */
            uint8_t src_start = 0, src_end = 0;
            if (*p == '\'' || *p == '"') {
                char delim = *p++;
                src_start = (uint8_t)*p++;
                if (*p && *p != delim) {
                    src_end = (uint8_t)*p++;
                } else {
                    src_end = src_start;
                }
                if (*p == delim) p++;
            } else {
                /* Numeric character code */
                src_start = src_end = (uint8_t)strtol(p, (char**)&p, 0);
            }

            /* Skip comma */
            while (*p && (DIR_ISSPACE(*p) || *p == ',')) p++;  /* Iteration 56 */

            /* Parse target value */
            uint8_t target = 0;
            if (*p == '\'' || *p == '"') {
                char delim = *p++;
                target = (uint8_t)*p++;
                if (*p == delim) p++;
            } else {
                target = (uint8_t)strtol(p, (char**)&p, 0);
            }

            /* Apply mapping */
            for (int c = src_start; c <= src_end; c++) {
                gen->charmap[c] = target + (c - src_start);
            }

            if (gen->pass == 2 && gen->listing) {
                if (src_start == src_end) {
                    fprintf(gen->listing, "; CHARMAP: '%c' ($%02X) -> $%02X\n",
                            isprint(src_start) ? src_start : '?', src_start, target);
                } else {
                    fprintf(gen->listing, "; CHARMAP: '%c'-'%c' ($%02X-$%02X) -> $%02X-$%02X\n",
                            isprint(src_start) ? src_start : '?',
                            isprint(src_end) ? src_end : '?',
                            src_start, src_end, target, target + (src_end - src_start));
                }
            }
            break;
        }

        case DIR_CHARSET: {
            /* CHARSET - Select predefined character set
             *
             * Switches to a predefined character mapping.
             * Resets all 256 characters to the selected encoding.
             *
             * Syntax: CHARSET ASCII      ; Standard ASCII
             *         .CHARSET PETSCII   ; C64 PETSCII
             *         ENCODING APPLE     ; Apple II high-bit ASCII
             *         CHARSET ATASCII    ; Atari ASCII
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "CHARSET requires encoding name");
                break;
            }

            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            /* Initialize to identity mapping first */
            for (int i = 0; i < 256; i++) {
                gen->charmap[i] = (uint8_t)i;
            }

            if (strcasecmp_portable(p, "ASCII") == 0 ||
                strcasecmp_portable(p, "STANDARD") == 0) {
                /* Standard ASCII - identity mapping, already set */
                gen->highbit_mode = 0;
            } else if (strcasecmp_portable(p, "APPLE") == 0 ||
                       strcasecmp_portable(p, "APPLE2") == 0 ||
                       strcasecmp_portable(p, "HIGHASCII") == 0) {
                /* Apple II high-bit ASCII: set bit 7 on printable chars */
                for (int i = 0x20; i < 0x7F; i++) {
                    gen->charmap[i] = (uint8_t)(i | 0x80);
                }
                gen->highbit_mode = 1;
            } else if (strcasecmp_portable(p, "PETSCII") == 0 ||
                       strcasecmp_portable(p, "CBM") == 0) {
                /* PETSCII - swap upper/lower case */
                for (int i = 'A'; i <= 'Z'; i++) {
                    gen->charmap[i] = (uint8_t)(i + 32);  /* Upper -> lower range */
                }
                for (int i = 'a'; i <= 'z'; i++) {
                    gen->charmap[i] = (uint8_t)(i - 32);  /* Lower -> upper range */
                }
                gen->highbit_mode = 0;
            } else if (strcasecmp_portable(p, "ATASCII") == 0 ||
                       strcasecmp_portable(p, "ATARI") == 0) {
                /* ATASCII - mostly identity with some control chars */
                gen->highbit_mode = 0;
            } else if (strcasecmp_portable(p, "SCREEN") == 0 ||
                       strcasecmp_portable(p, "SCREENCODE") == 0) {
                /* Apple II screen codes: $00-$1F=inverse, $20-$3F=flash, $40-$7F=normal */
                for (int i = 0x20; i < 0x60; i++) {
                    gen->charmap[i] = (uint8_t)(i - 0x20);  /* Space->@ becomes $00-$3F */
                }
                for (int i = 'a'; i <= 'z'; i++) {
                    gen->charmap[i] = (uint8_t)(i - 0x60);  /* a-z -> $01-$1A */
                }
                gen->highbit_mode = 0;
            } else {
                codegen_error(gen, line->line_number,
                              "CHARSET: unknown encoding '%s'", p);
                break;
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; CHARSET set to: %s\n", p);
            }
            break;
        }

        case DIR_HIGHBIT: {
            /* HIGHBIT - Set high bit mode for strings
             *
             * Controls whether string characters have bit 7 set.
             * Useful for Apple II inverse/flash text.
             *
             * Syntax: HIGHBIT ON       ; Set bit 7 on all chars
             *         .HIGHBIT OFF     ; Clear bit 7 on all chars
             *         HIBIT 1          ; Enable high bit mode
             *         HIGHBIT LAST     ; Set bit 7 on last char only
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "HIGHBIT requires mode");
                break;
            }

            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            if (strcasecmp_portable(p, "ON") == 0 ||
                strcasecmp_portable(p, "1") == 0 ||
                strcasecmp_portable(p, "SET") == 0) {
                gen->highbit_mode = 1;  /* Set bit 7 on all chars */
            } else if (strcasecmp_portable(p, "OFF") == 0 ||
                       strcasecmp_portable(p, "0") == 0 ||
                       strcasecmp_portable(p, "CLEAR") == 0) {
                gen->highbit_mode = 0;  /* Don't modify bit 7 */
            } else if (strcasecmp_portable(p, "LAST") == 0 ||
                       strcasecmp_portable(p, "LASTONLY") == 0) {
                gen->highbit_mode = 2;  /* Set bit 7 on last char only */
            } else if (strcasecmp_portable(p, "FIRST") == 0 ||
                       strcasecmp_portable(p, "FIRSTONLY") == 0) {
                gen->highbit_mode = 3;  /* Set bit 7 on first char only */
            } else if (strcasecmp_portable(p, "INVERT") == 0 ||
                       strcasecmp_portable(p, "TOGGLE") == 0) {
                gen->highbit_mode = 4;  /* Toggle bit 7 */
            } else {
                codegen_error(gen, line->line_number,
                              "HIGHBIT: unknown mode '%s'", p);
                break;
            }

            if (gen->pass == 2 && gen->listing) {
                const char *mode_names[] = {"OFF", "ON", "LAST", "FIRST", "INVERT"};
                fprintf(gen->listing, "; HIGHBIT mode: %s\n",
                        gen->highbit_mode < 5 ? mode_names[gen->highbit_mode] : "?");
            }
            break;
        }

        case DIR_REPEAT:
        case DIR_REPT: {
            /* REPEAT/REPT - Repeat block of code N times
             *
             * Repeats the enclosed code block a specified number of times.
             * Supports nested repeats and counter variable.
             *
             * Syntax: REPEAT 10         ; Repeat 10 times
             *             NOP
             *         ENDR
             *
             *         .REPT 4           ; ORCA style
             *             ASL A
             *         .ENDR
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "REPEAT requires count");
                break;
            }

            /* Parse repeat count */
            int64_t count = 0;
            if (parse_expression(operand, &count, gen->symbols, gen->pass,
                                 gen->source_file, line->line_number) != 0) {
                codegen_error(gen, line->line_number,
                              "REPEAT: invalid count expression '%s'", operand);
                break;
            }

            if (count < 0) {
                codegen_error(gen, line->line_number,
                              "REPEAT: count cannot be negative (%lld)", (long long)count);
                break;
            }

            if (count > 65536) {
                codegen_error(gen, line->line_number,
                              "REPEAT: count too large (%lld, max 65536)", (long long)count);
                break;
            }

            /* Push repeat context onto stack */
            if (gen->repeat_depth >= MAX_REPEAT_DEPTH) {
                codegen_error(gen, line->line_number,
                              "REPEAT: nesting too deep (max %d)", MAX_REPEAT_DEPTH);
                break;
            }

            gen->repeat_stack[gen->repeat_depth].count = (int)count;
            gen->repeat_stack[gen->repeat_depth].current = 0;
            gen->repeat_stack[gen->repeat_depth].start_line = gen->current_line_idx;
            gen->repeat_stack[gen->repeat_depth].start_addr = gen->current_addr;
            gen->repeat_depth++;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; REPEAT %d times\n", (int)count);
            }
            break;
        }

        case DIR_ENDR: {
            /* ENDR - End repeat block
             *
             * Marks the end of a REPEAT block.
             * Loops back if more iterations remain.
             *
             * Syntax: ENDR
             *         .ENDR
             *         ENDREPEAT
             */
            if (gen->repeat_depth == 0) {
                codegen_error(gen, line->line_number, "ENDR without matching REPEAT");
                break;
            }

            gen->repeat_depth--;
            gen->repeat_stack[gen->repeat_depth].current++;

            if (gen->repeat_stack[gen->repeat_depth].current <
                gen->repeat_stack[gen->repeat_depth].count) {
                /* More iterations - jump back to start */
                gen->current_line_idx = gen->repeat_stack[gen->repeat_depth].start_line;
                gen->repeat_depth++;  /* Restore depth for next iteration */
            } else {
                /* Done with repeat */
                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; ENDR (completed %d iterations)\n",
                            gen->repeat_stack[gen->repeat_depth].count);
                }
            }
            break;
        }

        case DIR_TIMES: {
            /* TIMES - Repeat single instruction/directive N times
             *
             * NASM-style repeat that applies to a single line.
             * More concise than REPEAT/ENDR for single statements.
             *
             * Syntax: TIMES 16 DB 0     ; 16 zero bytes
             *         .TIMES 8 NOP      ; 8 NOPs
             *         TIMES $100-$ DB 0 ; Pad to $100
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "TIMES requires count and instruction");
                break;
            }

            /* Parse count (first token) */
            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            char count_str[64];
            int ci = 0;
            while (*p && !DIR_ISSPACE(*p) && ci < (int)sizeof(count_str) - 1) {  /* Iteration 56 */
                count_str[ci++] = *p++;
            }
            count_str[ci] = '\0';

            int64_t count = 0;
            if (parse_expression(count_str, &count, gen->symbols, gen->pass,
                                 gen->source_file, line->line_number) != 0) {
                codegen_error(gen, line->line_number,
                              "TIMES: invalid count '%s'", count_str);
                break;
            }

            if (count < 0) {
                codegen_error(gen, line->line_number,
                              "TIMES: count cannot be negative (%lld)", (long long)count);
                break;
            }

            /* Skip whitespace to get to instruction */
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            if (!*p) {
                codegen_error(gen, line->line_number, "TIMES: missing instruction");
                break;
            }

            /* Store the instruction for repeated assembly */
            /* Note: In a full implementation, this would re-parse and assemble
             * the instruction 'count' times. For now, emit a placeholder. */
            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; TIMES %lld: %s\n", (long long)count, p);
            }

            /* For simple cases like "TIMES n DB value", handle directly */
            if (strncasecmp(p, "DB", 2) == 0 || strncasecmp(p, "BYTE", 4) == 0 ||
                strncasecmp(p, "DFB", 3) == 0) {
                const char *val_str = p + (strncasecmp(p, "BYTE", 4) == 0 ? 4 :
                                           strncasecmp(p, "DFB", 3) == 0 ? 3 : 2);
                while (*val_str && DIR_ISSPACE(*val_str)) val_str++;  /* Iteration 56 */

                int64_t val = 0;
                parse_expression(val_str, &val, gen->symbols, gen->pass,
                                 gen->source_file, line->line_number);

                for (int i = 0; i < count; i++) {
                    if (gen->pass == 2 && gen->code_size < gen->code_capacity) {
                        gen->code_buffer[gen->code_size++] = (uint8_t)(val & 0xFF);
                    }
                    gen->current_addr++;
                }
            } else if (strncasecmp(p, "NOP", 3) == 0) {
                for (int i = 0; i < count; i++) {
                    if (gen->pass == 2 && gen->code_size < gen->code_capacity) {
                        gen->code_buffer[gen->code_size++] = 0xEA;  /* NOP opcode */
                    }
                    gen->current_addr++;
                }
            }
            break;
        }

        case DIR_SCOPE: {
            /* SCOPE [name] - Begin local scope
             *
             * Creates a new local scope for symbols. Symbols defined within
             * the scope are not visible outside unless exported.
             *
             * Syntax: SCOPE
             *         SCOPE "MyScope"
             *         .SCOPE module_init
             */
            #define MAX_SCOPE_DEPTH 32
            static int scope_depth = 0;
            static char scope_names[MAX_SCOPE_DEPTH][64];
            static int scope_symbol_base[MAX_SCOPE_DEPTH];

            if (scope_depth >= MAX_SCOPE_DEPTH) {
                codegen_error(gen, line->line_number, "SCOPE nesting too deep (max %d)", MAX_SCOPE_DEPTH);
                break;
            }

            /* Extract scope name if provided */
            char scope_name[64] = {0};
            if (operand && *operand) {
                const char *p = operand;
                while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                if (*p == '"' || *p == '\'') {
                    char quote = *p++;
                    int i = 0;
                    while (*p && *p != quote && i < 63) {
                        scope_name[i++] = *p++;
                    }
                    scope_name[i] = '\0';
                } else {
                    int i = 0;
                    while (*p && !DIR_ISSPACE(*p) && i < 63) {  /* Iteration 56 */
                        scope_name[i++] = *p++;
                    }
                    scope_name[i] = '\0';
                }
            } else {
                snprintf(scope_name, sizeof(scope_name), "_scope%d", scope_depth);
            }

            safe_strcpy(scope_names[scope_depth], scope_name, sizeof(scope_names[0]));
            scope_symbol_base[scope_depth] = gen->symbols ? (int)symtab_count(gen->symbols) : 0;
            scope_depth++;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; SCOPE %s (depth %d)\n", scope_name, scope_depth);
            }
            break;
        }

        case DIR_ENDSCOPE: {
            /* ENDSCOPE - End local scope
             *
             * Closes the current local scope. Local symbols become
             * inaccessible (or prefixed with scope name).
             */
            extern int scope_depth;
            extern char scope_names[MAX_SCOPE_DEPTH][64];

            if (scope_depth <= 0) {
                codegen_error(gen, line->line_number, "ENDSCOPE without matching SCOPE");
                break;
            }

            scope_depth--;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ENDSCOPE %s\n", scope_names[scope_depth]);
            }
            break;
        }

        case DIR_PHASE: {
            /* PHASE addr - Set logical PC different from physical PC
             *
             * Code stored at current physical address but assembled as if
             * at the logical address. Used for code that will be relocated
             * at runtime.
             *
             * Syntax: PHASE $4000    ; Assemble for $4000 but store here
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "PHASE requires a target address");
                break;
            }

            int64_t logical_pc = 0;
            parse_expression(operand, &logical_pc, gen->symbols, gen->pass,
                             gen->source_file, line->line_number);

            uint32_t physical_pc = gen->current_addr;
            gen->phase_offset = (int32_t)logical_pc - (int32_t)physical_pc;
            gen->in_phase = true;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; PHASE $%06X (physical $%06X, offset %+d)\n",
                        (uint32_t)logical_pc, physical_pc, (int)gen->phase_offset);
            }
            break;
        }

        case DIR_DEPHASE: {
            /* DEPHASE - End phase block, restore logical PC = physical PC
             *
             * Ends a PHASE block. Labels and addresses return to using
             * the physical (actual) PC.
             */
            if (!gen->in_phase) {
                codegen_error(gen, line->line_number, "DEPHASE without matching PHASE");
                break;
            }

            gen->in_phase = false;
            gen->phase_offset = 0;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; DEPHASE (back to physical $%06X)\n", gen->current_addr);
            }
            break;
        }

        case DIR_GOTO: {
            /* GOTO label - Unconditional branch to label
             *
             * Always generates BRL for consistent sizing between passes.
             * MPW structured assembly directive for unconditional jumps.
             *
             * Syntax: GOTO .loop
             *         GOTO done
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "GOTO requires a target label");
                break;
            }

            /* Evaluate target address */
            expr_context_t ectx = {
                .symbols = gen->symbols,
                .pc = gen->current_addr,
                .pass1 = (gen->pass == 1)
            };

            expr_result_t result;
            expr_evaluate(operand, &ectx, &result);

            if (gen->pass == 2 && !result.is_resolved) {
                codegen_error(gen, line->line_number, "GOTO target '%s' is undefined", operand);
                break;
            }

            /* Always use BRL for consistent sizing with pass 1 */
            int32_t target = result.is_resolved ? result.value : gen->current_addr;
            int32_t offset = target - (gen->current_addr + 3);  /* +3 for BRL */
            uint8_t bytes[3];
            bytes[0] = 0x82;  /* BRL opcode */
            bytes[1] = (uint8_t)(offset & 0xFF);
            bytes[2] = (uint8_t)((offset >> 8) & 0xFF);
            codegen_emit(gen, bytes, 3);
            gen->current_addr += 3;
            break;
        }

        case DIR_ENDF: {
            /* ENDF - End function
             *
             * Generates RTL if in a long function (JSL entry),
             * or RTS if in a short function (JSR entry).
             * Default to RTS if function type is unknown.
             *
             * Syntax: ENDF
             */
            uint8_t opcode = 0x60;  /* RTS opcode */
            if (gen->func_return_kind == FUNC_RETURN_LONG) {
                opcode = 0x6B;  /* RTL opcode */
            }
            codegen_emit(gen, &opcode, 1);
            gen->current_addr += 1;
            break;
        }

        case DIR_SHORTM_EMIT: {
            /* SHORTM - SEP #$20 (8-bit accumulator) */
            uint8_t bytes[2] = {0xE2, 0x20};  /* SEP #$20 */
            codegen_emit(gen, bytes, 2);
            gen->current_addr += 2;
            gen->cpu_state.m_flag = true;  /* Track 8-bit accumulator */
            break;
        }

        case DIR_LONGM_EMIT: {
            /* LONGM - REP #$20 (16-bit accumulator) */
            uint8_t bytes[2] = {0xC2, 0x20};  /* REP #$20 */
            codegen_emit(gen, bytes, 2);
            gen->current_addr += 2;
            gen->cpu_state.m_flag = false;  /* Track 16-bit accumulator */
            break;
        }

        case DIR_SHORTAX_EMIT: {
            /* SHORTAX - SEP #$30 (8-bit both) */
            uint8_t bytes[2] = {0xE2, 0x30};  /* SEP #$30 */
            codegen_emit(gen, bytes, 2);
            gen->current_addr += 2;
            gen->cpu_state.m_flag = true;
            gen->cpu_state.x_flag = true;
            break;
        }

        case DIR_LONGAX_EMIT: {
            /* LONGAX - REP #$30 (16-bit both) */
            uint8_t bytes[2] = {0xC2, 0x30};  /* REP #$30 */
            codegen_emit(gen, bytes, 2);
            gen->current_addr += 2;
            gen->cpu_state.m_flag = false;
            gen->cpu_state.x_flag = false;
            break;
        }

        case DIR_SHORTX_EMIT: {
            /* IND8 - SEP #$10 (8-bit index) */
            uint8_t bytes[2] = {0xE2, 0x10};  /* SEP #$10 */
            codegen_emit(gen, bytes, 2);
            gen->current_addr += 2;
            gen->cpu_state.x_flag = true;  /* Track 8-bit index */
            break;
        }

        case DIR_LONGX_EMIT: {
            /* IND16 - REP #$10 (16-bit index) */
            uint8_t bytes[2] = {0xC2, 0x10};  /* REP #$10 */
            codegen_emit(gen, bytes, 2);
            gen->current_addr += 2;
            gen->cpu_state.x_flag = false;  /* Track 16-bit index */
            break;
        }

        case DIR_ORCA_SHORT:
        case DIR_ORCA_LONG: {
            /* Parse operand: m/x/mx/a/i/am/ma/ai/ia/etc. (comma or no
             * separator, lowercase or uppercase).  Emit SEP/REP #$N where
             * N has bit 5 set for M and bit 4 set for X. */
            bool is_short = (dir == DIR_ORCA_SHORT);
            uint8_t mask = 0;
            const char *p = operand ? operand : "";
            while (*p && DIR_ISSPACE(*p)) p++;
            if (!*p) {
                /* "short"/"long" alone defaults to m (accumulator) */
                mask = 0x20;
            } else {
                for (; *p; p++) {
                    char c = *p;
                    if (c == ' ' || c == '\t' || c == ',') continue;
                    if (c == ';') break;
                    if (c == 'm' || c == 'M' || c == 'a' || c == 'A') {
                        mask |= 0x20;
                    } else if (c == 'x' || c == 'X' || c == 'i' || c == 'I') {
                        mask |= 0x10;
                    } else {
                        /* Unknown flag letter — fall back to m */
                        mask = 0x20;
                        break;
                    }
                }
                if (!mask) mask = 0x20;
            }
            uint8_t bytes[2];
            bytes[0] = is_short ? 0xE2 : 0xC2;  /* SEP / REP */
            bytes[1] = mask;
            codegen_emit(gen, bytes, 2);
            gen->current_addr += 2;
            if (mask & 0x20) gen->cpu_state.m_flag = is_short;
            if (mask & 0x10) gen->cpu_state.x_flag = is_short;
            break;
        }

        case DIR_ORCA_SETCOM: {
            /* Comment-column setting, no-op for code emission */
            break;
        }

        case DIR_ORCA_KEEP: {
            /* Output-name hint, no-op for code emission */
            break;
        }

        case DIR_ORCA_PH2:
        case DIR_ORCA_PH4:
        case DIR_ORCA_PL2:
        case DIR_ORCA_PL4: {
            /* Evaluate the operand for ph*/pl* and emit the expansion.
             * Immediate form:  ph2 #val -> PEA val  ;  ph4 #val -> PEA >val / PEA <val
             * Memory form:     ph2 addr -> LDA addr / PHA
             *                  ph4 addr -> LDA addr+2 / PHA / LDA addr / PHA
             *                  pl2 addr -> PLA / STA addr
             *                  pl4 addr -> PLA / STA addr / PLA / STA addr+2 */
            const char *op = operand ? operand : "";
            while (*op && DIR_ISSPACE(*op)) op++;
            bool is_immediate = (*op == '#');
            const char *expr = is_immediate ? op + 1 : op;

            expr_result_t r;
            (void)expr_evaluate(expr, expr_ctx, &r);
            uint32_t v = r.value;

            /* Pad to exact byte counts that match pass-1 pc increments */
            uint8_t buf[12];
            int emit_len = 0;

            if (dir == DIR_ORCA_PH2) {
                if (is_immediate) {
                    buf[emit_len++] = 0xF4;                 /* PEA */
                    buf[emit_len++] = (uint8_t)(v & 0xFF);
                    buf[emit_len++] = (uint8_t)((v >> 8) & 0xFF);
                    /* 3 bytes */
                } else {
                    buf[emit_len++] = 0xAD;                 /* LDA abs */
                    buf[emit_len++] = (uint8_t)(v & 0xFF);
                    buf[emit_len++] = (uint8_t)((v >> 8) & 0xFF);
                    buf[emit_len++] = 0x48;                 /* PHA */
                    /* 4 bytes */
                }
            } else if (dir == DIR_ORCA_PH4) {
                if (is_immediate) {
                    /* PEA high */
                    buf[emit_len++] = 0xF4;
                    buf[emit_len++] = (uint8_t)((v >> 16) & 0xFF);
                    buf[emit_len++] = (uint8_t)((v >> 24) & 0xFF);
                    /* PEA low */
                    buf[emit_len++] = 0xF4;
                    buf[emit_len++] = (uint8_t)(v & 0xFF);
                    buf[emit_len++] = (uint8_t)((v >> 8) & 0xFF);
                    /* 6 bytes */
                } else {
                    /* LDA addr+2 / PHA / LDA addr / PHA */
                    uint32_t high = v + 2;
                    buf[emit_len++] = 0xAD;
                    buf[emit_len++] = (uint8_t)(high & 0xFF);
                    buf[emit_len++] = (uint8_t)((high >> 8) & 0xFF);
                    buf[emit_len++] = 0x48;
                    buf[emit_len++] = 0xAD;
                    buf[emit_len++] = (uint8_t)(v & 0xFF);
                    buf[emit_len++] = (uint8_t)((v >> 8) & 0xFF);
                    buf[emit_len++] = 0x48;
                    /* 8 bytes */
                }
            } else if (dir == DIR_ORCA_PL2) {
                /* PLA / STA addr (absolute) — pad to 4 bytes */
                buf[emit_len++] = 0x68;                     /* PLA */
                buf[emit_len++] = 0x8D;                     /* STA abs */
                buf[emit_len++] = (uint8_t)(v & 0xFF);
                buf[emit_len++] = (uint8_t)((v >> 8) & 0xFF);
                /* 4 bytes */
            } else { /* DIR_ORCA_PL4 */
                uint32_t high = v + 2;
                buf[emit_len++] = 0x68;
                buf[emit_len++] = 0x8D;
                buf[emit_len++] = (uint8_t)(v & 0xFF);
                buf[emit_len++] = (uint8_t)((v >> 8) & 0xFF);
                buf[emit_len++] = 0x68;
                buf[emit_len++] = 0x8D;
                buf[emit_len++] = (uint8_t)(high & 0xFF);
                buf[emit_len++] = (uint8_t)((high >> 8) & 0xFF);
                /* 8 bytes */
            }

            if (!r.is_resolved && gen->pass == 2) {
                codegen_warning(gen, line->line_number,
                    "Unresolved expression (treated as external)");
            }
            codegen_emit(gen, buf, emit_len);
            gen->current_addr += emit_len;
            break;
        }

        case DIR_WRITELN:
        case DIR_WRITE: {
            /* WRITELN/WRITE - MPW debug output (no-op) */
            /* These directives print messages during assembly, ignored in pass 1 */
            break;
        }

        case DIR_EQUSECT: {
            /* EQUSECT addr - Set base address for EQUDS */
            expr_evaluate(operand, &expr_ctx, &expr_result);
            gen->equsect_addr = expr_result.value;
            gen->in_equsect = true;
            /* Define label if present */
            if (label && *label) {
                symtab_define(gen->symbols, label, gen->equsect_addr, SYM_EQUATE, 0);
            }
            break;
        }

        case DIR_EQUDS: {
            /* EQUDS label|* - Define label at current equate address */
            if (label && *label) {
                symtab_define(gen->symbols, label, gen->equsect_addr, SYM_EQUATE, 0);
            }
            /* EQUDS * just defines label at current addr, no increment */
            /* EQUDS count would increment, but MPW usage shows EQUDS * mostly */
            break;
        }

        case DIR_EQUDS_B: {
            /* EQUDS.B count - Advance equate address by count bytes */
            if (label && *label) {
                symtab_define(gen->symbols, label, gen->equsect_addr, SYM_EQUATE, 0);
            }
            expr_evaluate(operand, &expr_ctx, &expr_result);
            gen->equsect_addr += expr_result.value;
            break;
        }

        case DIR_EQUDS_A:
        case DIR_EQUDS_W: {
            /* EQUDS.W count - Advance equate address by count words */
            if (label && *label) {
                symtab_define(gen->symbols, label, gen->equsect_addr, SYM_EQUATE, 0);
            }
            expr_evaluate(operand, &expr_ctx, &expr_result);
            gen->equsect_addr += expr_result.value * 2;
            break;
        }

        case DIR_EQUDS_L: {
            /* EQUDS.L count - Advance equate address by count longs */
            if (label && *label) {
                symtab_define(gen->symbols, label, gen->equsect_addr, SYM_EQUATE, 0);
            }
            expr_evaluate(operand, &expr_ctx, &expr_result);
            gen->equsect_addr += expr_result.value * 4;
            break;
        }

        case DIR_ACTR: {
            /* ACTR count - Set loop counter (MPW macro preprocessor) */
            /* Handled by preprocessor, no-op here */
            break;
        }

        case DIR_ENDW: {
            /* ENDW - End WHILE loop (MPW macro preprocessor) */
            /* Handled by preprocessor, no-op here */
            break;
        }

        case DIR_LOCAL: {
            /* LOCAL symbol[,symbol...] - Declare local symbols
             *
             * Marks symbols as local to the current scope.
             * They will not be exported or visible outside the scope.
             *
             * Syntax: LOCAL temp, counter, ptr
             *         .LOCAL _loop
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "LOCAL requires symbol name(s)");
                break;
            }

            char buf[256];
            safe_strcpy(buf, operand, sizeof(buf));
            char *token = strtok(buf, ",");

            while (token) {
                while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */
                char *end = token + strlen(token) - 1;
                while (end > token && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

                if (*token) {
                    /* Mark symbol as local */
                    symbol_t *sym = symtab_lookup(gen->symbols, token);
                    if (sym) {
                        sym->flags |= SYMF_LOCAL;
                    } else {
                        /* Define as local symbol with current address */
                        symtab_define(gen->symbols, token, gen->current_addr, SYM_LABEL, SYMF_LOCAL);
                    }

                    if (gen->pass == 2 && gen->listing) {
                        fprintf(gen->listing, "; LOCAL %s\n", token);
                    }
                }
                token = strtok(NULL, ",");
            }
            break;
        }

        case DIR_PUSHS: {
            /* PUSHS - Push scope state
             *
             * Saves the current scope state to a stack, allowing
             * temporary scope changes that can be restored.
             */
            #define MAX_SCOPE_STACK 16
            static int scope_stack[MAX_SCOPE_STACK];
            static int scope_stack_ptr = 0;
            extern int scope_depth;

            if (scope_stack_ptr >= MAX_SCOPE_STACK) {
                codegen_error(gen, line->line_number, "PUSHS: scope stack overflow");
                break;
            }

            scope_stack[scope_stack_ptr++] = scope_depth;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; PUSHS (saved depth %d)\n", scope_depth);
            }
            break;
        }

        case DIR_POPS: {
            /* POPS - Pop scope state
             *
             * Restores the previously saved scope state.
             */
            extern int scope_stack[MAX_SCOPE_STACK];
            extern int scope_stack_ptr;
            extern int scope_depth;

            if (scope_stack_ptr <= 0) {
                codegen_error(gen, line->line_number, "POPS: scope stack underflow");
                break;
            }

            scope_depth = scope_stack[--scope_stack_ptr];

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; POPS (restored depth %d)\n", scope_depth);
            }
            break;
        }

        case DIR_NOWARN: {
            /* NOWARN [warning_id...] - Disable specific warnings
             *
             * Disables specific assembler warnings by ID or category.
             * Without arguments, disables all warnings.
             *
             * Syntax: NOWARN
             *         NOWARN 101,102
             *         NOWARN UNUSED,DEPRECATED
             */
            #define MAX_DISABLED_WARNINGS 64
            static int disabled_warnings[MAX_DISABLED_WARNINGS];
            static int disabled_warning_count = 0;

            if (!operand || !*operand) {
                /* Disable all warnings */
                gen->suppress_warnings = true;
                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; NOWARN (all warnings disabled)\n");
                }
            } else {
                /* Disable specific warnings */
                char buf[256];
                safe_strcpy(buf, operand, sizeof(buf));
                char *token = strtok(buf, ",");

                while (token && disabled_warning_count < MAX_DISABLED_WARNINGS) {
                    while (*token && DIR_ISSPACE(*token)) token++;  /* Iteration 56 */

                    /* Parse warning ID or category */
                    int warn_id = 0;
                    if (DIR_ISDIGIT(*token)) {  /* Iteration 56 */
                        warn_id = (int)strtol(token, NULL, 0);
                    } else {
                        /* Named categories */
                        if (strcasecmp_portable(token, "UNUSED") == 0) warn_id = 100;
                        else if (strcasecmp_portable(token, "DEPRECATED") == 0) warn_id = 200;
                        else if (strcasecmp_portable(token, "RANGE") == 0) warn_id = 300;
                        else if (strcasecmp_portable(token, "COMPATIBILITY") == 0) warn_id = 400;
                    }

                    if (warn_id > 0) {
                        disabled_warnings[disabled_warning_count++] = warn_id;
                    }
                    token = strtok(NULL, ",");
                }

                if (gen->pass == 2 && gen->listing) {
                    fprintf(gen->listing, "; NOWARN: %s\n", operand);
                }
            }
            break;
        }

        case DIR_WARNING: {
            /* WARNING "message" - Emit custom warning
             *
             * Outputs a warning message. Unlike WARN, always emits
             * (not conditional). Increments warning count.
             *
             * Syntax: WARNING "This is deprecated"
             */
            if (!operand || !*operand) {
                break;
            }

            if (gen->pass == 2 && !gen->suppress_warnings) {
                const char *msg = operand;
                if (*msg == '"' || *msg == '\'') {
                    msg++;
                    size_t len = strlen(msg);
                    if (len > 0 && (msg[len-1] == '"' || msg[len-1] == '\'')) {
                        fprintf(stderr, "WARNING: %s:%d: %.*s\n",
                                gen->current_file, line->line_number,
                                (int)(len - 1), msg);
                    } else {
                        fprintf(stderr, "WARNING: %s:%d: %s\n",
                                gen->current_file, line->line_number, msg);
                    }
                } else {
                    fprintf(stderr, "WARNING: %s:%d: %s\n",
                            gen->current_file, line->line_number, msg);
                }
                gen->warning_count++;
            }
            break;
        }

        case DIR_ERROR: {
            /* ERROR "message" - Emit custom error
             *
             * Outputs an error message and stops assembly.
             *
             * Syntax: ERROR "Invalid configuration"
             *         .ERROR "Unsupported platform"
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "User-defined error");
                break;
            }

            const char *msg = operand;
            if (*msg == '"' || *msg == '\'') {
                msg++;
                size_t len = strlen(msg);
                if (len > 0 && (msg[len-1] == '"' || msg[len-1] == '\'')) {
                    char clean_msg[256];
                    if (len - 1 < sizeof(clean_msg)) {
                        strncpy(clean_msg, msg, len - 1);
                        clean_msg[len - 1] = '\0';
                        codegen_error(gen, line->line_number, "%s", clean_msg);
                    } else {
                        codegen_error(gen, line->line_number, "%s", msg);
                    }
                } else {
                    codegen_error(gen, line->line_number, "%s", msg);
                }
            } else {
                codegen_error(gen, line->line_number, "%s", msg);
            }
            break;
        }

        case DIR_MESSAGE: {
            /* MESSAGE "text" - Emit informational message
             *
             * Outputs an informational message during assembly.
             * Does not affect warning/error counts.
             *
             * Syntax: MESSAGE "Assembling module A"
             *         .MSG "Version 1.0"
             */
            if (!operand || !*operand) {
                break;
            }

            if (gen->pass == 2) {
                const char *msg = operand;
                if (*msg == '"' || *msg == '\'') {
                    msg++;
                    size_t len = strlen(msg);
                    if (len > 0 && (msg[len-1] == '"' || msg[len-1] == '\'')) {
                        printf("MESSAGE: %.*s\n", (int)(len - 1), msg);
                    } else {
                        printf("MESSAGE: %s\n", msg);
                    }
                } else {
                    printf("MESSAGE: %s\n", msg);
                }
            }
            break;
        }

        case DIR_STRUCT: {
            /* STRUCT name - Begin structure definition
             *
             * Defines a named structure type with sized fields.
             * Structure fields are defined with FIELD directive.
             *
             * Syntax: STRUCT MyStruct
             *         .STRUCT Point
             */
            #define MAX_STRUCT_DEPTH 16
            #define MAX_STRUCT_FIELDS 64
            typedef struct {
                char name[64];
                int offset;
                int field_count;
                struct {
                    char name[32];
                    int offset;
                    int size;
                    int type;  /* 0=byte, 1=word, 2=long, 3=ptr, 4=array */
                } fields[MAX_STRUCT_FIELDS];
            } struct_def_t;
            static struct_def_t struct_stack[MAX_STRUCT_DEPTH];
            static int struct_depth = 0;

            if (struct_depth >= MAX_STRUCT_DEPTH) {
                codegen_error(gen, line->line_number, "STRUCT nesting too deep");
                break;
            }

            /* Get structure name */
            char struct_name[64] = {0};
            if (label && *label) {
                safe_strcpy(struct_name, label, sizeof(struct_name));
            } else if (operand && *operand) {
                const char *p = operand;
                while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                int i = 0;
                while (*p && !DIR_ISSPACE(*p) && i < 63) {  /* Iteration 56 */
                    struct_name[i++] = *p++;
                }
                struct_name[i] = '\0';
            } else {
                snprintf(struct_name, sizeof(struct_name), "_struct%d", struct_depth);
            }

            /* Initialize structure */
            struct_def_t *s = &struct_stack[struct_depth];
            memset(s, 0, sizeof(*s));
            safe_strcpy(s->name, struct_name, sizeof(s->name));
            struct_depth++;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; STRUCT %s\n", struct_name);
            }
            break;
        }

        case DIR_ENDS: {
            /* ENDSTRUCT - End structure definition
             *
             * Closes the current structure and defines its size.
             */
            extern struct_def_t struct_stack[MAX_STRUCT_DEPTH];
            extern int struct_depth;

            if (struct_depth <= 0) {
                codegen_error(gen, line->line_number, "ENDSTRUCT without matching STRUCT");
                break;
            }

            struct_depth--;
            struct_def_t *s = &struct_stack[struct_depth];

            /* Define structure size symbol */
            char size_sym[80];
            snprintf(size_sym, sizeof(size_sym), "%s_SIZE", s->name);
            symtab_define(gen->symbols, size_sym, s->offset, SYM_CONSTANT, 0);

            /* Define structure type symbol */
            symtab_define(gen->symbols, s->name, s->offset, SYM_RECORD, 0);

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ENDSTRUCT %s (size=%d, %d fields)\n",
                        s->name, s->offset, s->field_count);
            }
            break;
        }

        case DIR_FIELD: {
            /* FIELD name,size[,type] - Define structure field
             *
             * Adds a field to the current structure.
             * Types: BYTE, WORD, LONG, PTR, ARRAY
             *
             * Syntax: FIELD x,2       ; 2-byte field
             *         FIELD data,256  ; 256-byte array
             */
            extern struct_def_t struct_stack[MAX_STRUCT_DEPTH];
            extern int struct_depth;

            if (struct_depth <= 0) {
                codegen_error(gen, line->line_number, "FIELD outside of STRUCT");
                break;
            }

            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "FIELD requires name,size");
                break;
            }

            struct_def_t *s = &struct_stack[struct_depth - 1];
            if (s->field_count >= MAX_STRUCT_FIELDS) {
                codegen_error(gen, line->line_number, "Too many structure fields");
                break;
            }

            /* Parse name,size[,type] */
            char buf[128];
            safe_strcpy(buf, operand, sizeof(buf));
            char *name_str = buf;
            char *size_str = strchr(buf, ',');
            char *type_str = NULL;

            if (!size_str) {
                /* Use label as name, operand as size */
                if (label && *label) {
                    name_str = (char *)label;
                    size_str = buf;
                } else {
                    codegen_error(gen, line->line_number, "FIELD requires size");
                    break;
                }
            } else {
                *size_str++ = '\0';
                type_str = strchr(size_str, ',');
                if (type_str) *type_str++ = '\0';
            }

            /* Trim whitespace */
            while (*name_str && DIR_ISSPACE(*name_str)) name_str++;  /* Iteration 56 */
            while (*size_str && DIR_ISSPACE(*size_str)) size_str++;  /* Iteration 56 */

            int field_size = (int)strtol(size_str, NULL, 0);
            if (field_size <= 0) field_size = 1;

            int field_type = 0;
            if (type_str) {
                while (*type_str && DIR_ISSPACE(*type_str)) type_str++;  /* Iteration 56 */
                if (strcasecmp_portable(type_str, "WORD") == 0) field_type = 1;
                else if (strcasecmp_portable(type_str, "LONG") == 0) field_type = 2;
                else if (strcasecmp_portable(type_str, "PTR") == 0) field_type = 3;
                else if (strcasecmp_portable(type_str, "ARRAY") == 0) field_type = 4;
            }

            /* Add field */
            int fi = s->field_count;
            safe_strcpy(s->fields[fi].name, name_str, sizeof(s->fields[fi].name));
            s->fields[fi].offset = s->offset;
            s->fields[fi].size = field_size;
            s->fields[fi].type = field_type;
            s->field_count++;

            /* Define field offset symbol */
            char field_sym[96];
            snprintf(field_sym, sizeof(field_sym), "%s.%s", s->name, name_str);
            symtab_define(gen->symbols, field_sym, s->offset, SYM_CONSTANT, 0);

            s->offset += field_size;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; FIELD %s.%s offset=%d size=%d\n",
                        s->name, name_str, s->fields[fi].offset, field_size);
            }
            break;
        }

        case DIR_SIZEOF_STRUCT: {
            /* SIZEOFSTRUCT name - Get size of structure
             *
             * Returns the size of a defined structure.
             * Result stored in label or as expression value.
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "SIZEOFSTRUCT requires structure name");
                break;
            }

            char size_sym[80];
            snprintf(size_sym, sizeof(size_sym), "%s_SIZE", operand);
            symbol_t *sym = symtab_lookup(gen->symbols, size_sym);

            if (!sym && gen->pass == 2) {
                codegen_error(gen, line->line_number, "Unknown structure '%s'", operand);
                break;
            }

            if (label && *label && sym) {
                symtab_define(gen->symbols, label, sym->value, SYM_CONSTANT, 0);
                if (gen->pass == 2) {
                    printf("; %s = SIZEOFSTRUCT(%s) = %d\n", label, operand, sym->value);
                }
            }
            break;
        }

        case DIR_UNION: {
            /* UNION name - Begin union definition
             *
             * Defines a union type where all fields share the same offset.
             * Size is the maximum of all field sizes.
             *
             * Syntax: UNION MyUnion
             */
            #define MAX_UNION_DEPTH 8
            typedef struct {
                char name[64];
                int max_size;
                int field_count;
            } union_def_t;
            static union_def_t union_stack[MAX_UNION_DEPTH];
            static int union_depth = 0;

            if (union_depth >= MAX_UNION_DEPTH) {
                codegen_error(gen, line->line_number, "UNION nesting too deep");
                break;
            }

            char union_name[64] = {0};
            if (label && *label) {
                safe_strcpy(union_name, label, sizeof(union_name));
            } else if (operand && *operand) {
                const char *p = operand;
                while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                int i = 0;
                while (*p && !DIR_ISSPACE(*p) && i < 63) {  /* Iteration 56 */
                    union_name[i++] = *p++;
                }
                union_name[i] = '\0';
            } else {
                snprintf(union_name, sizeof(union_name), "_union%d", union_depth);
            }

            union_def_t *u = &union_stack[union_depth];
            memset(u, 0, sizeof(*u));
            safe_strcpy(u->name, union_name, sizeof(u->name));
            union_depth++;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; UNION %s\n", union_name);
            }
            break;
        }

        case DIR_ENDU: {
            /* ENDUNION - End union definition */
            extern union_def_t union_stack[MAX_UNION_DEPTH];
            extern int union_depth;

            if (union_depth <= 0) {
                codegen_error(gen, line->line_number, "ENDUNION without matching UNION");
                break;
            }

            union_depth--;
            union_def_t *u = &union_stack[union_depth];

            /* Define union size symbol */
            char size_sym[80];
            snprintf(size_sym, sizeof(size_sym), "%s_SIZE", u->name);
            symtab_define(gen->symbols, size_sym, u->max_size, SYM_CONSTANT, 0);

            symtab_define(gen->symbols, u->name, u->max_size, SYM_RECORD, 0);

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ENDUNION %s (size=%d, %d fields)\n",
                        u->name, u->max_size, u->field_count);
            }
            break;
        }

        case DIR_BITFIELD: {
            /* BITFIELD name,bits[,offset] - Define bit field
             *
             * Defines a bit field within a structure or union.
             *
             * Syntax: BITFIELD flags,4      ; 4-bit field
             *         BITFIELD mode,2,4     ; 2 bits at bit offset 4
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "BITFIELD requires name,bits");
                break;
            }

            char buf[128];
            safe_strcpy(buf, operand, sizeof(buf));
            char *name_str = buf;
            char *bits_str = strchr(buf, ',');
            char *offset_str = NULL;

            if (!bits_str) {
                codegen_error(gen, line->line_number, "BITFIELD requires bit count");
                break;
            }
            *bits_str++ = '\0';
            offset_str = strchr(bits_str, ',');
            if (offset_str) *offset_str++ = '\0';

            while (*name_str && DIR_ISSPACE(*name_str)) name_str++;  /* Iteration 56 */
            while (*bits_str && DIR_ISSPACE(*bits_str)) bits_str++;  /* Iteration 56 */

            int bits = (int)strtol(bits_str, NULL, 0);
            int bit_offset = offset_str ? (int)strtol(offset_str, NULL, 0) : 0;

            /* Create mask constant */
            uint32_t mask = ((1U << bits) - 1) << bit_offset;
            char mask_sym[80];
            snprintf(mask_sym, sizeof(mask_sym), "%s_MASK", name_str);
            symtab_define(gen->symbols, mask_sym, mask, SYM_CONSTANT, 0);

            char shift_sym[80];
            snprintf(shift_sym, sizeof(shift_sym), "%s_SHIFT", name_str);
            symtab_define(gen->symbols, shift_sym, bit_offset, SYM_CONSTANT, 0);

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; BITFIELD %s: %d bits at offset %d (mask=$%X)\n",
                        name_str, bits, bit_offset, mask);
            }
            break;
        }

        case DIR_ALIGNFIELD: {
            /* ALIGNFIELD boundary - Align next field to boundary
             *
             * Pads the current structure offset to the specified alignment.
             *
             * Syntax: ALIGNFIELD 2   ; Align to word boundary
             *         ALIGNFIELD 4   ; Align to long boundary
             */
            extern struct_def_t struct_stack[MAX_STRUCT_DEPTH];
            extern int struct_depth;

            if (struct_depth <= 0) {
                codegen_error(gen, line->line_number, "ALIGNFIELD outside of STRUCT");
                break;
            }

            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "ALIGNFIELD requires boundary");
                break;
            }

            int align = (int)strtol(operand, NULL, 0);
            if (align <= 0) align = 1;

            struct_def_t *s = &struct_stack[struct_depth - 1];
            int padding = (align - (s->offset % align)) % align;
            s->offset += padding;

            if (gen->pass == 2 && gen->listing && padding > 0) {
                fprintf(gen->listing, "; ALIGNFIELD %d: added %d padding bytes\n",
                        align, padding);
            }
            break;
        }

        case DIR_COMPILE_IF: {
            /* COMPILE_IF condition - Conditional compilation block
             *
             * Similar to IF/ELSE but specifically for compile-time decisions.
             * The condition must be evaluable at assembly time.
             * Clearer intent than IF for configuration-based compilation.
             *
             * Syntax: COMPILE_IF DEBUG_ENABLED
             *             ... debug code ...
             *         COMPILE_ELSE
             *             ... release code ...
             *         COMPILE_ENDIF
             *
             * Can also be used for one-shot checks:
             * COMPILE_IF FEATURE_X
             *     INCLUDE "feature_x.s"
             * COMPILE_ENDIF
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "COMPILE_IF requires condition");
                break;
            }

            /* Evaluate condition */
            expression_result_t cond_res = expression_evaluate(gen->symtab, operand,
                                                                gen->pc, gen->current_segment);

            /* Use existing conditional system - push onto IF stack */
            if (gen->if_stack_ptr >= MAX_IF_DEPTH) {
                codegen_error(gen, line->line_number, "COMPILE_IF: conditional nesting too deep");
                break;
            }

            /* If condition evaluates false or is undefined, skip this block */
            bool condition_met = cond_res.valid && cond_res.value != 0;
            gen->if_stack[gen->if_stack_ptr].active = condition_met;
            gen->if_stack[gen->if_stack_ptr].else_seen = false;
            gen->if_stack_ptr++;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; COMPILE_IF %s: %s\n",
                        operand, condition_met ? "TRUE" : "FALSE");
            }
            break;
        }

        case DIR_COMPILE_ERROR: {
            /* COMPILE_ERROR "message" - Emit compile-time error
             *
             * When this directive is reached during assembly, emits an
             * error and halts. Useful for detecting invalid configurations
             * or unsupported code paths.
             *
             * Syntax: COMPILE_ERROR "Unsupported platform"
             *         .COMPILE_ERROR 'Invalid configuration'
             *
             * Often used inside conditional blocks:
             * COMPILE_IF TARGET == UNKNOWN
             *     COMPILE_ERROR "Unknown target platform"
             * COMPILE_ENDIF
             */
            if (gen->pass == 2) {
                const char *msg = "Compilation error";
                if (operand && *operand) {
                    const char *p = operand;
                    while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                    if (*p == '"' || *p == '\'') {
                        char delim = *p++;
                        static char err_msg[256];
                        int i = 0;
                        while (*p && *p != delim && i < (int)sizeof(err_msg) - 1) {
                            err_msg[i++] = *p++;
                        }
                        err_msg[i] = '\0';
                        msg = err_msg;
                    } else {
                        msg = p;
                    }
                }
                codegen_error(gen, line->line_number, "COMPILE_ERROR: %s", msg);
            }
            break;
        }

        case DIR_COMPILE_WARN: {
            /* COMPILE_WARN "message" - Emit compile-time warning
             *
             * When this directive is reached, emits a warning but continues
             * assembly. Useful for deprecation notices or optional checks.
             *
             * Syntax: COMPILE_WARN "Using deprecated API"
             *         .COMPILE_WARN 'Consider using new interface'
             *
             * Unlike COMPILE_ERROR, does not halt assembly.
             */
            if (gen->pass == 2) {
                const char *msg = "Compilation warning";
                if (operand && *operand) {
                    const char *p = operand;
                    while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                    if (*p == '"' || *p == '\'') {
                        char delim = *p++;
                        static char warn_msg[256];
                        int i = 0;
                        while (*p && *p != delim && i < (int)sizeof(warn_msg) - 1) {
                            warn_msg[i++] = *p++;
                        }
                        warn_msg[i] = '\0';
                        msg = warn_msg;
                    } else {
                        msg = p;
                    }
                }
                fprintf(stderr, "WARNING: %s:%d: %s\n",
                        gen->source_file, line->line_number, msg);
                gen->warning_count++;

                if (gen->listing) {
                    fprintf(gen->listing, "; COMPILE_WARN: %s\n", msg);
                }
            }
            break;
        }

        case DIR_ALIGNOF: {
            /* ALIGNOF symbol - Get alignment requirement
             *
             * Returns the alignment requirement (in bytes) of a symbol.
             * For labels, returns alignment based on address.
             * For structures, returns maximum field alignment.
             *
             * Syntax: align_val = ALIGNOF my_struct
             *         ALIGNOF label      ; Label in first column stores result
             *
             * Returns:
             * - 1: byte-aligned (no special alignment)
             * - 2: word-aligned (address % 2 == 0)
             * - 4: long-aligned (address % 4 == 0)
             * - 256: page-aligned (address % 256 == 0)
             */
            if (!label || !*label) {
                codegen_error(gen, line->line_number, "ALIGNOF requires a label to store result");
                break;
            }
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "ALIGNOF requires a symbol name");
                break;
            }

            uint32_t alignment = 1;  /* Default: byte-aligned */
            symbol_t *sym = symtab_lookup(gen->symbols, operand);

            if (!sym) {
                if (gen->pass == 2) {
                    codegen_error(gen, line->line_number,
                                  "ALIGNOF: undefined symbol '%s'", operand);
                }
            } else {
                /* Determine alignment based on symbol address or type */
                uint32_t addr = sym->value;

                /* Check alignment from most to least restrictive */
                if ((addr & 0xFF) == 0) {
                    alignment = 256;  /* Page-aligned */
                } else if ((addr & 0x0F) == 0) {
                    alignment = 16;   /* 16-byte aligned */
                } else if ((addr & 0x07) == 0) {
                    alignment = 8;    /* 8-byte aligned */
                } else if ((addr & 0x03) == 0) {
                    alignment = 4;    /* Long-aligned */
                } else if ((addr & 0x01) == 0) {
                    alignment = 2;    /* Word-aligned */
                }

                /* For structures, use declared alignment if available */
                if (sym->type == SYM_RECORD && sym->alignment > alignment) {
                    alignment = sym->alignment;
                }
            }

            symtab_define(gen->symbols, label, alignment, SYM_CONSTANT, 0);

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; %s = ALIGNOF(%s) = %u\n",
                        label, operand, alignment);
            }
            break;
        }

        case DIR_OFFSETOF: {
            /* OFFSETOF struct.field - Get offset of field in structure
             *
             * Returns the byte offset of a field within a structure.
             * The field name must be qualified with the structure name.
             *
             * Syntax: off = OFFSETOF MyStruct.field_name
             *         OFFSETOF Record.member
             *
             * The field symbols are typically defined as:
             *   MyStruct_field_name EQU offset_value
             * during STRUCT processing.
             */
            if (!label || !*label) {
                codegen_error(gen, line->line_number, "OFFSETOF requires a label to store result");
                break;
            }
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "OFFSETOF requires struct.field");
                break;
            }

            uint32_t offset = 0;
            char field_sym[128];

            /* Convert dot notation to underscore: MyStruct.field -> MyStruct_field */
            char *dot = strchr(operand, '.');
            if (dot) {
                size_t struct_len = dot - operand;
                if (struct_len >= 64) struct_len = 63;

                char struct_name[64];
                strncpy(struct_name, operand, struct_len);
                struct_name[struct_len] = '\0';

                snprintf(field_sym, sizeof(field_sym), "%s_%s", struct_name, dot + 1);
            } else {
                /* No dot - look up directly */
                safe_strcpy(field_sym, operand, sizeof(field_sym));
            }

            /* Trim trailing whitespace */
            char *end = field_sym + strlen(field_sym) - 1;
            while (end >= field_sym && DIR_ISSPACE(*end)) *end-- = '\0';  /* Iteration 56 */

            symbol_t *sym = symtab_lookup(gen->symbols, field_sym);

            if (!sym) {
                if (gen->pass == 2) {
                    codegen_error(gen, line->line_number,
                                  "OFFSETOF: undefined field '%s'", field_sym);
                }
            } else {
                offset = sym->value;
            }

            symtab_define(gen->symbols, label, offset, SYM_CONSTANT, 0);

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; %s = OFFSETOF(%s) = %u\n",
                        label, operand, offset);
            }
            break;
        }

        /*=======================================================================
         * REPEAT BLOCKS (Iteration 44)
         *
         * REPT n / ENDR - Repeat block n times
         * IRP var,<item1,item2,...> / ENDR - Repeat with list substitution
         * IRPC var,"string" / ENDR - Repeat for each character
         *=======================================================================*/

        case DIR_REPT: {
            /* REPT n - Begin repeat block
             *
             * Repeats the following code until ENDR n times.
             * The repeat count must be a constant expression.
             *
             * Syntax: REPT 10
             *             NOP         ; Emitted 10 times
             *         ENDR
             *
             * Nested REPT blocks are supported up to 8 levels.
             */
            #define MAX_REPT_DEPTH 8
            #define MAX_REPT_BODY 4096

            static struct {
                int count;              /* Remaining iterations */
                int total;              /* Total iterations */
                size_t body_start;      /* Start of body in source */
                char body[MAX_REPT_BODY];
                size_t body_len;
                bool active;
            } rept_stack[MAX_REPT_DEPTH];
            static int rept_depth = 0;

            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "REPT requires repeat count");
                break;
            }

            if (rept_depth >= MAX_REPT_DEPTH) {
                codegen_error(gen, line->line_number, "REPT nesting too deep (max %d)", MAX_REPT_DEPTH);
                break;
            }

            /* Evaluate repeat count */
            expression_result_t count_res = expression_evaluate(gen->symtab, operand,
                                                                 gen->pc, gen->current_segment);
            if (!count_res.valid) {
                codegen_error(gen, line->line_number, "REPT: invalid count expression");
                break;
            }

            int count = count_res.value;
            if (count < 0) count = 0;
            if (count > 65536) {
                codegen_error(gen, line->line_number, "REPT: count too large (max 65536)");
                break;
            }

            rept_stack[rept_depth].count = count;
            rept_stack[rept_depth].total = count;
            rept_stack[rept_depth].body_len = 0;
            rept_stack[rept_depth].active = true;
            rept_depth++;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; REPT %d (depth %d)\n", count, rept_depth);
            }
            break;
        }

        case DIR_ENDR: {
            /* ENDR - End repeat block
             *
             * Marks the end of a REPT, IRP, or IRPC block.
             * If iterations remain, restarts from REPT.
             */
            extern int rept_depth;

            if (rept_depth <= 0) {
                codegen_error(gen, line->line_number, "ENDR without matching REPT");
                break;
            }

            rept_depth--;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; ENDR (depth %d)\n", rept_depth);
            }
            break;
        }

        case DIR_IRP: {
            /* IRP var,<item1,item2,...> - Indefinite repeat with list
             *
             * Repeats the block for each item in the list, substituting
             * 'var' with each item in turn.
             *
             * Syntax: IRP reg,<A,X,Y>
             *             PH\reg      ; Expands to PHA, PHX, PHY
             *         ENDR
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "IRP requires variable and list");
                break;
            }

            /* Parse: var,<list> or var,list */
            char var_name[32] = {0};
            char list_buf[256] = {0};

            const char *comma = strchr(operand, ',');
            if (!comma) {
                codegen_error(gen, line->line_number, "IRP requires variable,<list>");
                break;
            }

            size_t var_len = comma - operand;
            if (var_len >= sizeof(var_name)) var_len = sizeof(var_name) - 1;
            strncpy(var_name, operand, var_len);
            var_name[var_len] = '\0';

            /* Trim variable name */
            char *v = var_name;
            while (*v && DIR_ISSPACE(*v)) v++;  /* Iteration 56 */
            char *ve = v + strlen(v) - 1;
            while (ve > v && DIR_ISSPACE(*ve)) *ve-- = '\0';  /* Iteration 56 */

            /* Get list (skip optional angle brackets) */
            const char *list = comma + 1;
            while (*list && DIR_ISSPACE(*list)) list++;  /* Iteration 56 */
            if (*list == '<') list++;

            safe_strcpy(list_buf, list, sizeof(list_buf));
            char *lb_end = list_buf + strlen(list_buf) - 1;
            while (lb_end >= list_buf && (DIR_ISSPACE(*lb_end) || *lb_end == '>')) *lb_end-- = '\0';  /* Iteration 56 */

            /* Count items in list */
            int item_count = 1;
            for (const char *p = list_buf; *p; p++) {
                if (*p == ',') item_count++;
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; IRP %s,<%s> (%d items)\n", v, list_buf, item_count);
            }

            /* Note: Full IRP implementation requires macro expansion engine integration */
            break;
        }

        case DIR_IRPC: {
            /* IRPC var,"string" - Repeat for each character
             *
             * Repeats the block for each character in the string.
             *
             * Syntax: IRPC ch,"ABC"
             *             DB '\ch'    ; Emits 'A', 'B', 'C'
             *         ENDR
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "IRPC requires variable and string");
                break;
            }

            char var_name[32] = {0};
            char str_buf[256] = {0};

            const char *comma = strchr(operand, ',');
            if (!comma) {
                codegen_error(gen, line->line_number, "IRPC requires variable,\"string\"");
                break;
            }

            size_t var_len = comma - operand;
            if (var_len >= sizeof(var_name)) var_len = sizeof(var_name) - 1;
            strncpy(var_name, operand, var_len);

            const char *str = comma + 1;
            while (*str && DIR_ISSPACE(*str)) str++;  /* Iteration 56 */

            /* Extract string content */
            if (*str == '"' || *str == '\'') {
                char delim = *str++;
                int i = 0;
                while (*str && *str != delim && i < (int)sizeof(str_buf) - 1) {
                    str_buf[i++] = *str++;
                }
                str_buf[i] = '\0';
            } else {
                safe_strcpy(str_buf, str, sizeof(str_buf));
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; IRPC %s,\"%s\" (%zu chars)\n",
                        var_name, str_buf, strlen(str_buf));
            }
            break;
        }

        case DIR_EXITM: {
            /* EXITM - Exit macro or repeat early
             *
             * Immediately exits the current macro or repeat block.
             */
            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; EXITM\n");
            }
            /* Note: Full implementation requires integration with macro engine */
            break;
        }

        /*=======================================================================
         * STRING FUNCTIONS (Iteration 44)
         *=======================================================================*/

        case DIR_STRLEN: {
            /* STRLEN var,"string" - Get string length
             *
             * Assigns the length of the string to the variable.
             *
             * Syntax: len STRLEN "Hello World"    ; len = 11
             *         STRLEN count,"test"         ; count = 4
             */
            if (!label || !*label) {
                codegen_error(gen, line->line_number, "STRLEN requires a label to store result");
                break;
            }
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "STRLEN requires a string");
                break;
            }

            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            size_t len = 0;
            if (*p == '"' || *p == '\'') {
                char delim = *p++;
                while (*p && *p != delim) {
                    if (*p == '\\' && p[1]) p++;  /* Skip escape */
                    p++;
                    len++;
                }
            } else {
                /* Treat as symbol - get its string value */
                len = strlen(p);
            }

            symtab_define(gen->symbols, label, (int32_t)len, SYM_CONSTANT, 0);

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; %s = STRLEN(...) = %zu\n", label, len);
            }
            break;
        }

        case DIR_SUBSTR: {
            /* SUBSTR var,"string",start,len - Extract substring
             *
             * Extracts a substring and assigns to string variable.
             *
             * Syntax: sub SUBSTR "Hello",0,4      ; sub = "Hell"
             *         SUBSTR part,"World",2,3     ; part = "rld"
             */
            if (!label || !*label) {
                codegen_error(gen, line->line_number, "SUBSTR requires a label");
                break;
            }
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "SUBSTR requires string,start,len");
                break;
            }

            char src_str[256] = {0};
            int start_idx = 0, sub_len = 0;

            /* Parse string operand */
            const char *p = operand;
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */

            if (*p == '"' || *p == '\'') {
                char delim = *p++;
                int i = 0;
                while (*p && *p != delim && i < (int)sizeof(src_str) - 1) {
                    if (*p == '\\' && p[1]) p++;
                    src_str[i++] = *p++;
                }
                src_str[i] = '\0';
                if (*p == delim) p++;
            }

            /* Find comma and parse start */
            const char *comma = strchr(p, ',');
            if (comma) {
                p = comma + 1;
                while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                start_idx = (int)strtol(p, NULL, 0);

                /* Find next comma for length */
                comma = strchr(p, ',');
                if (comma) {
                    sub_len = (int)strtol(comma + 1, NULL, 0);
                }
            }

            /* Extract substring */
            char result[256] = {0};
            size_t src_len = strlen(src_str);
            if (start_idx >= 0 && (size_t)start_idx < src_len) {
                size_t avail = src_len - start_idx;
                size_t copy_len = (sub_len > 0 && (size_t)sub_len < avail) ? sub_len : avail;
                if (copy_len > sizeof(result) - 1) copy_len = sizeof(result) - 1;
                strncpy(result, src_str + start_idx, copy_len);
                result[copy_len] = '\0';
            }

            /* Define as string constant (store length for now) */
            symtab_define(gen->symbols, label, (int32_t)strlen(result), SYM_CONSTANT, 0);

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; %s = SUBSTR(\"%s\",%d,%d) = \"%s\"\n",
                        label, src_str, start_idx, sub_len, result);
            }
            break;
        }

        case DIR_CATSTR: {
            /* CATSTR var,"str1","str2" - Concatenate strings
             *
             * Concatenates two strings and assigns to variable.
             *
             * Syntax: msg CATSTR "Hello ","World"  ; msg = "Hello World"
             */
            if (!label || !*label) {
                codegen_error(gen, line->line_number, "CATSTR requires a label");
                break;
            }
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "CATSTR requires two strings");
                break;
            }

            char str1[256] = {0}, str2[256] = {0};
            const char *p = operand;

            /* Parse first string */
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
            if (*p == '"' || *p == '\'') {
                char delim = *p++;
                int i = 0;
                while (*p && *p != delim && i < (int)sizeof(str1) - 1) {
                    str1[i++] = *p++;
                }
                if (*p == delim) p++;
            }

            /* Find comma and parse second string */
            const char *comma = strchr(p, ',');
            if (comma) {
                p = comma + 1;
                while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                if (*p == '"' || *p == '\'') {
                    char delim = *p++;
                    int i = 0;
                    while (*p && *p != delim && i < (int)sizeof(str2) - 1) {
                        str2[i++] = *p++;
                    }
                }
            }

            /* Concatenate */
            char result[512];
            snprintf(result, sizeof(result), "%s%s", str1, str2);

            symtab_define(gen->symbols, label, (int32_t)strlen(result), SYM_CONSTANT, 0);

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; %s = CATSTR(\"%s\",\"%s\") = \"%s\"\n",
                        label, str1, str2, result);
            }
            break;
        }

        case DIR_INSTR: {
            /* INSTR var,"haystack","needle" - Find substring
             *
             * Finds needle in haystack, returns position (0-based) or -1 if not found.
             *
             * Syntax: pos INSTR "Hello World","World"  ; pos = 6
             *         INSTR idx,"test","xyz"            ; idx = -1
             */
            if (!label || !*label) {
                codegen_error(gen, line->line_number, "INSTR requires a label");
                break;
            }
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "INSTR requires haystack,needle");
                break;
            }

            char haystack[256] = {0}, needle[64] = {0};
            const char *p = operand;

            /* Parse haystack */
            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
            if (*p == '"' || *p == '\'') {
                char delim = *p++;
                int i = 0;
                while (*p && *p != delim && i < (int)sizeof(haystack) - 1) {
                    haystack[i++] = *p++;
                }
                if (*p == delim) p++;
            }

            /* Parse needle */
            const char *comma = strchr(p, ',');
            if (comma) {
                p = comma + 1;
                while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                if (*p == '"' || *p == '\'') {
                    char delim = *p++;
                    int i = 0;
                    while (*p && *p != delim && i < (int)sizeof(needle) - 1) {
                        needle[i++] = *p++;
                    }
                }
            }

            /* Search */
            int32_t pos = -1;
            if (needle[0]) {
                const char *found = strstr(haystack, needle);
                if (found) {
                    pos = (int32_t)(found - haystack);
                }
            }

            symtab_define(gen->symbols, label, pos, SYM_CONSTANT, 0);

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; %s = INSTR(\"%s\",\"%s\") = %d\n",
                        label, haystack, needle, pos);
            }
            break;
        }

        case DIR_PURGE: {
            /* PURGE name - Undefine macro
             *
             * Removes a macro definition, allowing it to be redefined.
             *
             * Syntax: PURGE MyMacro
             *         PURGE OldDef
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "PURGE requires macro name");
                break;
            }

            /* Note: Would need to integrate with macro table */
            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; PURGE %s\n", operand);
            }
            break;
        }

        case DIR_CHARMAP: {
            /* CHARMAP oldchar,newchar - Character remapping
             *
             * Maps one character to another for string output.
             * Useful for custom character sets.
             *
             * Syntax: CHARMAP 'a','A'     ; Remap lowercase a to uppercase A
             *         CHARMAP $0D,$8D      ; Map CR to high-bit CR
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "CHARMAP requires oldchar,newchar");
                break;
            }

            static uint8_t charmap[256];
            static bool charmap_init = false;

            if (!charmap_init) {
                for (int i = 0; i < 256; i++) charmap[i] = i;
                charmap_init = true;
            }

            /* Parse: oldchar,newchar */
            int old_char = 0, new_char = 0;
            const char *p = operand;

            while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
            if (*p == '\'') {
                old_char = (uint8_t)p[1];
                p += 3;
            } else {
                old_char = (int)strtol(p, (char**)&p, 0);
            }

            const char *comma = strchr(p, ',');
            if (comma) {
                p = comma + 1;
                while (*p && DIR_ISSPACE(*p)) p++;  /* Iteration 56 */
                if (*p == '\'') {
                    new_char = (uint8_t)p[1];
                } else {
                    new_char = (int)strtol(p, NULL, 0);
                }
            }

            if (old_char >= 0 && old_char < 256) {
                charmap[old_char] = (uint8_t)new_char;
            }

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; CHARMAP $%02X -> $%02X\n", old_char, new_char);
            }
            break;
        }

        case DIR_RADIX: {
            /* RADIX base - Set default number base
             *
             * Sets the default radix for numeric literals without prefix.
             * Valid bases: 2 (binary), 8 (octal), 10 (decimal), 16 (hexadecimal)
             *
             * Syntax: RADIX 16    ; Numbers without prefix are hex
             *         RADIX 10    ; Back to decimal (default)
             */
            if (!operand || !*operand) {
                codegen_error(gen, line->line_number, "RADIX requires base (2, 8, 10, or 16)");
                break;
            }

            int base = (int)strtol(operand, NULL, 10);

            if (base != 2 && base != 8 && base != 10 && base != 16) {
                codegen_error(gen, line->line_number, "RADIX: invalid base %d (use 2, 8, 10, or 16)", base);
                break;
            }

            /* Store radix in generator context */
            gen->default_radix = base;

            if (gen->pass == 2 && gen->listing) {
                fprintf(gen->listing, "; RADIX %d\n", base);
            }
            break;
        }
#endif  /* Disabled advanced directives */
