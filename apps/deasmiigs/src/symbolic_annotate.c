/**
 * @file symbolic_annotate.c
 * @brief Symbolic Annotation Engine Implementation
 *
 * Generates rich annotations for disassembled instructions including
 * I/O access descriptions, API call identification, and side effects.
 *
 * Part of Rosetta v2 Phase 3: Annotation Engine & User Symbols
 */

#include <string.h>
#include <stdio.h>
#include "symbolic_annotate.h"
#include "symbol_lookup.h"

/*===========================================================================
 * Static State
 *===========================================================================*/

static bool annot_initialized = false;

/*===========================================================================
 * Access Type Names
 *===========================================================================*/

static const char *access_type_names[] = {
    "none",
    "read",
    "write",
    "rmw",
    "execute"
};

/*===========================================================================
 * Subsystem Information Tables
 *===========================================================================*/

static const char *subsystem_descriptions[] = {
    "Unknown",
    "Keyboard Input",
    "Speaker Audio",
    "Ensoniq DOC Sound",
    "Video Graphics Controller",
    "Super Hi-Res Graphics",
    "Memory Banking",
    "IWM Disk Controller",
    "SmartPort Interface",
    "Apple Desktop Bus",
    "Joystick/Paddle",
    "Serial Communications",
    "Real-Time Clock",
    "Interrupt Controller",
    "Shadow RAM Control",
    "Mega II Chip",
    "Expansion Slot",
    "ROM",
    "Language Card",
    "Video Display"
};

static const char *subsystem_short_names[] = {
    "UNK",
    "KBD",
    "SPKR",
    "DOC",
    "VGC",
    "SHR",
    "MEM",
    "IWM",
    "SMPT",
    "ADB",
    "JOY",
    "SCC",
    "RTC",
    "IRQ",
    "SHDW",
    "MEGA2",
    "SLOT",
    "ROM",
    "LC",
    "VIDEO"
};

/*===========================================================================
 * Initialization
 *===========================================================================*/

void annot_init(void) {
    if (!annot_initialized) {
        symbol_lookup_init();
        annot_initialized = true;
    }
}

void annot_shutdown(void) {
    if (annot_initialized) {
        annot_initialized = false;
    }
}

/*===========================================================================
 * Access Type Detection
 *
 * Classifies 65816 opcodes by their memory access behavior
 *===========================================================================*/

inst_access_type_t annot_get_access_type(uint8_t opcode) {
    /*
     * Opcode classification based on 65816 instruction set
     * Format: opcodes grouped by access pattern
     */

    /* Read instructions */
    switch (opcode) {
        /* LDA - Load Accumulator */
        case 0xA1: case 0xA3: case 0xA5: case 0xA7: case 0xA9:
        case 0xAD: case 0xAF: case 0xB1: case 0xB2: case 0xB3:
        case 0xB5: case 0xB7: case 0xB9: case 0xBD: case 0xBF:
        /* LDX - Load X */
        case 0xA2: case 0xA6: case 0xAE: case 0xB6: case 0xBE:
        /* LDY - Load Y */
        case 0xA0: case 0xA4: case 0xAC: case 0xB4: case 0xBC:
        /* CMP - Compare */
        case 0xC1: case 0xC3: case 0xC5: case 0xC7: case 0xC9:
        case 0xCD: case 0xCF: case 0xD1: case 0xD2: case 0xD3:
        case 0xD5: case 0xD7: case 0xD9: case 0xDD: case 0xDF:
        /* CPX - Compare X */
        case 0xE0: case 0xE4: case 0xEC:
        /* CPY - Compare Y */
        case 0xC0: case 0xC4: case 0xCC:
        /* AND - Logical AND */
        case 0x21: case 0x23: case 0x25: case 0x27: case 0x29:
        case 0x2D: case 0x2F: case 0x31: case 0x32: case 0x33:
        case 0x35: case 0x37: case 0x39: case 0x3D: case 0x3F:
        /* ORA - Logical OR */
        case 0x01: case 0x03: case 0x05: case 0x07: case 0x09:
        case 0x0D: case 0x0F: case 0x11: case 0x12: case 0x13:
        case 0x15: case 0x17: case 0x19: case 0x1D: case 0x1F:
        /* EOR - Exclusive OR */
        case 0x41: case 0x43: case 0x45: case 0x47: case 0x49:
        case 0x4D: case 0x4F: case 0x51: case 0x52: case 0x53:
        case 0x55: case 0x57: case 0x59: case 0x5D: case 0x5F:
        /* ADC - Add with Carry */
        case 0x61: case 0x63: case 0x65: case 0x67: case 0x69:
        case 0x6D: case 0x6F: case 0x71: case 0x72: case 0x73:
        case 0x75: case 0x77: case 0x79: case 0x7D: case 0x7F:
        /* SBC - Subtract with Carry */
        case 0xE1: case 0xE3: case 0xE5: case 0xE7: case 0xE9:
        case 0xED: case 0xEF: case 0xF1: case 0xF2: case 0xF3:
        case 0xF5: case 0xF7: case 0xF9: case 0xFD: case 0xFF:
        /* BIT - Bit Test */
        case 0x24: case 0x2C: case 0x34: case 0x3C: case 0x89:
        /* PEI - Push Effective Indirect */
        case 0xD4:
            return INST_ACCESS_READ;

        /* Write instructions */
        /* STA - Store Accumulator */
        case 0x81: case 0x83: case 0x85: case 0x87: case 0x8D:
        case 0x8F: case 0x91: case 0x92: case 0x93: case 0x95:
        case 0x97: case 0x99: case 0x9D: case 0x9F:
        /* STX - Store X */
        case 0x86: case 0x8E: case 0x96:
        /* STY - Store Y */
        case 0x84: case 0x8C: case 0x94:
        /* STZ - Store Zero */
        case 0x64: case 0x74: case 0x9C: case 0x9E:
            return INST_ACCESS_WRITE;

        /* Read-Modify-Write instructions */
        /* INC - Increment Memory */
        case 0xE6: case 0xEE: case 0xF6: case 0xFE:
        /* DEC - Decrement Memory */
        case 0xC6: case 0xCE: case 0xD6: case 0xDE:
        /* ASL - Arithmetic Shift Left */
        case 0x06: case 0x0E: case 0x16: case 0x1E:
        /* LSR - Logical Shift Right */
        case 0x46: case 0x4E: case 0x56: case 0x5E:
        /* ROL - Rotate Left */
        case 0x26: case 0x2E: case 0x36: case 0x3E:
        /* ROR - Rotate Right */
        case 0x66: case 0x6E: case 0x76: case 0x7E:
        /* TRB - Test and Reset Bits */
        case 0x14: case 0x1C:
        /* TSB - Test and Set Bits */
        case 0x04: case 0x0C:
            return INST_ACCESS_RMW;

        /* Jump/Call instructions */
        /* JMP - Jump */
        case 0x4C: case 0x5C: case 0x6C: case 0x7C: case 0xDC:
        /* JSR - Jump to Subroutine */
        case 0x20: case 0x22: case 0xFC:
        /* JSL - Jump to Subroutine Long */
            return INST_ACCESS_EXECUTE;

        default:
            return INST_ACCESS_NONE;
    }
}

const char *annot_access_type_str(inst_access_type_t type) {
    if (type < sizeof(access_type_names) / sizeof(access_type_names[0])) {
        return access_type_names[type];
    }
    return "unknown";
}

bool annot_is_io_access(uint8_t opcode, uint32_t addr) {
    /* Check if address is in any Apple II I/O range */
    uint16_t addr16 = addr & 0xFFFF;
    uint8_t bank = (addr >> 16) & 0xFF;

    /* Sprint 2.4: Extended I/O ranges */
    bool is_io_addr = false;

    /* Standard I/O range: $C000-$C0FF in bank 00 or E0/E1 */
    if (addr16 >= 0xC000 && addr16 <= 0xC0FF) {
        if (bank == 0x00 || bank == 0xE0 || bank == 0xE1) {
            is_io_addr = true;
        }
    }
    /* Slot ROM I/O: $C100-$C7FF */
    else if (addr16 >= 0xC100 && addr16 <= 0xC7FF && bank == 0x00) {
        is_io_addr = true;
    }
    /* Slot expansion ROM: $C800-$CFFF */
    else if (addr16 >= 0xC800 && addr16 <= 0xCFFF && bank == 0x00) {
        is_io_addr = true;
    }

    if (!is_io_addr) {
        return false;
    }

    /* Check if opcode actually accesses memory */
    inst_access_type_t access = annot_get_access_type(opcode);
    return access == INST_ACCESS_READ ||
           access == INST_ACCESS_WRITE ||
           access == INST_ACCESS_RMW;
}

/*===========================================================================
 * Annotation Generation
 *===========================================================================*/

bool annot_generate_io(const inst_context_t *ctx, const annot_config_t *config,
                       annot_result_t *result) {
    if (!ctx || !result) return false;
    (void)config;

    uint16_t addr = ctx->effective_addr & 0xFFFF;
    uint8_t bank = (ctx->effective_addr >> 16) & 0xFF;

    /* Sprint 2.4: Extended I/O range check */

    /* Standard I/O range $C000-$C0FF */
    if (addr >= 0xC000 && addr <= 0xC0FF) {
        if (bank != 0x00 && bank != 0xE0 && bank != 0xE1) {
            return false;
        }

        /* Look up the I/O register */
        const io_reg_entry_t *entry = io_patterns_lookup(addr);
        if (!entry) {
            /* Unknown I/O address */
            result->is_io = true;
            snprintf(result->symbol, sizeof(result->symbol), "$%04X", addr);
            snprintf(result->description, sizeof(result->description),
                     "Unknown I/O register");
            result->side_effects[0] = '\0';
            result->subsystem = IIGS_SUBSYS_UNKNOWN;
            result->confidence = ANNOT_CONF_LOW;
            return true;
        }

        /* Fill in result */
        result->is_io = true;
        strncpy(result->symbol, entry->name, sizeof(result->symbol) - 1);
        result->symbol[sizeof(result->symbol) - 1] = '\0';

        if (entry->description) {
            strncpy(result->description, entry->description,
                    sizeof(result->description) - 1);
            result->description[sizeof(result->description) - 1] = '\0';
        } else {
            result->description[0] = '\0';
        }

        result->subsystem = entry->subsystem;
        result->confidence = ANNOT_CONF_HIGH;

        /* Generate side effects description */
        bool is_write = (ctx->access == INST_ACCESS_WRITE ||
                         ctx->access == INST_ACCESS_RMW);
        annot_get_side_effects(addr, is_write, result->side_effects,
                               sizeof(result->side_effects));

        return true;
    }

    /* Sprint 2.4: Slot ROM I/O $C100-$C7FF */
    if (addr >= 0xC100 && addr <= 0xC7FF && bank == 0x00) {
        int slot = (addr >> 8) & 0x07;
        uint8_t offset = addr & 0xFF;

        result->is_io = true;
        snprintf(result->symbol, sizeof(result->symbol), "S%d_x%02X", slot, offset);
        snprintf(result->description, sizeof(result->description),
                 "Slot %d ROM offset $%02X", slot, offset);
        result->side_effects[0] = '\0';
        result->subsystem = IIGS_SUBSYS_SLOT;
        result->confidence = ANNOT_CONF_MEDIUM;
        return true;
    }

    /* Sprint 2.4: Slot expansion ROM $C800-$CFFF */
    if (addr >= 0xC800 && addr <= 0xCFFF && bank == 0x00) {
        uint16_t offset = addr - 0xC800;

        result->is_io = true;
        snprintf(result->symbol, sizeof(result->symbol), "SLOTEXP_x%03X", offset);
        snprintf(result->description, sizeof(result->description),
                 "Slot expansion ROM offset $%03X", offset);
        result->side_effects[0] = '\0';
        result->subsystem = IIGS_SUBSYS_SLOT;
        result->confidence = ANNOT_CONF_MEDIUM;
        return true;
    }

    return false;
}

bool annot_generate_call(const inst_context_t *ctx, const annot_config_t *config,
                         annot_result_t *result) {
    if (!ctx || !result) return false;
    (void)config;

    result->params[0] = '\0';  /* Initialize params field */

    /* Check for JSL $E10000 (Toolbox dispatch) */
    if (ctx->opcode == 0x22 && ctx->effective_addr == 0xE10000) {
        result->is_io = false;
        result->subsystem = IIGS_SUBSYS_ROM;

        /* Sprint 2.4: If call_num is known, look up the actual toolbox call */
        if (ctx->call_num != 0) {
            const toolbox_call_t *tool = symbol_lookup_toolbox(ctx->call_num);
            if (tool) {
                strncpy(result->symbol, tool->name, sizeof(result->symbol) - 1);
                result->symbol[sizeof(result->symbol) - 1] = '\0';

                if (tool->description) {
                    strncpy(result->description, tool->description,
                            sizeof(result->description) - 1);
                } else if (tool->tool_name) {
                    snprintf(result->description, sizeof(result->description),
                             "%s function", tool->tool_name);
                } else {
                    result->description[0] = '\0';
                }

                /* Format parameter info */
                if (tool->param_bytes > 0 || tool->result_bytes > 0) {
                    snprintf(result->params, sizeof(result->params),
                             "%d bytes in, %d bytes out",
                             tool->param_bytes, tool->result_bytes);
                }

                result->confidence = ANNOT_CONF_CERTAIN;
                return true;
            }

            /* Unknown tool call, but we have the number (internal format) */
            uint8_t tool_num = (ctx->call_num >> 8) & 0xFF;
            uint8_t func_num = ctx->call_num & 0xFF;
            snprintf(result->symbol, sizeof(result->symbol),
                     "Tool$%02X_%02X", tool_num, func_num);
            snprintf(result->description, sizeof(result->description),
                     "Toolbox call (tool %d, func %d)", tool_num, func_num);
            result->confidence = ANNOT_CONF_HIGH;
            return true;
        }

        /* Fallback: dispatcher only */
        strncpy(result->symbol, "_ToolDispatch", sizeof(result->symbol) - 1);
        strncpy(result->description, "IIgs Toolbox dispatcher",
                sizeof(result->description) - 1);
        result->side_effects[0] = '\0';
        result->confidence = ANNOT_CONF_CERTAIN;
        return true;
    }

    /* Check for JSL $E100A8 (GS/OS dispatch) */
    if (ctx->opcode == 0x22 && ctx->effective_addr == 0xE100A8) {
        result->is_io = false;
        result->subsystem = IIGS_SUBSYS_ROM;

        /* Sprint 2.4: If call_num is known, look up the GS/OS call */
        if (ctx->call_num != 0) {
            const gsos_call_t *gsos = symbol_lookup_gsos(ctx->call_num);
            if (gsos) {
                strncpy(result->symbol, gsos->name, sizeof(result->symbol) - 1);
                result->symbol[sizeof(result->symbol) - 1] = '\0';

                if (gsos->description) {
                    strncpy(result->description, gsos->description,
                            sizeof(result->description) - 1);
                } else {
                    result->description[0] = '\0';
                }

                /* Format parameter info */
                if (ctx->param_block != 0) {
                    snprintf(result->params, sizeof(result->params),
                             "pBlock=$%06X, pCount>=%d%s",
                             ctx->param_block, gsos->min_pcount,
                             gsos->class1 ? " (class 1)" : "");
                } else if (gsos->min_pcount > 0) {
                    snprintf(result->params, sizeof(result->params),
                             "pCount>=%d%s", gsos->min_pcount,
                             gsos->class1 ? " (class 1)" : "");
                }

                result->confidence = ANNOT_CONF_CERTAIN;
                return true;
            }

            /* Unknown GS/OS call, but we have the number */
            snprintf(result->symbol, sizeof(result->symbol),
                     "GSOS_x%04X", ctx->call_num);
            snprintf(result->description, sizeof(result->description),
                     "GS/OS call $%04X", ctx->call_num);
            if (ctx->param_block != 0) {
                snprintf(result->params, sizeof(result->params),
                         "pBlock=$%06X", ctx->param_block);
            }
            result->confidence = ANNOT_CONF_HIGH;
            return true;
        }

        /* Fallback: dispatcher only */
        strncpy(result->symbol, "_GSOSDispatch", sizeof(result->symbol) - 1);
        strncpy(result->description, "GS/OS system call dispatcher",
                sizeof(result->description) - 1);
        result->side_effects[0] = '\0';
        result->confidence = ANNOT_CONF_CERTAIN;
        return true;
    }

    /* Check for JSR $BF00 (ProDOS MLI) */
    if (ctx->opcode == 0x20 && (ctx->effective_addr & 0xFFFF) == 0xBF00) {
        result->is_io = false;
        result->subsystem = IIGS_SUBSYS_ROM;

        /* Sprint 2.4: If call_num is known (from inline byte after JSR), look it up */
        if (ctx->call_num != 0) {
            const prodos_call_t *mli = symbol_lookup_prodos((uint8_t)ctx->call_num);
            if (mli) {
                strncpy(result->symbol, mli->name, sizeof(result->symbol) - 1);
                result->symbol[sizeof(result->symbol) - 1] = '\0';

                if (mli->description) {
                    strncpy(result->description, mli->description,
                            sizeof(result->description) - 1);
                } else {
                    result->description[0] = '\0';
                }

                if (ctx->param_block != 0) {
                    snprintf(result->params, sizeof(result->params),
                             "parms=$%04X, %d params",
                             (uint16_t)ctx->param_block, mli->param_count);
                } else if (mli->param_count > 0) {
                    snprintf(result->params, sizeof(result->params),
                             "%d params", mli->param_count);
                }

                result->confidence = ANNOT_CONF_CERTAIN;
                return true;
            }

            /* Unknown MLI call */
            snprintf(result->symbol, sizeof(result->symbol),
                     "MLI_x%02X", (uint8_t)ctx->call_num);
            snprintf(result->description, sizeof(result->description),
                     "ProDOS MLI call $%02X", (uint8_t)ctx->call_num);
            result->confidence = ANNOT_CONF_HIGH;
            return true;
        }

        /* Fallback: MLI entry only */
        strncpy(result->symbol, "_MLIEntry", sizeof(result->symbol) - 1);
        strncpy(result->description, "ProDOS Machine Language Interface",
                sizeof(result->description) - 1);
        result->side_effects[0] = '\0';
        result->confidence = ANNOT_CONF_CERTAIN;
        return true;
    }

    /* Try ROM lookup */
    const symbol_info_t *sym = symbol_lookup_rom(ctx->effective_addr);
    if (sym) {
        result->is_io = false;
        strncpy(result->symbol, sym->name, sizeof(result->symbol) - 1);
        if (sym->description) {
            strncpy(result->description, sym->description,
                    sizeof(result->description) - 1);
        } else {
            result->description[0] = '\0';
        }
        result->side_effects[0] = '\0';
        result->subsystem = IIGS_SUBSYS_ROM;
        result->confidence = ANNOT_CONF_HIGH;
        return true;
    }

    return false;
}

bool annot_generate(const inst_context_t *ctx, const annot_config_t *config,
                    annot_result_t *result) {
    if (!ctx || !result) return false;

    /* Initialize result */
    memset(result, 0, sizeof(*result));

    /* Try I/O annotation first */
    if (annot_generate_io(ctx, config, result)) {
        return true;
    }

    /* Try call annotation */
    if (annot_generate_call(ctx, config, result)) {
        return true;
    }

    return false;
}

/*===========================================================================
 * Formatting Functions
 *===========================================================================*/

int annot_format(const annot_result_t *result, const inst_context_t *ctx,
                 const annot_config_t *config, char *buf, size_t buflen) {
    if (!result || !buf || buflen == 0) return 0;
    (void)ctx;

    const annot_config_t default_config = ANNOT_CONFIG_DEFAULT;
    if (!config) config = &default_config;

    char *p = buf;
    size_t remaining = buflen;
    int written;

    /* Comment prefix */
    const char *prefix;
    const char *suffix = "";
    switch (config->format) {
        case ANNOT_FMT_C:
            prefix = "/* ";
            suffix = " */";
            break;
        case ANNOT_FMT_CPP:
            prefix = "// ";
            break;
        case ANNOT_FMT_ASM:
        default:
            prefix = "; ";
            break;
    }

    written = snprintf(p, remaining, "%s", prefix);
    if (written < 0 || (size_t)written >= remaining) return (int)(p - buf);
    p += written;
    remaining -= written;

    /* Subsystem prefix if enabled */
    if (config->show_subsystem && result->subsystem != IIGS_SUBSYS_UNKNOWN) {
        written = snprintf(p, remaining, "[%s] ",
                          annot_subsystem_short_name(result->subsystem));
        if (written < 0 || (size_t)written >= remaining) return (int)(p - buf);
        p += written;
        remaining -= written;
    }

    /* Symbol name */
    written = snprintf(p, remaining, "%s", result->symbol);
    if (written < 0 || (size_t)written >= remaining) return (int)(p - buf);
    p += written;
    remaining -= written;

    /* Description based on verbosity */
    if (config->verbosity >= ANNOT_NORMAL && result->description[0]) {
        written = snprintf(p, remaining, " - %s", result->description);
        if (written < 0 || (size_t)written >= remaining) return (int)(p - buf);
        p += written;
        remaining -= written;
    }

    /* Sprint 2.4: Parameter info if present */
    if (config->verbosity >= ANNOT_NORMAL && result->params[0]) {
        written = snprintf(p, remaining, " (%s)", result->params);
        if (written < 0 || (size_t)written >= remaining) return (int)(p - buf);
        p += written;
        remaining -= written;
    }

    /* Side effects if verbose */
    if (config->verbosity >= ANNOT_VERBOSE &&
        config->show_side_effects && result->side_effects[0]) {
        written = snprintf(p, remaining, " [%s]", result->side_effects);
        if (written < 0 || (size_t)written >= remaining) return (int)(p - buf);
        p += written;
        remaining -= written;
    }

    /* Confidence if enabled */
    if (config->show_confidence) {
        written = snprintf(p, remaining, " (%s)",
                          annot_confidence_str(result->confidence));
        if (written < 0 || (size_t)written >= remaining) return (int)(p - buf);
        p += written;
        remaining -= written;
    }

    /* Comment suffix */
    written = snprintf(p, remaining, "%s", suffix);
    if (written < 0 || (size_t)written >= remaining) return (int)(p - buf);
    p += written;

    return (int)(p - buf);
}

int annot_mnemonic_io(const inst_context_t *ctx, const char *mnemonic,
                      char *buf, size_t buflen) {
    if (!ctx || !mnemonic || !buf || buflen == 0) return 0;

    annot_result_t result;
    annot_config_t config = ANNOT_CONFIG_DEFAULT;

    if (annot_generate_io(ctx, &config, &result)) {
        return snprintf(buf, buflen, "%s %s  ; %s",
                       mnemonic, result.symbol, result.description);
    }

    return snprintf(buf, buflen, "%s $%04X",
                   mnemonic, ctx->effective_addr & 0xFFFF);
}

int annot_symbolic_operand(uint32_t addr, char *buf, size_t buflen) {
    if (!buf || buflen == 0) return 0;

    uint16_t addr16 = addr & 0xFFFF;
    uint8_t bank = (addr >> 16) & 0xFF;

    /* Check standard I/O range $C000-$C0FF */
    if (addr16 >= 0xC000 && addr16 <= 0xC0FF &&
        (bank == 0x00 || bank == 0xE0 || bank == 0xE1)) {
        const char *name = io_patterns_get_name(addr16);
        if (name) {
            return snprintf(buf, buflen, "%s", name);
        }
    }

    /* Sprint 2.4: Slot ROM I/O $C100-$C7FF */
    if (addr16 >= 0xC100 && addr16 <= 0xC7FF && bank == 0x00) {
        int slot = (addr16 >> 8) & 0x07;
        uint8_t offset = addr16 & 0xFF;
        return snprintf(buf, buflen, "S%d_x%02X", slot, offset);
    }

    /* Sprint 2.4: Slot expansion ROM $C800-$CFFF */
    if (addr16 >= 0xC800 && addr16 <= 0xCFFF && bank == 0x00) {
        uint16_t offset = addr16 - 0xC800;
        return snprintf(buf, buflen, "SLOTEXP_x%03X", offset);
    }

    /* Check hardware name */
    const char *hw_name = symbol_hardware_name(addr16);
    if (hw_name) {
        return snprintf(buf, buflen, "%s", hw_name);
    }

    /* Just format as hex */
    if (addr > 0xFFFF) {
        return snprintf(buf, buflen, "$%06X", addr & 0xFFFFFF);
    }
    return snprintf(buf, buflen, "$%04X", addr16);
}

int annot_io_instruction(uint32_t pc, uint8_t opcode, uint32_t addr,
                         char *buf, size_t buflen) {
    if (!buf || buflen == 0) return 0;

    inst_context_t ctx = {
        .pc = pc,
        .opcode = opcode,
        .effective_addr = addr,
        .access = annot_get_access_type(opcode),
        .data_known = false,
        .data_value = 0,
        .m_flag = true,
        .x_flag = true,
        /* Sprint 2.4: Initialize API call fields */
        .call_num = 0,
        .param_block = 0
    };

    annot_result_t result;
    annot_config_t config = ANNOT_CONFIG_DEFAULT;

    if (annot_generate_io(&ctx, &config, &result)) {
        return snprintf(buf, buflen, "; %s - %s",
                       result.symbol, result.description);
    }

    return 0;
}

/*===========================================================================
 * Side Effect Detection
 *===========================================================================*/

int annot_get_side_effects(uint16_t addr, bool is_write, char *buf, size_t buflen) {
    if (!buf || buflen == 0) return 0;
    (void)is_write;

    const io_reg_entry_t *entry = io_patterns_lookup(addr);
    if (!entry) {
        buf[0] = '\0';
        return 0;
    }

    /* Check flags for side effects */
    uint16_t flags = entry->access;

    if (flags & IO_ACCESS_STROBE) {
        return snprintf(buf, buflen, "Strobe - access triggers action");
    }

    if (flags & IO_ACCESS_STATUS) {
        return snprintf(buf, buflen, "Status register - read clears flags");
    }

    /* Specific side effects based on subsystem and address */
    switch (entry->subsystem) {
        case IIGS_SUBSYS_SPEAKER:
            return snprintf(buf, buflen, "Toggles speaker cone position");

        case IIGS_SUBSYS_KEYBOARD:
            if (addr == 0xC010) {
                return snprintf(buf, buflen, "Clears keyboard strobe");
            }
            break;

        case IIGS_SUBSYS_IWM:
            if (addr >= 0xC0E0 && addr <= 0xC0EF) {
                if ((addr & 1) == 0) {
                    return snprintf(buf, buflen, "Phase/mode off");
                } else {
                    return snprintf(buf, buflen, "Phase/mode on");
                }
            }
            break;

        case IIGS_SUBSYS_MEMORY:
        case IIGS_SUBSYS_LANGUAGE_CARD:
            return snprintf(buf, buflen, "Affects memory banking");

        case IIGS_SUBSYS_VIDEO:
            return snprintf(buf, buflen, "Changes display mode");

        default:
            break;
    }

    buf[0] = '\0';
    return 0;
}

bool annot_has_side_effects(uint16_t addr, bool is_write) {
    const io_reg_entry_t *entry = io_patterns_lookup(addr);
    if (!entry) return false;

    uint16_t flags = entry->access;

    /* Strobe registers always have side effects */
    if (flags & IO_ACCESS_STROBE) return true;

    /* Speaker always has side effects */
    if (entry->subsystem == IIGS_SUBSYS_SPEAKER) return true;

    /* Writes to memory banking have side effects */
    if (is_write && (entry->subsystem == IIGS_SUBSYS_MEMORY ||
                     entry->subsystem == IIGS_SUBSYS_LANGUAGE_CARD)) {
        return true;
    }

    /* Writes to video registers have side effects */
    if (is_write && entry->subsystem == IIGS_SUBSYS_VIDEO) {
        return true;
    }

    return false;
}

/*===========================================================================
 * Subsystem Information
 *===========================================================================*/

const char *annot_subsystem_description(iigs_subsystem_t subsys) {
    if (subsys < sizeof(subsystem_descriptions) / sizeof(subsystem_descriptions[0])) {
        return subsystem_descriptions[subsys];
    }
    return "Unknown";
}

const char *annot_subsystem_short_name(iigs_subsystem_t subsys) {
    if (subsys < sizeof(subsystem_short_names) / sizeof(subsystem_short_names[0])) {
        return subsystem_short_names[subsys];
    }
    return "UNK";
}

/*===========================================================================
 * Confidence Levels
 *===========================================================================*/

const char *annot_confidence_str(int confidence) {
    if (confidence >= ANNOT_CONF_CERTAIN) return "certain";
    if (confidence >= ANNOT_CONF_HIGH) return "high";
    if (confidence >= ANNOT_CONF_MEDIUM) return "medium";
    if (confidence >= ANNOT_CONF_LOW) return "low";
    return "unknown";
}
