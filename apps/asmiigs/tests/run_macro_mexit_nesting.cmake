#[==[
Macro MEXIT nesting-depth balance gate (macro_mexit_nesting).

Regression test for the audit fix: MEXIT (and the runaway-iteration guards) return
early from macro_get_expansion_line() and MUST decrement the shared macro nesting
depth, exactly like the normal end-of-expansion return.  macro_expand() increments
mt->nesting_level on entry and refuses any further macro once it reaches
MAX_MACRO_NESTING (64); the drain loop relies on each expansion returning the
counter to balance.  Before the fix every MEXIT leaked +1, so after 64 MEXIT-macro
invocations the counter is pinned at 64 and the NEXT macro invocation is silently
refused (macro_expand returns -1, which the caller ignores) — the macro emits
nothing.

Fixture: `mx` is a MEXIT-only macro (emits nothing) invoked 64 times, then a normal
`emit1` macro that emits a distinctive 4-byte sentinel ($DEADBEEF -> little-endian
EF BE AD DE).  With the leak, `emit1` is the 65th macro invocation and is refused,
so the sentinel bytes never reach the object.  With the fix the counter returns to
0 after each `mx`, so `emit1` expands and the sentinel is emitted.

Assertion: the assembled object contains the little-endian sentinel `efbeadde`.
This FAILS before the fix (bytes absent) and PASSES after (bytes present).

Registered under the name `macro_mexit_nesting`, OUTSIDE the
asmiigs|liblink|linkiigs golden-count regex group.
]==]
cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED ASMIIGS)
    message(FATAL_ERROR "ASMIIGS must be defined")
endif()
if(NOT EXISTS "${ASMIIGS}")
    message(FATAL_ERROR "asmiigs binary not found: ${ASMIIGS}")
endif()

set(WORK "${CMAKE_CURRENT_BINARY_DIR}/_macro_mexit_nesting")
file(MAKE_DIRECTORY "${WORK}")

set(FAILS 0)
macro(fail msg)
    message(WARNING "${msg}")
    math(EXPR FAILS "${FAILS}+1")
endmacro()

# Exactly MAX_MACRO_NESTING (64) MEXIT-macro invocations bring the leaked counter
# to the refusal threshold; the following emit1 is then the 65th macro and is
# refused in the buggy build.  Staying at exactly 64 keeps the counter monotonic
# (no oscillation), so the outcome is deterministic across both assembler passes.
set(MX_LINES "")
foreach(i RANGE 1 64)
    set(MX_LINES "${MX_LINES}         mx\n")
endforeach()

set(SRC "${WORK}/mexit_nesting.s")
file(WRITE "${SRC}"
"         MACRO\n"
"         mx\n"
"         mexit\n"
"         MEND\n"
"         MACRO\n"
"         emit1\n"
"         dc    i4'$DEADBEEF'\n"
"         MEND\n"
"MTEST    start\n"
"${MX_LINES}"
"         emit1\n"
"         end\n")

set(OBJ "${WORK}/mexit_nesting.omf")
execute_process(COMMAND "${ASMIIGS}" "${SRC}" -o "${OBJ}"
                RESULT_VARIABLE RC OUTPUT_QUIET ERROR_QUIET)
if(NOT RC EQUAL 0 OR NOT EXISTS "${OBJ}")
    fail("[assemble] MEXIT nesting fixture failed to assemble (rc=${RC})")
else()
    file(READ "${OBJ}" OBJ_HEX HEX)
    if(OBJ_HEX MATCHES "efbeadde")
        message(STATUS "[emit] macro after 64 MEXITs still expands (sentinel present) -> nesting balanced")
    else()
        fail("[emit] the post-MEXIT macro was refused (sentinel EF BE AD DE absent) -> nesting leaked")
    endif()
endif()

if(FAILS GREATER 0)
    message(FATAL_ERROR "macro_mexit_nesting: ${FAILS} assertion(s) FAILED")
endif()
message(STATUS "macro_mexit_nesting: MEXIT keeps the macro nesting depth balanced")
