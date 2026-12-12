# Checks every build-time patch of the decomp (cmake/DecompSources.cmake) without game data,
# a compiler or a full configure: cmake -P runs DecompSources.cmake with the build commands
# stubbed out, then tools/patch_source.py applies each file's replacements.
#
#   cmake -DD3_DECOMP_ROOT=<decomp checkout> -DPROFILE=<switch|ps4|headless|probe> \
#         [-DPLATFORM=<linux|windows|macos|android|ios>] [-DOUT=<dir>] [-DD3_MOD_...=...] \
#         -P tools/patch_check/check.cmake
#
# tools/patch_check/check_all.sh runs every profile on every platform.
#
# A patch whose text no longer matches the decomp exactly once fails here, as it would in a build.
cmake_minimum_required(VERSION 3.20)
get_filename_component(PROJECT_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
if(NOT D3_DECOMP_ROOT OR NOT IS_DIRECTORY "${D3_DECOMP_ROOT}/src/X")
    message(FATAL_ERROR "patch check: pass -DD3_DECOMP_ROOT=<NSDiablo3Decomp checkout>")
endif()
get_filename_component(D3_DECOMP_ROOT "${D3_DECOMP_ROOT}" ABSOLUTE)
if(NOT PROFILE)
    set(PROFILE switch)
endif()
if(NOT OUT)
    set(OUT "${CMAKE_CURRENT_BINARY_DIR}/patch-check")
endif()
file(REMOVE_RECURSE "${OUT}")
set(CMAKE_BINARY_DIR "${OUT}")
set(CMAKE_CURRENT_SOURCE_DIR "${PROJECT_SOURCE_DIR}")
set(CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

# The build profiles a release makes. Platform switches stay off (Linux), as in CI.
set(D3_NO_SWITCH OFF)
set(D3_HEADLESS_HOST OFF)
set(D3_DEDICATED_PROBE OFF)
if(PROFILE STREQUAL "ps4")
    set(D3_NO_SWITCH ON)
elseif(PROFILE STREQUAL "headless")
    set(D3_HEADLESS_HOST ON)
elseif(PROFILE STREQUAL "probe")
    set(D3_NO_SWITCH ON)
    set(D3_DEDICATED_PROBE ON)
elseif(NOT PROFILE STREQUAL "switch")
    message(FATAL_ERROR "patch check: unknown PROFILE ${PROFILE}")
endif()
if(D3_NO_SWITCH)
    # As the PS4 setup builds it (tools/release.py).
    if(NOT DEFINED D3_MOD_LOOSE_FILES)
        set(D3_MOD_LOOSE_FILES 1)
    endif()
    if(NOT DEFINED D3_PS4_PACK)
        set(D3_PS4_PACK Fonts)
    endif()
endif()
if(NOT PLATFORM)
    set(PLATFORM linux)
endif()
set(WIN32 OFF)
set(APPLE OFF)
set(ANDROID OFF)
set(IOS OFF)
if(PLATFORM STREQUAL "windows")
    set(WIN32 ON)
elseif(PLATFORM STREQUAL "macos")
    set(APPLE ON)
elseif(PLATFORM STREQUAL "android")
    set(ANDROID ON)
elseif(PLATFORM STREQUAL "ios")
    set(APPLE ON)
    set(IOS ON)
elseif(NOT PLATFORM STREQUAL "linux")
    message(FATAL_ERROR "patch check: unknown PLATFORM ${PLATFORM}")
endif()
set(D3_CONSOLE_FORMATS ${D3_NO_SWITCH})
set(D3_SAVE_UPGRADE_INC "${D3_DECOMP_ROOT}/src/X/Common/generated-game-data/save_upgrade.inc")
find_program(Python3_EXECUTABLE NAMES python3 python REQUIRED)

# Build commands have no meaning here: stand-ins that do nothing.
foreach(_cmd add_library target_compile_definitions target_compile_options target_include_directories
        target_link_libraries target_sources set_source_files_properties add_dependencies)
    cmake_language(EVAL CODE "function(${_cmd})\nendfunction()")
endforeach()
macro(find_package)
endmacro()
# file(GENERATE) is a configure-time command; here it writes at once (its CONTENT has no
# generator expressions apart from the encoded $<SEMICOLON>, which patch_source.py reads as text).
set(_d3_check_outputs "")
function(add_custom_command)
    cmake_parse_arguments(_c "VERBATIM" "OUTPUT;COMMENT" "COMMAND;DEPENDS" ${ARGN})
    set_property(GLOBAL APPEND PROPERTY D3_CHECK_OUTPUTS "${_c_OUTPUT}")
endfunction()

# file(): CONFIGURE_DEPENDS has no meaning in script mode, and GENERATE (a configure-time command)
# writes at once. The only generator expression its CONTENT holds is the encoded $<SEMICOLON>,
# which the build's generate step turns into ";". Arguments are passed on one by one as bracket
# arguments, so empty ones and ones holding ";" arrive unchanged.
function(file)
    set(_call "")
    set(_generate OFF)
    math(EXPR _last "${ARGC} - 1")
    foreach(_i RANGE 0 ${_last})
        set(_a "${ARGV${_i}}")
        if(_i EQUAL 0 AND _a STREQUAL "GENERATE")
            set(_generate ON)
            continue()
        endif()
        if(_a STREQUAL "CONFIGURE_DEPENDS")
            continue()
        endif()
        if(_generate AND _a STREQUAL "OUTPUT")
            set(_a "WRITE")
        elseif(_generate AND _a STREQUAL "CONTENT")
            continue()
        elseif(_generate)
            string(REPLACE "$<SEMICOLON>" ";" _a "${_a}")
            if(_a MATCHES "\\$<")
                message(FATAL_ERROR "patch check: file(GENERATE) content with a generator expression it can't evaluate")
            endif()
        endif()
        string(APPEND _call " [==[${_a}]==]")
    endforeach()
    cmake_language(EVAL CODE "_file(${_call})")
    # A function has its own scope: hand the result variable to the caller.
    if(ARGV0 MATCHES "^(GLOB|GLOB_RECURSE)$")
        set(${ARGV1} "${${ARGV1}}" PARENT_SCOPE)
    elseif(ARGV0 MATCHES "^(READ|STRINGS)$")
        set(${ARGV2} "${${ARGV2}}" PARENT_SCOPE)
    endif()
endfunction()

# set_property(SOURCE ...) sets compile options and set_property(DIRECTORY ...) what reruns
# CMake: nothing to do here. Others (GLOBAL, which the patches are collected in) go through.
function(set_property)
    if(ARGV0 STREQUAL "SOURCE" OR ARGV0 STREQUAL "DIRECTORY")
        return()
    endif()
    set(_call "")
    math(EXPR _last "${ARGC} - 1")
    foreach(_i RANGE 0 ${_last})
        string(APPEND _call " [==[${ARGV${_i}}]==]")
    endforeach()
    cmake_language(EVAL CODE "_set_property(${_call})")
endfunction()

include("${PROJECT_SOURCE_DIR}/cmake/Glob.cmake")

include("${PROJECT_SOURCE_DIR}/cmake/DecompSources.cmake")

# Apply each patched file's replacements now, as the build would.
get_property(_files GLOBAL PROPERTY D3_PATCH_FILES)
list(LENGTH _files _nfiles)
set(_failed 0)
foreach(relative IN LISTS _files)
    set(_patched "${OUT}/generated/mods/${relative}")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/patch_source.py"
            "${D3_DECOMP_ROOT}/src/${relative}" "${_patched}" --args-file "${_patched}.args"
        RESULT_VARIABLE _status ERROR_VARIABLE _err OUTPUT_QUIET)
    if(NOT _status EQUAL 0)
        math(EXPR _failed "${_failed} + 1")
        message(SEND_ERROR "patch check (${PROFILE}, ${PLATFORM}): ${relative}: ${_err}")
    endif()
endforeach()
if(_failed)
    message(FATAL_ERROR "patch check (${PROFILE}, ${PLATFORM}): ${_failed} of ${_nfiles} patched files failed")
endif()
message(STATUS "patch check (${PROFILE}, ${PLATFORM}): all ${_nfiles} patched files apply")
