/**
 * @file test_io_patterns.c
 * @brief Unit tests for I/O pattern database
 *
 * Part of Rosetta v2 Phase 1: IIgs Hardware Foundation
 */

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "hw/io_patterns.h"
#include "hw/softswitch_regs.h"
#include "hw/iigs_hardware.h"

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
 * Basic Lookup Tests
 *===========================================================================*/

TEST(init_shutdown) {
    io_patterns_init();
    io_patterns_shutdown();
    io_patterns_init();  /* Can reinitialize */
}

TEST(lookup_by_address) {
    const io_reg_entry_t *entry;

    /* Test keyboard */
    entry = io_patterns_lookup(0xC000);
    ASSERT(entry != NULL);
    ASSERT(entry->addr == 0xC000);
    ASSERT(strcmp(entry->name, "KBD") == 0);
    ASSERT(entry->subsystem == IIGS_SUBSYS_KEYBOARD);

    /* Test speaker */
    entry = io_patterns_lookup(0xC030);
    ASSERT(entry != NULL);
    ASSERT(strcmp(entry->name, "SPKR") == 0);
    ASSERT(entry->subsystem == IIGS_SUBSYS_SPEAKER);

    /* Test NEWVIDEO */
    entry = io_patterns_lookup(0xC029);
    ASSERT(entry != NULL);
    ASSERT(strcmp(entry->name, "NEWVIDEO") == 0);
    ASSERT(entry->subsystem == IIGS_SUBSYS_SHR);

    /* Test IWM motor */
    entry = io_patterns_lookup(0xC0E9);
    ASSERT(entry != NULL);
    ASSERT(strcmp(entry->name, "MTRON") == 0);
    ASSERT(entry->subsystem == IIGS_SUBSYS_IWM);
}

TEST(lookup_by_name) {
    const io_reg_entry_t *entry;

    /* Test primary name */
    entry = io_patterns_lookup_by_name("SPKR");
    ASSERT(entry != NULL);
    ASSERT(entry->addr == 0xC030);

    /* Test alternate name */
    entry = io_patterns_lookup_by_name("SPEAKER");
    ASSERT(entry != NULL);
    ASSERT(entry->addr == 0xC030);

    /* Test case insensitivity */
    entry = io_patterns_lookup_by_name("spkr");
    ASSERT(entry != NULL);
    ASSERT(entry->addr == 0xC030);

    /* Test non-existent */
    entry = io_patterns_lookup_by_name("NOTEXIST");
    ASSERT(entry == NULL);
}

TEST(lookup_unknown_address) {
    const io_reg_entry_t *entry;

    /* Address not in database */
    entry = io_patterns_lookup(0xC037);  /* Reserved/unused */
    ASSERT(entry == NULL);

    /* Completely outside I/O range */
    entry = io_patterns_lookup(0x2000);
    ASSERT(entry == NULL);
}

/*===========================================================================
 * Helper Function Tests
 *===========================================================================*/

TEST(get_name) {
    const char *name;

    name = io_patterns_get_name(0xC000);
    ASSERT(name != NULL);
    ASSERT(strcmp(name, "KBD") == 0);

    name = io_patterns_get_name(0xC037);  /* Unknown */
    ASSERT(name == NULL);
}

TEST(get_description) {
    const char *desc;

    desc = io_patterns_get_description(0xC030);
    ASSERT(desc != NULL);
    ASSERT(strstr(desc, "Speaker") != NULL);

    desc = io_patterns_get_description(0xC037);
    ASSERT(desc == NULL);
}

TEST(get_subsystem) {
    iigs_subsystem_t subsys;

    subsys = io_patterns_get_subsystem(0xC000);
    ASSERT(subsys == IIGS_SUBSYS_KEYBOARD);

    subsys = io_patterns_get_subsystem(0xC030);
    ASSERT(subsys == IIGS_SUBSYS_SPEAKER);

    subsys = io_patterns_get_subsystem(0xC029);
    ASSERT(subsys == IIGS_SUBSYS_SHR);

    subsys = io_patterns_get_subsystem(0xC03C);
    ASSERT(subsys == IIGS_SUBSYS_DOC);

    subsys = io_patterns_get_subsystem(0xC0E9);
    ASSERT(subsys == IIGS_SUBSYS_IWM);
}

/*===========================================================================
 * Pattern Detection Tests
 *===========================================================================*/

TEST(detect_keyboard) {
    io_pattern_result_t result;
    bool detected;

    detected = io_patterns_detect_single(0xC000, false, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_KEYBOARD_READ);
    ASSERT(result.subsystem == IIGS_SUBSYS_KEYBOARD);

    detected = io_patterns_detect_single(0xC010, false, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_KEYBOARD_STROBE);
}

TEST(detect_speaker) {
    io_pattern_result_t result;
    bool detected;

    detected = io_patterns_detect_single(0xC030, false, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_SPEAKER_TOGGLE);
    ASSERT(result.subsystem == IIGS_SUBSYS_SPEAKER);
}

TEST(detect_video) {
    io_pattern_result_t result;
    bool detected;

    /* Page switch */
    detected = io_patterns_detect_single(0xC054, true, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_PAGE_SWITCH);

    detected = io_patterns_detect_single(0xC055, true, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_PAGE_SWITCH);

    /* Video mode */
    detected = io_patterns_detect_single(0xC050, true, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_VIDEO_MODE_SET);

    /* VBL */
    detected = io_patterns_detect_single(0xC019, false, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_VBL_WAIT);
}

TEST(detect_disk) {
    io_pattern_result_t result;
    bool detected;

    /* Motor control */
    detected = io_patterns_detect_single(0xC0E8, true, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_DISK_MOTOR);

    detected = io_patterns_detect_single(0xC0E9, true, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_DISK_MOTOR);

    /* Phase control */
    detected = io_patterns_detect_single(0xC0E0, true, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_DISK_PHASE);

    /* Data access */
    detected = io_patterns_detect_single(0xC0EC, false, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_DISK_ACCESS);
}

TEST(detect_joystick) {
    io_pattern_result_t result;
    bool detected;

    /* Button read */
    detected = io_patterns_detect_single(0xC061, false, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_JOYSTICK_READ);

    /* Paddle trigger */
    detected = io_patterns_detect_single(0xC070, true, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_JOYSTICK_TRIGGER);
}

TEST(detect_doc) {
    io_pattern_result_t result;
    bool detected;

    detected = io_patterns_detect_single(0xC03C, true, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_DOC_ACCESS);
    ASSERT(result.subsystem == IIGS_SUBSYS_DOC);
}

TEST(detect_adb) {
    io_pattern_result_t result;
    bool detected;

    detected = io_patterns_detect_single(0xC026, false, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_ADB_ACCESS);
    ASSERT(result.subsystem == IIGS_SUBSYS_ADB);
}

TEST(detect_language_card) {
    io_pattern_result_t result;
    bool detected;

    detected = io_patterns_detect_single(0xC083, true, &result);
    ASSERT(detected);
    ASSERT(result.type == IO_PATTERN_LANGUAGE_CARD);
    ASSERT(result.subsystem == IIGS_SUBSYS_LANGUAGE_CARD);
}

/*===========================================================================
 * Iteration Tests
 *===========================================================================*/

TEST(count_entries) {
    size_t count = io_patterns_count();
    ASSERT(count > 50);  /* Should have at least 50 entries */
    ASSERT(count < 500); /* Sanity check */
}

TEST(get_by_index) {
    size_t count = io_patterns_count();
    const io_reg_entry_t *entry;

    /* First entry */
    entry = io_patterns_get_by_index(0);
    ASSERT(entry != NULL);
    ASSERT(entry->name != NULL);

    /* Last entry */
    entry = io_patterns_get_by_index(count - 1);
    ASSERT(entry != NULL);
    ASSERT(entry->name != NULL);

    /* Out of range */
    entry = io_patterns_get_by_index(count);
    ASSERT(entry == NULL);

    entry = io_patterns_get_by_index(9999);
    ASSERT(entry == NULL);
}

/* Callback counter for iteration test */
static int callback_count;
static void count_callback(const io_reg_entry_t *entry, void *context) {
    (void)entry;
    (void)context;
    callback_count++;
}

TEST(foreach_subsystem) {
    callback_count = 0;
    io_patterns_foreach_subsystem(IIGS_SUBSYS_IWM, count_callback, NULL);
    ASSERT(callback_count > 0);  /* Should have IWM entries */
    ASSERT(callback_count < 20); /* But not too many */

    callback_count = 0;
    io_patterns_foreach_subsystem(IIGS_SUBSYS_DOC, count_callback, NULL);
    ASSERT(callback_count == 4);  /* Exactly 4 DOC registers */
}

/*===========================================================================
 * Formatting Tests
 *===========================================================================*/

TEST(format_operand) {
    char buf[256];
    int len;

    /* Known register */
    len = io_patterns_format_operand(0xC030, buf, sizeof(buf), false);
    ASSERT(len > 0);
    ASSERT(strcmp(buf, "SPKR") == 0);

    /* With comment */
    len = io_patterns_format_operand(0xC030, buf, sizeof(buf), true);
    ASSERT(len > 0);
    ASSERT(strstr(buf, "SPKR") != NULL);
    ASSERT(strstr(buf, "Speaker") != NULL);

    /* Unknown address */
    len = io_patterns_format_operand(0xC037, buf, sizeof(buf), false);
    ASSERT(len > 0);
    ASSERT(strstr(buf, "$C037") != NULL);
}

TEST(format_value) {
    char buf[64];
    int len;

    len = io_patterns_format_value(0xC030, 0x42, buf, sizeof(buf));
    ASSERT(len > 0);
    ASSERT(strstr(buf, "42") != NULL);
}

/*===========================================================================
 * Utility Function Tests
 *===========================================================================*/

TEST(is_io_addr) {
    /* Valid I/O addresses */
    ASSERT(io_patterns_is_io_addr(0xC000));
    ASSERT(io_patterns_is_io_addr(0xC0FF));
    ASSERT(io_patterns_is_io_addr(0xC050));

    /* Invalid addresses */
    ASSERT(!io_patterns_is_io_addr(0xBFFF));
    ASSERT(!io_patterns_is_io_addr(0xC100));
    ASSERT(!io_patterns_is_io_addr(0x2000));

    /* 24-bit addresses with bank */
    ASSERT(io_patterns_is_io_addr(0x00C030));  /* Bank 0 */
    ASSERT(io_patterns_is_io_addr(0xE1C030));  /* Bank E1 (still has $C0xx offset) */
}

TEST(is_slot_io) {
    /* Slot I/O range */
    ASSERT(io_patterns_is_slot_io(0xC080));
    ASSERT(io_patterns_is_slot_io(0xC0FF));
    ASSERT(io_patterns_is_slot_io(0xC0E0));

    /* Not slot I/O */
    ASSERT(!io_patterns_is_slot_io(0xC000));
    ASSERT(!io_patterns_is_slot_io(0xC07F));
    ASSERT(!io_patterns_is_slot_io(0xC100));
}

TEST(get_slot) {
    /* Valid slots */
    ASSERT(io_patterns_get_slot(0xC080) == 0);  /* Slot 0 (LC) */
    ASSERT(io_patterns_get_slot(0xC090) == 1);  /* Slot 1 */
    ASSERT(io_patterns_get_slot(0xC0E0) == 6);  /* Slot 6 (IWM) */
    ASSERT(io_patterns_get_slot(0xC0F0) == 7);  /* Slot 7 */

    /* Invalid */
    ASSERT(io_patterns_get_slot(0xC000) == -1);
    ASSERT(io_patterns_get_slot(0x2000) == -1);
}

/*===========================================================================
 * Subsystem Classification Tests
 *===========================================================================*/

TEST(subsystem_classification) {
    iigs_subsystem_t subsys;

    /* Test fast classification matches database */
    subsys = iigs_classify_io_addr_fast(0xC000);
    ASSERT(subsys == IIGS_SUBSYS_KEYBOARD);

    subsys = iigs_classify_io_addr_fast(0xC030);
    ASSERT(subsys == IIGS_SUBSYS_SPEAKER);

    subsys = iigs_classify_io_addr_fast(0xC03C);
    ASSERT(subsys == IIGS_SUBSYS_DOC);

    subsys = iigs_classify_io_addr_fast(0xC061);
    ASSERT(subsys == IIGS_SUBSYS_JOYSTICK);

    subsys = iigs_classify_io_addr_fast(0xC0E0);
    ASSERT(subsys == IIGS_SUBSYS_IWM);

    subsys = iigs_classify_io_addr_fast(0xC080);
    ASSERT(subsys == IIGS_SUBSYS_LANGUAGE_CARD);
}

TEST(subsystem_names) {
    const char *name;

    name = iigs_subsystem_name(IIGS_SUBSYS_KEYBOARD);
    ASSERT(name != NULL);
    ASSERT(strcmp(name, "Keyboard") == 0);

    name = iigs_subsystem_name(IIGS_SUBSYS_DOC);
    ASSERT(name != NULL);
    ASSERT(strstr(name, "DOC") != NULL || strstr(name, "Ensoniq") != NULL);

    name = iigs_subsystem_name(IIGS_SUBSYS_IWM);
    ASSERT(name != NULL);

    /* Invalid subsystem */
    name = iigs_subsystem_name((iigs_subsystem_t)999);
    ASSERT(name != NULL);  /* Should return "Unknown" */
}

/*===========================================================================
 * Pattern Type Name Tests
 *===========================================================================*/

TEST(pattern_type_names) {
    const char *name;

    name = io_pattern_type_name(IO_PATTERN_NONE);
    ASSERT(name != NULL);
    ASSERT(strcmp(name, "none") == 0);

    name = io_pattern_type_name(IO_PATTERN_KEYBOARD_READ);
    ASSERT(name != NULL);

    name = io_pattern_type_name(IO_PATTERN_SPEAKER_TOGGLE);
    ASSERT(name != NULL);

    name = io_pattern_type_name(IO_PATTERN_DISK_ACCESS);
    ASSERT(name != NULL);

    /* Invalid type */
    name = io_pattern_type_name((io_pattern_type_t)999);
    ASSERT(name != NULL);  /* Should return "unknown" */
}

/*===========================================================================
 * Main
 *===========================================================================*/

TEST(dsm15_names_and_strobes) {
    /* Ledger DSM-15.  Every assertion here comes from
     * docs/hardware/iigs/IO_REGISTER_REFERENCE.md or from this file's own
     * IO_ACCESS_STROBE flags, never from the behaviour that was there.  The
     * previous version of this suite passed 26/26 against the inverted tables,
     * which is what a test derived from the code buys you. */
    io_patterns_init();

    const io_reg_entry_t *e;

    /* :67-68 -- $C006 turns INTCXROM OFF, $C007 turns it ON. */
    e = io_patterns_lookup(0xC006);
    ASSERT(e && strcmp(e->name, "SETSLOTCXROM") == 0);
    e = io_patterns_lookup(0xC007);
    ASSERT(e && strcmp(e->name, "SETINTCXROM") == 0);

    /* :212-213 -- $C05E ENABLES double hi-res, $C05F disables it. */
    e = io_patterns_lookup(0xC05E);
    ASSERT(e && strcmp(e->name, "DHIRESSET") == 0);
    e = io_patterns_lookup(0xC05F);
    ASSERT(e && strcmp(e->name, "DHIRESCLR") == 0);

    /* $C058 CLEARS annunciator 0; the primaries were inverted against their
     * own alt-names, which were right all along. */
    e = io_patterns_lookup(0xC058);
    ASSERT(e && strcmp(e->name, "CLRAN0") == 0);
    e = io_patterns_lookup(0xC059);
    ASSERT(e && strcmp(e->name, "SETAN0") == 0);

    /* Three invented Mega II interrupt names, and CLRROM's real address. */
    e = io_patterns_lookup(0xC044);
    ASSERT(e && strcmp(e->name, "MMDELTAX") == 0);
    e = io_patterns_lookup(0xC047);
    ASSERT(e && strcmp(e->name, "CLRVBLINT") == 0);
    e = io_patterns_lookup(0xC048);
    ASSERT(e && strcmp(e->name, "CLRXYINT") == 0);
    e = io_patterns_lookup(0xC04F);
    ASSERT(e && strcmp(e->name, "CLRROM") == 0);

    /* "STROBE" was the primary name of $C040 AND the alt-name of $C010, and
     * the by-name lookup answered $C010 for it. */
    e = io_patterns_lookup_by_name("STROBE");
    ASSERT(e && e->addr == 0xC010);
    e = io_patterns_lookup_by_name("UTRSTROBE");
    ASSERT(e && e->addr == 0xC040);

    /* A READ of a $C050-$C05F strobe SETS the mode.  `LDA $C050` is the
     * dominant idiom for entering graphics and was reported as a mode read. */
    io_pattern_result_t r;
    ASSERT(io_patterns_detect_single(0xC050, false, &r));
    ASSERT(r.type == IO_PATTERN_VIDEO_MODE_SET);
    ASSERT(io_patterns_detect_single(0xC05E, false, &r));
    ASSERT(r.type == IO_PATTERN_VIDEO_MODE_SET);
    /* $C054/$C055 stay page switches, which they were and are. */
    ASSERT(io_patterns_detect_single(0xC055, false, &r));
    ASSERT(r.type == IO_PATTERN_PAGE_SWITCH);

    /* The language card decodes all 16 of $C080-$C08F; 8 were missing and the
     * slot-I/O fallback started at $C080 and swallowed them. */
    for (uint16_t a = 0xC080; a <= 0xC08F; a++) {
        e = io_patterns_lookup(a);
        ASSERT(e && e->subsystem == IIGS_SUBSYS_LANGUAGE_CARD);
    }
    ASSERT(io_patterns_detect_single(0xC090, false, &r));
    ASSERT(r.type == IO_PATTERN_SLOT_IO);
}

int main(void) {
    printf("Running I/O patterns tests...\n\n");

    io_patterns_init();

    /* Basic lookup tests */
    printf("Basic lookup tests:\n");
    RUN_TEST(init_shutdown);
    RUN_TEST(lookup_by_address);
    RUN_TEST(lookup_by_name);
    RUN_TEST(lookup_unknown_address);

    /* Helper function tests */
    printf("\nHelper function tests:\n");
    RUN_TEST(get_name);
    RUN_TEST(get_description);
    RUN_TEST(get_subsystem);

    /* Pattern detection tests */
    printf("\nPattern detection tests:\n");
    RUN_TEST(detect_keyboard);
    RUN_TEST(detect_speaker);
    RUN_TEST(detect_video);
    RUN_TEST(detect_disk);
    RUN_TEST(detect_joystick);
    RUN_TEST(detect_doc);
    RUN_TEST(detect_adb);
    RUN_TEST(detect_language_card);

    /* Iteration tests */
    printf("\nIteration tests:\n");
    RUN_TEST(count_entries);
    RUN_TEST(get_by_index);
    RUN_TEST(foreach_subsystem);

    /* Formatting tests */
    printf("\nFormatting tests:\n");
    RUN_TEST(format_operand);
    RUN_TEST(format_value);

    /* Utility function tests */
    printf("\nUtility function tests:\n");
    RUN_TEST(is_io_addr);
    RUN_TEST(is_slot_io);
    RUN_TEST(get_slot);

    /* Subsystem classification tests */
    printf("\nSubsystem classification tests:\n");
    RUN_TEST(subsystem_classification);
    RUN_TEST(subsystem_names);

    /* Pattern type name tests */
    printf("\nPattern type name tests:\n");

    RUN_TEST(pattern_type_names);
    RUN_TEST(dsm15_names_and_strobes);

    io_patterns_shutdown();

    printf("\n========================================\n");
    printf("Results: %d passed, %d failed\n", tests_passed, tests_failed);
    printf("========================================\n");

    return tests_failed > 0 ? 1 : 0;
}
