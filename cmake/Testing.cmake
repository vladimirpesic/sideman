# Test executables (plan §10). Catch2 v3 test programs built as JUCE console apps, registered test case by test case
# with CTest and labelled by tier (unit, integration, hostload, …; plan §9.3).

# sideman_add_catch2_tests(<target> LABEL <label> PREFIX <prefix> SOURCES <file>... [LIBRARIES <target>...])
function(sideman_add_catch2_tests target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "LABEL;PREFIX;FIXTURE" "SOURCES;LIBRARIES")
    if(NOT arg_LABEL OR NOT arg_PREFIX OR NOT arg_SOURCES)
        message(FATAL_ERROR "sideman_add_catch2_tests(${target}): LABEL, PREFIX and SOURCES are required")
    endif()

    juce_add_console_app(${target} PRODUCT_NAME "${target}")
    target_sources(${target} PRIVATE ${arg_SOURCES})
    target_compile_definitions(${target} PRIVATE JUCE_DISABLE_JUCE_VERSION_PRINTING=1)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/plugins/tests/support")
    target_include_directories(${target} SYSTEM PRIVATE
        "${SIDEMAN_EXTERNAL_DIR}/Catch2/src"
        "${PROJECT_BINARY_DIR}/external/Catch2/generated-includes")
    target_link_libraries(${target}
        PRIVATE
            ${arg_LIBRARIES}
            juce::juce_core
            Catch2::Catch2WithMain
        PUBLIC
            juce::juce_recommended_config_flags)
    sideman_enable_warnings(${target})

    # FIXTURE names a fixture the tests set up, for checks that read what they write (FIXTURES_REQUIRED).
    set(properties LABELS "${arg_LABEL}")
    if(arg_FIXTURE)
        list(APPEND properties FIXTURES_SETUP "${arg_FIXTURE}")
    endif()
    catch_discover_tests(${target}
        TEST_PREFIX "${arg_PREFIX}."
        DISCOVERY_MODE PRE_TEST
        PROPERTIES ${properties})
endfunction()
