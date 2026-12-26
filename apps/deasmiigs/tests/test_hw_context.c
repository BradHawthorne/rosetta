/**
 * @file test_hw_context.c
 * @brief Unit tests for hardware context state tracker
 *
 * Part of Rosetta v2 Phase 2: State Tracking & Symbol Lookup
 */

#include <stdio.h>
#include <string.h>
#include "hw_context.h"
#include "hw/softswitch_regs.h"
#include "hw/doc_regs.h"
#include "hw/io_patterns.h"

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  Testing " #name "... "); \
    test_##name(); \
    printf("PASS\n"); \
    tests_passed++; \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf("FAIL at line %d: %s\n", __LINE__, #cond); \
        tests_failed++; \
        return; \
    } \
} while(0)

/*===========================================================================
 * Lifecycle Tests
 *===========================================================================*/

TEST(init) {
    hw_context_t ctx;
    hwctx_init(&ctx);

    /* Check default state */
    ASSERT(ctx.video.text == true);
    ASSERT(ctx.video.mode == VIDEO_MODE_TEXT40);
    ASSERT(ctx.emulation_mode == true);
    ASSERT(ctx.fast_mode == false);
    ASSERT(ctx.disk.motor_on == false);
    ASSERT(ctx.memory.lc_bank2 == true);
    ASSERT(ctx.history_count == 0);
}

TEST(reset) {
    hw_context_t ctx;
    hwctx_init(&ctx);

    /* Modify some state */
    ctx.video.text = false;
    ctx.disk.motor_on = true;
    ctx.total_io_reads = 100;

    hwctx_reset(&ctx);

    /* Check state is reset but stats preserved */
    ASSERT(ctx.video.text == true);
    ASSERT(ctx.disk.motor_on == false);
    ASSERT(ctx.total_io_reads == 100);  /* Stats preserved */
}

/*===========================================================================
 * Video State Tests
 *===========================================================================*/

TEST(video_text_mode) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    /* Switch to graphics */
    hwctx_update(&ctx, 0x1000, TXTCLR, 0, true, 0x8D);
    ASSERT(ctx.video.text == false);

    /* Switch back to text */
    hwctx_update(&ctx, 0x1001, TXTSET, 0, true, 0x8D);
    ASSERT(ctx.video.text == true);
}

TEST(video_hires_mode) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    /* Enable hi-res */
    hwctx_update(&ctx, 0x1000, TXTCLR, 0, true, 0x8D);  /* Graphics */
    hwctx_update(&ctx, 0x1001, HIRES, 0, true, 0x8D);   /* Hi-res */

    ASSERT(ctx.video.hires == true);
    ASSERT(ctx.video.mode == VIDEO_MODE_HIRES);
}

TEST(video_shr_mode) {
    /* Ledger DSM-15.  This test used to assert the defect: it wrote $81 to
     * $C029 and required `shr_640 == true`.  Bit 0 of NEWVIDEO is the BANK
     * LATCH INHIBIT -- docs/hardware/iigs/IO_REGISTER_REFERENCE.md:105-115,
     * marked VERIFIED against the Apple IIGS Hardware Reference -- and 320 vs
     * 640 is not a register bit at all: it is per-scanline in the SCB
     * (shr_regs.h SCB_640_MODE 0x80).  So the old assertion required the
     * implementation to answer "640" for a program that had merely set the
     * bank latch, and it passed 26/26 against exactly that behaviour.
     *
     * This is the failure mode the audit called out for the whole hw module:
     * a test derived from the code cannot disagree with the code. */
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    /* Bit 7 enables SHR.  That much the reference does say. */
    hwctx_update(&ctx, 0x1000, NEWVIDEO, 0x80, true, 0x8D);
    ASSERT(ctx.video.super_hires == true);
    ASSERT(ctx.video.mode == VIDEO_MODE_SHR_320);

    /* Bit 6 linearises SHR screen memory. */
    hwctx_update(&ctx, 0x1001, NEWVIDEO, 0xC0, true, 0x8D);
    ASSERT(ctx.video.linear_shr == true);
    ASSERT(ctx.video.super_hires == true);

    /* Bit 0 is the bank latch inhibit and must NOT be read as a resolution. */
    hwctx_update(&ctx, 0x1002, NEWVIDEO, 0x81, true, 0x8D);
    ASSERT(ctx.video.shr_640 == false);
    ASSERT(ctx.video.mode == VIDEO_MODE_SHR_320);

    /* Clearing bit 7 leaves SHR. */
    hwctx_update(&ctx, 0x1003, NEWVIDEO, 0x00, true, 0x8D);
    ASSERT(ctx.video.super_hires == false);
}

TEST(dsm15_softswitch_senses) {
    /* Ledger DSM-15.  Every value below is quoted from
     * docs/hardware/iigs/IO_REGISTER_REFERENCE.md, and every one of them was
     * the other way round in the tables before 2026-08-29.  Written against
     * the reference, not against the implementation. */
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    /* :67-68 -- $C006 INTCXROM off (slot ROM), $C007 INTCXROM on (internal). */
    hwctx_update(&ctx, 0x1000, SETINTCXROM, 0, true, 0x8D);
    ASSERT(SETINTCXROM == 0xC007);
    ASSERT(ctx.memory.int_cxrom == true);
    hwctx_update(&ctx, 0x1001, SETSLOTCXROM, 0, true, 0x8D);
    ASSERT(SETSLOTCXROM == 0xC006);
    ASSERT(ctx.memory.int_cxrom == false);

    /* :212-213 -- $C05E ENABLES double hi-res, $C05F disables it.  The pair
     * runs opposite to $C050-$C057, which is why it was got wrong. */
    ASSERT(DHIRESSET == 0xC05E);
    ASSERT(DHIRESCLR == 0xC05F);
    hwctx_update(&ctx, 0x1002, DHIRESSET, 0, true, 0x8D);
    ASSERT(ctx.video.double_res == true);
    hwctx_update(&ctx, 0x1003, DHIRESCLR, 0, true, 0x8D);
    ASSERT(ctx.video.double_res == false);

    /* $C058/$C059 are annunciator 0, and $C058 CLEARS it.  The old names had
     * the wrong annunciator AND the wrong direction. */
    ASSERT(CLRAN0 == 0xC058);
    ASSERT(SETAN0 == 0xC059);

    /* :156-166 -- $C03C bit 7 is Busy, bit 6 is DOC/RAM access.  AUTO_INC at
     * 0x20 already matched, which is what identified this as a swap. */
    ASSERT(DOC_CTRL_BUSY == 0x80);
    ASSERT(DOC_CTRL_RAM_ACCESS == 0x40);
    ASSERT(DOC_CTRL_AUTO_INC == 0x20);

    /* The three invented Mega II interrupt names. */
    ASSERT(MMDELTAX == 0xC044);
    ASSERT(CLRVBLINT == 0xC047);
    ASSERT(CLRXYINT == 0xC048);
    ASSERT(CLRROM == 0xC04F);
}

TEST(dsm15_rom_and_clock_reach_state) {
    /* Ledger DSM-15.  `hwctx_update` had no case for IIGS_SUBSYS_ROM or
     * IIGS_SUBSYS_CLOCK, so these three fields could never leave their initial
     * values -- a missing switch case that nothing warns about. */
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(ctx.memory.int_cxrom == false);
    hwctx_update(&ctx, 0x1000, SETINTCXROM, 0, true, 0x8D);
    ASSERT(ctx.memory.int_cxrom == true);

    hwctx_update(&ctx, 0x1001, SETSLOTC3ROM, 0, true, 0x8D);
    ASSERT(ctx.memory.slotc3rom == true);
    hwctx_update(&ctx, 0x1002, SETINTC3ROM, 0, true, 0x8D);
    ASSERT(ctx.memory.slotc3rom == false);

    /* $C034 low nibble is the border colour. */
    hwctx_update(&ctx, 0x1003, BORDCOLOR, 0x07, true, 0x8D);
    ASSERT(ctx.video.border == 0x07);
}

TEST(video_80col) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(ctx.video.col80 == false);

    /* Enable 80-column */
    hwctx_update(&ctx, 0x1000, SET80VID, 0, true, 0x8D);
    ASSERT(ctx.video.col80 == true);
    ASSERT(ctx.video.mode == VIDEO_MODE_TEXT80);

    /* Disable 80-column */
    hwctx_update(&ctx, 0x1001, CLR80VID, 0, true, 0x8D);
    ASSERT(ctx.video.col80 == false);
    ASSERT(ctx.video.mode == VIDEO_MODE_TEXT40);
}

TEST(video_page_switch) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(ctx.video.page2 == false);

    /* Switch to page 2 */
    hwctx_update(&ctx, 0x1000, HISCR, 0, true, 0x8D);
    ASSERT(ctx.video.page2 == true);

    /* Switch back to page 1 */
    hwctx_update(&ctx, 0x1001, LOWSCR, 0, true, 0x8D);
    ASSERT(ctx.video.page2 == false);
}

/*===========================================================================
 * Memory State Tests
 *===========================================================================*/

TEST(memory_80store) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(ctx.memory.store_80 == false);

    /* Enable 80STORE */
    hwctx_update(&ctx, 0x1000, SS_80STORESET, 0, true, 0x8D);
    ASSERT(ctx.memory.store_80 == true);

    /* Disable 80STORE (write to $C000) */
    hwctx_update(&ctx, 0x1001, SS_80STORECLR, 0, true, 0x8D);
    ASSERT(ctx.memory.store_80 == false);
}

TEST(memory_aux_ram) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(ctx.memory.read_aux == false);
    ASSERT(ctx.memory.write_aux == false);

    /* Read from aux RAM */
    hwctx_update(&ctx, 0x1000, RDCARDRAM, 0, true, 0x8D);
    ASSERT(ctx.memory.read_aux == true);

    /* Write to aux RAM */
    hwctx_update(&ctx, 0x1001, WRCARDRAM, 0, true, 0x8D);
    ASSERT(ctx.memory.write_aux == true);

    /* Back to main RAM */
    hwctx_update(&ctx, 0x1002, RDMAINRAM, 0, true, 0x8D);
    ASSERT(ctx.memory.read_aux == false);

    hwctx_update(&ctx, 0x1003, WRMAINRAM, 0, true, 0x8D);
    ASSERT(ctx.memory.write_aux == false);
}

TEST(memory_altzp) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(ctx.memory.altzp == false);

    /* Enable alt zero page */
    hwctx_update(&ctx, 0x1000, SETALTZP, 0, true, 0x8D);
    ASSERT(ctx.memory.altzp == true);

    /* Disable alt zero page */
    hwctx_update(&ctx, 0x1001, SETSTDZP, 0, true, 0x8D);
    ASSERT(ctx.memory.altzp == false);
}

/*===========================================================================
 * Disk State Tests
 *===========================================================================*/

TEST(disk_motor) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(ctx.disk.motor_on == false);
    ASSERT(hwctx_disk_motor_on(&ctx) == false);

    /* Turn motor on */
    hwctx_update(&ctx, 0x1000, IWM_MOTOR_ON, 0, true, 0x8D);
    ASSERT(ctx.disk.motor_on == true);
    ASSERT(hwctx_disk_motor_on(&ctx) == true);

    /* Turn motor off */
    hwctx_update(&ctx, 0x1001, IWM_MOTOR_OFF, 0, true, 0x8D);
    ASSERT(ctx.disk.motor_on == false);
    ASSERT(hwctx_disk_motor_on(&ctx) == false);
}

TEST(disk_drive_select) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(ctx.disk.drive == 0);
    ASSERT(hwctx_disk_drive(&ctx) == 0);

    /* Select drive 2 */
    hwctx_update(&ctx, 0x1000, IWM_DRIVE2, 0, true, 0x8D);
    ASSERT(ctx.disk.drive == 1);
    ASSERT(hwctx_disk_drive(&ctx) == 1);

    /* Select drive 1 */
    hwctx_update(&ctx, 0x1001, IWM_DRIVE1, 0, true, 0x8D);
    ASSERT(ctx.disk.drive == 0);
    ASSERT(hwctx_disk_drive(&ctx) == 0);
}

TEST(disk_q6q7_latches) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(ctx.disk.q6 == false);
    ASSERT(ctx.disk.q7 == false);
    ASSERT(ctx.disk.write_mode == false);

    /* Set write mode (Q6=0, Q7=1) */
    hwctx_update(&ctx, 0x1000, IWM_Q7H, 0, true, 0x8D);
    ASSERT(ctx.disk.q7 == true);
    ASSERT(ctx.disk.write_mode == true);

    /* Set read mode (Q6=0, Q7=0) */
    hwctx_update(&ctx, 0x1001, IWM_Q7L, 0, true, 0x8D);
    ASSERT(ctx.disk.q7 == false);
    ASSERT(ctx.disk.write_mode == false);
}

/*===========================================================================
 * Audio State Tests
 *===========================================================================*/

TEST(audio_speaker) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(ctx.audio.speaker_toggled == false);
    ASSERT(hwctx_speaker_active(&ctx) == false);

    /* Toggle speaker */
    hwctx_update(&ctx, 0x1000, SPKR, 0, false, 0xAD);
    ASSERT(ctx.audio.speaker_toggled == true);
    ASSERT(hwctx_speaker_active(&ctx) == true);
    ASSERT(ctx.audio.speaker_count == 1);

    /* Clear speaker flag */
    hwctx_clear_speaker(&ctx);
    ASSERT(ctx.audio.speaker_toggled == false);
    ASSERT(hwctx_speaker_active(&ctx) == false);
}

TEST(audio_doc) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(ctx.audio.doc_enabled == false);

    /* Access DOC data register */
    hwctx_update(&ctx, 0x1000, SOUNDDATA, 0x42, true, 0x8D);
    ASSERT(ctx.audio.doc_enabled == true);
}

/*===========================================================================
 * History Tests
 *===========================================================================*/

TEST(history_add) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(ctx.history_count == 0);

    /* Add some accesses */
    hwctx_update(&ctx, 0x1000, SPKR, 0, false, 0xAD);
    ASSERT(ctx.history_count == 1);

    hwctx_update(&ctx, 0x1001, KBD, 0x41, false, 0xAD);
    ASSERT(ctx.history_count == 2);

    /* Check history retrieval */
    const hw_access_t *h0 = hwctx_get_history(&ctx, 0);  /* Most recent */
    ASSERT(h0 != NULL);
    ASSERT(h0->addr == KBD);
    ASSERT(h0->pc == 0x1001);

    const hw_access_t *h1 = hwctx_get_history(&ctx, 1);
    ASSERT(h1 != NULL);
    ASSERT(h1->addr == SPKR);
    ASSERT(h1->pc == 0x1000);
}

TEST(history_clear) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    hwctx_update(&ctx, 0x1000, SPKR, 0, false, 0xAD);
    hwctx_update(&ctx, 0x1001, KBD, 0x41, false, 0xAD);
    ASSERT(ctx.history_count == 2);

    hwctx_clear_history(&ctx);
    ASSERT(ctx.history_count == 0);

    const hw_access_t *h = hwctx_get_history(&ctx, 0);
    ASSERT(h == NULL);
}

TEST(history_circular) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    /* Fill history beyond capacity */
    for (int i = 0; i < HW_HISTORY_SIZE + 10; i++) {
        hwctx_update(&ctx, 0x1000 + i, SPKR, (uint8_t)i, false, 0xAD);
    }

    ASSERT(ctx.history_count == HW_HISTORY_SIZE);

    /* Most recent should be the last one added */
    const hw_access_t *h0 = hwctx_get_history(&ctx, 0);
    ASSERT(h0 != NULL);
    ASSERT(h0->pc == 0x1000 + HW_HISTORY_SIZE + 9);
}

/*===========================================================================
 * Pattern Detection Tests
 *===========================================================================*/

TEST(detect_keyread) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(hwctx_detect_keyread(&ctx) == false);

    /* Simulate keyboard read pattern */
    hwctx_update(&ctx, 0x1000, KBD, 0x80, false, 0xAD);      /* Read keyboard */
    hwctx_update(&ctx, 0x1001, KBDSTRB, 0, false, 0xAD);     /* Clear strobe */

    ASSERT(hwctx_detect_keyread(&ctx) == true);
}

TEST(detect_vbl_wait) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(hwctx_detect_vbl_wait(&ctx) == false);

    /* Simulate VBL wait loop */
    hwctx_update(&ctx, 0x1000, RDVBL, 0, false, 0xAD);
    hwctx_update(&ctx, 0x1001, RDVBL, 0, false, 0xAD);

    ASSERT(hwctx_detect_vbl_wait(&ctx) == true);
}

TEST(detect_disk_read) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(hwctx_detect_diskread(&ctx) == false);

    /* Setup for disk read: motor on, Q6=0, Q7=0 */
    hwctx_update(&ctx, 0x1000, IWM_MOTOR_ON, 0, true, 0x8D);
    hwctx_update(&ctx, 0x1001, IWM_Q6L, 0, true, 0x8D);
    hwctx_update(&ctx, 0x1002, IWM_Q7L, 0, true, 0x8D);

    ASSERT(hwctx_detect_diskread(&ctx) == true);
    ASSERT(hwctx_detect_diskwrite(&ctx) == false);
}

TEST(detect_disk_write) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    ASSERT(hwctx_detect_diskwrite(&ctx) == false);

    /* Setup for disk write: motor on, Q6=0, Q7=1 */
    hwctx_update(&ctx, 0x1000, IWM_MOTOR_ON, 0, true, 0x8D);
    hwctx_update(&ctx, 0x1001, IWM_Q6L, 0, true, 0x8D);
    hwctx_update(&ctx, 0x1002, IWM_Q7H, 0, true, 0x8D);

    ASSERT(hwctx_detect_diskwrite(&ctx) == true);
    ASSERT(hwctx_detect_diskread(&ctx) == false);
}

/*===========================================================================
 * Query Function Tests
 *===========================================================================*/

TEST(video_mode_str) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    const char *mode = hwctx_video_mode_str(&ctx);
    ASSERT(mode != NULL);
    ASSERT(strcmp(mode, "TEXT40") == 0);

    /* Switch to 80-column */
    hwctx_update(&ctx, 0x1000, SET80VID, 0, true, 0x8D);
    mode = hwctx_video_mode_str(&ctx);
    ASSERT(strcmp(mode, "TEXT80") == 0);
}

TEST(memory_str) {
    hw_context_t ctx;
    hwctx_init(&ctx);

    char buf[256];
    int len = hwctx_memory_str(&ctx, buf, sizeof(buf));
    ASSERT(len > 0);
    ASSERT(strstr(buf, "80STORE=") != NULL);
    ASSERT(strstr(buf, "RAMRD=") != NULL);
}

TEST(format_summary) {
    hw_context_t ctx;
    hwctx_init(&ctx);

    char buf[512];
    int len = hwctx_format_summary(&ctx, buf, sizeof(buf));
    ASSERT(len > 0);
    ASSERT(strstr(buf, "Video:") != NULL);
    ASSERT(strstr(buf, "Memory:") != NULL);
    ASSERT(strstr(buf, "Disk:") != NULL);
}

TEST(subsys_count) {
    hw_context_t ctx;
    hwctx_init(&ctx);
    io_patterns_init();

    uint32_t before = hwctx_get_subsys_count(&ctx, IIGS_SUBSYS_SPEAKER);

    hwctx_update(&ctx, 0x1000, SPKR, 0, false, 0xAD);
    hwctx_update(&ctx, 0x1001, SPKR, 0, false, 0xAD);
    hwctx_update(&ctx, 0x1002, SPKR, 0, false, 0xAD);

    uint32_t after = hwctx_get_subsys_count(&ctx, IIGS_SUBSYS_SPEAKER);
    ASSERT(after == before + 3);
}

/*===========================================================================
 * Main
 *===========================================================================*/

int main(void) {
    printf("Running hardware context tests...\n\n");

    io_patterns_init();

    /* Lifecycle tests */
    printf("Lifecycle tests:\n");
    RUN_TEST(init);
    RUN_TEST(reset);

    /* Video state tests */
    printf("\nVideo state tests:\n");
    RUN_TEST(video_text_mode);
    RUN_TEST(video_hires_mode);
    RUN_TEST(video_shr_mode);
    RUN_TEST(video_80col);
    RUN_TEST(video_page_switch);

    /* Memory state tests */
    printf("\nMemory state tests:\n");
    RUN_TEST(memory_80store);
    RUN_TEST(memory_aux_ram);
    RUN_TEST(memory_altzp);

    /* Disk state tests */
    printf("\nDisk state tests:\n");
    RUN_TEST(disk_motor);
    RUN_TEST(disk_drive_select);
    RUN_TEST(disk_q6q7_latches);

    /* Audio state tests */
    printf("\nAudio state tests:\n");
    RUN_TEST(audio_speaker);
    RUN_TEST(audio_doc);

    /* History tests */
    printf("\nHistory tests:\n");
    RUN_TEST(history_add);
    RUN_TEST(history_clear);
    RUN_TEST(history_circular);

    /* Pattern detection tests */
    printf("\nPattern detection tests:\n");
    RUN_TEST(detect_keyread);
    RUN_TEST(detect_vbl_wait);
    RUN_TEST(detect_disk_read);
    RUN_TEST(detect_disk_write);

    /* Query function tests */
    printf("\nQuery function tests:\n");
    RUN_TEST(video_mode_str);
    RUN_TEST(memory_str);
    RUN_TEST(format_summary);
    RUN_TEST(subsys_count);
    RUN_TEST(dsm15_softswitch_senses);
    RUN_TEST(dsm15_rom_and_clock_reach_state);

    io_patterns_shutdown();

    printf("\n========================================\n");
    printf("Results: %d passed, %d failed\n", tests_passed, tests_failed);
    printf("========================================\n");

    return tests_failed > 0 ? 1 : 0;
}
