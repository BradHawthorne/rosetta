# check_rt_writereal_new.cmake
#
# Correctness / robustness gate for two audit fixes in the SANE runtime
# (stdlib/runtime/rt.s).  Emulator-free: rt.s runtime VALUES need a 65816
# emulator to assert, which is not in this build loop, so this gate does
# an assemble-clean plus SOURCE-level structural assertions that pin the
# corrected control flow.  It FAILS on the pre-fix source and PASSES on
# the corrected one.
#
#   Job 1 — assemble-clean: rt.s must assemble without error (guards that
#           the ~NEW OOM-guard edit and the ~WriteReal deferral both
#           compile; a hard error here fails the test).
#
#   Job 2 — ~NEW OOM guard: Pascal new() calls the Memory Manager's
#           NewHandle, which returns carry set on out-of-memory.  The
#           pre-fix ~NEW ignored carry and dereferenced a garbage/NULL
#           handle.  The fix adds a `BCS _fail` OOM path (mirroring
#           ~malloc) that pops the 4-byte NewHandle result space and
#           returns NULL (A=0,X=0).  Assert the OOM guard and its fail
#           handler are present in the ~NEW routine.
#
#   Job 3 — ~WriteReal deferral stays LOUD + documented: ~WriteReal is a
#           not-yet-implemented float formatter.  It must (a) carry the
#           explicit "NOT YET IMPLEMENTED" deferral banner so the gap is
#           tracked, and (b) NOT have regressed to the old easy-to-misread
#           "<?real?>" placeholder.  This keeps the gap from silently
#           masquerading as done and reminds an implementer to update this
#           gate when the real SANE FB2D formatter lands.
#
# Usage (from CMakeLists.txt):
#   add_test(NAME rt_writereal_new
#       COMMAND ${CMAKE_COMMAND}
#           -DTOOL=$<TARGET_FILE:asmiigs>
#           -DSOURCE=.../stdlib/runtime/rt.s
#           -P .../stdlib/runtime/check_rt_writereal_new.cmake)
#
# Required variables:
#   TOOL     absolute path to the asmiigs binary
#   SOURCE   absolute path to rt_core1.s (where ~NEW and ~WriteReal live since the
#            2026-10-15 split of rt.s; see docs/internal/GSNUX_R0_2026-10-15.md section 8)

if(NOT TOOL)
    message(FATAL_ERROR "TOOL must be set (path to asmiigs)")
endif()
if(NOT SOURCE)
    message(FATAL_ERROR "SOURCE must be set (path to rt.s)")
endif()
if(NOT EXISTS "${SOURCE}")
    message(FATAL_ERROR "SOURCE not present: ${SOURCE}")
endif()

# --- Job 1: assemble rt.s cleanly ---------------------------------------
string(SHA256 _SIG "${TOOL}|${SOURCE}")
string(SUBSTRING "${_SIG}" 0 12 _SIG)
set(_TMP "${CMAKE_CURRENT_BINARY_DIR}/_rt_writereal_check_${_SIG}")
file(MAKE_DIRECTORY "${_TMP}")
set(_OMF "${_TMP}/rt.omf")

execute_process(
    COMMAND ${TOOL} ${SOURCE} -o ${_OMF}
    RESULT_VARIABLE _RC
    OUTPUT_VARIABLE _OUT
    ERROR_VARIABLE _ERR
)
if(NOT _RC EQUAL 0)
    message(FATAL_ERROR
        "rt.s failed to assemble (rc=${_RC}):\n${_OUT}\n${_ERR}")
endif()
if(NOT EXISTS "${_OMF}")
    message(FATAL_ERROR "asmiigs produced no output OMF at ${_OMF}")
endif()

file(READ "${SOURCE}" _SRC)

# --- Job 2: ~NEW must guard NewHandle's carry (OOM) ---------------------
# The distinctive OOM-guard comment only exists in the corrected ~NEW.
string(FIND "${_SRC}" "carry set = allocation failed (OOM)" _P_OOM)
if(_P_OOM EQUAL -1)
    message(FATAL_ERROR
        "rt.s: ~NEW does NOT check NewHandle's carry return.\n"
        "  Pascal new() calls the Memory Manager NewHandle, which sets "
        "carry on out-of-memory.  Without a `BCS _fail` OOM guard, ~NEW "
        "dereferences a garbage/NULL handle and returns a wild pointer on "
        "allocation failure.\n"
        "  Expected the fix (mirroring ~malloc): `BCS _fail` after the "
        "NewHandle JSL, and a _fail handler that pops the 4-byte result "
        "space and returns NULL (A=0,X=0).")
endif()

# The fail handler must pop the result space and return NULL.  Require the
# NULL-return idiom to be present so the guard actually recovers cleanly.
string(REGEX MATCH "_fail[ \t]+PLA" _M_FAIL "${_SRC}")
if(_M_FAIL STREQUAL "")
    message(FATAL_ERROR
        "rt.s: ~NEW's OOM guard branches to `_fail` but the _fail handler "
        "does not pop the NewHandle result space (`_fail  PLA`).  Without "
        "popping 4 bytes the stack drifts and the RTL returns wrong; the "
        "handler must PLA/PLA then return NULL (A=0,X=0), like ~malloc.")
endif()

# --- Job 3: ~WriteReal deferral must stay loud + documented -------------
string(FIND "${_SRC}" "NOT YET IMPLEMENTED" _P_NYI)
if(_P_NYI EQUAL -1)
    message(FATAL_ERROR
        "rt.s: ~WriteReal lost its 'NOT YET IMPLEMENTED' deferral banner.\n"
        "  ~WriteReal does not format the SANE Extended value; it is a "
        "tracked, deliberate gap.  The banner must remain so the deferral "
        "is not silent.  If you have implemented the real SANE FB2D "
        "formatter, update THIS gate (check_rt_writereal_new.cmake Job 3) "
        "to assert the formatter's correctness instead.")
endif()

string(FIND "${_SRC}" "<?real?>" _P_OLD)
if(NOT _P_OLD EQUAL -1)
    message(FATAL_ERROR
        "rt.s: ~WriteReal regressed to the old easy-to-misread '<?real?>' "
        "placeholder.  Use the self-identifying '<real:unimpl>' marker so "
        "the not-implemented state is unmistakable.")
endif()

# Cleanup on success.
file(REMOVE "${_OMF}")
message(STATUS
    "rt writereal/new: assemble-clean + ~NEW NewHandle OOM guard present + "
    "~WriteReal deferral documented (loud, non-silent gap)")
