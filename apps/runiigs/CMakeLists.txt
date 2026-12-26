cmake_minimum_required(VERSION 3.10)

project(runiigs
    VERSION 1.0.0
    DESCRIPTION "Rosetta Emulator Launcher"
    LANGUAGES C
)

add_executable(runiigs src/main.c)

target_include_directories(runiigs PRIVATE
    ${CMAKE_SOURCE_DIR}/libs/libdisk/include
)

target_link_libraries(runiigs PRIVATE libdisk)

install(TARGETS runiigs
    RUNTIME DESTINATION bin
)

# Tests
option(RUNIIGS_BUILD_TESTS "Build runiigs tests" ON)

if(RUNIIGS_BUILD_TESTS)
    add_executable(test_run tests/test_run.c)
    if(WIN32)
        target_compile_definitions(test_run PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    add_test(NAME test_run COMMAND test_run)
endif()
