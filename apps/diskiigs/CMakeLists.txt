cmake_minimum_required(VERSION 3.10)

project(diskiigs
    VERSION 1.0.0
    DESCRIPTION "Apple IIgs Disk Utility"
    LANGUAGES C
)

add_executable(diskiigs
    src/main.c
    src/diskiigs_util.c
    src/manifest_volume.c
)

target_include_directories(diskiigs PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/libs/libdisk/include
)

target_link_libraries(diskiigs PRIVATE libdisk)

if(MSVC)
    target_compile_definitions(diskiigs PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# CLI regression tests (strict behavior checks)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_diskiigs_cli_regression.py)
    message(FATAL_ERROR "Missing required test: diskiigs/tests/test_diskiigs_cli_regression.py")
endif()
add_test(NAME test_diskiigs_cli_regression
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_diskiigs_cli_regression.py
            --diskiigs $<TARGET_FILE:diskiigs>
)

# Ledger DSK-17: `add ... DIR/FILE --mkdirs` creates the parents; every component is validated.
add_test(NAME diskiigs_add_mkdirs
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_add_mkdirs.py
            --diskiigs $<TARGET_FILE:diskiigs>)
set_tests_properties(diskiigs_add_mkdirs PROPERTIES
    LABELS "diskiigs;regression"
    TIMEOUT 120)

# External audit 2026-12-17 (ledger EXT-01, EXT-02): a forged or cyclic
# subdirectory link must never be followed -- delete -r refuses with the image
# untouched; list -R and extract-all report the damaged entry instead of
# recursing until the stack overflows.  Images are built in a temp directory.
foreach(_case delete list extract)
    if(_case STREQUAL "delete")
        set(_name diskiigs_delete_forged_subdir)
    elseif(_case STREQUAL "list")
        set(_name diskiigs_list_dir_cycle)
    else()
        set(_name diskiigs_extract_all_dir_cycle)
    endif()
    add_test(NAME ${_name}
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dir_link_guard.py
                --diskiigs $<TARGET_FILE:diskiigs> --case ${_case})
    set_tests_properties(${_name} PROPERTIES
        LABELS "diskiigs;regression"
        TIMEOUT 300)
endforeach()

# External audit 2026-12-17 (ledger EXT-06): /<volume>/... is the ProDOS absolute path.
add_test(NAME diskiigs_volume_name_path
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_volume_name_path.py
            --diskiigs $<TARGET_FILE:diskiigs>)
set_tests_properties(diskiigs_volume_name_path PROPERTIES
    LABELS "diskiigs;regression"
    TIMEOUT 120)

# External audit 2026-12-25: ROS-001 overlength path components, ROS-002
# transactional saves, ROS-004 container format, ROS-005 subdirectory rename.
add_test(NAME diskiigs_audit_integrity
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_audit_integrity.py
            --diskiigs $<TARGET_FILE:diskiigs>)
set_tests_properties(diskiigs_audit_integrity PROPERTIES
    LABELS "diskiigs;libdisk;regression"
    TIMEOUT 300)

add_test(NAME diskiigs_manifest_build
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_manifest_build.py
            --diskiigs $<TARGET_FILE:diskiigs>
)

add_test(NAME diskiigs_manifest_volume_full
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_manifest_volume_full.py
            --diskiigs $<TARGET_FILE:diskiigs>)
set_tests_properties(diskiigs_manifest_volume_full PROPERTIES
    LABELS "diskiigs;regression"
    TIMEOUT 120)

add_test(NAME diskiigs_apm_logical_ranges
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_apm_logical_ranges.py
            --diskiigs $<TARGET_FILE:diskiigs>
)

add_test(NAME diskiigs_hfs_unsupported
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_hfs_unsupported.py
            --diskiigs $<TARGET_FILE:diskiigs>
)

# 5-and-3 encode/decode self-consistency (no real DOS 3.2 disk required).
add_test(NAME diskiigs_5and3_roundtrip
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_5and3_roundtrip.py
)

# End-to-end resource-fork deploy: reziigs compiles a resource fork, diskiigs
# deploys it onto a ProDOS volume as a storage-$5 extended file (empty data
# fork) and reads it back byte-identical. Closes the "rfork mint has no
# consumer" gap. Guarded on the reziigs target being present in this build.
if(TARGET reziigs)
    add_test(NAME diskiigs_reziigs_rfork_roundtrip
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rfork_deploy_roundtrip.py
                --reziigs $<TARGET_FILE:reziigs>
                --diskiigs $<TARGET_FILE:diskiigs>
    )
endif()

# AUDIT K-9 (2026-04): WOZ header CRC enforcement regression
add_test(
    NAME diskiigs_woz_crc_check
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DDISKIIGS=$<TARGET_FILE:diskiigs>
            -DFIXTURE_WOZ=${CMAKE_SOURCE_DIR}/misc/Genetic Drift.woz
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_woz_crc_check.cmake
)

# R7 (Goal-1 hardening): a crafted WOZ2 with an attacker-controlled
# bit_count=0xFFFFFFFF must not drive a ~512MB malloc / heap OOB read.  The
# clamp at both extract/scan sites is exercised end-to-end here.
add_test(
    NAME diskiigs_woz2_bitcount_clamp
    COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
            -DDISKIIGS=$<TARGET_FILE:diskiigs>
            -DPYTHON=${Python3_EXECUTABLE}
            -DGEN=${CMAKE_CURRENT_SOURCE_DIR}/tests/make_woz2_bitcount_attack.py
            -DWORKDIR=${CMAKE_CURRENT_BINARY_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_woz2_bitcount_clamp.cmake
)

# AUDIT (HIGH): short-track wrap-around OOB read. The DOS 3.3/3.2 nibble
# decode/analyze/scan helpers copied an unconditional 512-byte wrap slice past
# the source `nib` buffer (guarded only by nib_size>=256 / >=64) -> heap OOB
# read on short WOZ2 tracks. This unit test drives the file-local helpers with a
# short `nib` flush against a no-access guard page: the pre-fix 512-byte read
# faults; the clamped wrap stays in bounds. Includes main.c directly (entry
# point renamed) to reach the static helpers.
add_executable(diskiigs_wrap_oob_test
    tests/test_wrap_oob_shorttrack.c
    src/diskiigs_util.c
    src/manifest_volume.c   # main.c, included by the test, calls it (GSOS61-51)
)
target_include_directories(diskiigs_wrap_oob_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/libs/libdisk/include
)
target_link_libraries(diskiigs_wrap_oob_test PRIVATE libdisk)
if(MSVC)
    target_compile_definitions(diskiigs_wrap_oob_test PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME diskiigs_wrap_oob_shorttrack
    COMMAND diskiigs_wrap_oob_test
)

# AUDIT (LOW): 2IMG header block-count overflow. A crafted `blocks` field with
# blocks*512 >= 2^32 wrapped in 32-bit arithmetic, yielding a bogus small/zero
# data_size that could slip past the data_offset+data_size bound check. This
# unit test drives the file-local img2_parse_header (via #include of main.c with
# the entry point renamed) and asserts the overflow is rejected while an
# in-range derivation stays exact.
add_executable(diskiigs_img2_overflow_test
    tests/test_img2_blocks_overflow.c
    src/diskiigs_util.c
    src/manifest_volume.c   # main.c, included by the test, calls it (GSOS61-51)
)
target_include_directories(diskiigs_img2_overflow_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/libs/libdisk/include
)
target_link_libraries(diskiigs_img2_overflow_test PRIVATE libdisk)
if(MSVC)
    target_compile_definitions(diskiigs_img2_overflow_test PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME diskiigs_img2_blocks_overflow
    COMMAND diskiigs_img2_overflow_test
)

install(TARGETS diskiigs
    RUNTIME DESTINATION bin
)

# Opus 5.6 audit (v3.0.1): multi-partition images, .2img, DOS conversion,
# make errors, size suffixes and locked files.
add_test(NAME diskiigs_opus_audit
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_opus_disk.py
            --diskiigs $<TARGET_FILE:diskiigs>)
set_tests_properties(diskiigs_opus_audit PROPERTIES
    LABELS "diskiigs;libdisk;regression" TIMEOUT 300)
