/*
 * AUDIT (HIGH): short-track wrap-around OOB read regression test.
 *
 * The DOS 3.3 / DOS 3.2 nibble decode/analyze/scan helpers emulate a circular
 * track by copying a wrap-around slice of the source `nib` buffer past its end
 * (buf[nib_size..]).  The wrap copy was an UNCONDITIONAL 512 bytes, guarded only
 * by nib_size >= 256 (decode) / >= 64 (analyze,scan).  On a short WOZ2 track
 * (fewer than 512 decoded nibbles) that read runs off the end of the heap
 * `nib` allocation -- a heap OOB read on an untrusted public-tool input.
 *
 * This test places a short `nib` buffer flush against a no-access guard page so
 * the out-of-bounds byte is unmapped: the pre-fix unconditional 512-byte read
 * faults (test process dies -> ctest FAIL); the fixed clamp
 *   wrap = nib_size < 512 ? nib_size : 512
 * reads only within the buffer (-> clean exit, ctest PASS).  It also asserts the
 * handled runtime result (empty/zero track content is reported, not garbage).
 *
 * Reaches the file-local (static) helpers by including main.c directly, with its
 * entry point renamed out of the way.
 */
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN

#define main diskiigs_cli_main_shim
#include "../src/main.c"
#undef main

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

/*
 * Allocate a two-page region whose SECOND page is inaccessible, and return a
 * pointer to `nib_size` writable bytes sitting flush against that guard page,
 * i.e. nib[nib_size] is the first unmapped byte.  Any read past nib_size faults.
 */
static unsigned char *guard_alloc(size_t nib_size, unsigned char **base_out) {
#ifdef _WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    size_t page = (size_t)si.dwPageSize;
    unsigned char *base = (unsigned char *)VirtualAlloc(
        NULL, page * 2, MEM_RESERVE, PAGE_NOACCESS);
    if (!base) return NULL;
    if (!VirtualAlloc(base, page, MEM_COMMIT, PAGE_READWRITE)) {
        VirtualFree(base, 0, MEM_RELEASE);
        return NULL;
    }
#else
    size_t page = (size_t)sysconf(_SC_PAGESIZE);
    unsigned char *base = (unsigned char *)mmap(
        NULL, page * 2, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (base == MAP_FAILED) return NULL;
    if (mprotect(base + page, page, PROT_NONE) != 0) {
        munmap(base, page * 2);
        return NULL;
    }
#endif
    if (nib_size > page) return NULL; /* would not fit before the guard */
    unsigned char *nib = base + page - nib_size;
    memset(nib, 0, nib_size);         /* benign content: no D5-AA markers */
    *base_out = base;
    return nib;
}

static void guard_free(unsigned char *base) {
    if (!base) return;
#ifdef _WIN32
    VirtualFree(base, 0, MEM_RELEASE);
#else
    size_t page = (size_t)sysconf(_SC_PAGESIZE);
    munmap(base, page * 2);
#endif
}

static int fail(const char *what) {
    fprintf(stderr, "FAIL: %s\n", what);
    return 1;
}

int main(void) {
    unsigned char *base = NULL;
    unsigned char *nib = NULL;

    /* --- decode_track_6and2: guard nib_size in [256, 512) --- */
    nib = guard_alloc(384, &base);
    if (!nib) return fail("guard_alloc(384) for decode_6and2");
    {
        uint8_t sectors[16][256];
        bool present[16] = {0};
        int chk = -1;
        int rec = decode_track_6and2(nib, 384, sectors, present, &chk);
        /* Empty (all-zero) track: nothing recovered, no bogus checksum hits. */
        if (rec != 0 || chk != 0) { guard_free(base); return fail("decode_6and2 result"); }
    }
    guard_free(base);

    /* --- decode_track_5and3 --- */
    nib = guard_alloc(384, &base);
    if (!nib) return fail("guard_alloc(384) for decode_5and3");
    {
        uint8_t sectors[13][256];
        bool present[13] = {0};
        int chk = -1;
        int rec = decode_track_5and3(nib, 384, sectors, present, &chk);
        if (rec != 0 || chk != 0) { guard_free(base); return fail("decode_5and3 result"); }
    }
    guard_free(base);

    /* --- analyze_track_6and2: guard nib_size in [64, 512) --- */
    nib = guard_alloc(128, &base);
    if (!nib) return fail("guard_alloc(128) for analyze_6and2");
    {
        struct track_stats st;
        analyze_track_6and2(nib, 128, &st);
        if (st.addr_fields != 0 || st.data_fields != 0 ||
            st.unique_sectors != 0 || st.missing_sectors != 16) {
            guard_free(base);
            return fail("analyze_6and2 result");
        }
    }
    guard_free(base);

    /* --- analyze_track_5and3 --- */
    nib = guard_alloc(128, &base);
    if (!nib) return fail("guard_alloc(128) for analyze_5and3");
    {
        struct track_stats st;
        analyze_track_5and3(nib, 128, &st);
        if (st.addr_fields != 0 || st.data_fields != 0 ||
            st.unique_sectors != 0 || st.missing_sectors != 13) {
            guard_free(base);
            return fail("analyze_5and3 result");
        }
    }
    guard_free(base);

    /* --- scan_track_6and2_sectors --- */
    nib = guard_alloc(128, &base);
    if (!nib) return fail("guard_alloc(128) for scan_6and2");
    {
        uint8_t status[16];
        memset(status, 0xEE, sizeof(status));
        scan_track_6and2_sectors(nib, 128, status);
        for (int i = 0; i < 16; i++) {
            if (status[i] != 0) { guard_free(base); return fail("scan_6and2 status"); }
        }
    }
    guard_free(base);

    /* --- scan_track_5and3_sectors --- */
    nib = guard_alloc(128, &base);
    if (!nib) return fail("guard_alloc(128) for scan_5and3");
    {
        uint8_t status[13];
        memset(status, 0xEE, sizeof(status));
        scan_track_5and3_sectors(nib, 128, status);
        for (int i = 0; i < 13; i++) {
            if (status[i] != 0) { guard_free(base); return fail("scan_5and3 status"); }
        }
    }
    guard_free(base);

    printf("OK: short-track wrap clamp held across all 6 nibble sites\n");
    return 0;
}
