# Product identity: the single source of every product name and code (plan Project card, F-01, ADR-001).
# Included by the top-level CMakeLists.txt before project(), so it may only use commands that work before project().

set(SIDEMAN_PRODUCT_NAME "Sideman")
set(SIDEMAN_COMPANY_NAME "bass1st")
set(SIDEMAN_BUNDLE_ID "com.bass1st.sideman")
set(SIDEMAN_MANUFACTURER_CODE "B1st")
set(SIDEMAN_PLUGIN_CODE "Sdmn")
set(SIDEMAN_AU_MAIN_TYPE "kAudioUnitType_Effect") # aufx
set(SIDEMAN_VST3_CATEGORIES "Fx")
set(SIDEMAN_COPYRIGHT "Copyright (c) 2026 bass1st. All rights reserved.")
set(SIDEMAN_ENGINE_NAME "sideman-engine")
set(SIDEMAN_ENGINE_PROTOCOL 1)

# Per-user data folder names (plan §8.9): "Sideman" on macOS and Windows, "sideman" on Linux.
set(SIDEMAN_DATA_FOLDER_NAME "${SIDEMAN_PRODUCT_NAME}")
string(TOLOWER "${SIDEMAN_PRODUCT_NAME}" SIDEMAN_DATA_FOLDER_NAME_LINUX)

# Version (plan §13): taken from the nearest release tag `v<major>.<minor>.<patch>[-<pre-release>]` via git describe.
#   SIDEMAN_VERSION        numeric major.minor.patch, used for plugin and binary metadata
#   SIDEMAN_VERSION_STRING full version, e.g. "1.0.0", "1.0.0-rc.2", "1.0.0-rc.2+3.gabc1234" or "0.0.0-dev+gabc1234"
# Before the first release tag the version is 0.0.0 with a "-dev" pre-release and the commit as build metadata.
# A "-dirty" suffix in the build metadata marks builds from a working tree with uncommitted changes.
function(sideman_version_from_git source_dir out_numeric out_full)
    find_program(SIDEMAN_GIT_EXECUTABLE NAMES git)
    if(NOT SIDEMAN_GIT_EXECUTABLE)
        message(FATAL_ERROR "Sideman: git is required to determine the product version (plan §13).")
    endif()

    execute_process(
        COMMAND "${SIDEMAN_GIT_EXECUTABLE}" -C "${source_dir}" rev-parse --short=7 HEAD
        OUTPUT_VARIABLE commit
        RESULT_VARIABLE commit_result
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    if(NOT commit_result EQUAL 0)
        message(FATAL_ERROR "Sideman: ${source_dir} is not a git checkout; the product version comes from git (plan §13).")
    endif()

    execute_process(
        COMMAND "${SIDEMAN_GIT_EXECUTABLE}" -C "${source_dir}" status --porcelain --untracked-files=no
        OUTPUT_VARIABLE changes
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    set(dirty "")
    if(NOT changes STREQUAL "")
        set(dirty ".dirty")
    endif()

    execute_process(
        COMMAND "${SIDEMAN_GIT_EXECUTABLE}" -C "${source_dir}" describe --tags --long
                --match "v[0-9]*.[0-9]*.[0-9]*" --abbrev=7
        OUTPUT_VARIABLE description
        RESULT_VARIABLE describe_result
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)

    if(describe_result EQUAL 0 AND description MATCHES
       "^v([0-9]+)\\.([0-9]+)\\.([0-9]+)(-[0-9A-Za-z.]+)?-([0-9]+)-g([0-9a-f]+)$")
        set(numeric "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${CMAKE_MATCH_3}")
        set(pre_release "${CMAKE_MATCH_4}")
        set(distance "${CMAKE_MATCH_5}")
        set(full "${numeric}${pre_release}")
        if(NOT distance EQUAL 0)
            string(APPEND full "+${distance}.g${CMAKE_MATCH_6}${dirty}")
        elseif(dirty)
            string(APPEND full "+g${CMAKE_MATCH_6}${dirty}")
        endif()
    else()
        set(numeric "0.0.0")
        set(full "0.0.0-dev+g${commit}${dirty}")
    endif()

    set(${out_numeric} "${numeric}" PARENT_SCOPE)
    set(${out_full} "${full}" PARENT_SCOPE)
endfunction()

sideman_version_from_git("${CMAKE_CURRENT_LIST_DIR}/.." SIDEMAN_VERSION SIDEMAN_VERSION_STRING)

# Generates <binary_dir>/generated/sideman/Product.h with the values above for C++ code.
function(sideman_generate_product_header binary_dir)
    configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/Product.h.in" "${binary_dir}/generated/sideman/Product.h" @ONLY)
endfunction()
