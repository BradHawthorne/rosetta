/**
 * @file pcode_format.c
 * @brief UCSD Pascal .CODE file format parser
 *
 * Parses Apple Pascal / UCSD p-System codefile structure:
 * - Segment dictionary (block 0, 512 bytes)
 * - Procedure dictionaries (at end of each segment)
 * - Procedure attributes (JTAB area)
 *
 * Reference: Apple Pascal Operating System Reference Manual
 * Reference: UCSD P-System Internal Architecture Guide
 */

#include "pcode_format.h"
#include <string.h>
#include <stdlib.h>

/*===========================================================================
 * Helper: read little-endian 16-bit word
 *===========================================================================*/

static uint16_t read_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

/*===========================================================================
 * Segment Kind Names
 *===========================================================================*/

static const char *seg_kind_names[] = {
    "Linked",               /* 0 */
    "HostSegment",          /* 1 */
    "SegmentProcedure",     /* 2 */
    "UnitSegment",          /* 3 */
    "SeparateSegment",      /* 4 */
    "UnlinkedIntrinsic",    /* 5 */
    "LinkedIntrinsic",      /* 6 */
    "DataSegment",          /* 7 */
};

const char *pcode_seg_kind_name(pcode_seg_kind_t kind) {
    if (kind <= PCODE_SEG_DATASEG)
        return seg_kind_names[kind];
    return "Unknown";
}

/*===========================================================================
 * Codefile Detection
 *===========================================================================*/

bool pcode_is_codefile(const uint8_t *data, size_t size) {
    if (!data || size < 1024)
        return false;  /* Minimum: 1 block dict + 1 block data */

    /* Check segment dictionary for validity:
     * - At least one non-empty segment name
     * - Code addresses must be within file bounds
     * - Segment kinds must be valid (0-7)
     */
    int valid_segments = 0;
    int valid_names = 0;

    for (int i = 0; i < PCODE_MAX_SEGMENTS; i++) {
        uint16_t addr = read_u16(data + i * 4);
        uint16_t len  = read_u16(data + i * 4 + 2);

        /* Check if name slot has printable ASCII */
        const uint8_t *name = data + 0x40 + i * 8;
        bool has_name = false;
        for (int j = 0; j < 8; j++) {
            if (name[j] >= 0x21 && name[j] <= 0x7E) {
                has_name = true;
                break;
            }
        }

        if (addr == 0 && len == 0)
            continue;  /* Empty slot */

        /* Validate: code must fit within file */
        size_t byte_offset = (size_t)addr * PCODE_BLOCK_SIZE;
        if (byte_offset + len > size)
            return false;  /* Out of bounds */

        /* Validate: kind must be 0-7 */
        uint16_t kind = read_u16(data + 0xC0 + i * 2);
        if (kind > 7)
            return false;

        valid_segments++;
        if (has_name) valid_names++;
    }

    /* Must have at least one valid segment with a name */
    return valid_segments > 0 && valid_names > 0;
}

/*===========================================================================
 * Parse Codefile
 *===========================================================================*/

int pcode_parse_codefile(pcode_codefile_t *cf, const uint8_t *data, size_t size) {
    if (!cf || !data || size < PCODE_BLOCK_SIZE)
        return -1;

    memset(cf, 0, sizeof(*cf));
    cf->file_data = data;
    cf->file_size = size;

    /* Parse segment dictionary (first 512 bytes) */
    for (int i = 0; i < PCODE_MAX_SEGMENTS; i++) {
        pcode_segment_t *seg = &cf->segments[i];

        /* Code info: offset 0x00, 4 bytes per entry */
        seg->code_addr   = read_u16(data + i * 4);
        seg->code_length = read_u16(data + i * 4 + 2);

        /* Segment name: offset 0x40, 8 bytes per entry */
        memcpy(seg->name, data + 0x40 + i * 8, PCODE_SEG_NAME_LEN);
        seg->name[PCODE_SEG_NAME_LEN] = '\0';

        /* Trim trailing spaces */
        for (int j = PCODE_SEG_NAME_LEN - 1; j >= 0; j--) {
            if (seg->name[j] == ' ' || seg->name[j] == '\0')
                seg->name[j] = '\0';
            else
                break;
        }

        /* Segment kind: offset 0xC0, 2 bytes per entry */
        uint16_t kind = read_u16(data + 0xC0 + i * 2);
        seg->kind = (kind <= PCODE_SEG_DATASEG)
                  ? (pcode_seg_kind_t)kind
                  : PCODE_SEG_LINKED;

        /* Text address: offset 0xE0, 2 bytes per entry */
        seg->text_addr = read_u16(data + 0xE0 + i * 2);

        /* Segment info: offset 0x100, 2 bytes per entry
         * Bits 0-7:   segment number
         * Bits 8-11:  machine type (pcode_mtype_t)
         * Bit 12:     reserved (always 0)
         * Bits 13-15: p-code version
         * Reference: CiderPress2 ApplePascal_Code.cs, UCSD p-System docs */
        uint16_t info = read_u16(data + 0x100 + i * 2);
        seg->seg_num = info & 0xFF;
        seg->mtype   = (pcode_mtype_t)((info >> 8) & 0x0F);
        seg->version = (info >> 13) & 0x07;

        /* Compute block-aligned size (actual disk allocation) */
        if (seg->code_length > 0) {
            uint16_t blocks = (seg->code_length + PCODE_BLOCK_SIZE - 1)
                            / PCODE_BLOCK_SIZE;
            seg->block_size = blocks * PCODE_BLOCK_SIZE;
        } else {
            seg->block_size = 0;
        }

        /* Mark as active if non-empty */
        seg->active = (seg->code_addr != 0 || seg->code_length != 0);
        if (seg->active)
            cf->active_count++;
    }

    /* Copyright notice: offset 0x1B0, up to 80 bytes
     * Note: exact offset varies by p-System version. Apple Pascal 1.3
     * uses the area near the end of block 0. We try 0x1D0 first (II.1),
     * then 0x1B0 as fallback. */
    const uint8_t *copy_ptr = NULL;
    if (size >= 0x200) {
        /* Try offset 0x1D0 (version II.1 / Apple Pascal 1.3) */
        copy_ptr = data + 0x1D0;
        if (copy_ptr[0] < 0x20 || copy_ptr[0] > 0x7E) {
            /* Try offset 0x1B0 */
            copy_ptr = data + 0x1B0;
        }
    }

    if (copy_ptr) {
        int len = 0;
        int max_copy = (int)(data + size - copy_ptr);
        if (max_copy > PCODE_COPYRIGHT_LEN) max_copy = PCODE_COPYRIGHT_LEN;
        for (int i = 0; i < max_copy; i++) {
            if (copy_ptr[i] >= 0x20 && copy_ptr[i] <= 0x7E)
                cf->copyright[len++] = (char)copy_ptr[i];
            else if (copy_ptr[i] == 0)
                break;
        }
        cf->copyright[len] = '\0';
    }

    return 0;
}

/*===========================================================================
 * Get Segment Data
 *===========================================================================*/

const uint8_t *pcode_get_segment_data(const pcode_codefile_t *cf,
                                       int seg_idx, size_t *out_size) {
    if (!cf || seg_idx < 0 || seg_idx >= PCODE_MAX_SEGMENTS)
        return NULL;

    const pcode_segment_t *seg = &cf->segments[seg_idx];
    if (!seg->active)
        return NULL;

    size_t offset = (size_t)seg->code_addr * PCODE_BLOCK_SIZE;

    /* Return block-aligned size — the actual disk allocation.
     * For overlay segments (Sir-Tech Wizardry), code extends past
     * code_length into the block-aligned padding area. The proc dict
     * and additional procedure code live in this region. */
    size_t length = seg->block_size;

    /* Fall back to code_length if block_size exceeds file bounds */
    if (offset + length > cf->file_size) {
        length = seg->code_length;
        if (offset + length > cf->file_size)
            return NULL;
    }

    if (out_size)
        *out_size = length;

    return cf->file_data + offset;
}

/* Forward declaration — defined in the synthetic codefile section below */
static int validate_jtab_at(const uint8_t *data, size_t size, int pos);

/*===========================================================================
 * Parse Procedure Dictionary
 *
 * The procedure dictionary is at the END of each segment:
 *   Second-to-last byte: segment number
 *   Last byte:           procedure count
 *   Then:                proc_count × 2-byte self-relative offsets (reversed)
 *
 * Each procedure's attributes (JTAB) are at the offset pointed to:
 *   JTAB[0]:   procedure number
 *   JTAB[1]:   lex level (signed byte)
 *   JTAB[-2]:  self-relative offset to enter IC
 *   JTAB[-4]:  self-relative offset to exit IC
 *   JTAB[-6]:  parameter size (words)
 *   JTAB[-8]:  data size (words)
 *
 * Sir-Tech Wizardry modified format:
 *   - The host segment (seg 0) has a standard proc dict at code_length
 *     but may undercount proc_count (extended scanning compensates)
 *   - Overlay segments often have NO proc dict (code extends past
 *     code_length to the block boundary). For these, JTAB scanning
 *     discovers procedures by searching for valid JTAB attribute blocks.
 *===========================================================================*/

/**
 * Try to parse a proc dict at a specific footer position within seg_data.
 * Returns number of validated procs, or 0 if the footer is invalid.
 */
static int try_parse_procdict_at(const uint8_t *seg_data, size_t footer_size,
                                  size_t bounds_size,
                                  pcode_segment_t *seg) {
    if (footer_size < 4)
        return 0;

    /* UCSD P-System proc dict footer byte order:
     * seg_data[footer_size - 2] = segment number
     * seg_data[footer_size - 1] = procedure count */
    int footer_seg_num = seg_data[footer_size - 2];
    int proc_count = seg_data[footer_size - 1];

    /* Validate: footer seg_num must match the segment's actual seg_num.
     * This prevents false positives from random byte patterns at the
     * block-aligned boundary. Allow seg_num=0 as a wildcard (some
     * Sir-Tech segments may store 0 in the footer). */
    if (footer_seg_num != 0 && footer_seg_num != seg->seg_num)
        return 0;

    if (proc_count == 0 || proc_count > PCODE_MAX_PROCS)
        return 0;
    if ((size_t)(2 + proc_count * 2) > footer_size)
        return 0;

    int validated = 0;

    /* Sir-Tech Wizardry extended format: the proc_count footer byte may
     * undercount (e.g., set to 1) while the proc dict actually contains
     * many more valid entries. Scan up to PCODE_MAX_PROCS slots. */
    int scan_limit = proc_count;
    if (proc_count >= 1 && proc_count <= 2)
        scan_limit = PCODE_MAX_PROCS;

    for (int i = 0; i < scan_limit; i++) {
        int proc_idx = i + 1;
        int dict_pos = (int)footer_size - 2 - (proc_idx * 2);

        if (dict_pos < 0 || dict_pos + 1 >= (int)footer_size)
            break;

        uint16_t offset_val = read_u16(seg_data + dict_pos);
        int jtab_pos = dict_pos - offset_val;

        if (jtab_pos < 8 || jtab_pos + 1 >= (int)bounds_size)
            break;

        /* Read JTAB and validate */
        uint16_t enter_off = read_u16(seg_data + jtab_pos - 2);
        uint16_t exit_off = read_u16(seg_data + jtab_pos - 4);
        int enter_ic = jtab_pos - 2 - enter_off;
        int exit_ic = jtab_pos - 4 - exit_off;
        uint16_t param_size = read_u16(seg_data + jtab_pos - 6);
        uint16_t data_size  = read_u16(seg_data + jtab_pos - 8);

        /* Bounds validation */
        if (enter_ic < 0 || enter_ic >= (int)bounds_size) break;
        if (exit_ic < 0 || exit_ic >= (int)bounds_size) break;

        /* Sanity: param and data sizes should be reasonable */
        if (param_size > 16384 || data_size > 32768) break;

        /* For extended scanning: verify proc_num is plausible */
        uint8_t pnum = seg_data[jtab_pos];
        if (i >= proc_count && pnum != proc_idx) {
            if (pnum == 0) break;
            if (enter_ic >= exit_ic) break;
        }

        /* Valid procedure — record it */
        pcode_proc_info_t *proc = &seg->procs[validated];
        proc->proc_num = pnum;
        int raw_lex = (int)(int8_t)seg_data[jtab_pos + 1];
        proc->lex_level = raw_lex;
        proc->is_native = (raw_lex < 0);
        proc->enter_ic = (uint16_t)enter_ic;
        proc->exit_ic = (uint16_t)exit_ic;
        proc->param_size = param_size;
        proc->data_size = data_size;
        proc->jtab_pos = (uint16_t)jtab_pos;
        validated++;

        if (validated >= PCODE_MAX_PROCS)
            break;
    }

    if (validated > 0)
        seg->proc_count = validated;

    return validated;
}

/**
 * Scan segment data for valid JTAB attribute blocks.
 * This is the fallback for segments without a standard proc dict
 * (e.g., Sir-Tech overlay segments where code extends to the block boundary).
 * Returns number of procedures found.
 */
static int scan_jtabs_fallback(const uint8_t *seg_data, size_t seg_size,
                                pcode_segment_t *seg) {
    if (seg_size < 16)
        return 0;

    /* Phase 1: Collect all candidate JTABs */
    typedef struct {
        int jtab_pos;
        int enter_ic;
        int exit_ic;
        uint8_t pnum;
        int8_t lex;
        uint16_t param_size;
        uint16_t data_size;
    } jtab_cand_t;

    int max_cands = 512;
    jtab_cand_t *cands = (jtab_cand_t *)malloc(max_cands * sizeof(jtab_cand_t));
    if (!cands)
        return 0;

    int num_cands = 0;

    for (int pos = 8; pos + 1 < (int)seg_size; pos++) {
        int code_size = validate_jtab_at(seg_data, seg_size, pos);
        if (code_size < 6)
            continue;

        uint8_t pnum = seg_data[pos];
        int8_t lex = (int8_t)seg_data[pos + 1];

        /* Filter: lex level must be reasonable (-1 to 10).
         * Overlay segments in deeply nested call chains can have high
         * lex levels. The RNP check below is the primary false-positive
         * filter; this is just a broad sanity check. */
        if (lex > 10)
            continue;

        uint16_t enter_off = read_u16(seg_data + pos - 2);
        uint16_t exit_off  = read_u16(seg_data + pos - 4);
        int enter_ic = pos - 2 - enter_off;
        int exit_ic  = pos - 4 - exit_off;

        /* Strong validation: exit_ic should point to RNP (0xAD) opcode.
         * In UCSD Pascal, every non-base procedure ends with RNP. This
         * check dramatically reduces false positives from random byte
         * patterns that happen to look like valid JTAB structures. */
        if (exit_ic >= 0 && exit_ic < (int)seg_size) {
            if (seg_data[exit_ic] != 0xAD)  /* RNP opcode */
                continue;
        }

        if (num_cands >= max_cands) {
            max_cands *= 2;
            jtab_cand_t *new_buf = (jtab_cand_t *)realloc(
                cands, max_cands * sizeof(jtab_cand_t));
            if (!new_buf) {
                free(cands);
                return 0;
            }
            cands = new_buf;
        }

        cands[num_cands].jtab_pos = pos;
        cands[num_cands].enter_ic = enter_ic;
        cands[num_cands].exit_ic  = exit_ic;
        cands[num_cands].pnum = pnum;
        cands[num_cands].lex = lex;
        cands[num_cands].param_size = read_u16(seg_data + pos - 6);
        cands[num_cands].data_size  = read_u16(seg_data + pos - 8);
        num_cands++;
    }

    if (num_cands == 0) {
        free(cands);
        return 0;
    }

    /* Phase 2: Deduplicate by pnum — keep the candidate with the largest
     * code range for each unique proc number. This eliminates false
     * positives that overlap with real procedures. */
    typedef struct {
        int best_idx;
        int best_code_size;
    } pnum_best_t;

    pnum_best_t pnum_map[256];
    memset(pnum_map, 0, sizeof(pnum_map));
    for (int i = 0; i < 256; i++)
        pnum_map[i].best_idx = -1;

    for (int i = 0; i < num_cands; i++) {
        int pn = cands[i].pnum;
        int cs = cands[i].exit_ic - cands[i].enter_ic;
        if (pnum_map[pn].best_idx < 0 || cs > pnum_map[pn].best_code_size) {
            pnum_map[pn].best_idx = i;
            pnum_map[pn].best_code_size = cs;
        }
    }

    /* Phase 3: Collect unique procs, sorted by enter_ic.
     * Use insertion sort since count is small. */
    int unique_idxs[PCODE_MAX_PROCS];
    int num_unique = 0;

    for (int pn = 1; pn < 256 && num_unique < PCODE_MAX_PROCS; pn++) {
        if (pnum_map[pn].best_idx < 0)
            continue;
        unique_idxs[num_unique++] = pnum_map[pn].best_idx;
    }

    /* Sort by enter_ic */
    for (int i = 1; i < num_unique; i++) {
        int tmp = unique_idxs[i];
        int j = i - 1;
        while (j >= 0 && cands[unique_idxs[j]].enter_ic > cands[tmp].enter_ic) {
            unique_idxs[j + 1] = unique_idxs[j];
            j--;
        }
        unique_idxs[j + 1] = tmp;
    }

    /* Phase 4: Greedy non-overlapping selection */
    int used = 0;
    int last_exit = -1;

    for (int i = 0; i < num_unique && used < PCODE_MAX_PROCS; i++) {
        jtab_cand_t *c = &cands[unique_idxs[i]];
        if (c->enter_ic < last_exit)
            continue;  /* Overlaps with previous */

        pcode_proc_info_t *proc = &seg->procs[used];
        proc->proc_num = c->pnum;
        proc->lex_level = c->lex;
        proc->is_native = (c->lex < 0);
        proc->enter_ic = (uint16_t)c->enter_ic;
        proc->exit_ic = (uint16_t)c->exit_ic;
        proc->param_size = c->param_size;
        proc->data_size = c->data_size;
        proc->jtab_pos = (uint16_t)c->jtab_pos;
        used++;
        last_exit = c->exit_ic;
    }

    free(cands);

    if (used > 0)
        seg->proc_count = used;

    return used;
}

int pcode_parse_proc_dict(pcode_codefile_t *cf, int seg_idx) {
    if (!cf || seg_idx < 0 || seg_idx >= PCODE_MAX_SEGMENTS)
        return -1;

    pcode_segment_t *seg = &cf->segments[seg_idx];
    if (!seg->active)
        return -1;

    size_t seg_size;
    const uint8_t *seg_data = pcode_get_segment_data(cf, seg_idx, &seg_size);
    if (!seg_data || seg_size < 4)
        return -1;

    /* Strategy 1: Try proc dict at code_length position.
     * This is the standard UCSD Pascal layout and works for host segments. */
    size_t code_len = seg->code_length;
    if (code_len >= 4 && code_len <= seg_size) {
        int found = try_parse_procdict_at(seg_data, code_len, seg_size, seg);
        if (found > 0)
            return found;
    }

    /* Strategy 2: Try proc dict at block-aligned end.
     * Some implementations place the proc dict at the disk block boundary. */
    if (seg_size > code_len && seg_size >= 4) {
        int found = try_parse_procdict_at(seg_data, seg_size, seg_size, seg);
        if (found > 0)
            return found;
    }

    /* Strategy 3: JTAB scanning fallback.
     * For Sir-Tech overlay segments and other modified formats where the
     * proc dict is absent, scan for valid JTAB attribute blocks to discover
     * procedure boundaries. */
    {
        int found = scan_jtabs_fallback(seg_data, seg_size, seg);
        if (found > 0)
            return found;
    }

    /* Strategy 4: Linear sweep — single synthetic procedure.
     * Last resort when no procedures can be discovered. */
    seg->proc_count = 1;
    seg->procs[0].proc_num = 1;
    seg->procs[0].lex_level = 0;
    seg->procs[0].is_native = false;
    seg->procs[0].enter_ic = 0;
    seg->procs[0].exit_ic = (uint16_t)(seg_size > 4 ? seg_size - 4 : seg_size - 1);
    seg->procs[0].param_size = 0;
    seg->procs[0].data_size = 0;
    seg->procs[0].jtab_pos = 0;
    return 1;
}

/*===========================================================================
 * Synthetic Codefile from Raw Data (--force-pascal)
 *
 * For non-standard codefiles like Wizardry IV/V ASCII.KRN that lack a
 * standard segment dictionary. Scans the raw data for JTAB attribute
 * blocks to discover procedure boundaries automatically.
 *
 * JTAB layout (relative to jtab_pos):
 *   jtab_pos - 8: data_size (2 bytes LE)
 *   jtab_pos - 6: param_size (2 bytes LE)
 *   jtab_pos - 4: exit_ic offset (2 bytes, self-relative)
 *   jtab_pos - 2: enter_ic offset (2 bytes, self-relative)
 *   jtab_pos:     proc_num (1 byte)
 *   jtab_pos + 1: lex_level (1 byte, signed)
 *===========================================================================*/

/**
 * Validate a candidate JTAB at position 'pos' within data of given size.
 * Returns code size (exit_ic - enter_ic) if valid, -1 otherwise.
 */
static int validate_jtab_at(const uint8_t *data, size_t size, int pos) {
    if (pos < 8 || pos + 2 > (int)size)
        return -1;

    uint8_t pnum = data[pos];
    int8_t lex = (int8_t)data[pos + 1];

    /* proc_num must be 1-255, lex_level small (0-10) or native (-1) */
    if (pnum == 0)
        return -1;
    if (lex > 10 || lex < -1)
        return -1;

    uint16_t enter_off = read_u16(data + pos - 2);
    uint16_t exit_off  = read_u16(data + pos - 4);
    uint16_t param_sz  = read_u16(data + pos - 6);
    uint16_t data_sz   = read_u16(data + pos - 8);

    int enter_ic = pos - 2 - enter_off;
    int exit_ic  = pos - 4 - exit_off;

    if (enter_ic < 0 || enter_ic >= (int)size)
        return -1;
    if (exit_ic < 0 || exit_ic >= (int)size)
        return -1;
    if (exit_ic < enter_ic)
        return -1;
    if (param_sz > 4096 || data_sz > 16384)
        return -1;

    int code_size = exit_ic - enter_ic;
    if (code_size < 4)  /* too small to be a real procedure */
        return -1;

    return code_size;
}

int pcode_create_synthetic(pcode_codefile_t *cf, const uint8_t *data,
                           size_t size, const char *name) {
    if (!cf || !data || size < 16)
        return 0;

    memset(cf, 0, sizeof(*cf));
    cf->file_data = data;
    cf->file_size = size;

    /* Set up a single segment covering the entire file */
    pcode_segment_t *seg = &cf->segments[0];
    seg->active = true;
    seg->kind = PCODE_SEG_LINKED;
    seg->code_addr = 0;
    seg->code_length = (uint16_t)(size > 65535 ? 65535 : size);
    seg->seg_num = 1;
    seg->mtype = PCODE_MTYPE_6502;
    seg->version = 0;

    if (name) {
        strncpy(seg->name, name, PCODE_SEG_NAME_LEN);
        seg->name[PCODE_SEG_NAME_LEN] = '\0';
    } else {
        strcpy(seg->name, "UNKNOWN");
    }

    cf->active_count = 1;

    /* Scan for valid JTAB attribute blocks.
     * A JTAB is valid if it has a reasonable proc_num, lex_level,
     * and the enter_ic/exit_ic offsets resolve to in-bounds positions.
     * We collect all valid JTABs with code >= 10 bytes. */
    typedef struct {
        int jtab_pos;
        int enter_ic;
        int exit_ic;
        uint8_t pnum;
        int8_t lex;
        uint16_t param_size;
        uint16_t data_size;
    } jtab_candidate_t;

    /* Allocate candidate array */
    int max_candidates = 1024;
    jtab_candidate_t *candidates = (jtab_candidate_t *)malloc(
        max_candidates * sizeof(jtab_candidate_t));
    if (!candidates) {
        /* Fallback: single synthetic procedure */
        goto fallback;
    }

    int num_candidates = 0;

    for (int pos = 8; pos < (int)size - 2; pos++) {
        int code_size = validate_jtab_at(data, size, pos);
        if (code_size < 10)
            continue;  /* Only substantial procedures */

        uint8_t pnum = data[pos];
        int8_t lex = (int8_t)data[pos + 1];
        uint16_t enter_off = read_u16(data + pos - 2);
        uint16_t exit_off  = read_u16(data + pos - 4);

        if (num_candidates >= max_candidates) {
            max_candidates *= 2;
            jtab_candidate_t *new_buf = (jtab_candidate_t *)realloc(
                candidates, max_candidates * sizeof(jtab_candidate_t));
            if (!new_buf) {
                free(candidates);
                candidates = NULL;
                num_candidates = 0;
                break;
            }
            candidates = new_buf;
        }

        candidates[num_candidates].jtab_pos = pos;
        candidates[num_candidates].enter_ic = pos - 2 - enter_off;
        candidates[num_candidates].exit_ic  = pos - 4 - exit_off;
        candidates[num_candidates].pnum = pnum;
        candidates[num_candidates].lex = lex;
        candidates[num_candidates].param_size = read_u16(data + pos - 6);
        candidates[num_candidates].data_size  = read_u16(data + pos - 8);
        num_candidates++;
    }

    if (num_candidates == 0) {
        free(candidates);
        goto fallback;
    }

    /* Strategy: sort by enter_ic, then greedily select non-overlapping
     * procedures. When multiple candidates claim the same code region,
     * prefer the one whose proc_num matches the sequence (1, 2, 3, ...)
     * or whose JTAB position is highest (closest to code end, which is
     * where real JTABs live in UCSD Pascal). */

    /* Sort candidates by enter_ic (insertion sort, stable) */
    for (int i = 1; i < num_candidates; i++) {
        jtab_candidate_t tmp = candidates[i];
        int j = i - 1;
        while (j >= 0 && candidates[j].enter_ic > tmp.enter_ic) {
            candidates[j + 1] = candidates[j];
            j--;
        }
        candidates[j + 1] = tmp;
    }

    /* Greedy non-overlapping selection.
     * For each code region, if multiple candidates cover overlapping
     * ranges, pick the one with the largest code_size (it likely has
     * the most accurate JTAB). */
    int used = 0;
    int last_exit = -1;

    for (int i = 0; i < num_candidates && used < PCODE_MAX_PROCS; i++) {
        jtab_candidate_t *c = &candidates[i];

        if (c->enter_ic < last_exit)
            continue;  /* Overlaps with previous selected */

        /* Look ahead for a better candidate covering the same start region */
        int best_j = i;
        int best_code_size = c->exit_ic - c->enter_ic;
        for (int j = i + 1; j < num_candidates; j++) {
            /* Same approximate start region (within 4 bytes) */
            if (candidates[j].enter_ic > c->enter_ic + 4)
                break;
            int jcode = candidates[j].exit_ic - candidates[j].enter_ic;
            if (jcode > best_code_size) {
                best_code_size = jcode;
                best_j = j;
            }
        }
        c = &candidates[best_j];

        pcode_proc_info_t *proc = &seg->procs[used];
        proc->proc_num = c->pnum;
        proc->lex_level = c->lex;
        proc->is_native = (c->lex < 0);
        proc->enter_ic = (uint16_t)c->enter_ic;
        proc->exit_ic = (uint16_t)c->exit_ic;
        proc->param_size = c->param_size;
        proc->data_size = c->data_size;
        proc->jtab_pos = (uint16_t)c->jtab_pos;
        used++;
        last_exit = c->exit_ic;
    }

    free(candidates);

    if (used > 0) {
        seg->proc_count = used;
        return used;
    }

fallback:
    /* No valid JTABs found — create a single synthetic procedure */
    seg->proc_count = 1;
    seg->procs[0].proc_num = 1;
    seg->procs[0].lex_level = 0;
    seg->procs[0].is_native = false;
    seg->procs[0].enter_ic = 0;
    seg->procs[0].exit_ic = (uint16_t)(size > 4 ? size - 4 : size - 1);
    seg->procs[0].param_size = 0;
    seg->procs[0].data_size = 0;
    seg->procs[0].jtab_pos = 0;
    return 1;
}

/*===========================================================================
 * Print Summary
 *===========================================================================*/

void pcode_print_summary(const pcode_codefile_t *cf, FILE *out) {
    if (!cf || !out) return;

    fprintf(out, "UCSD Pascal Codefile Summary\n");
    fprintf(out, "============================\n\n");

    if (cf->copyright[0])
        fprintf(out, "Copyright: %s\n\n", cf->copyright);

    fprintf(out, "Segments: %d active\n\n", cf->active_count);

    fprintf(out, "%-4s %-10s %-18s %6s %6s %5s\n",
            "Idx", "Name", "Kind", "Addr", "Length", "Procs");
    fprintf(out, "---- ---------- ------------------ ------ ------ -----\n");

    for (int i = 0; i < PCODE_MAX_SEGMENTS; i++) {
        const pcode_segment_t *seg = &cf->segments[i];
        if (!seg->active) continue;

        fprintf(out, " %2d  %-10s %-18s %5u  %5u  %5d\n",
                i,
                seg->name[0] ? seg->name : "(unnamed)",
                pcode_seg_kind_name(seg->kind),
                seg->code_addr,
                seg->code_length,
                seg->proc_count);
    }
    fprintf(out, "\n");
}
