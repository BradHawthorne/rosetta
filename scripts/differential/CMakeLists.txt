# scripts/differential -- negative controls for the GSSquared-backed gates.
#
# Ledger LOOPA-09 / LOOPX-01.  A gate that reads its verdict from an emulator
# must fail when the emulator did not do the work.  These controls launch a
# FAKE emulator (fakes/fake_gssquared.c: prints a plausible transcript, runs
# nothing, writes no artifact) and require the gates to FAIL; and, where a
# real emulator is present, programs that crash after storing their result.
#
# Included from the top-level CMakeLists.txt inside its Python3 block, after
# asmiigs/linkiigs exist.

add_executable(gsq_fake_emulator fakes/fake_gssquared.c)
if(MINGW)
    # Self-contained: the controls must not depend on a DLL search path.
    target_link_options(gsq_fake_emulator PRIVATE -static)
endif()

add_test(NAME rt_fixed_fmul_value_fake_controls
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/test_fixed_value_gate.py
            --mode fake
            --fake     $<TARGET_FILE:gsq_fake_emulator>
            --asmiigs  $<TARGET_FILE:asmiigs>
            --linkiigs $<TARGET_FILE:linkiigs>
            --rt-fixed ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_fixed.s
            --fixture  ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/fmul_value.s
            --workdir  ${CMAKE_BINARY_DIR}/rt_fixed_fmul_fake_controls)
set_tests_properties(rt_fixed_fmul_value_fake_controls PROPERTIES
    LABELS "stdlib;runtime;regression;gssquared;negative-control"
    TIMEOUT 300)

# LOOP-04's differential returned 0 whenever both sides ran (audit A22-A24).
# Replays the outputs of a recorded real run, intact and with planted
# divergences, through the allowlist; needs no compiler and no emulator.
add_test(NAME lib65816_cpu_differential_allowlist
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/test_cpu_differential_allowlist.py)
set_tests_properties(lib65816_cpu_differential_allowlist PROPERTIES
    LABELS "differential;lib65816;regression;gssquared;loop04;negative-control"
    TIMEOUT 120)

# Audit A37: CtrlReply ignored the a2ctrl-reply-v2 envelope on a stale GSQ-01
# premise; ctrl_session's envelope check was check(..., True).  Verbatim fork
# replies, including an ok:false envelope around a PASS text, no emulator.
add_test(NAME ctrl_reply_parsing
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_ctrl_reply.py)
set_tests_properties(ctrl_reply_parsing PROPERTIES
    LABELS "differential;regression;gssquared;ctrl"
    TIMEOUT 60)

# Audit A41: the behavioural boot gate passed against a printf fake, even with
# ROSETTA_REQUIRE_GSSQUARED=1.  Every fake mode must now fail it.
add_test(NAME differential_harness_fake_controls
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/test_boot_gate_controls.py
            --fake $<TARGET_FILE:gsq_fake_emulator>)
set_tests_properties(differential_harness_fake_controls PROPERTIES
    LABELS "differential;regression;gssquared;negative-control"
    TIMEOUT 300)

add_test(NAME boot_gate_evidence_binding
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_boot_gate_binding.py)
set_tests_properties(boot_gate_evidence_binding PROPERTIES
    LABELS "differential;regression;gssquared"
    TIMEOUT 60)

# Audit A38: a crt0 program that returns from main was reported "crashed".
add_test(NAME program_exit_verdict
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_program_exit_verdict.py)
set_tests_properties(program_exit_verdict PROPERTIES
    LABELS "differential;regression;gssquared"
    TIMEOUT 60)

add_test(NAME crt0_exit_verdict
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_crt0_exit_live.py
            --cciigs $<TARGET_FILE:cciigs> --asmiigs $<TARGET_FILE:asmiigs>
            --linkiigs $<TARGET_FILE:linkiigs> --diskiigs $<TARGET_FILE:diskiigs>
            --stdlib ${CMAKE_BINARY_DIR}/stdlib)
set_tests_properties(crt0_exit_verdict PROPERTIES
    LABELS "differential;regression;gssquared;negative-control"
    SKIP_RETURN_CODE 77
    RUN_SERIAL TRUE
    TIMEOUT 600)

add_test(NAME rt_fixed_fmul_value_real_controls
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/test_fixed_value_gate.py
            --mode real
            --asmiigs  $<TARGET_FILE:asmiigs>
            --linkiigs $<TARGET_FILE:linkiigs>
            --rt-fixed ${CMAKE_SOURCE_DIR}/stdlib/runtime/rt_fixed.s
            --fixture  ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/fmul_value.s
            --workdir  ${CMAKE_BINARY_DIR}/rt_fixed_fmul_real_controls)
set_tests_properties(rt_fixed_fmul_value_real_controls PROPERTIES
    LABELS "stdlib;runtime;regression;behavioral;gssquared;negative-control"
    SKIP_RETURN_CODE 77 TIMEOUT 600 RUN_SERIAL TRUE)

# Ledger LOOPX-01 part D: one ROSETTA_REQUIRE_GSSQUARED parser, and the
# ORACLE_MACHINE coverage check.  Needs neither a compiler nor GSSquared.
add_test(NAME oracle_machine_contract
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_oracle_machine_contract.py)
set_tests_properties(oracle_machine_contract PROPERTIES
    LABELS "differential;regression;negative-control"
    TIMEOUT 120)

# LOOPX-02 items 3-4: SPIKE pins (BRAM/RAMDISK/NO_WRITEBACK/PACE), per-call
# STRICT typed as strict-warning, and the full GSDIAG line.  No emulator needed.
add_test(NAME spike_pins_contract
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_spike_pins.py)
set_tests_properties(spike_pins_contract PROPERTIES
    LABELS "differential;regression;negative-control"
    TIMEOUT 120)

# LOOPX-02 item 5: reexec.py refuses before launch when the recorded emulator
# or image identity changed (re-bless needed, exit 2).  No emulator needed; the
# live half is `scripts/gsq/reexec.py --selftest`.
add_test(NAME reexec_identity_store
    COMMAND ${ROSETTA_TEST_WRAP} ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/scripts/gsq/test_reexec_identity.py)
set_tests_properties(reexec_identity_store PROPERTIES
    LABELS "differential;regression;negative-control"
    TIMEOUT 60)

rosetta_apply_oracle_machine()
