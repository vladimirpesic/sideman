# Third-party dependencies, all pinned submodules under external/ (plan §7; pins checked by tools/ci/verify_pins.py).
# Each dependency is added here when the first Sideman target that uses it exists.

set(SIDEMAN_EXTERNAL_DIR "${PROJECT_SOURCE_DIR}/external")

foreach(submodule JUCE acestep.cpp acestep.cpp/ggml Catch2 clap-juce-extensions clap-juce-extensions/clap-libs/clap
                  clap-juce-extensions/clap-libs/clap-helpers)
    if(NOT EXISTS "${SIDEMAN_EXTERNAL_DIR}/${submodule}/CMakeLists.txt")
        message(FATAL_ERROR "Submodule external/${submodule} is missing. Run: git submodule update --init --recursive")
    endif()
endforeach()

# --- JUCE 9 (F-02) -----------------------------------------------------------------------------------------------------
add_subdirectory("${SIDEMAN_EXTERNAL_DIR}/JUCE" "${PROJECT_BINARY_DIR}/external/JUCE" EXCLUDE_FROM_ALL)
set(SIDEMAN_JUCE_MODULES_DIR "${SIDEMAN_EXTERNAL_DIR}/JUCE/modules")

# --- CLAP: clap-juce-extensions with the CLAP SDK and clap-helpers (F-18) -------------------------------------------------
# The plugin's CLAP format and the test host's CLAP path (plan §9.2). JUCE must exist first.
if(SIDEMAN_BUILD_PLUGINS)
    set(CLAP_JUCE_EXTENSIONS_BUILD_EXAMPLES OFF CACHE BOOL "clap-juce-extensions: build the example plugins")
    add_subdirectory("${SIDEMAN_EXTERNAL_DIR}/clap-juce-extensions" "${PROJECT_BINARY_DIR}/external/clap-juce-extensions"
        EXCLUDE_FROM_ALL)
    # Third-party headers: code that includes them sees them as system headers, as with JUCE and ggml.
    foreach(target clap clap-helpers clap_juce_extensions clap_juce_sources)
        get_target_property(directories ${target} INTERFACE_INCLUDE_DIRECTORIES)
        set_property(TARGET ${target} APPEND PROPERTY INTERFACE_SYSTEM_INCLUDE_DIRECTORIES ${directories})
    endforeach()
endif()

# --- acestep.cpp and ggml (F-04, plan §9.4) ------------------------------------------------------------------------------

# acestep-core compiles a copy of src/pipeline-synth-ops.cpp whose float reader uses acestep.cpp's own parser with every
# libc++ (ADR-061).
function(sideman_acestep_portable_float_parser)
    set(original "${SIDEMAN_ACESTEP_DIR}/src/pipeline-synth-ops.cpp")
    set(copy "${SIDEMAN_ACESTEP_BINARY_DIR}/sideman/pipeline-synth-ops.cpp")
    set(guard "#if defined(_LIBCPP_VERSION) && _LIBCPP_VERSION < 200000")
    file(READ "${original}" text)
    string(FIND "${text}" "${guard}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "acestep.cpp's float reader in ${original} changed; review ADR-061 for the new pin.")
    endif()
    string(REPLACE "${guard}" "#if defined(_LIBCPP_VERSION)" text "${text}")
    set(existing "")
    if(EXISTS "${copy}")
        file(READ "${copy}" existing)
    endif()
    if(NOT existing STREQUAL text)
        file(WRITE "${copy}" "${text}")
    endif()
    get_target_property(sources acestep-core SOURCES)
    list(TRANSFORM sources REPLACE "^src/pipeline-synth-ops\\.cpp$" "${copy}")
    if(NOT "${copy}" IN_LIST sources)
        message(FATAL_ERROR "acestep-core no longer lists src/pipeline-synth-ops.cpp; review ADR-061 for the new pin.")
    endif()
    set_property(TARGET acestep-core PROPERTY SOURCES ${sources})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
endfunction()
# cpp-httplib sends with no flags, so on Linux a send on a connection the peer has closed raises SIGPIPE, which ends
# the process: in the plugin, the host. Every send carries MSG_NOSIGNAL instead (macOS: SO_NOSIGPIPE on the plugin's
# sockets, plugins/common/EngineClient.cpp; Windows has no SIGPIPE).
function(sideman_httplib_without_sigpipe)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_definitions(httplib PUBLIC CPPHTTPLIB_SEND_FLAGS=MSG_NOSIGNAL)
    endif()
endfunction()

set(SIDEMAN_ACESTEP_DIR "${SIDEMAN_EXTERNAL_DIR}/acestep.cpp")
set(SIDEMAN_ACESTEP_BINARY_DIR "${PROJECT_BINARY_DIR}/external/acestep.cpp")

if(SIDEMAN_BUILD_ENGINE OR SIDEMAN_BUILD_ACESTEP_TOOLS)
    # ggml is never built for the build machine's CPU: release binaries must run on every supported machine.
    if(GGML_NATIVE)
        message(FATAL_ERROR "GGML_NATIVE must be OFF (plan §9.4); configure with a preset from CMakePresets.json.")
    endif()
    set(GGML_NATIVE OFF CACHE BOOL "ggml: optimize the build for the current system")
    # Engines use ggml's own thread pool: OpenMP measured no faster (ADR-043) and would add a runtime library to ship
    # (libgomp on Linux, vcomp140.dll on Windows; Apple Clang has none).
    if(GGML_OPENMP)
        message(FATAL_ERROR "GGML_OPENMP must be OFF (ADR-043); configure with a preset from CMakePresets.json.")
    endif()
    set(GGML_OPENMP OFF CACHE BOOL "ggml: use OpenMP")

    # acestep.cpp resolves its ggml checkout from CMAKE_SOURCE_DIR unless GGML_SOURCE_DIR is already cached (ADR-024).
    set(GGML_SOURCE_DIR "${SIDEMAN_ACESTEP_DIR}/ggml" CACHE PATH "ggml source tree")

    # Backends loaded at run time (GGML_BACKEND_DL) require ggml itself to be a shared library; everything else in the
    # project stays static, so BUILD_SHARED_LIBS is set only while acestep.cpp and ggml are added.
    if(GGML_BACKEND_DL)
        set(BUILD_SHARED_LIBS ON)
    else()
        set(BUILD_SHARED_LIBS OFF)
    endif()
    # The numeric kernels are optimised in Debug builds too (GCC and Clang): unoptimised, a take on the processor takes
    # ten times as long, which makes the real-model tests and the editor preview impractical on the development
    # machine. Sideman's own code keeps its Debug flags; the directory's options are restored after acestep.cpp.
    get_directory_property(sideman_saved_compile_options COMPILE_OPTIONS)
    if(NOT MSVC)
        add_compile_options($<$<CONFIG:Debug>:-O2>)
    endif()
    add_subdirectory("${SIDEMAN_ACESTEP_DIR}" "${SIDEMAN_ACESTEP_BINARY_DIR}" EXCLUDE_FROM_ALL)
    set_directory_properties(PROPERTIES COMPILE_OPTIONS "${sideman_saved_compile_options}")
    unset(BUILD_SHARED_LIBS)
    sideman_httplib_without_sigpipe()

    # acestep.cpp adds its own source and binary directories through CMAKE_SOURCE_DIR and CMAKE_BINARY_DIR, which point at
    # Sideman's directories when it is a subproject. Its headers include "mp3/…" from its root and "version.h" from its
    # binary directory, so both are added to the targets Sideman builds (ADR-024).
    foreach(target acestep-core ace-understand ace-synth)
        target_include_directories(${target} PRIVATE
            "${SIDEMAN_ACESTEP_DIR}/src"
            "${SIDEMAN_ACESTEP_DIR}"
            "${SIDEMAN_ACESTEP_BINARY_DIR}")
    endforeach()

    # acestep.cpp reads floats with std::from_chars on libc++ 20 and later (src/pipeline-synth-ops.cpp), which Apple's
    # libc++ provides only from macOS 26, while Sideman supports macOS 11 (ADR-061). On Apple, acestep-core compiles a
    # copy of that file, made at configure time from the pinned one, that keeps acestep.cpp's own locale-independent
    # parser for every libc++. Configuring fails when a new pin no longer has the guard this relies on.
    if(APPLE)
        sideman_acestep_portable_float_parser()
    endif()

    # Developer tools (plan §9.2): ace-understand records song captions (P1.3, fixtures); ace-synth times generation
    # (P3.1 measurements).
    if(SIDEMAN_BUILD_ACESTEP_TOOLS)
        set_target_properties(ace-understand ace-synth PROPERTIES EXCLUDE_FROM_ALL FALSE)
    endif()
else()
    # Without the engine, only the HTTP and JSON libraries acestep.cpp vendors are needed (by sideman-common); they are
    # built the way acestep.cpp builds them, without configuring acestep.cpp and ggml.
    add_library(httplib STATIC "${SIDEMAN_ACESTEP_DIR}/vendor/cpp-httplib/httplib.cpp")
    target_include_directories(httplib PUBLIC "${SIDEMAN_ACESTEP_DIR}/vendor/cpp-httplib")
    sideman_httplib_without_sigpipe()
    add_library(yyjson STATIC "${SIDEMAN_ACESTEP_DIR}/vendor/yyjson/yyjson.c")
    target_include_directories(yyjson PUBLIC "${SIDEMAN_ACESTEP_DIR}/vendor/yyjson")
    foreach(library httplib yyjson)
        if(MSVC)
            target_compile_options(${library} PRIVATE /w)
        else()
            target_compile_options(${library} PRIVATE -w)
        endif()
    endforeach()
    if(WIN32)
        target_link_libraries(httplib PRIVATE ws2_32)
    endif()
endif()

# --- r8brain-free-src (sample-rate conversion, MIT; plan §7, task P4.1) ------------------------------------------------
# Built with its own C interface (DLL/r8bsrc.cpp as a plain object file: R8BSRC_DECL empty), which is all Sideman calls,
# so r8brain's templates are compiled only here (ADR-046).
add_library(sideman-r8brain STATIC
    "${SIDEMAN_EXTERNAL_DIR}/r8brain-free-src/r8bbase.cpp"
    "${SIDEMAN_EXTERNAL_DIR}/r8brain-free-src/DLL/r8bsrc.cpp")
target_include_directories(sideman-r8brain SYSTEM PUBLIC "${SIDEMAN_EXTERNAL_DIR}/r8brain-free-src/DLL")
target_include_directories(sideman-r8brain PRIVATE "${SIDEMAN_EXTERNAL_DIR}/r8brain-free-src")
target_compile_definitions(sideman-r8brain PUBLIC "R8BSRC_DECL=")
set_target_properties(sideman-r8brain PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(sideman-r8brain PRIVATE /w)
else()
    target_compile_options(sideman-r8brain PRIVATE -w)
endif()

# --- Catch2 (F-10) ------------------------------------------------------------------------------------------------------
if(SIDEMAN_BUILD_TESTS)
    add_subdirectory("${SIDEMAN_EXTERNAL_DIR}/Catch2" "${PROJECT_BINARY_DIR}/external/Catch2" EXCLUDE_FROM_ALL)
    list(APPEND CMAKE_MODULE_PATH "${SIDEMAN_EXTERNAL_DIR}/Catch2/extras")
    include(Catch)
endif()
