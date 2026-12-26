# =============================================================================
# romiigs — Apple IIgs ROM Explorer (Python / PySide6)
# =============================================================================
# Unlike its C siblings, romiigs has no compiled target. It is wired into the
# Rosetta build solely so its pytest suite runs under ctest like everything
# else. Two gates: a fast CORE suite (default) and a slow GUI suite (opt-in).
#
# The tests need the Python deps installed:   pip install -e apps/romiigs[all]
# (or [dev] to skip the optional AI deps). When they are NOT importable
# the tests are skipped at configure time so a C-only checkout still configures.

find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(_romiigs_pypath "PYTHONPATH=${CMAKE_CURRENT_SOURCE_DIR}/src")

# Collection imports Qt and the TOML writer even with GUI tests deselected;
# pytest alone is not enough to register a runnable suite.
execute_process(
    COMMAND ${CMAKE_COMMAND} -E env "${_romiigs_pypath}"
            ${Python3_EXECUTABLE} -c "import romiigs, pytest, pytestqt, tomli_w; from PySide6 import QtCore, QtWidgets"
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    RESULT_VARIABLE _romiigs_import_rc
    OUTPUT_QUIET ERROR_QUIET)

if(_romiigs_import_rc EQUAL 0)
    set(_romiigs_env "QT_QPA_PLATFORM=offscreen" "${_romiigs_pypath}")

    # Fast CORE suite — the default gate (~816 tests, ~4s). No GUI window
    # instantiation, no live Ollama. `--import-mode=importlib` avoids the
    # duplicate-module collection flake.
    add_test(NAME romiigs_core
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -m pytest -q
                -m "not gui and not ollama" --import-mode=importlib
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(romiigs_core PROPERTIES
        LABELS "romiigs;python" TIMEOUT 600 ENVIRONMENT "${_romiigs_env}")

    # Full GUI suite — SLOW (~324 Qt tests, ~13 min of offscreen window
    # instantiation). Labeled `slow` so the routine gate can skip it
    # (ctest -LE slow); run it explicitly with `ctest -L romiigs_gui`.
    add_test(NAME romiigs_gui
        COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -m pytest -q
                -m "gui and not ollama" --import-mode=importlib
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(romiigs_gui PROPERTIES
        LABELS "romiigs;python;slow" TIMEOUT 1800 ENVIRONMENT "${_romiigs_env}")
else()
    message(STATUS "romiigs: Python deps not importable — pytest gates skipped "
                   "(install with: pip install -e apps/romiigs[all])")
endif()
