# Ledger BLD-01.  `cmake --install` used to abort after four tools: two
# `install(DIRECTORY)` rules at the ROOT still named the v2 layout
# (`lib65816/include/` instead of `libs/lib65816/include/`), and root rules run
# before every subdirectory's `cmake_install.cmake` -- so one missing directory
# made every per-app and per-lib rule unreachable.  It failed with
#     file INSTALL cannot find ".../rosetta_v3/lib65816/include": File exists.
# after installing asmiigs, linkiigs, deasmiigs and reziigs.
#
# This installs into a fresh prefix and asserts what a usable prefix contains.
# An install is not covered by any other test in the suite: nothing else runs it.
if(NOT DEFINED BUILD_DIR OR NOT DEFINED PREFIX)
    message(FATAL_ERROR "BUILD_DIR and PREFIX must be set")
endif()
if(NOT DEFINED CONFIG OR CONFIG STREQUAL "")
    set(CONFIG Release)
endif()

file(REMOVE_RECURSE "${PREFIX}")

execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${BUILD_DIR}" --config "${CONFIG}"
            --prefix "${PREFIX}"
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "cmake --install failed (rc=${rc}):\n${out}${err}")
endif()

# Every C tool.  romiigs is Python and has no install target, which is why it is
# not in this list -- state that rather than leave a silent gap.
set(EXPECTED asmiigs linkiigs deasmiigs reziigs cciigs pciigs diskiigs
             dumpiigs fesextract lspiigs runiigs rosetta)
set(MISSING "")
foreach(t ${EXPECTED})
    if(NOT EXISTS "${PREFIX}/bin/${t}" AND NOT EXISTS "${PREFIX}/bin/${t}.exe")
        list(APPEND MISSING ${t})
    endif()
endforeach()
if(MISSING)
    message(FATAL_ERROR "install prefix is missing tool(s): ${MISSING}")
endif()

foreach(d include/lib65816 include/liblink include/libcg include/libdisk
          share/rosetta/templates share/rosetta/stdlib)
    if(NOT IS_DIRECTORY "${PREFIX}/${d}")
        message(FATAL_ERROR "install prefix is missing ${d}")
    endif()
endforeach()

message(STATUS "PASS: install prefix has all 12 C tools, four public headers, "
               "templates/ and stdlib/")
