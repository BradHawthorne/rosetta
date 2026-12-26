/**
 * @file pcode_disasm.c
 * @brief UCSD Pascal p-code bytecode disassembler and output formatter
 *
 * Decodes p-code instructions from .CODE file segments and produces
 * annotated assembly-like listings. Handles all operand formats including
 * the complex cases (XJP case tables, LSA string literals, LDC constants,
 * CSP/CXP procedure calls).
 *
 * Reference: Apple Pascal Operating System Reference Manual, Appendix A & B
 */

#include "pcode_format.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "pcode_opcodes.h"

/*===========================================================================
 * Helpers
 *===========================================================================*/

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static int16_t rd16s(const uint8_t *p) {
    return (int16_t)rd16(p);
}

/*===========================================================================
 * Decode one operand, return bytes consumed
 *===========================================================================*/

static int decode_operand(pcode_param_t ptype,
                          const uint8_t *code, size_t code_size,
                          int pos, int32_t *out_val) {
    if (pos >= (int)code_size) return 0;

    switch (ptype) {
    case P_NONE:
        return 0;

    case P_UB:
    case P_CSP:
    case P_DB:
        *out_val = code[pos];
        return 1;

    case P_SB:
        *out_val = (int8_t)code[pos];
        return 1;

    case P_B:
        if (code[pos] <= 127) {
            *out_val = code[pos];
            return 1;
        } else {
            if (pos + 1 >= (int)code_size) return 0;
            *out_val = ((code[pos] & 0x7F) << 8) | code[pos + 1];
            return 2;
        }

    case P_W:
        if (pos + 1 >= (int)code_size) return 0;
        *out_val = rd16s(code + pos);
        return 2;

    case P_RET:
        *out_val = code[pos];
        return 1;

    case P_CMP:
        *out_val = code[pos];
        return 1;

    default:
        return 0;
    }
}

/*===========================================================================
 * Decode and print one p-code instruction
 * Returns total bytes consumed (including opcode byte)
 *===========================================================================*/

static int decode_instruction(const uint8_t *code, size_t code_size,
                              int offset, int jtab_pos, FILE *out) {
    if (offset >= (int)code_size)
        return 0;

    uint8_t opcode = code[offset];
    const pcode_opinfo_t *info = &pcode_optable[opcode];
    int pos = offset + 1;  /* Position after opcode byte */

    /* Print offset and raw opcode byte */
    fprintf(out, "  %04X: %02X", offset, opcode);

    /* Handle SLDC 0-127 (opcodes $00-$7F) — single byte, no operands */
    if (opcode <= 0x7F) {
        fprintf(out, "          SLDC    %d", opcode);
        fprintf(out, "           ; push constant %d\n", opcode);
        return 1;
    }

    /* For uninitialized table entries (SLDC 16-127 not individually listed) */
    if (!info->mnemonic || info->mnemonic[0] == '\0') {
        /* Should not happen for $80+ — treat as data */
        fprintf(out, "          DB      $%02X\n", opcode);
        return 1;
    }

    /* Special handling for complex opcodes */
    switch (info->p1) {
    case P_CXP: {
        /* CXP: two UB operands (segment, procedure) */
        if (pos + 1 >= (int)code_size) goto short_instr;
        int seg = code[pos];
        int proc = code[pos + 1];
        fprintf(out, " %02X %02X    %-8s%d,%d",
                code[pos], code[pos+1], info->mnemonic, seg, proc);
        /* Annotate known OS procedures */
        if (seg == 0) {
            const char *name = pcode_cxp_seg0_name(proc);
            if (name) fprintf(out, "       ; %s", name);
        }
        fprintf(out, "\n");
        return 3;
    }

    case P_CSP: {
        /* CSP: one UB operand (standard procedure index) */
        if (pos >= (int)code_size) goto short_instr;
        int idx = code[pos];
        fprintf(out, " %02X       %-8s%d", code[pos], info->mnemonic, idx);
        const char *name = pcode_csp_name(idx);
        if (name) fprintf(out, "        ; %s", name);
        fprintf(out, "\n");
        return 2;
    }

    case P_LSA: {
        /* LSA/LPA: UB length byte, then that many character bytes */
        if (pos >= (int)code_size) goto short_instr;
        int slen = code[pos];
        fprintf(out, " %02X       %-8s%d, '", code[pos], info->mnemonic, slen);
        pos++;
        for (int i = 0; i < slen && pos < (int)code_size; i++, pos++) {
            uint8_t ch = code[pos];
            if (ch >= 0x20 && ch <= 0x7E)
                fputc(ch, out);
            else
                fprintf(out, "\\x%02X", ch);
        }
        fprintf(out, "'\n");
        return 1 + 1 + slen;  /* opcode + length + chars */
    }

    case P_LDC: {
        /* LDC: UB word count, then word-aligned data words */
        if (pos >= (int)code_size) goto short_instr;
        int wcount = code[pos];
        fprintf(out, " %02X       %-8s%d", code[pos], info->mnemonic, wcount);
        pos++;
        /* Word-align IPC (UCSD p-machine aligns to even byte offset) */
        if (pos % 2 != 0)
            pos++;
        fprintf(out, "\n");
        for (int i = 0; i < wcount && pos + 1 < (int)code_size; i++) {
            uint16_t w = rd16(code + pos);
            fprintf(out, "  %04X:     %02X %02X            DW $%04X\n",
                    pos, code[pos], code[pos+1], w);
            pos += 2;
        }
        return pos - offset;
    }

    case P_XJP: {
        /* XJP: word-aligned, then min(W), max(W), default_jump(W),
         * then (max-min+1) self-relative word entries */
        /* Word-align */
        if ((pos & 1) != 0) {
            pos++;
        }
        if (pos + 5 >= (int)code_size) goto short_instr;
        int16_t min_val = rd16s(code + pos);
        int16_t max_val = rd16s(code + pos + 2);
        /* Word at pos+4 is the default jump (self-relative) */
        fprintf(out, "          %-8s", info->mnemonic);
        fprintf(out, "  ; CASE %d..%d\n", min_val, max_val);
        fprintf(out, "  %04X:   %02X %02X            min = %d\n",
                pos, code[pos], code[pos+1], min_val);
        pos += 2;
        fprintf(out, "  %04X:   %02X %02X            max = %d\n",
                pos, code[pos], code[pos+1], max_val);
        pos += 2;
        /* Default jump */
        uint16_t def_off = rd16(code + pos);
        fprintf(out, "  %04X:   %02X %02X            default -> $%04X\n",
                pos, code[pos], code[pos+1],
                (uint16_t)(pos - def_off));
        pos += 2;
        /* Case entries */
        int count = max_val - min_val + 1;
        for (int i = 0; i < count && pos + 1 < (int)code_size; i++) {
            uint16_t entry = rd16(code + pos);
            uint16_t target = (uint16_t)(pos - entry);
            fprintf(out, "  %04X:   %02X %02X              [%d] -> $%04X\n",
                    pos, code[pos], code[pos+1], min_val + i, target);
            pos += 2;
        }
        return pos - offset;
    }

    case P_CMP: {
        /* Comparison: UB type byte, optionally followed by B (for byte arrays/words) */
        if (pos >= (int)code_size) goto short_instr;
        int type_byte = code[pos];
        const char *tname = pcode_cmp_type_name(type_byte);
        fprintf(out, " %02X", code[pos]);
        pos++;

        /* Byte array (10) and word (12) comparisons have an extra B operand */
        if (type_byte == 10 || type_byte == 12) {
            if (pos < (int)code_size) {
                int32_t bval;
                int blen = decode_operand(P_B, code, code_size, pos, &bval);
                if (blen == 1)
                    fprintf(out, " %02X", code[pos]);
                else if (blen == 2)
                    fprintf(out, " %02X %02X", code[pos], code[pos+1]);
                pos += blen;
                fprintf(out, "    %-8s", info->mnemonic);
                if (tname) fprintf(out, " %s, %d", tname, (int)bval);
                else fprintf(out, " type=%d, %d", type_byte, (int)bval);
            }
        } else {
            fprintf(out, "       %-8s", info->mnemonic);
            if (tname) fprintf(out, " %s", tname);
            else fprintf(out, " type=%d", type_byte);
        }
        fprintf(out, "\n");
        return pos - offset;
    }

    default:
        break;
    }

    /* Standard operand handling for simple opcodes */
    {
        int32_t val1 = 0, val2 = 0;
        int len1 = 0, len2 = 0;

        if (info->p1 != P_NONE) {
            len1 = decode_operand(info->p1, code, code_size, pos, &val1);
            pos += len1;
        }
        if (info->p2 != P_NONE) {
            len2 = decode_operand(info->p2, code, code_size, pos, &val2);
            pos += len2;
        }

        /* Print raw bytes */
        int raw_bytes = len1 + len2;
        for (int i = 0; i < raw_bytes && i < 4; i++)
            fprintf(out, " %02X", code[offset + 1 + i]);
        /* Pad to align mnemonic column */
        int pad = (4 - raw_bytes) * 3 + 4;
        if (pad < 4) pad = 4;
        fprintf(out, "%*s", pad, "");

        /* Print mnemonic and operands */
        fprintf(out, "%-8s", info->mnemonic);

        if (len1 > 0 && len2 > 0) {
            fprintf(out, "%d,%d", (int)val1, (int)val2);
        } else if (len1 > 0) {
            /* Jump instructions: show target */
            if (info->p1 == P_SB) {
                int target;
                if (val1 >= 0) {
                    target = offset + 2 + (int)val1;
                } else {
                    /* Negative = JTAB-relative backward jump */
                    int jtab_idx = (int)val1 / 2;
                    if (jtab_pos > 0) {
                        int lookup = jtab_pos + (jtab_idx * 2);
                        if (lookup >= 0 && lookup + 1 < (int)code_size) {
                            uint16_t joff = rd16(code + lookup);
                            target = lookup - joff;
                        } else {
                            target = offset + 2 + (int)val1;
                        }
                    } else {
                        target = offset + 2 + (int)val1;
                    }
                }
                fprintf(out, "$%04X", target & 0xFFFF);
            } else if (info->p1 == P_RET) {
                fprintf(out, "%d", (int)val1);
                if (val1 == 0) fprintf(out, "       ; procedure return");
                else if (val1 == 1) fprintf(out, "       ; function return (word)");
                else if (val1 == 2) fprintf(out, "       ; function return (real)");
            } else {
                fprintf(out, "%d", (int)val1);
            }
        }

        /* Add description comment for instructive opcodes */
        if (info->description && info->p1 == P_NONE && info->p2 == P_NONE) {
            fprintf(out, "           ; %s", info->description);
        }

        fprintf(out, "\n");
        return pos - offset;
    }

short_instr:
    fprintf(out, "          DB      $%02X   ; truncated instruction\n", opcode);
    return 1;
}

/*===========================================================================
 * Disassemble a single procedure
 *===========================================================================*/

int pcode_disasm_proc(const uint8_t *seg_data, size_t seg_size,
                      const pcode_proc_info_t *proc, FILE *out) {
    if (!seg_data || !proc || !out) return -1;

    fprintf(out, "\n; --- Procedure %d", proc->proc_num);
    if (proc->is_native)
        fprintf(out, " (NATIVE CODE)");
    fprintf(out, " ---\n");
    fprintf(out, "; Lex level: %d\n", proc->lex_level);
    fprintf(out, "; Enter IC:  $%04X\n", proc->enter_ic);
    fprintf(out, "; Exit IC:   $%04X\n", proc->exit_ic);
    fprintf(out, "; Params:    %d words\n", proc->param_size);
    fprintf(out, "; Data size: %d words\n", proc->data_size);
    fprintf(out, "\n");

    if (proc->is_native) {
        /* For HostSegment native code, just hex dump */
        int start = proc->enter_ic;
        int end = proc->exit_ic;
        if (end <= start) end = start + 64; /* Fallback */
        if (end > (int)seg_size) end = (int)seg_size;

        fprintf(out, "; Native 6502 code ($%04X-$%04X):\n", start, end);
        for (int i = start; i < end; i += 16) {
            fprintf(out, "  %04X: ", i);
            for (int j = 0; j < 16 && i + j < end; j++)
                fprintf(out, "%02X ", seg_data[i + j]);
            fprintf(out, "\n");
        }
        return 0;
    }

    /* Decode p-code instructions from enter_ic to exit_ic */
    int pc = proc->enter_ic;
    int end_pc = proc->exit_ic;

    /* Use stored JTAB position for backward jump resolution */
    int jtab_pos = (proc->jtab_pos > 0) ? (int)proc->jtab_pos : -1;

    if (pc >= (int)seg_size || end_pc > (int)seg_size) {
        fprintf(out, "; ERROR: procedure code out of bounds\n");
        return -1;
    }

    while (pc <= end_pc && pc < (int)seg_size) {
        int consumed = decode_instruction(seg_data, seg_size, pc, jtab_pos, out);
        if (consumed <= 0) {
            fprintf(out, "  %04X: %02X       DB      $%02X  ; decode error\n",
                    pc, seg_data[pc], seg_data[pc]);
            consumed = 1;
        }
        pc += consumed;
    }

    return 0;
}

/*===========================================================================
 * Disassemble an entire segment
 *===========================================================================*/

int pcode_disasm_segment(const pcode_codefile_t *cf, int seg_idx, FILE *out) {
    if (!cf || !out) return -1;

    const pcode_segment_t *seg = &cf->segments[seg_idx];
    if (!seg->active) return -1;

    size_t seg_size;
    const uint8_t *seg_data = pcode_get_segment_data(cf, seg_idx, &seg_size);
    if (!seg_data) return -1;

    fprintf(out, "\n; =======================================================\n");
    fprintf(out, "; Segment %d: %s (%s, %u bytes",
            seg_idx,
            seg->name[0] ? seg->name : "(unnamed)",
            pcode_seg_kind_name(seg->kind),
            (unsigned)seg_size);
    if (seg->proc_count > 0)
        fprintf(out, ", %d procedures", seg->proc_count);
    fprintf(out, ")\n");
    fprintf(out, "; =======================================================\n");

    if (seg->proc_count == 0) {
        fprintf(out, "; (no procedure dictionary parsed)\n");
        /* Raw hex dump */
        int limit = (int)seg_size;
        if (limit > 256) limit = 256;
        fprintf(out, "; First %d bytes:\n", limit);
        for (int i = 0; i < limit; i += 16) {
            fprintf(out, ";  %04X: ", i);
            for (int j = 0; j < 16 && i + j < limit; j++)
                fprintf(out, "%02X ", seg_data[i + j]);
            fprintf(out, "\n");
        }
        return 0;
    }

    /* Disassemble each procedure */
    for (int i = 0; i < seg->proc_count; i++) {
        pcode_disasm_proc(seg_data, seg_size, &seg->procs[i], out);
    }

    return 0;
}

/*===========================================================================
 * Disassemble an entire codefile
 *===========================================================================*/

int pcode_disasm_codefile(const pcode_codefile_t *cf, FILE *out) {
    if (!cf || !out) return -1;

    fprintf(out, "; UCSD Pascal P-Code Disassembly\n");
    fprintf(out, "; Generated by deasmiigs (Rosetta v2 Toolchain)\n");
    fprintf(out, ";\n");

    if (cf->copyright[0])
        fprintf(out, "; %s\n", cf->copyright);

    fprintf(out, "; Segments: %d active\n", cf->active_count);
    fprintf(out, "\n");

    /* Print segment summary */
    pcode_print_summary(cf, out);

    /* Disassemble each active segment */
    for (int i = 0; i < PCODE_MAX_SEGMENTS; i++) {
        if (!cf->segments[i].active) continue;
        pcode_disasm_segment(cf, i, out);
    }

    fprintf(out, "\n; === End of P-Code Disassembly ===\n");
    return 0;
}
