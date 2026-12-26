cmake_minimum_required(VERSION 3.10)

project(libdisk
    VERSION 1.0.0
    DESCRIPTION "ProDOS Disk Image Library"
    LANGUAGES C
)

add_library(libdisk STATIC
    src/disk.c
)

target_include_directories(libdisk
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

install(TARGETS libdisk
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
)

# Ledger BLD-01: the archive was installed without its public header, so a
# consumer got a library it could not include.
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/
    DESTINATION include/libdisk
)

# tests/test_sparse_forks.c is linked into the same registered test: sparse
# ProDOS index pointers (a hole is a ZERO pointer, never block 0) compared
# against an independent walker, plus zero key pointers that must be refused.
# tests/test_dir_extend.c: the volume directory is fixed-size and a full root
# is refused (ProDOS error $49); subdirectories still grow.
add_executable(test_libdisk
    tests/test_libdisk.c
    tests/test_sparse_forks.c
    tests/test_dir_extend.c
)
target_link_libraries(test_libdisk PRIVATE libdisk)
add_test(NAME test_libdisk COMMAND test_libdisk)

# R8 regression: ProDOS sapling EOF OOB read (crafted >128 KB sapling).
add_executable(test_libdisk_sapling_oob
    tests/test_sapling_oob.c
)
target_link_libraries(test_libdisk_sapling_oob PRIVATE libdisk)
add_test(NAME test_libdisk_sapling_oob COMMAND test_libdisk_sapling_oob)

# Volume-header creation date/time packing: block-2 +22..+25 must carry the
# real ProDOS date/time bits (was zeros), packed DETERMINISTICALLY from
# SOURCE_DATE_EPOCH so the mint stays reproducible (disk-image golden safe).
add_executable(test_libdisk_voldate
    tests/test_voldate.c
)
target_link_libraries(test_libdisk_voldate PRIVATE libdisk)
add_test(NAME test_libdisk_voldate COMMAND test_libdisk_voldate)

# Subdirectory-header parent linkage: create_directory must stamp the minted
# subdir header's +39..40 parent_pointer, +41 parent_entry_number, +42
# parent_entry_length (was left zero -> spec-non-conformant ProDOS).
add_executable(test_libdisk_subdir_parent
    tests/test_subdir_parent.c
)
target_link_libraries(test_libdisk_subdir_parent PRIVATE libdisk)
add_test(NAME test_libdisk_subdir_parent COMMAND test_libdisk_subdir_parent)

# Directory-entry correctness + path-resolution robustness:
#  (A) a minted subdirectory's dir-entry EOF must be 0x200 (was 0);
#  (B) resolve_directory must REJECT an over-long (>15 char) path component
#      instead of silently truncating it into an aliased directory.
add_executable(test_libdisk_dir_robustness
    tests/test_dir_robustness.c
)
target_link_libraries(test_libdisk_dir_robustness PRIVATE libdisk)
add_test(NAME test_libdisk_dir_robustness COMMAND test_libdisk_dir_robustness)

# Single-fork size limit: libdisk_add_file must reject size > 0xFFFFFF (the
# 3-byte ProDOS EOF max) instead of silently truncating the EOF and losing data.
add_executable(test_libdisk_add_file_size
    tests/test_add_file_size.c
)
target_link_libraries(test_libdisk_add_file_size PRIVATE libdisk)
add_test(NAME test_libdisk_add_file_size COMMAND test_libdisk_add_file_size)

# Directory-chain cycle guard: a corrupt/cyclic next-block chain must not hang
# libdisk_list. The TIMEOUT turns a pre-fix infinite loop into a test failure.
add_executable(test_libdisk_dir_cycle
    tests/test_dir_cycle.c
)
target_link_libraries(test_libdisk_dir_cycle PRIVATE libdisk)
add_test(NAME test_libdisk_dir_cycle COMMAND test_libdisk_dir_cycle)
set_tests_properties(test_libdisk_dir_cycle PROPERTIES TIMEOUT 30)

# Ledger DSK-06 / DSK-07.  normalize_name() only upcased and truncated, so a
# ProDOS entry could be named `../../ETC/PASSW`; and the 2IMG LOCKED flag (bit
# 31) was read, stored, written back and never consulted.  Each rejection is
# asserted next to an acceptance.
add_executable(test_libdisk_name_and_lock
    tests/test_name_and_lock.c
)
target_link_libraries(test_libdisk_name_and_lock PRIVATE libdisk)
add_test(NAME test_libdisk_name_and_lock COMMAND test_libdisk_name_and_lock)
set_tests_properties(test_libdisk_name_and_lock PROPERTIES TIMEOUT 30)

add_executable(test_libdisk_container_integrity tests/test_container_integrity.c)
target_link_libraries(test_libdisk_container_integrity PRIVATE libdisk)
add_test(NAME test_libdisk_container_integrity COMMAND test_libdisk_container_integrity)
