cmake_minimum_required(VERSION 3.22...4.2)

include(cmake/Product.cmake)

project(Sideman
    VERSION ${SIDEMAN_VERSION}
    DESCRIPTION "AI session player plugin"
    HOMEPAGE_URL "https://github.com/vladimirpesic/sideman"
    LANGUAGES C CXX)

if(NOT PROJECT_IS_TOP_LEVEL)
    message(FATAL_ERROR "Sideman must be configured as the top-level project.")
endif()

option(SIDEMAN_BUILD_ENGINE "Build sideman-engine (OFF: embed the prebuilt engine in SIDEMAN_ENGINE_PREBUILT_DIR)" ON)
option(SIDEMAN_BUILD_PLUGINS "Build the plugin and its test host" ON)
set(SIDEMAN_ENGINE_PREBUILT_DIR "" CACHE PATH "Prebuilt engine folder embedded when SIDEMAN_BUILD_ENGINE is OFF")
option(SIDEMAN_BUILD_TESTS "Build the tests and register them with CTest" ON)
option(SIDEMAN_BUILD_ACESTEP_TOOLS "Build the acestep.cpp developer tools (ace-understand, ace-synth)" OFF)
option(SIDEMAN_WARNINGS_AS_ERRORS "Treat compiler warnings in Sideman's own sources as errors" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT SIDEMAN_BUILD_ENGINE AND NOT SIDEMAN_BUILD_PLUGINS)
    message(FATAL_ERROR "Nothing to build: SIDEMAN_BUILD_ENGINE and SIDEMAN_BUILD_PLUGINS are both OFF.")
endif()
if(SIDEMAN_BUILD_PLUGINS AND NOT SIDEMAN_BUILD_ENGINE AND NOT IS_DIRECTORY "${SIDEMAN_ENGINE_PREBUILT_DIR}")
    message(FATAL_ERROR "SIDEMAN_BUILD_ENGINE is OFF: set SIDEMAN_ENGINE_PREBUILT_DIR to the prebuilt engine folder.")
endif()

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    message(FATAL_ERROR "Set CMAKE_BUILD_TYPE or configure with a preset from CMakePresets.json.")
endif()

sideman_generate_product_header("${PROJECT_BINARY_DIR}")
message(STATUS "Sideman ${SIDEMAN_VERSION_STRING} (engine protocol ${SIDEMAN_ENGINE_PROTOCOL})")

include(cmake/CompilerWarnings.cmake)
include(cmake/Instrumentation.cmake)
include(cmake/Dependencies.cmake)
include(cmake/EmbedEngine.cmake)

if(SIDEMAN_BUILD_TESTS)
    enable_testing()
    include(cmake/Testing.cmake)
endif()

add_subdirectory(notation)
add_subdirectory(plugins)
if(SIDEMAN_BUILD_ENGINE)
    add_subdirectory(engine)
endif()
if(SIDEMAN_FUZZ)
    add_subdirectory(fuzz)
endif()
if(SIDEMAN_BUILD_TESTS)
    add_subdirectory(tools/fixtures)
    add_subdirectory(tools/models)
    add_subdirectory(tools/prompts)
    add_subdirectory(tools/release)
endif()
