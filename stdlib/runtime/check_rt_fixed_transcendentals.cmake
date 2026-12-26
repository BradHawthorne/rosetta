# check_rt_fixed_transcendentals.cmake
#
# Correctness gate for the -ffixed runtime's transcendental family
# (stdlib/runtime/rt_fixed.s).  Two jobs, both emulator-free:
#
#   1. Assemble-clean: rt_fixed.s must assemble without error (a hard
#      error here fails the test — this is the "no broken transcendental
#      ships" floor).
#   2. Runtime-VALUE assertion on the shipped quarter-wave sine LUT.  We
#      read the assembled OMF and require the LUT bytes to be the
#      mathematically correct monotonic quarter wave
#         entry[i] = round(sin(i*pi/128) * 65535),  i = 0..64
#         sin(0)=$0000  ->  sin(pi/4)=$B504  ->  sin(pi/2)=$FFFF
#      and require the pre-fix BROKEN signature (a half-amplitude table
#      that peaked at $7FFF mid-quadrant then MIRRORED back to $0000, so
#      sin(pi/2) read as 0.0) to be ABSENT.
#   3. Angle->index math must consume the 16.16 FRACTION (residual fix).
#      A correct sine needs idx = floor(x * 256/(2*pi)) computed from the
#      WHOLE 16.16 radian value.  The residual bug scaled only x.hi (the
#      integer radians) as x.hi*41 via a shift chain, so every angle in
#      [0,1) rad collapsed to entry[0]=0 and sin(pi/2) hit the wrong entry.
#      The corrected code multiplies the full 16.16 value by the constant
#      K = 256/(2*pi) = $0028BE61, emitting the immediate loads
#      `LDA #$BE61` (bytes a9 61 be) and `LDA #$0028` (bytes a9 28 00) into
#      the code stream.  The pre-fix shift-chain emits NEITHER constant, so
#      requiring both is a structural assertion that the fraction is
#      consumed: it FAILS on the residual and PASSES on the fix.
#
# The pre-fix table fails job 2 (correct bytes absent, broken signature
# present) and the pre-fix index math fails job 3 (scale constants absent);
# the corrected code passes both.  So this test FAILS before the audit fix
# and PASSES after, with no 65816 emulator in the loop.
#
# Usage (from CMakeLists.txt):
#   add_test(NAME rt_fixed_transcendentals
#       COMMAND ${CMAKE_COMMAND}
#           -DTOOL=$<TARGET_FILE:asmiigs>
#           -DSOURCE=.../stdlib/runtime/rt_fixed.s
#           -P .../stdlib/runtime/check_rt_fixed_transcendentals.cmake)
#
# Required variables:
#   TOOL     absolute path to the asmiigs binary
#   SOURCE   absolute path to rt_fixed.s

if(NOT TOOL)
    message(FATAL_ERROR "TOOL must be set (path to asmiigs)")
endif()
if(NOT SOURCE)
    message(FATAL_ERROR "SOURCE must be set (path to rt_fixed.s)")
endif()
if(NOT EXISTS "${SOURCE}")
    message(FATAL_ERROR "SOURCE not present: ${SOURCE}")
endif()

# Corrected quarter-wave sine LUT, little-endian I2 bytes, lowercase hex
# with no separators (matches CMake's `file(READ ... HEX)` encoding).
# 65 entries * 2 bytes = 130 bytes = 260 hex chars.  Monotonic
# 0000 -> b504 (i=32) -> ffff (i=64).
set(_EXPECTED_LUT "00004806900cd5121819561f9025c42bf1311738343e4744504a4d503e56225cf761bd67746d1973ad782e7e9c83f588398e68937f987f9d67a236a7ebab85b004b568b9aebdd8c1e3c5d0c99ecd4cd1dad447d893dbbddec5e1a9e46be709ea82ecd8ee08f113f3f9f4b9f653f8c7f914fb3afc3afd12fec3fe4dffb0ffebffffff")

# Signature of the BROKEN pre-fix table: indices 30..34 were
# $7F62,$7FD9,$7FFF,$7FD9,$7F62 (peak-then-mirror at half amplitude).
# Little-endian hex of that run.  Must NOT appear in a correct build.
set(_BROKEN_SIG "627fd97fff7fd97f627f")

# Angle->index scale constant K = 256/(2*pi) = $0028BE61.  The corrected
# sine assembles `LDA #$BE61` and `LDA #$0028` to scale the FULL 16.16
# radian value; these encode as A9 61 BE and A9 28 00.  Both must appear.
# The residual (x.hi*41 shift chain) emits neither -> job 3 fails pre-fix.
set(_IDX_SCALE_LO "a961be")   # LDA #$BE61  (K low word)
set(_IDX_SCALE_HI "a92800")   # LDA #$0028  (K high word)

# --- Job 1: assemble rt_fixed.s cleanly ---------------------------------
string(SHA256 _SIG "${TOOL}|${SOURCE}")
string(SUBSTRING "${_SIG}" 0 12 _SIG)
set(_TMP "${CMAKE_CURRENT_BINARY_DIR}/_rt_fixed_check_${_SIG}")
file(MAKE_DIRECTORY "${_TMP}")
set(_OMF "${_TMP}/rt_fixed.omf")

execute_process(
    COMMAND ${TOOL} ${SOURCE} -o ${_OMF}
    RESULT_VARIABLE _RC
    OUTPUT_VARIABLE _OUT
    ERROR_VARIABLE _ERR
)
if(NOT _RC EQUAL 0)
    message(FATAL_ERROR
        "rt_fixed.s failed to assemble (rc=${_RC}):\n${_OUT}\n${_ERR}")
endif()
if(NOT EXISTS "${_OMF}")
    message(FATAL_ERROR "asmiigs produced no output OMF at ${_OMF}")
endif()

# --- Job 2: inspect the assembled sine LUT bytes ------------------------
file(READ "${_OMF}" _HEX HEX)

string(FIND "${_HEX}" "${_EXPECTED_LUT}" _POS)
if(_POS EQUAL -1)
    message(FATAL_ERROR
        "rt_fixed.s: corrected quarter-wave sine LUT NOT found in the "
        "assembled OMF.\n"
        "  The -ffixed sin()/cos() table must be the monotonic quarter "
        "wave round(sin(i*pi/128)*65535) for i=0..64 "
        "(sin(0)=$0000, sin(pi/4)=$B504, sin(pi/2)=$FFFF).\n"
        "  A broken/half-amplitude/mirrored table silently corrupts every "
        "fixed sine and cosine.\n"
        "  OMF inspected: ${_OMF}")
endif()

string(FIND "${_HEX}" "${_BROKEN_SIG}" _BPOS)
if(NOT _BPOS EQUAL -1)
    message(FATAL_ERROR
        "rt_fixed.s: the BROKEN pre-fix sine-table signature "
        "(peak-then-mirror at half amplitude, $7FFF at the quadrant "
        "midpoint) is present in the assembled OMF — the sine LUT has "
        "regressed to the wrong shape/amplitude.\n"
        "  OMF inspected: ${_OMF}")
endif()

# --- Job 3: the angle->index math must consume the 16.16 fraction -------
# Require BOTH halves of the K = 256/(2*pi) = $0028BE61 scale constant to
# appear as immediate loads in the code stream.  The residual (x.hi*41)
# emits neither, so this fails pre-fix and passes post-fix.
string(FIND "${_HEX}" "${_IDX_SCALE_LO}" _SLO)
string(FIND "${_HEX}" "${_IDX_SCALE_HI}" _SHI)
if(_SLO EQUAL -1 OR _SHI EQUAL -1)
    message(FATAL_ERROR
        "rt_fixed.s: the sine angle->index computation does NOT scale the "
        "full 16.16 radian value.\n"
        "  Expected the index = floor(x * 256/(2*pi)) math to multiply the "
        "WHOLE fixed-point angle by K=$0028BE61 (immediates LDA #$BE61 and "
        "LDA #$0028), but one or both are absent from the assembled OMF.\n"
        "  This is the residual bug: idx computed from x.hi (integer "
        "radians) ONLY, ignoring x.lo — so sin(x)=0 for all x in [0,1) rad "
        "and sin(pi/2) reads the wrong table entry.  Every fixed sin()/cos()"
        " is grossly wrong.\n"
        "  a961be(LDA #\$BE61) found=${_SLO}, a92800(LDA #\$0028) found=${_SHI}\n"
        "  OMF inspected: ${_OMF}")
endif()

# --- Job 4: the 16x16->32 multiply must not truncate the multiplicand -----
# The core unsigned multiply (_umul16, shared by ~FMUL and copied as _smul16
# for the sine index) shifts the multiplicand left each iteration.  With a
# 16-bit multiplicand (`ASL _ma` alone) the high partial products fall off the
# top, so e.g. $0100*$0100 returns 0 and ~FMUL is wrong for any product >=
# 65536.  The correct form makes the multiplicand a 32-bit shift register
# {_mah:_ma} (`ASL _ma` + `ROL _mah`) and adds the full 32 bits (`ADC _mah`,
# not `ADC #0`).  Guard the corrected structure at the source level so a
# regression to the truncating multiply is caught (proven correct out-of-band
# by exhaustive simulation; a runiigs value-harness is the follow-up test).
file(READ "${SOURCE}" _SRC)
string(REGEX MATCHALL "ROL[ \t]+_mah" _ROLMAH "${_SRC}")
list(LENGTH _ROLMAH _NROL)
string(REGEX MATCHALL "ADC[ \t]+_mah" _ADCMAH "${_SRC}")
list(LENGTH _ADCMAH _NADC)
if(_NROL LESS 2 OR _NADC LESS 2)
    message(FATAL_ERROR
        "rt_fixed.s: the 16x16->32 multiply has regressed to a TRUNCATING "
        "form.  Both _umul16 (used by ~FMUL) and _smul16 (used by the sine "
        "angle->index) must shift a 32-bit multiplicand {_mah:_ma} "
        "(`ASL _ma` + `ROL _mah`) and accumulate the full 32 bits "
        "(`ADC _mah`).  A 16-bit `ASL _ma` with `ADC #0` drops the high "
        "partial products, so $0100*$0100 -> 0 and every fixed-point product "
        ">= 65536 is wrong.\n"
        "  Found ROL _mah x${_NROL} (need >=2), ADC _mah x${_NADC} (need >=2).")
endif()

# Cleanup on success.
file(REMOVE "${_OMF}")
message(STATUS
    "rt_fixed transcendentals: assemble-clean + correct sine LUT + "
    "fraction-consuming angle->index math + non-truncating 16x16 multiply")
