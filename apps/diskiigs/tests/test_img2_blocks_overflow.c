/*
 * AUDIT (LOW, logic): 2IMG header block-count overflow.
 *
 * img2_parse_header() derives data_size from the untrusted `blocks` field when
 * the explicit data_size is 0:  data_size = blocks * 512.  Computed in 32-bit
 * arithmetic this wraps for blocks >= 0x00800000 (0x00800000 * 512 ==
 * 0x1_0000_0000 -> 0 mod 2^32), so a crafted header could yield a bogus small /
 * zero data_size that slips past the `data_offset + data_size > size` bound
 * check.  The fix computes the product in 64-bit and rejects the header when it
 * exceeds 0xFFFFFFFF.
 *
 * This unit test drives the file-local (static) img2_parse_header directly by
 * including main.c with its entry point renamed out of the way.
 */
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN

#define main diskiigs_cli_main_shim
#include "../src/main.c"
#undef main

static void put_u16(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}
static void put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

/* Build a minimal, CRC-disabled 2IMG header at the front of `buf`. */
static void build_2img(uint8_t *buf, size_t size,
                       uint32_t blocks, uint32_t data_size,
                       uint32_t data_offset) {
    memset(buf, 0, size);
    memcpy(buf, "2IMG", 4);
    put_u16(buf + 8, 64);            /* header_len */
    put_u32(buf + 12, 1);            /* format = prodos-order */
    put_u32(buf + 16, 0);            /* flags */
    put_u32(buf + 20, blocks);       /* num_blocks */
    put_u32(buf + 24, data_offset);  /* data_offset */
    put_u32(buf + 28, data_size);    /* data_len */
    put_u32(buf + 60, 0);            /* header CRC = 0 -> not checked */
}

static int fail(const char *what) {
    fprintf(stderr, "FAIL: %s\n", what);
    return 1;
}

int main(void) {
    img2_header_t hdr;

    /* Overflow case: blocks * 512 == 2^32.  Must be REJECTED, not wrapped to 0. */
    {
        uint8_t buf[128];
        build_2img(buf, sizeof(buf), 0x00800000u, 0u, 64u);
        if (img2_parse_header(buf, sizeof(buf), &hdr)) {
            return fail("blocks=0x00800000 (512-byte product overflows u32) accepted");
        }
    }

    /* Just past the wrap boundary: blocks*512 = 2^32 + 512. Must be REJECTED. */
    {
        uint8_t buf[128];
        build_2img(buf, sizeof(buf), 0x00800001u, 0u, 64u);
        if (img2_parse_header(buf, sizeof(buf), &hdr)) {
            return fail("blocks=0x00800001 accepted");
        }
    }

    /* Sanity: a small in-range derived data_size still parses and is exact. */
    {
        uint8_t buf[2048];
        build_2img(buf, sizeof(buf), 2u, 0u, 64u); /* 2 blocks -> 1024 bytes */
        if (!img2_parse_header(buf, sizeof(buf), &hdr)) {
            return fail("valid 2-block header rejected");
        }
        if (hdr.data_size != 1024u) {
            return fail("derived data_size != 1024 for 2 blocks");
        }
    }

    printf("OK: img2 block-count overflow rejected; in-range derivation exact\n");
    return 0;
}
