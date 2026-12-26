cmake_minimum_required(VERSION 3.10)

project(linkiigs
    # Ledger INT-03/DOC-03: the canonical version is ROSETTA_VERSION_STRING in
    # platform/include/rosetta_version.h (3.0.0).  This was the fourth place
    # linkiigs declared a version, and the only one nothing derived from.
    VERSION 3.0.1
    DESCRIPTION "65816 Linker for Apple IIgs"
    LANGUAGES C
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Platform detection
if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    add_compile_definitions(_CRT_NONSTDC_NO_DEPRECATE)
    add_compile_options(/utf-8 /W4)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -pedantic)
endif()

# =============================================================================
# Linker Library (shared between executable and tests)
# =============================================================================

set(LINKIIGS_LIB_SOURCES
    src/linker.c            # Main linking logic
)

# Add getopt implementation for MSVC
if(MSVC)
    list(APPEND LINKIIGS_LIB_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/../../platform/src/getopt.c)
endif()

add_library(linkiigs_lib STATIC ${LINKIIGS_LIB_SOURCES})

target_include_directories(linkiigs_lib
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/liblink/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/lib65816/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../../platform/include
)

# Link against CMake targets (defined by parent project's add_subdirectory)
# for proper LTCG propagation — find_library resolves stale standalone build paths.
target_link_libraries(linkiigs_lib PUBLIC liblink lib65816)

# =============================================================================
# Build Linker Executable
# =============================================================================

add_executable(linkiigs src/main.c)

target_include_directories(linkiigs
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/liblink/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/lib65816/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../../platform/include
)

target_link_libraries(linkiigs PRIVATE linkiigs_lib)

# =============================================================================
# Installation
# =============================================================================

install(TARGETS linkiigs
    RUNTIME DESTINATION bin
)

# =============================================================================
# Tests
# =============================================================================

option(LINKIIGS_BUILD_TESTS "Build linkiigs tests" ON)

if(LINKIIGS_BUILD_TESTS)
    add_executable(test_linker tests/test_linker.c)
    target_link_libraries(test_linker PRIVATE linkiigs_lib)
    if(WIN32)
        target_compile_definitions(test_linker PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    add_test(NAME test_linker COMMAND test_linker)

    add_test(
        NAME linkiigs_reject_tagged_ext32_for_65816
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DLINKIIGS=$<TARGET_FILE:linkiigs>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/requires_ext32_tag.s
                -DOBJECT=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_reject_tagged_ext32_for_65816.omf
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_reject_tagged_ext32_for_65816.out
                -DTARGET_CPU=65816
                -DREGEX=requires ext32
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_link_expected_fail.cmake
    )

    # L-3 regression: tool-write failure must exit non-zero + leave no file
    add_test(
        NAME linkiigs_tool_write_fail
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DLINKIIGS=$<TARGET_FILE:linkiigs>
                -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/tool_write_fail_empty.s
                -DOBJECT=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_tool_write_fail.omf
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_tool_write_fail.tol
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_link_tool_write_fail.cmake
    )

    add_test(
        NAME linkiigs_debug_info_sidecar
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DLINKIIGS=$<TARGET_FILE:linkiigs>
                -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/integration/debug_sidecar_basic.s
                -DOBJECT=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_debug_info_sidecar.omf
                -DOBJECT_DEBUG=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_debug_info_sidecar.dbg
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_debug_info_sidecar.bin
                -DFINAL_DEBUG=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_debug_info_sidecar.final.dbg
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_link_debug_info.cmake
    )

    add_test(
        NAME linkiigs_debug_self_overwrite
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DLINKIIGS=$<TARGET_FILE:linkiigs>
                -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/integration/debug_sidecar_basic.s
                -DWORKDIR=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_debug_self_overwrite
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_link_debug_self_overwrite.cmake
    )

    add_test(
        NAME linkiigs_debug_info_override
        COMMAND ${ROSETTA_TEST_WRAP} ${CMAKE_COMMAND}
                -DASMIIGS=$<TARGET_FILE:asmiigs>
                -DLINKIIGS=$<TARGET_FILE:linkiigs>
                -DSOURCE=${CMAKE_SOURCE_DIR}/apps/asmiigs/tests/integration/debug_sidecar_basic.s
                -DOBJECT=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_debug_info_override.omf
                -DOBJECT_DEBUG=${CMAKE_CURRENT_BINARY_DIR}/custom-input-debug.dbg
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_debug_info_override.bin
                -DFINAL_DEBUG=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_debug_info_override.final.dbg
                -DDEBUG_INPUT_MAP=${CMAKE_CURRENT_BINARY_DIR}/linkiigs_debug_info_override.omf=${CMAKE_CURRENT_BINARY_DIR}/custom-input-debug.dbg
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_link_debug_info.cmake
    )

    # Ledger LOOPA-02: ExpressLoad / --format tool output kept the
    # pre-ExpressLoad segment numbers in every cINTERSEG/INTERSEG and
    # ~JumpTable entry, so each reference named the segment before its target
    # (GS/OS BRKed), while --verify and linkiigs_expressload both passed.
    # sim_runner is defined by the top-level CMakeLists under
    # LIB65816_BUILD_TESTS AND TARGET asmiigs; the generator expression
    # resolves it at generate time.
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND AND LIB65816_BUILD_TESTS AND TARGET asmiigs)
        add_test(NAME linkiigs_expressload_interseg
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_expressload_interseg.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --sim $<TARGET_FILE:sim_runner>)
        set_tests_properties(linkiigs_expressload_interseg PROPERTIES
            LABELS "linkiigs;liblink;expressload;regression"
            TIMEOUT 180)
    endif()

    # Orchard 6.1 plan defect O: MPW LinkIIGS `-t $BD`, `-t TOL` and `-at $DB03`
    # (Apple's own make scripts) were rejected.
    if(Python3_Interpreter_FOUND AND TARGET asmiigs)
        add_test(NAME linkiigs_mpw_filetype
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mpw_filetype.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_mpw_filetype PROPERTIES
            LABELS "linkiigs;cli;orca-compat;regression"
            TIMEOUT 120)
        # Ledger LNK-21: MPW LinkIIGS -x is the no-ExpressLoad switch.
        add_test(NAME linkiigs_mpw_no_expressload
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mpw_no_expressload.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_mpw_no_expressload PROPERTIES
            LABELS "linkiigs;cli;orca-compat;regression"
            TIMEOUT 120)
        # Ledger LNK-23: a segment name is a label; a private one stays in its file.
        add_test(NAME linkiigs_segment_name_label
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_segment_name_label.py
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --makebiniigs ${CMAKE_SOURCE_DIR}/scripts/makebiniigs.py)
        set_tests_properties(linkiigs_segment_name_label PROPERTIES
            LABELS "linkiigs;orca-compat;regression"
            TIMEOUT 180)
        # Ledger LNK-27: an empty segment does not decide where a fixed image starts.
        add_test(NAME linkiigs_empty_segment_fixed_image
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_empty_segment_fixed_image.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --makebiniigs ${CMAKE_SOURCE_DIR}/scripts/makebiniigs.py)
        set_tests_properties(linkiigs_empty_segment_fixed_image PROPERTIES
            LABELS "linkiigs;orca-compat;regression"
            TIMEOUT 300)

        # Ledger LNK-38: a single INTERSEG site in a load file linked at 0 holds zero.
        add_test(NAME linkiigs_interseg_field_zero
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_interseg_field_zero.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_interseg_field_zero PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)

        # Ledger LNK-37: objects named before the first -lseg form a load segment `main`.
        add_test(NAME linkiigs_pre_lseg_main
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_pre_lseg_main.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_pre_lseg_main PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)

        # Ledger LNK-36: a load file's SUPER record packs even a single site.
        add_test(NAME linkiigs_super_single_site
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_super_single_site.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_super_single_site PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)

        # Ledger LNK-43: a load file's SUPER body is not capped at 4,096 bytes.
        add_test(NAME linkiigs_super_body_size
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_super_body_size.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_super_body_size PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 300)

        # Ledger LNK-44: a selected segment's definition wins over a name harvested from an unselected one.
        add_test(NAME linkiigs_selector_harvest_precedence
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_selector_harvest_precedence.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_selector_harvest_precedence PROPERTIES
            LABELS "linkiigs;mpw;regression")

        # Ledger LNK-45: an INTERSEG into a segment an obj(SEG) selector dropped binds by name.
        add_test(NAME linkiigs_selector_interseg_by_name
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_selector_interseg_by_name.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_selector_interseg_by_name PROPERTIES
            LABELS "linkiigs;mpw;regression")

        # Ledger LNK-35: ~JumpTable holds only calls from other load segments, before the dynamic ones.
        add_test(NAME linkiigs_jumptable_layout
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_jumptable_layout.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_jumptable_layout PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)

        # Ledger LNK-47: ~JumpTable entries are numbered in the order of their references.
        add_test(NAME linkiigs_jumptable_ref_order
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_jumptable_ref_order.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_jumptable_ref_order PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)

        # Ledger LNK-46: no relocation for a 16-bit offset into a bank-relative segment.
        add_test(NAME linkiigs_bankrel_no_reloc16
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_bankrel_no_reloc16.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_bankrel_no_reloc16 PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)

        # Ledger LNK-38: with no -lseg, one load segment per LOADNAME (statics, ~JumpTable, dynamics).
        add_test(NAME linkiigs_loadname_groups
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_loadname_groups.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_loadname_groups PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)

        # Ledger LNK-40: a library segment pulled alone brings the library segments its INTERSEGs name.
        add_test(NAME linkiigs_library_interseg_closure
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_library_interseg_closure.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(linkiigs_library_interseg_closure PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)

        # Ledger LNK-41: MPW library pull order (512-bucket hash; Apple Installer main).
        add_test(NAME linkiigs_mpw_library_order
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mpw_library_order.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --mpwmake ${CMAKE_SOURCE_DIR}/scripts/mpwmake.py)
        set_tests_properties(linkiigs_mpw_library_order PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)

        # Ledger LNK-42: a DP/stack load segment has BANKSIZE 0 (header and ~ExpressLoad copy; Apple INSTALLER).
        add_test(NAME linkiigs_dpstack_banksize
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dpstack_banksize.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_dpstack_banksize PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)

        # Ledger LNK-34: single relocation records in ascending site order (both writers).
        add_test(NAME linkiigs_reloc_record_order
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_reloc_record_order.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_reloc_record_order PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)

        # Ledger LNK-33: a shifted RELOC site holds the unshifted value (both writers).
        add_test(NAME linkiigs_reloc_field_unshifted
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_reloc_field_unshifted.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_reloc_field_unshifted PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 120)

        # Ledger LNK-32: DC.L sites pack as SUPER RELOC3, #^label as SUPER INTERSEG25+n.
        add_test(NAME linkiigs_super_bank_reloc3
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_super_bank_reloc3.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_super_bank_reloc3 PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 600)

        # Ledger LNK-31: an ExpressLoad file's LOADNAME fields are zero.
        add_test(NAME linkiigs_express_loadname
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_express_loadname.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_express_loadname PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 300)

        # Ledger LNK-30: the output load segment is named by the input's LOADNAME.
        add_test(NAME linkiigs_loadname_segname
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_loadname_segname.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_loadname_segname PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 300)

        # Ledger LNK-29: a load file is laid out as MPW LinkIIGS writes it.
        add_test(NAME linkiigs_mpw_load_layout
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mpw_load_layout.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_mpw_load_layout PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 300)

        # Ledger LNK-28: a load segment with no KIND takes its input's attributes.
        add_test(NAME linkiigs_lseg_kind_inherit
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_lseg_kind.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_lseg_kind_inherit PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 300)

        # Ledger LNK-48: an equates-only input segment does not give the load segment its kind.
        add_test(NAME linkiigs_kind_equ_main
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_kind_equ_main.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>
                    --dumpiigs $<TARGET_FILE:dumpiigs>)
        set_tests_properties(linkiigs_kind_equ_main PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 300)

        # LNK-49: a load segment's ALIGN is the largest ALIGN of its inputs.
        add_test(NAME linkiigs_load_segment_align
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_load_segment_align.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_load_segment_align PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 300)

        # LNK-51: a library member's RELEXPR names a label private to its
        # library file (Apple's GSOString.lib, GSTRCOMPARENOCASE1).
        add_test(NAME linkiigs_lib_private_relexpr
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_lib_private_relexpr.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_lib_private_relexpr PROPERTIES
            LABELS "linkiigs;mpw;regression"
            SKIP_RETURN_CODE 77
            TIMEOUT 300)

        # LNK-52: a 2-byte cross-segment word after a $82 byte is an address,
        # not a BRL displacement (Apple's HFS.FST table).
        add_test(NAME linkiigs_word_after_82_relocates
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_word_after_82_relocates.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_word_after_82_relocates PROPERTIES
            LABELS "linkiigs;mpw;regression"
            TIMEOUT 300)
        # Ledger LNK-67: OMF expression records are always evaluated; ROSETTA_EVAL_EXPR=0
        # (placeholder zeros, even in Rosetta's own cross-segment BRL) is no longer
        # read, and --eval-expr is refused.
        add_test(NAME linkiigs_eval_expr_removed
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_eval_expr_removed.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_eval_expr_removed PROPERTIES
            LABELS "linkiigs;liblink;regression"
            TIMEOUT 300)
        # Ledger LNK-54: -org over segments that carry their own ORG is a fixed image there.
        add_test(NAME linkiigs_org_matches_source_org
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_org_matches_source_org.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_org_matches_source_org PROPERTIES
            LABELS "linkiigs;mpw;regression")
        # Ledger LNK-55: CASE ON names that differ only in case are two symbols.
        add_test(NAME linkiigs_case_on_distinct_symbols
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_case_on_distinct_symbols.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_case_on_distinct_symbols PROPERTIES
            LABELS "linkiigs;mpw;regression")
        # External audit 2026-12-17 (ledger EXT-03): an ORG or ORG + length outside
        # $000000-$FFFFFF is refused before any placement gap is allocated.
        add_test(NAME linkiigs_org_24bit_bounds
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_org_24bit.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_org_24bit_bounds PROPERTIES
            LABELS "linkiigs;regression" TIMEOUT 300)
        # Ledger LNK-56: an input's own ORG inside a -lseg is kept, the gap zero-filled.
        add_test(NAME linkiigs_lseg_org_gap
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_lseg_org_gap.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_lseg_org_gap PROPERTIES
            LABELS "linkiigs;mpw;regression")
        # Ledger LNK-57: obj(@name) selects the segment name, as obj(name) does.
        add_test(NAME linkiigs_lseg_at_selector
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_lseg_at_selector.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_lseg_at_selector PROPERTIES
            LABELS "linkiigs;mpw;regression")
        # Ledger LNK-58: a load segment without -org takes the ORG its inputs give.
        add_test(NAME linkiigs_lseg_anchor_org
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_lseg_anchor_org.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_lseg_anchor_org PROPERTIES
            LABELS "linkiigs;mpw;regression")
        # Ledger LNK-59: static load segments come before the ~JumpTable and the dynamic ones.
        add_test(NAME linkiigs_static_before_dynamic
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_static_before_dynamic.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_static_before_dynamic PROPERTIES
            LABELS "linkiigs;mpw;regression")

        # LNK-26: a GLOBAL with the private flag is known only in its own file.
        add_test(NAME linkiigs_private_global
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_private_global.py
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_private_global PROPERTIES
            LABELS "linkiigs;orca-compat;regression"
            TIMEOUT 120)

        # GSOS61-43: named/hex -lseg kinds, per-segment -org, -apw, and the
        # default output segment name.
        foreach(pair "kind;linkiigs_lseg_kind" "org;linkiigs_lseg_org"
                     "apw;linkiigs_apw" "name;linkiigs_apple_segname")
            list(GET pair 0 mode)
            list(GET pair 1 test_name)
            add_test(NAME ${test_name}
                COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mpw_link_caps.py
                        --asmiigs $<TARGET_FILE:asmiigs>
                        --linkiigs $<TARGET_FILE:linkiigs>
                        --mode ${mode})
            set_tests_properties(${test_name} PROPERTIES
                LABELS "linkiigs;cli;orca-compat;regression"
                TIMEOUT 120)
        endforeach()

        # GSOS61-44: load files (OMF and ExpressLoad) pack dense relocation
        # runs into SUPER records.  Object files stay one record per site.
        add_test(NAME linkiigs_loadfile_super
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_loadfile_super.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_loadfile_super PROPERTIES
            LABELS "linkiigs;cli;orca-compat;regression"
            TIMEOUT 180)

        # ROS-3.  GS/OS refused the hardware-proof app with $110A: linked with
        # -t $B3 it still carried GLOBAL records.  A load file may hold only the
        # loader's records; checked with a parser independent of liblink over
        # the app, the templates, every load type and the build's fixtures.
        add_test(NAME linkiigs_load_file_records
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_load_file_records.py
                    --root ${CMAKE_SOURCE_DIR}
                    --build ${CMAKE_BINARY_DIR}
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_load_file_records PROPERTIES
            LABELS "linkiigs;load-file;hardware-proof;regression"
            TIMEOUT 180)

        # LOOPA-11: the linked debug sidecar keeps segment identity; every line
        # row is checked against the linked bytes (deasmiigs --coverage-plan;
        # its target is defined after this directory, which the generator
        # expression resolves).
        add_test(NAME linkiigs_debug_segments
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_debug_segments.py
                    --asm $<TARGET_FILE:asmiigs>
                    --link $<TARGET_FILE:linkiigs>
                    --deasm $<TARGET_FILE:deasmiigs>
                    --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(linkiigs_debug_segments PROPERTIES
            LABELS "linkiigs;debug;closed-loop;regression"
            TIMEOUT 180)

        # GSOS61-49: --orgmap writes each output segment's header ORG.
        add_test(NAME linkiigs_orgmap
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_orgmap.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_orgmap PROPERTIES
            LABELS "linkiigs;cli;orca-compat;regression"
            TIMEOUT 120)
        # LNK-76: -s/--strip is advertised but never applied. Failing test;
        # linker.c is not changed (owner reserves implement vs remove).
        add_test(NAME linkiigs_strip_symbols
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_strip_symbols.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_strip_symbols PROPERTIES
            LABELS "linkiigs;cli;regression"
            TIMEOUT 120)
        # LNK-77: MPW LinkIIGS mode (--mpw) defaults ExpressLoad on; -x opts
        # out; a bare link stays relinkable OMF (decision B, 2026-12-15).
        add_test(NAME linkiigs_mpw_expressload_default
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mpw_expressload_default.py
                    --asmiigs $<TARGET_FILE:asmiigs>
                    --linkiigs $<TARGET_FILE:linkiigs>)
        set_tests_properties(linkiigs_mpw_expressload_default PROPERTIES
            LABELS "linkiigs;cli;mpw-compat;regression"
            TIMEOUT 120)
    endif()
endif()

if (LINKIIGS_BUILD_TESTS)
    find_package(Python3 COMPONENTS Interpreter)
    if (Python3_Interpreter_FOUND AND TARGET asmiigs)
        add_test(NAME linkiigs_incremental
            COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/../../scripts/test_incremental_link.py
            $<TARGET_FILE:linkiigs>
            $<TARGET_FILE:asmiigs>
        )
    endif()

endif()

