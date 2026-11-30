# Shared test runners (owner, 2026-11-29: the Windows job's 47 minutes; CI
# budget 30). On the x86_64-pc-windows-msvc target the GUI.Forms SDK's
# archives hold ThinLTO bitcode (GUI_FORMS_LTO, on in the SDK's build_sdk.py
# release build whose compiler cache CI imports), and the Application archive
# is linked whole into every program. Each program that reaches
# GUIForms::Application (everything linking notepad_document or notepad_ui)
# therefore ran ThinLTO code generation over the whole toolkit at its own
# link: about 150 s per program at -j4, 54 test and bench programs, 35 of
# the job's 47 minutes. GUI.Forms met the same cost in its own tests
# (gui_forms_tests cmake/TestRunners.cmake, 79 of 112 minutes) and answered
# it the same way; this file follows that design.
#
# swiftedit_merge_test_programs() puts many test programs into one runner
# program each, keeping one process per test:
#
#   - the program's source compiles as an object library,
#     <program>_objects, with the program's compile settings;
#   - llvm-objcopy renames that object's `main` to
#     swiftedit_test_main_<program> (the source is untouched; a main that
#     takes no arguments may be called with argc and argv on every host);
#   - a runner, swiftedit-test-runner-<group>-<n>, links the renamed objects
#     of its programs with their libraries once, and its main calls the
#     program its first argument names, with that argument removed (argv[0]
#     stays the runner's path, in the same directory as the programs);
#   - the program itself becomes a launcher of a few lines of C
#     (tests/support/test_launcher.c) that runs `<runner> <program>
#     <arguments>` and returns its exit status, so every add_test name, test
#     property, target name and path (tools/Build-Native.py runs benches by
#     path) is as it was.
#
# Programs with the same LINK_LIBRARIES share a runner, which links exactly
# that list. A program joins one when at least three programs share its
# links, it has one C++ source with no per-source settings and no link
# options of its own, its name ends in -tests, -bench or -probe, and
# tools/check_runner_source.py finds no namespace-scope name with external
# linkage outside an anonymous namespace (two programs' helpers of the same
# name would otherwise fail the link or, for inline and template code, merge
# silently) and no replaced operator new or delete. Programs that run or copy
# their own image (keep_separate below) always link on their own. Each test
# source is a configure dependency, so the verdict follows edits.
#
# The default is ON on Windows, where the links cost the time, and OFF
# elsewhere, where the SDK holds native objects and each program links in
# seconds. SWIFTEDIT_TEST_RUNNERS=OFF links every program on its own.

if(WIN32)
    set(_swiftedit_test_runners_default ON)
else()
    set(_swiftedit_test_runners_default OFF)
endif()
option(SWIFTEDIT_TEST_RUNNERS "Link the test and bench programs into shared runner programs (cmake/TestRunners.cmake)"
       ${_swiftedit_test_runners_default})
set(SWIFTEDIT_TEST_RUNNER_PROGRAMS 64 CACHE STRING "Most programs in one runner (cmake/TestRunners.cmake)")

find_package(Python3 3.12 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME runner-source-check
             COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_LIST_DIR}/../tools/test_check_runner_source.py")
    set_tests_properties(runner-source-check PROPERTIES TIMEOUT 30)
endif()

# Programs that start or copy their own executable (new_window_tests.cpp
# copies its image; new_window_native_tests.cpp launches itself with
# --parent): their image must be their own.
set(_swiftedit_test_runner_keep_separate
    swiftedit-window-tests
    swiftedit-window-native-tests)

# Whether `program` may join a runner; the reason it may not otherwise.
function(_swiftedit_test_runner_eligible program result reason)
    set(${result} FALSE PARENT_SCOPE)
    if(program IN_LIST _swiftedit_test_runner_keep_separate)
        set(${reason} "runs or copies its own image" PARENT_SCOPE)
        return()
    endif()
    get_target_property(links ${program} LINK_LIBRARIES)
    if(NOT links)
        set(${reason} "no links" PARENT_SCOPE)
        return()
    endif()
    # The directory's link options (add_link_options) reach every target,
    # the runners too; options of the program's own keep it apart.
    get_target_property(link_options ${program} LINK_OPTIONS)
    get_directory_property(directory_link_options LINK_OPTIONS)
    if(link_options AND NOT link_options STREQUAL directory_link_options)
        set(${reason} "own link options" PARENT_SCOPE)
        return()
    endif()
    foreach(property IN ITEMS LINK_FLAGS MACOSX_BUNDLE WIN32_EXECUTABLE OUTPUT_NAME RUNTIME_OUTPUT_DIRECTORY)
        get_target_property(value ${program} ${property})
        if(value)
            set(${reason} "sets ${property}" PARENT_SCOPE)
            return()
        endif()
    endforeach()
    get_target_property(sources ${program} SOURCES)
    list(LENGTH sources source_count)
    if(NOT source_count EQUAL 1 OR NOT sources MATCHES "\\.(cpp|cc|cxx)$" OR sources MATCHES "\\$<")
        set(${reason} "not one C++ source" PARENT_SCOPE)
        return()
    endif()
    get_source_file_property(source_options "${sources}" COMPILE_OPTIONS)
    get_source_file_property(source_definitions "${sources}" COMPILE_DEFINITIONS)
    if(source_options OR source_definitions)
        set(${reason} "per-source settings" PARENT_SCOPE)
        return()
    endif()
    get_filename_component(path "${sources}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../tools/check_runner_source.py" "${path}"
        OUTPUT_VARIABLE verdict OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE status)
    if(NOT status EQUAL 0)
        set(${reason} "source check failed" PARENT_SCOPE)
        return()
    endif()
    if(NOT verdict STREQUAL "eligible")
        string(REGEX REPLACE "^kept: " "" verdict "${verdict}")
        message(STATUS "Test program ${program} links on its own: ${verdict}")
        set(${reason} "external names" PARENT_SCOPE)
        return()
    endif()
    set(${result} TRUE PARENT_SCOPE)
endfunction()

# Call once, after every test and bench program is defined.
function(swiftedit_merge_test_programs)
    if(NOT SWIFTEDIT_TEST_RUNNERS)
        message(STATUS "Test programs: each links on its own (SWIFTEDIT_TEST_RUNNERS=OFF)")
        return()
    endif()
    if(NOT Python3_Interpreter_FOUND)
        message(STATUS "Test programs: each links on its own (no Python 3.12 for tools/check_runner_source.py)")
        return()
    endif()
    get_filename_component(compiler_directory "${CMAKE_CXX_COMPILER}" DIRECTORY)
    find_program(SWIFTEDIT_LLVM_OBJCOPY NAMES llvm-objcopy HINTS "${compiler_directory}")
    if(NOT SWIFTEDIT_LLVM_OBJCOPY)
        message(STATUS "Test programs: each links on its own (no llvm-objcopy beside ${CMAKE_CXX_COMPILER})")
        return()
    endif()
    # The C symbol of main: Mach-O prefixes an underscore; ELF and 64-bit
    # COFF do not.
    set(symbol_prefix "")
    if(APPLE)
        set(symbol_prefix "_")
    endif()

    get_property(directory_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    set(merged "")
    set(kept "")
    foreach(target IN LISTS directory_targets)
        get_target_property(target_type ${target} TYPE)
        if(NOT target_type STREQUAL "EXECUTABLE" OR NOT target MATCHES "-(tests|bench|probe)$")
            continue()
        endif()
        _swiftedit_test_runner_eligible(${target} eligible reason)
        if(eligible)
            list(APPEND merged ${target})
        else()
            list(APPEND kept "${target} (${reason})")
        endif()
    endforeach()

    set(work "${CMAKE_CURRENT_BINARY_DIR}/test_runners")
    file(MAKE_DIRECTORY "${work}")
    # Programs that link the same libraries share runners. A group of fewer
    # than three gains nothing (a launcher and a runner for one or two
    # programs), so its programs stay on their own.
    set(groups "")
    foreach(program IN LISTS merged)
        get_target_property(links ${program} LINK_LIBRARIES)
        string(MD5 link_digest "${links}")
        string(SUBSTRING "${link_digest}" 0 6 group)
        if(NOT group IN_LIST groups)
            list(APPEND groups ${group})
            set(group_${group} "")
            set(group_links_${group} "${links}")
        endif()
        list(APPEND group_${group} ${program})
    endforeach()
    set(runners "")
    set(merged_count 0)
    foreach(group IN LISTS groups)
        list(LENGTH group_${group} group_size)
        if(group_size LESS 3)
            foreach(program IN LISTS group_${group})
                list(APPEND kept "${program} (fewer than three programs share its links)")
            endforeach()
            continue()
        endif()
        math(EXPR merged_count "${merged_count} + ${group_size}")
        # Each runner repeats the toolkit's code generation, so a group
        # takes as few runners as SWIFTEDIT_TEST_RUNNER_PROGRAMS allows;
        # members are placed by their name's MD5.
        math(EXPR group_runners "(${group_size} + ${SWIFTEDIT_TEST_RUNNER_PROGRAMS} - 1) / ${SWIFTEDIT_TEST_RUNNER_PROGRAMS}")
        math(EXPR last_runner "${group_runners} - 1")
        foreach(index RANGE ${last_runner})
            set(runner swiftedit-test-runner-${group}-${index})
            list(APPEND runners ${runner})
            set(members_${runner} "")
            set(runner_links_${runner} "${group_links_${group}}")
        endforeach()
        foreach(program IN LISTS group_${group})
            string(MD5 name_digest "${program}")
            string(SUBSTRING "${name_digest}" 0 4 name_prefix)
            math(EXPR index "0x${name_prefix} % ${group_runners}")
            list(APPEND members_swiftedit-test-runner-${group}-${index} ${program})
        endforeach()
    endforeach()

    set(runner_count 0)
    foreach(runner IN LISTS runners)
        if(NOT members_${runner})
            continue()
        endif()
        math(EXPR runner_count "${runner_count} + 1")
        set(declarations "")
        set(entries "")
        set(objects "")
        foreach(program IN LISTS members_${runner})
            string(MAKE_C_IDENTIFIER "${program}" program_symbol)
            get_target_property(sources ${program} SOURCES)
            # The program's code, compiled as it was.
            add_library(${program}_objects OBJECT ${sources})
            foreach(property IN ITEMS COMPILE_DEFINITIONS COMPILE_OPTIONS INCLUDE_DIRECTORIES COMPILE_FEATURES
                                      CXX_STANDARD CXX_STANDARD_REQUIRED CXX_EXTENSIONS POSITION_INDEPENDENT_CODE
                                      LINK_LIBRARIES)
                get_target_property(value ${program} ${property})
                if(NOT value STREQUAL "value-NOTFOUND")
                    set_property(TARGET ${program}_objects PROPERTY ${property} "${value}")
                endif()
            endforeach()
            # Native objects (not bitcode) for llvm-objcopy.
            set_property(TARGET ${program}_objects PROPERTY INTERPROCEDURAL_OPTIMIZATION OFF)
            set(renamed "${work}/${program}.main${CMAKE_CXX_OUTPUT_EXTENSION}")
            add_custom_command(
                OUTPUT "${renamed}"
                COMMAND "${SWIFTEDIT_LLVM_OBJCOPY}"
                        "--redefine-sym=${symbol_prefix}main=${symbol_prefix}swiftedit_test_main_${program_symbol}"
                        "$<TARGET_OBJECTS:${program}_objects>" "${renamed}"
                DEPENDS ${program}_objects "$<TARGET_OBJECTS:${program}_objects>"
                COMMENT "Renaming ${program}'s main for ${runner}"
                VERBATIM)
            list(APPEND objects "${renamed}")
            string(APPEND declarations
                   "extern \"C\" int swiftedit_test_main_${program_symbol}(int argument_count, char** arguments);\n")
            string(APPEND entries "    TestProgram{\"${program}\", &swiftedit_test_main_${program_symbol}},\n")
            # The program becomes its launcher.
            set_property(TARGET ${program} PROPERTY SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/tests/support/test_launcher.c")
            set_property(TARGET ${program} PROPERTY LINK_LIBRARIES "")
            foreach(property IN ITEMS COMPILE_OPTIONS COMPILE_FEATURES INCLUDE_DIRECTORIES COMPILE_DEFINITIONS)
                set_property(TARGET ${program} PROPERTY ${property} "")
            endforeach()
            set_property(TARGET ${program} PROPERTY LINKER_LANGUAGE C)
            target_compile_definitions(${program} PRIVATE "SWIFTEDIT_TEST_PROGRAM=\"${program}\""
                                                          "SWIFTEDIT_TEST_RUNNER=\"$<TARGET_FILE:${runner}>\"")
            add_dependencies(${program} ${runner})
        endforeach()
        set(registry "${work}/${runner}.cpp")
        set(registry_text
"// Generated by cmake/TestRunners.cmake: the test programs of ${runner}.
// The runner calls the program its first argument names, with that
// argument removed; argv[0] stays the runner's path.

#include <cstdio>
#include <cstring>

${declarations}
namespace {

struct TestProgram final {
    const char* name;
    int (*entry)(int argument_count, char** arguments);
};

constexpr TestProgram programs[] = {
${entries}};

} // namespace

int main(int argument_count, char** arguments) {
    if (argument_count < 2) {
        std::fputs(\"usage: ${runner} <test program> [arguments]\\n\", stderr);
        return 2;
    }
    for (const TestProgram& program : programs) {
        if (std::strcmp(program.name, arguments[1]) != 0) continue;
        arguments[1] = arguments[0];
        const int status = program.entry(argument_count - 1, arguments + 1);
        return status;
    }
    std::fprintf(stderr, \"${runner}: no test program %s\\n\", arguments[1]);
    return 2;
}
")
        file(CONFIGURE OUTPUT "${registry}" CONTENT "${registry_text}" @ONLY)
        add_executable(${runner} "${registry}" ${objects})
        # The renamed mains keep their own signatures (most are int()), which
        # the call through int (*)(int, char**) does not match; a sanitizer
        # build's -fsanitize=function would abort each call. The call is valid
        # on every host (above), so the registry alone compiles without it.
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            set_source_files_properties("${registry}" PROPERTIES COMPILE_OPTIONS "-fno-sanitize=function")
        endif()
        set_source_files_properties(${objects} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
        set_property(TARGET ${runner} PROPERTY LINK_LIBRARIES "${runner_links_${runner}}")
        string(REPLACE ";" " " member_text "${members_${runner}}")
        message(STATUS "Test runner ${runner}: ${member_text}")
    endforeach()
    list(LENGTH kept kept_count)
    message(STATUS "Test programs: ${merged_count} in ${runner_count} shared runners, ${kept_count} on their own "
                   "(cmake/TestRunners.cmake)")
    foreach(entry IN LISTS kept)
        message(STATUS "  on its own: ${entry}")
    endforeach()
endfunction()
