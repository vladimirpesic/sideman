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

option(SIDEMAN_BUILD_TESTS "Build the tests and register them with CTest" ON)
option(SIDEMAN_BUILD_ACESTEP_TOOLS "Build the acestep.cpp developer tools (ace-understand)" OFF)
option(SIDEMAN_WARNINGS_AS_ERRORS "Treat compiler warnings in Sideman's own sources as errors" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    message(FATAL_ERROR "Set CMAKE_BUILD_TYPE or configure with a preset from CMakePresets.json.")
endif()

sideman_generate_product_header("${PROJECT_BINARY_DIR}")
message(STATUS "Sideman ${SIDEMAN_VERSION_STRING} (engine protocol ${SIDEMAN_ENGINE_PROTOCOL})")

include(cmake/CompilerWarnings.cmake)
include(cmake/Instrumentation.cmake)
include(cmake/Dependencies.cmake)

if(SIDEMAN_BUILD_TESTS)
    enable_testing()
endif()

add_subdirectory(engine)
