# Compiler warnings for Sideman's own code (plan §0.2 rule 9: warnings are errors; never weakened).
#
# The flags are applied per source file to the target's own sources only. Third-party code (JUCE module sources that
# JUCE adds to a target, acestep.cpp, ggml) keeps its own flags, and targets include third-party headers as system
# headers (Dependencies.cmake), so warnings in third-party code never fail the build.

set(SIDEMAN_GNU_WARNINGS
    -Wall
    -Wextra
    -Wpedantic
    -Wshadow
    -Wconversion
    -Wsign-conversion
    -Wdouble-promotion
    -Wold-style-cast
    -Wcast-align
    -Wcast-qual
    -Wnon-virtual-dtor
    -Woverloaded-virtual
    -Wnull-dereference
    -Wformat=2
    -Wimplicit-fallthrough
    -Wmissing-declarations
    -Wundef
    -Wzero-as-null-pointer-constant
    -Wextra-semi)

set(SIDEMAN_GCC_WARNINGS
    -Wduplicated-cond
    -Wduplicated-branches
    -Wlogical-op
    -Wmisleading-indentation
    -Wuseless-cast)

set(SIDEMAN_CLANG_WARNINGS
    -Wshorten-64-to-32
    -Wunreachable-code
    -Wloop-analysis
    -Wconditional-uninitialized
    -Wcomma)

set(SIDEMAN_MSVC_WARNINGS
    /W4
    /permissive-
    /w14242 # conversion, possible loss of data
    /w14254 # larger bit field assigned to smaller bit field
    /w14263 # member function does not override any base class virtual member function
    /w14265 # class has virtual functions, but destructor is not virtual
    /w14287 # unsigned/negative constant mismatch
    /w14296 # expression is always true/false
    /w14311 # pointer truncation
    /w14545 # expression before comma evaluates to a function missing an argument list
    /w14546 # function call before comma missing argument list
    /w14547 # operator before comma has no effect
    /w14549 # operator before comma has no effect
    /w14555 # expression has no effect
    /w14619 # unknown warning number in pragma
    /w14640 # thread-unsafe static member initialisation
    /w14826 # sign-extending conversion
    /w14905 # wide string literal cast to LPSTR
    /w14906 # string literal cast to LPWSTR
    /w14928 # illegal copy-initialisation
    /external:W0)

function(sideman_warning_flags out_var)
    if(MSVC)
        set(flags ${SIDEMAN_MSVC_WARNINGS})
        if(SIDEMAN_WARNINGS_AS_ERRORS)
            list(APPEND flags /WX)
        endif()
    else()
        set(flags ${SIDEMAN_GNU_WARNINGS})
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            list(APPEND flags ${SIDEMAN_GCC_WARNINGS})
        elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            list(APPEND flags ${SIDEMAN_CLANG_WARNINGS})
        endif()
        if(SIDEMAN_WARNINGS_AS_ERRORS)
            list(APPEND flags -Werror)
        endif()
    endif()
    set(${out_var} ${flags} PARENT_SCOPE)
endfunction()

# Applies the warning flags to every C++ source of `target` that lives in this repository outside external/.
function(sideman_enable_warnings target)
    sideman_warning_flags(flags)
    get_target_property(sources ${target} SOURCES)
    get_target_property(source_dir ${target} SOURCE_DIR)
    foreach(source IN LISTS sources)
        if(source MATCHES "^\\$<")
            continue()
        endif()
        cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${source_dir}" NORMALIZE OUTPUT_VARIABLE path)
        cmake_path(IS_PREFIX PROJECT_SOURCE_DIR "${path}" NORMALIZE inside_project)
        cmake_path(IS_PREFIX SIDEMAN_EXTERNAL_DIR "${path}" NORMALIZE inside_external)
        cmake_path(IS_PREFIX PROJECT_BINARY_DIR "${path}" NORMALIZE generated)
        if(inside_project AND NOT inside_external AND NOT generated AND path MATCHES "\\.(cpp|cc|cxx|mm)$")
            set_property(SOURCE "${path}" TARGET_DIRECTORY ${target} APPEND PROPERTY COMPILE_OPTIONS ${flags})
        endif()
    endforeach()
endfunction()
