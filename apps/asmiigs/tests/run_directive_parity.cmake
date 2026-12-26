# AUDIT_REMEDIATION T-7 (2026-04):
# Verify the parser's directive whitelist in parser.c stays in parity with
# the dispatcher's name→enum table in directives.c.
#
# Failure mode being prevented: a directive gets added to one table but not
# the other.  If it's dispatched but not whitelisted, parser rejects the
# line.  If it's whitelisted but not dispatched, asmiigs accepts the line
# but silently does nothing.
#
# Both tables are compiled-in arrays with clear text patterns, so the
# parity check is a simple text-level extraction.

if(NOT DEFINED PARSER_C OR NOT DEFINED DIRECTIVES_C)
    message(FATAL_ERROR "PARSER_C and DIRECTIVES_C must be set")
endif()

if(NOT EXISTS "${PARSER_C}")
    message(FATAL_ERROR "Parser source not found: ${PARSER_C}")
endif()

if(NOT EXISTS "${DIRECTIVES_C}")
    message(FATAL_ERROR "Directives source not found: ${DIRECTIVES_C}")
endif()

# Extract the parser's directive whitelist.  The table is a C array of
# string literals terminated by NULL.  We scan from `directives[] = {` up
# to the first NULL sentinel on its own line.
# CMake regex is greedy and has no reliable non-greedy form for large
# spans, so we do this line-by-line to avoid accidentally spanning into
# the later mnemonics[] array.
file(STRINGS "${PARSER_C}" parser_lines)
set(parser_block "")
set(in_directives FALSE)
foreach(line IN LISTS parser_lines)
    if(NOT in_directives)
        if(line MATCHES "directives\\[\\][ \t]*=[ \t]*\\{")
            set(in_directives TRUE)
        endif()
    else()
        if(line MATCHES "^[ \t]*NULL[ \t]*$")
            break()
        endif()
        set(parser_block "${parser_block}\n${line}")
    endif()
endforeach()
if(parser_block STREQUAL "")
    message(FATAL_ERROR "Could not locate directives[] table in parser.c")
endif()

# Extract all quoted uppercase-ish names
string(REGEX MATCHALL "\"[A-Za-z_][A-Za-z0-9_.]*\"" parser_raw "${parser_block}")
set(parser_names "")
foreach(q IN LISTS parser_raw)
    string(REGEX REPLACE "^\"(.*)\"$" "\\1" n "${q}")
    # Normalize: strip leading dot; uppercase
    string(REGEX REPLACE "^\\." "" n "${n}")
    string(TOUPPER "${n}" n)
    list(APPEND parser_names "${n}")
endforeach()
list(REMOVE_DUPLICATES parser_names)
list(SORT parser_names)

# Extract the dispatcher's table — {"NAME", DIR_FOO} entries
file(READ "${DIRECTIVES_C}" directives_content)
string(REGEX MATCHALL "\\{[ \t]*\"[A-Za-z_][A-Za-z0-9_.]*\"[ \t]*,[ \t]*DIR_" dispatch_raw
       "${directives_content}")
set(dispatch_names "")
foreach(e IN LISTS dispatch_raw)
    string(REGEX REPLACE ".*\"([A-Za-z_][A-Za-z0-9_.]*)\".*" "\\1" n "${e}")
    string(REGEX REPLACE "^\\." "" n "${n}")
    string(TOUPPER "${n}" n)
    list(APPEND dispatch_names "${n}")
endforeach()
list(REMOVE_DUPLICATES dispatch_names)
list(SORT dispatch_names)

# Load the baseline of known one-sided drifts.
if(NOT DEFINED BASELINE)
    set(BASELINE "${CMAKE_CURRENT_LIST_DIR}/directive_parity_baseline.txt")
endif()
if(NOT EXISTS "${BASELINE}")
    message(FATAL_ERROR "Directive parity baseline not found: ${BASELINE}")
endif()

file(STRINGS "${BASELINE}" baseline_lines)
set(baseline_drifts "")
foreach(line IN LISTS baseline_lines)
    # Skip blank lines and '#' comments
    string(STRIP "${line}" line)
    if(line STREQUAL "" OR line MATCHES "^#")
        continue()
    endif()
    list(APPEND baseline_drifts "${line}")
endforeach()

# Compute the current set of drifts and compare against baseline.
# New drifts (not in baseline) → hard fail.
# Removed drifts (in baseline but not current) → warning (means cleanup
# happened; baseline should be regenerated).
set(current_drifts "")
# Ledger ASM-24.  `dispatch-only` is no longer a drift CATEGORY.
# `parser.c`'s `is_directive` now defers to the dispatch table, so a name
# with a handler is reachable whether or not it also appears in the
# hand-ordered `directives[]` list -- which is why 224 entries left the
# baseline in one move rather than being adjudicated one at a time.
# `asmiigs_directive_reachable` proves it behaviourally, by DRIVING every
# name in the dispatch table through the assembler; a text comparison
# between two arrays cannot tell reachable from unreachable and is what
# let `REPT` sit on the baseline while it assembled its body once.
#
# The other direction is still drift and is still checked below: a name in
# the whitelist with no handler is the "accepted here, handled nowhere"
# failure.

foreach(n IN LISTS parser_names)
    list(FIND dispatch_names "${n}" idx)
    if(idx LESS 0)
        list(APPEND current_drifts "parser-only: ${n}")
    endif()
endforeach()

# New drifts = current - baseline
set(new_drifts "")
foreach(d IN LISTS current_drifts)
    list(FIND baseline_drifts "${d}" idx)
    if(idx LESS 0)
        list(APPEND new_drifts "${d}")
    endif()
endforeach()

# Removed drifts = baseline - current (informational only)
set(removed_drifts "")
foreach(d IN LISTS baseline_drifts)
    list(FIND current_drifts "${d}" idx)
    if(idx LESS 0)
        list(APPEND removed_drifts "${d}")
    endif()
endforeach()

list(LENGTH new_drifts new_count)
list(LENGTH removed_drifts removed_count)

if(new_count GREATER 0)
    string(REPLACE ";" "\n  + " new_lines "${new_drifts}")
    message(FATAL_ERROR
        "New directive-table drift detected (AUDIT T-7):\n"
        "  + ${new_lines}\n\n"
        "A directive was added to parser.c or directives.c without the\n"
        "matching entry in the other table.  Fix by:\n"
        "  (a) adding the directive to both tables, OR\n"
        "  (b) adding it to tests/directive_parity_baseline.txt with a\n"
        "      comment if the one-sidedness is intentional.")
endif()

if(removed_count GREATER 0)
    string(REPLACE ";" "\n  - " removed_lines "${removed_drifts}")
    message(WARNING
        "Baseline has drifts that no longer exist — cleanup happened:\n"
        "  - ${removed_lines}\n"
        "Consider regenerating tests/directive_parity_baseline.txt.")
endif()

list(LENGTH current_drifts current_count)
message(STATUS "Directive parity OK: ${current_count} known drifts, 0 new (baseline ${BASELINE})")
