cmake_minimum_required(VERSION 3.16)
if(POLICY CMP0207)
    cmake_policy(SET CMP0207 NEW)
endif()

if(NOT DEFINED PACKAGE_DIR OR NOT IS_DIRECTORY "${PACKAGE_DIR}/bin")
    message(FATAL_ERROR "PACKAGE_DIR must name a staged installation")
endif()

# Resolve recursively, including libcurl's dependencies on MinGW.  Copying just
# the named executables succeeds on a developer's PATH and fails on a fresh PC.
file(GLOB _executables "${PACKAGE_DIR}/bin/*.exe")
file(GET_RUNTIME_DEPENDENCIES
    EXECUTABLES ${_executables}
    DIRECTORIES "${PACKAGE_DIR}/bin" "${RUNTIME_DIR}"
    PRE_EXCLUDE_REGEXES "^[Aa][Pp][Ii]-[Mm][Ss]-" "^[Ee][Xx][Tt]-[Mm][Ss]-"
    POST_EXCLUDE_REGEXES "[/\\][Ww][Ii][Nn][Dd][Oo][Ww][Ss][/\\]"
    RESOLVED_DEPENDENCIES_VAR _resolved
    UNRESOLVED_DEPENDENCIES_VAR _unresolved
    CONFLICTING_DEPENDENCIES_PREFIX _conflicts)
if(_unresolved)
    message(FATAL_ERROR "Unresolved package runtime dependencies: ${_unresolved}")
endif()
if(_conflicts_FILENAMES)
    message(FATAL_ERROR "Conflicting package runtime dependencies: ${_conflicts_FILENAMES}")
endif()
foreach(_dll IN LISTS _resolved)
    get_filename_component(_parent "${_dll}" DIRECTORY)
    if(NOT _parent STREQUAL "${PACKAGE_DIR}/bin")
        file(COPY "${_dll}" DESTINATION "${PACKAGE_DIR}/bin")
    endif()
endforeach()
list(LENGTH _resolved _count)
message(STATUS "Resolved ${_count} non-system runtime DLL dependencies")
