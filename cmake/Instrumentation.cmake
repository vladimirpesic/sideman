# Sanitizer, coverage and fuzzing instrumentation for the Linux Clang presets (plan §9.3, §10.5, §10.6, T10).
# Instrumentation applies to every target, third-party code included: ThreadSanitizer needs all code instrumented,
# and AddressSanitizer reports are only reliable when allocations in dependencies are instrumented too.
# Included before the dependencies are added, so the flags reach them.

set(SIDEMAN_SANITIZERS "" CACHE STRING "Sanitizers to enable: address;undefined or thread")
option(SIDEMAN_COVERAGE "Instrument for llvm-cov source-based coverage (Clang)" OFF)
option(SIDEMAN_FUZZ "Instrument for libFuzzer with AddressSanitizer and UndefinedBehaviorSanitizer (Clang)" OFF)

set(sideman_allowed_sanitizers address undefined thread)
foreach(sanitizer IN LISTS SIDEMAN_SANITIZERS)
    if(NOT sanitizer IN_LIST sideman_allowed_sanitizers)
        message(FATAL_ERROR "SIDEMAN_SANITIZERS: unknown sanitizer '${sanitizer}' (allowed: ${sideman_allowed_sanitizers}).")
    endif()
endforeach()
if("thread" IN_LIST SIDEMAN_SANITIZERS AND ("address" IN_LIST SIDEMAN_SANITIZERS OR SIDEMAN_FUZZ))
    message(FATAL_ERROR "ThreadSanitizer cannot be combined with AddressSanitizer or fuzzing.")
endif()
if((SIDEMAN_COVERAGE OR SIDEMAN_FUZZ) AND NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "SIDEMAN_COVERAGE and SIDEMAN_FUZZ need Clang (use the coverage or fuzz preset).")
endif()
if((SIDEMAN_SANITIZERS OR SIDEMAN_COVERAGE OR SIDEMAN_FUZZ) AND MSVC)
    message(FATAL_ERROR "Sanitizer, coverage and fuzz builds are Linux Clang variants (plan §9.3).")
endif()

set(sideman_instrumentation_flags "")
if(SIDEMAN_FUZZ)
    list(APPEND sideman_instrumentation_flags -fsanitize=fuzzer-no-link,address,undefined)
elseif(SIDEMAN_SANITIZERS)
    list(JOIN SIDEMAN_SANITIZERS "," sanitizer_list)
    list(APPEND sideman_instrumentation_flags -fsanitize=${sanitizer_list})
endif()
if(SIDEMAN_FUZZ OR "undefined" IN_LIST SIDEMAN_SANITIZERS)
    list(APPEND sideman_instrumentation_flags -fno-sanitize-recover=all)
endif()
if(sideman_instrumentation_flags)
    list(APPEND sideman_instrumentation_flags -fno-omit-frame-pointer)
    add_compile_options(${sideman_instrumentation_flags})
    add_link_options(${sideman_instrumentation_flags})
    message(STATUS "Sideman instrumentation: ${sideman_instrumentation_flags}")

    # The plugin is a shared library linked with --no-undefined and loaded into instrumented hosts (the test host), so
    # every binary uses the shared sanitizer runtime, found through a run path to Clang's runtime folder.
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        if("thread" IN_LIST SIDEMAN_SANITIZERS)
            set(runtime_library libclang_rt.tsan-x86_64.so)
        else()
            set(runtime_library libclang_rt.asan-x86_64.so)
        endif()
        execute_process(COMMAND "${CMAKE_CXX_COMPILER}" "-print-file-name=${runtime_library}"
            OUTPUT_VARIABLE runtime_path OUTPUT_STRIP_TRAILING_WHITESPACE)
        if(NOT IS_ABSOLUTE "${runtime_path}" OR NOT EXISTS "${runtime_path}")
            message(FATAL_ERROR "Clang's shared sanitizer runtime ${runtime_library} was not found.")
        endif()
        cmake_path(GET runtime_path PARENT_PATH runtime_directory)
        add_link_options(-shared-libsan "LINKER:-rpath,${runtime_directory}")
    endif()
endif()

if(SIDEMAN_COVERAGE)
    add_compile_options(-fprofile-instr-generate -fcoverage-mapping)
    add_link_options(-fprofile-instr-generate)
    message(STATUS "Sideman instrumentation: source-based coverage")
endif()

# JUCE 9.0.7 passes its FLAC callbacks to the libFLAC it bundles with parameter types of its own namespace, so libFLAC
# calls them through pointers of another function type, which -fsanitize=function reports (ADR-059). Only that check is
# left out, only for JUCE's audio-formats module (one source file, holding that libFLAC), only in sanitizer builds.
# Call it in each directory whose targets link juce_audio_formats: source file properties are per directory.
function(sideman_juce_flac_without_function_check)
    if("undefined" IN_LIST SIDEMAN_SANITIZERS OR SIDEMAN_FUZZ)
        set_source_files_properties("${SIDEMAN_JUCE_MODULES_DIR}/juce_audio_formats/juce_audio_formats.cpp"
            PROPERTIES COMPILE_OPTIONS "-fno-sanitize=function")
    endif()
endfunction()
