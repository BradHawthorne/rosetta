/*
 * jump_tables.c - Jump Table Resolution for deasmiigs
 *
 * Detects and resolves jump table dispatch patterns including:
 * - JMP (table,X) indexed indirect jumps
 * - ASL A; TAX; JMP (table,X) patterns
 * - RTS dispatch (PHA; PHA; RTS) patterns
 * - JSL dispatch tables (consecutive JSL instructions)
 *
 * Part of Project Rosetta v2.0.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "deasmiigs.h"
#include "disasm_internal.h"
#include <lib65816.h>

/*===========================================================================
 * Jump Table Target Resolution
 *===========================================================================*/

/* Extract jump table targets from table data */
int resolve_jump_table(disasm_context_t *ctx, uint32_t table_addr,
                       int entry_size, int max_entries,
                       jump_table_t *table) {
    return resolve_jump_table_seg(ctx, 0, table_addr, entry_size, max_entries,
                                  table);
}

/* Ledger DSM-79.  In OMF input the dispatch operand and every table entry are
 * SEGMENT-relative (the two address spaces of DSM-31), so a table at $0005 of
 * the third segment was being read -- and its targets traced -- at flat $0005,
 * inside the first.  `seg_base` is the flat offset of the dispatch's segment.
 * And when the object carries relocation records, they bound the table
 * exactly: every entry of a real jump table is relocated, so the table ends
 * at the first entry no record starts at -- rather than at the first entry
 * whose target byte happens to be $00 or $FF, which is how the old scan could
 * run past the table into the code that follows it. */
int resolve_jump_table_seg(disasm_context_t *ctx, uint32_t seg_base,
                           uint32_t table_addr, int entry_size,
                           int max_entries, jump_table_t *table) {
    if (!ctx || !table) return 0;

    memset(table, 0, sizeof(*table));
    table->table_addr = seg_base + table_addr;
    table->seg_base = seg_base;
    table->entry_size = (uint8_t)entry_size;

    uint32_t off = table->table_addr - ctx->base_address;
    if (off >= ctx->data_size) return 0;
    /* A table never crosses its segment: `QD/text`'s iStdTxMeas is 13 bytes
     * ending in three intersegment vectors, and the unbounded scan read a
     * fourth entry out of the next segment's first two bytes. */
    uint32_t seg_end = disasm_flat_seg_end(ctx, off);
    bool by_record = ctx->omf && ctx->has_reloc_info &&
                     (disasm_intraseg_at(ctx, ctx->base_address + off,
                                         entry_size) != NULL ||
                      disasm_interseg_at(ctx, ctx->base_address + off,
                                         entry_size) != NULL);
    /* A record of ANOTHER size at the first entry means this is not a table
     * of `entry_size`-byte vectors at all: `MediaCtlTool` has a `jmp (t,X)`
     * in front of four-byte intersegment pointers, which read as 2-byte
     * entries came back with a same-segment word record on the low half. */
    if (ctx->omf && ctx->has_reloc_info && !by_record &&
        (disasm_intraseg_at(ctx, ctx->base_address + off, 0) != NULL ||
         disasm_interseg_at(ctx, ctx->base_address + off, 0) != NULL))
        return 0;
    if (off >= ctx->data_size) return 0;

    /* Read entries until we hit invalid targets or max */
    for (int i = 0; i < max_entries && i < 64; i++) {
        if (off + entry_size > ctx->data_size) break;
        if (off + entry_size > seg_end) break;
        /* DSM-79: the records say where the table ends. */
        if (by_record &&
            !disasm_intraseg_at(ctx, ctx->base_address + off, entry_size) &&
            !disasm_interseg_at(ctx, ctx->base_address + off, entry_size))
            break;

        uint32_t target = 0;
        if (entry_size == 2) {
            /* 16-bit address */
            target = ctx->data[off] | (ctx->data[off + 1] << 8);
            /* For RTS dispatch, add 1 (RTS pops addr-1) */
            /* For JMP (tbl,X), use directly */
        } else if (entry_size == 3) {
            /* 24-bit address */
            target = ctx->data[off] |
                     (ctx->data[off + 1] << 8) |
                     (ctx->data[off + 2] << 16);
        }

        /* Validate target - should point to code (segment-relative in OMF,
         * ledger DSM-79) */
        uint32_t target_off = seg_base + target - ctx->base_address;
        if (target_off < ctx->data_size) {
            /* Check if it looks like code (not all zeros) */
            uint8_t first_byte = ctx->data[target_off];
            if (first_byte != 0x00 && first_byte != 0xFF) {
                table->raw_targets[table->target_count] = target;   /* DSM-07 */
                table->raw_targets[table->target_count] = target;   /* DSM-07 */
            table->targets[table->target_count++] = target;
            } else {
                break;  /* Stop at invalid entry */
            }
        } else if (target >= 0xE10000 && target <= 0xE1FFFF) {
            /* Toolbox area - valid */
            table->raw_targets[table->target_count] = target;   /* DSM-07 */
            table->targets[table->target_count++] = target;
        } else {
            break;  /* Invalid target */
        }

        off += entry_size;
    }

    return table->target_count;
}

/* Find jump table dispatch patterns and resolve targets */
int find_and_resolve_jump_tables(disasm_context_t *ctx,
                                 jump_table_t *tables, int max_tables) {
    if (!ctx) return 0;

    int table_count = 0;

    for (size_t off = 0; off + 6 < ctx->data_size && table_count < max_tables; off++) {
        uint8_t op = ctx->data[off];

        /* Ledger DSM-134.  A byte the tracer decoded as part of an
         * instruction's operand -- code, but never an instruction start --
         * is not an opcode.  GQuit's `jsl >loader_install` field ($007C6E)
         * read as `jmp ($9000,X)`, and the early pass (DSM-79) turned
         * seg_e0's live code at $9000 into a table of DW. */
        if (ctx->is_code && ctx->state_map &&
            (ctx->is_code[off / 8] & (1u << (off % 8))) &&
            ctx->state_map[off] == 0)
            continue;

        /* Pattern 1: JMP ($XXXX,X) - indexed indirect */
        if (op == 0x7C) {  /* JMP (abs,X) */
            uint32_t table_addr = ctx->data[off + 1] | (ctx->data[off + 2] << 8);

            /* Resolve table at this address */
            jump_table_t *t = &tables[table_count];

            if (resolve_jump_table_seg(ctx, disasm_flat_seg_base(ctx, (uint32_t)off), table_addr, 2, 32, t) > 0) {
                t->dispatch_addr = ctx->base_address + (uint32_t)off;
                t->is_indirect = true;
                table_count++;
            }
        }

        /* Pattern 2: ASL A; TAX; JMP (table,X) */
        if (op == 0x0A && off + 4 < ctx->data_size) {  /* ASL A */
            if (ctx->data[off + 1] == 0xAA &&          /* TAX */
                ctx->data[off + 2] == 0x7C) {          /* JMP (abs,X) */

                uint32_t table_addr = ctx->data[off + 3] | (ctx->data[off + 4] << 8);

                jump_table_t *t = &tables[table_count];

                if (resolve_jump_table_seg(ctx, disasm_flat_seg_base(ctx, (uint32_t)off), table_addr, 2, 32, t) > 0) {
                    t->dispatch_addr = ctx->base_address + (uint32_t)off;
                    t->is_indirect = true;
                    table_count++;
                }
            }
        }

        /* Pattern 3: TAX; LDA table,X; PHA; LDA table+1,X; PHA; RTS */
        if (op == 0xAA && off + 10 < ctx->data_size) {  /* TAX */
            if (ctx->data[off + 1] == 0xBD) {           /* LDA abs,X */
                uint32_t table_addr = ctx->data[off + 2] | (ctx->data[off + 3] << 8);

                /* Look for PHA; LDA; PHA; RTS sequence */
                if (ctx->data[off + 4] == 0x48 &&       /* PHA */
                    ctx->data[off + 5] == 0xBD &&       /* LDA abs,X */
                    ctx->data[off + 8] == 0x48 &&       /* PHA */
                    ctx->data[off + 9] == 0x60) {       /* RTS */

                    jump_table_t *t = &tables[table_count];

                    /* For RTS dispatch, targets are addr-1 */
                    if (resolve_jump_table_seg(ctx, disasm_flat_seg_base(ctx, (uint32_t)off), table_addr, 2, 32, t) > 0) {
                        t->dispatch_addr = ctx->base_address + (uint32_t)off;
                        t->is_indirect = false;
                        /* Adjust for RTS (add 1 to each target).  DSM-07:
                         * raw_targets[] keeps what the image actually holds, so
                         * the data emitter can write the bytes back unchanged. */
                        t->rts_dispatch = true;
                        for (int i = 0; i < t->target_count; i++) {
                            t->targets[i]++;
                        }
                        table_count++;
                    }
                }
            }
        }

        /* Pattern 5 (ledger DSM-95): LDA table,X; DEC A; PHA; RTS -- the
         * native-mode form, one 16-bit push of `entry-1`, so each entry IS
         * the target (`dc.w Handler`).  `FontMgr`'s ChooseFont dispatches
         * its dialog's control hits this way (`lda >handlerTbl,X`); its
         * handlers were reached only by the coverage-gated heuristics, and
         * once the tool's dispatch entries were traced those stopped
         * firing.  With records the table ends where they do (DSM-79);
         * without them, at the first entry that leaves the segment. */
        if ((op == 0xBD || op == 0xBF) && off + 7 < ctx->data_size &&
            table_count < max_tables) {
            size_t n = op == 0xBD ? 3 : 4;
            if (ctx->data[off + n] == 0x3A &&            /* DEC A */
                ctx->data[off + n + 1] == 0x48 &&        /* PHA */
                ctx->data[off + n + 2] == 0x60 &&        /* RTS */
                (op == 0xBD || ctx->data[off + 3] == 0x00)) {
                uint32_t table_addr = ctx->data[off + 1] | (ctx->data[off + 2] << 8);
                uint32_t sb = disasm_flat_seg_base(ctx, (uint32_t)off);
                uint32_t se = disasm_flat_seg_end(ctx, (uint32_t)off);
                jump_table_t *t = &tables[table_count];
                if (resolve_jump_table_seg(ctx, sb, table_addr, 2, 32, t) > 0) {
                    int keep = 0;
                    while (keep < t->target_count &&
                           sb + t->targets[keep] - ctx->base_address < se)
                        keep++;
                    t->target_count = keep;
                    if (keep > 0) {
                        t->dispatch_addr = ctx->base_address + (uint32_t)off;
                        t->is_indirect = false;
                        table_count++;
                    }
                }
            }
        }

        /* Pattern 4: JSL table lookup */
        if (op == 0x22 && off + 4 < ctx->data_size) {  /* JSL */
            uint32_t target = ctx->data[off + 1] |
                             (ctx->data[off + 2] << 8) |
                             (ctx->data[off + 3] << 16);

            /* Check if target is followed by jump table data */
            uint32_t target_off = target - ctx->base_address;
            if (target_off < ctx->data_size && target_off + 6 < ctx->data_size) {
                /* Look for consecutive JSL instructions (dispatch table) */
                int jsl_count = 0;
                uint32_t check = target_off;
                while (check + 4 < ctx->data_size && ctx->data[check] == 0x22) {
                    jsl_count++;
                    check += 4;
                    if (jsl_count >= 3) break;
                }

                if (jsl_count >= 3) {
                    jump_table_t *t = &tables[table_count];
                    memset(t, 0, sizeof(*t));
                    t->dispatch_addr = ctx->base_address + (uint32_t)off;
                    t->table_addr = target;
                    t->entry_size = 4;  /* JSL = 4 bytes */
                    t->is_indirect = false;

                    /* Extract JSL targets */
                    check = target_off;
                    while (check + 4 < ctx->data_size &&
                           ctx->data[check] == 0x22 &&
                           t->target_count < 64) {
                        uint32_t jsl_target = ctx->data[check + 1] |
                                              (ctx->data[check + 2] << 8) |
                                              (ctx->data[check + 3] << 16);
                        t->raw_targets[t->target_count] = jsl_target;
                        t->targets[t->target_count++] = jsl_target;
                        check += 4;
                    }

                    if (t->target_count > 0) {
                        table_count++;
                    }
                }
            }
        }
    }

    return table_count;
}

/* Print resolved jump table information */
void print_jump_tables(const jump_table_t *tables, int count, FILE *fp) {
    if (!tables || count == 0) return;
    if (!fp) fp = stdout;

    fprintf(fp, "\n; === Resolved Jump Tables ===\n");

    for (int t = 0; t < count; t++) {
        const jump_table_t *jt = &tables[t];

        fprintf(fp, ";\n; Jump Table at $%06X (%d entries, %d-byte each)\n",
                jt->table_addr, jt->target_count, jt->entry_size);
        fprintf(fp, "; Dispatch code at $%06X (%s)\n",
                jt->dispatch_addr,
                jt->is_indirect ? "indirect" : "computed");

        for (int i = 0; i < jt->target_count; i++) {
            fprintf(fp, ";   [%2d] $%06X\n", i, jt->targets[i]);
        }
    }
}
