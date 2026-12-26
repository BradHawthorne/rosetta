#[==[
Compile APW Pascal interface units to .sym files.

Walks SRC_DIR for *.p, runs PCIIGS on each with -I SRC_DIR and -I SYM_DIR
so that uses-clauses find both the source .p and already-built .sym.
Three passes to let forward dependencies resolve (e.g. MiscTool uses
Types; Windows uses MiscTool).  We tolerate errors — APW's interface-
only units always report "interface procedure has no implementation",
which is expected; pciigs still writes the .sym.

Required variables:
    PCIIGS    — path to pciigs executable
    SRC_DIR   — directory containing .p source files
    SYM_DIR   — directory to write .sym output files
]==]
cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED PCIIGS OR NOT DEFINED SRC_DIR OR NOT DEFINED SYM_DIR)
    message(FATAL_ERROR "PCIIGS, SRC_DIR, SYM_DIR must be defined")
endif()

file(GLOB PASCAL_UNITS "${SRC_DIR}/*.p")
if(NOT PASCAL_UNITS)
    message(STATUS "No Pascal .p units under ${SRC_DIR}")
    return()
endif()

# Three passes to resolve forward dependencies between units
foreach(PASS RANGE 1 3)
    foreach(P ${PASCAL_UNITS})
        get_filename_component(BASE "${P}" NAME_WE)
        if(EXISTS "${SYM_DIR}/${BASE}.sym")
            continue()
        endif()
        execute_process(
            COMMAND "${PCIIGS}" -I "${SRC_DIR}" -I "${SYM_DIR}"
                    "${P}" -o "${SYM_DIR}/${BASE}.s"
            OUTPUT_QUIET
            ERROR_QUIET
            TIMEOUT 15
            RESULT_VARIABLE RC
        )
        # .sym is written alongside the -o path; .s file is an unwanted
        # side effect but harmless.  On Windows the RC may be non-zero
        # (warnings/interface-only errors) but .sym still gets written.
    endforeach()
endforeach()

# Clean up the .s noise
file(GLOB STRAY_S "${SYM_DIR}/*.s")
if(STRAY_S)
    file(REMOVE ${STRAY_S})
endif()

# Report
file(GLOB SYM_FILES "${SYM_DIR}/*.sym")
list(LENGTH SYM_FILES SYM_COUNT)
list(LENGTH PASCAL_UNITS TOTAL)
message(STATUS "pciigs sym: ${SYM_COUNT} / ${TOTAL} .sym files generated under ${SYM_DIR}")
