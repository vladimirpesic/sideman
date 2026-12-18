# sideman-engine: the shared background process that runs the models (plan §8.1, §8.3, §9.2).

juce_add_console_app(sideman-engine
    PRODUCT_NAME "${SIDEMAN_ENGINE_NAME}"
    VERSION "${SIDEMAN_VERSION}"
    COMPANY_NAME "${SIDEMAN_COMPANY_NAME}"
    COMPANY_COPYRIGHT "${SIDEMAN_COPYRIGHT}"
    BUNDLE_ID "${SIDEMAN_BUNDLE_ID}.engine"
    NEEDS_CURL TRUE
    NEEDS_WEB_BROWSER FALSE)

target_sources(sideman-engine PRIVATE
    src/app/Main.cpp)

# On Linux JUCE derives JUCE_USE_CURL=1 and JUCE_WEB_BROWSER=0 from the options above (plan §9.2). libcurl is loaded
# lazily and linked only as needed, so the engine starts without it and model downloads then report a clear error.
target_compile_definitions(sideman-engine PRIVATE
    JUCE_LOAD_CURL_SYMBOLS_LAZILY=1
    JUCE_DISABLE_JUCE_VERSION_PRINTING=1)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(sideman-engine PRIVATE "LINKER:--as-needed")
endif()

target_include_directories(sideman-engine PRIVATE "${PROJECT_BINARY_DIR}/generated")
target_include_directories(sideman-engine SYSTEM PRIVATE "${SIDEMAN_JUCE_MODULES_DIR}")

target_link_libraries(sideman-engine
    PRIVATE
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# The engine lives beside the ggml backend modules, which acestep.cpp writes to the build root and which ggml loads
# from the executable's directory.
set_target_properties(sideman-engine PROPERTIES
    OUTPUT_NAME "${SIDEMAN_ENGINE_NAME}"
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

sideman_enable_warnings(sideman-engine)

if(SIDEMAN_BUILD_TESTS)
    add_subdirectory(tests)
endif()
