cmake_minimum_required(VERSION 3.10)

project(fesextract
    VERSION 1.0.0
    DESCRIPTION "Front-End-Surface Extractor — GS/OS toolbox dispatch -> front-end contract"
    LANGUAGES C
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    add_compile_definitions(_CRT_NONSTDC_NO_DEPRECATE)
    add_compile_options(/utf-8 /W4)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -pedantic)
endif()

# Standalone text parser — no liblink/lib65816 dependency.
add_executable(fesextract src/fesextract.c)

install(TARGETS fesextract RUNTIME DESTINATION bin)

# =============================================================================
# Tests
# =============================================================================
# The committed gate is the self-contained --selftest (no source tree / fixtures
# required): it exercises the bare-CR normaliser, the three count-cell dialects
# (DC.L-PROC, DC.W-FPT with pad word, DC.L-FPT), conditional-assembly branch
# selection, the sentinel set (oEndCall0/NotImp/Reserved/nil/0), the -1-optional
# classifier, AND the contract-diff linter (identical=>pass, additive=>pass,
# renamed/impl-changed frozen call=>fail) on embedded tables.
# Extraction over the real (reference-gated, non-redistributable) GS/OS source tree is
# a manual/local invocation:
#   fesextract --manifest manifests/gsos-601.manifest --src-root <gsos-src> --check
option(FESEXTRACT_BUILD_TESTS "Build fesextract tests" ON)
if(FESEXTRACT_BUILD_TESTS)
    add_test(NAME fes_selftest COMMAND fesextract --selftest)
endif()
