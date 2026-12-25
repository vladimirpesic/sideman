# Engine tests (plan §10.2): T1 unit tests of the engine's modules and T2 integration tests that run the real engine
# binary.

sideman_add_catch2_tests(sideman-engine-unit-tests
    LABEL unit
    PREFIX engine
    SOURCES
        unit/AudioTests.cpp
        unit/DominanceTests.cpp
        unit/EngineUnitTests.cpp
        unit/GenerationRequestTests.cpp
        unit/GuidanceTests.cpp
        unit/PolishFilterTests.cpp
        unit/JobSystemTests.cpp
        unit/KeyEstimatorTests.cpp
        unit/LoudnessTests.cpp
        unit/ModelTests.cpp
        unit/NoteCreationTests.cpp
        unit/NotesSchemaTests.cpp
        unit/StorageTests.cpp
        unit/SuggestionTests.cpp
        unit/SystemTests.cpp
        unit/TakeNotesTests.cpp
        unit/TemplateTests.cpp
        unit/TimingTests.cpp
        unit/TranscriberTests.cpp
        unit/VocabularyTests.cpp
    LIBRARIES
        sideman-engine-core
        ggml
        ggml-base)
# The unit tests call ggml directly; ggml headers must see the definition acestep.cpp builds ggml with (ADR-024).
target_include_directories(sideman-engine-unit-tests SYSTEM PRIVATE "${GGML_SOURCE_DIR}/include")
target_compile_definitions(sideman-engine-unit-tests PRIVATE
    GGML_MAX_NAME=128
    SIDEMAN_TEST_ENGINE_DIRECTORY="$<TARGET_FILE_DIR:sideman-engine>"
    SIDEMAN_TEST_DATA_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}/data"
    SIDEMAN_TEST_FIXTURES_DIRECTORY="${PROJECT_SOURCE_DIR}/fixtures")
# The backends each build must provide (P3.1): Metal on macOS arm64, the Vulkan module beside the engine where it is
# built with Vulkan (it registers wherever a Vulkan device is present).
if(GGML_METAL)
    target_compile_definitions(sideman-engine-unit-tests PRIVATE SIDEMAN_TEST_EXPECT_METAL=1)
endif()
if(GGML_VULKAN AND GGML_BACKEND_DL)
    target_compile_definitions(sideman-engine-unit-tests PRIVATE
        SIDEMAN_TEST_VULKAN_MODULE="$<TARGET_FILE_NAME:ggml-vulkan>")
endif()
# Windows finds a program's DLLs in its own folder, not through an rpath: when ggml is a shared library, its DLLs go
# beside the test program.
if(WIN32 AND GGML_BACKEND_DL)
    add_custom_command(TARGET sideman-engine-unit-tests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_RUNTIME_DLLS:sideman-engine-unit-tests>" "$<TARGET_FILE_DIR:sideman-engine-unit-tests>"
        COMMAND_EXPAND_LISTS
        VERBATIM)
endif()

# T3a accuracy tests (plan §10.3): the transcriber on every pitched fixture stem against its exact notes
# (ctest -L accuracy; optimised builds take about a minute).
sideman_add_catch2_tests(sideman-engine-accuracy-tests
    LABEL accuracy
    PREFIX engine
    SOURCES
        accuracy/TranscriptionAccuracyTests.cpp
    LIBRARIES
        sideman-engine-core)
target_compile_definitions(sideman-engine-accuracy-tests PRIVATE
    SIDEMAN_TEST_DATA_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}/data"
    SIDEMAN_TEST_FIXTURES_DIRECTORY="${PROJECT_SOURCE_DIR}/fixtures")

# T3 real-model tests (plan §10.2): the real model files, on the processor; Linux nightly and on demand
# (ctest -L realmodel). The models come from SIDEMAN_TEST_MODELS_DIR or Sideman's models folder.
sideman_add_catch2_tests(sideman-engine-realmodel-tests
    LABEL realmodel
    PREFIX engine
    SOURCES
        realmodel/AceAdapterTests.cpp
        realmodel/AudioJobRealModelTests.cpp
    LIBRARIES
        sideman-engine-core
        sideman-common
        httplib
        ggml
        ggml-base)
target_include_directories(sideman-engine-realmodel-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/integration")
target_include_directories(sideman-engine-realmodel-tests SYSTEM PRIVATE "${SIDEMAN_ACESTEP_DIR}/vendor/cpp-httplib")
target_compile_definitions(sideman-engine-realmodel-tests PRIVATE
    GGML_MAX_NAME=128
    SIDEMAN_TEST_ENGINE_DIRECTORY="$<TARGET_FILE_DIR:sideman-engine>"
    SIDEMAN_TEST_ENGINE_PATH="$<TARGET_FILE:sideman-engine>"
    SIDEMAN_TEST_FIXTURES_DIRECTORY="${PROJECT_SOURCE_DIR}/fixtures"
    SIDEMAN_TEST_OUTPUT_DIRECTORY="${PROJECT_BINARY_DIR}/test-output/notation")
add_dependencies(sideman-engine-realmodel-tests sideman-engine)
if(WIN32 AND GGML_BACKEND_DL)
    add_custom_command(TARGET sideman-engine-realmodel-tests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_RUNTIME_DLLS:sideman-engine-realmodel-tests>" "$<TARGET_FILE_DIR:sideman-engine-realmodel-tests>"
        COMMAND_EXPAND_LISTS
        VERBATIM)
endif()

sideman_add_catch2_tests(sideman-engine-integration-tests
    LABEL integration
    PREFIX engine
    SOURCES
        integration/AudioJobTests.cpp
        integration/CacheCleanupTests.cpp
        integration/EngineProcessTests.cpp
        integration/EngineRecoveryTests.cpp
        integration/ModelDownloadTests.cpp
        integration/PromptRouteTests.cpp
    LIBRARIES
        sideman-engine-core
        sideman-common
        httplib)
target_include_directories(sideman-engine-integration-tests SYSTEM PRIVATE "${SIDEMAN_ACESTEP_DIR}/vendor/cpp-httplib")
target_compile_definitions(sideman-engine-integration-tests PRIVATE
    SIDEMAN_TEST_ENGINE_PATH="$<TARGET_FILE:sideman-engine>"
    SIDEMAN_TEST_FIXTURES_DIRECTORY="${PROJECT_SOURCE_DIR}/fixtures")
add_dependencies(sideman-engine-integration-tests sideman-engine)

# The free-space check of the model downloader against a real RAM disk of 16 MiB (Linux; plan §10.1). The test case
# is hidden from the default run and needs the wrapper, which mounts the RAM disk without administrator rights.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_test(NAME engine.models.small_volume
        COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/run_on_small_volume.sh"
            "$<TARGET_FILE:sideman-engine-integration-tests>" "[.small-volume]")
    set_tests_properties(engine.models.small_volume PROPERTIES LABELS integration)
endif()

# The engine's command line.
string(REGEX REPLACE "([][+.*?()^$|\\\\])" "\\\\\\1" escaped_version "${SIDEMAN_VERSION_STRING}")

add_test(NAME engine.cli.version COMMAND sideman-engine --version)
set_tests_properties(engine.cli.version PROPERTIES
    LABELS integration
    PASS_REGULAR_EXPRESSION "^${SIDEMAN_ENGINE_NAME} ${escaped_version} \\(protocol ${SIDEMAN_ENGINE_PROTOCOL}\\)\n$")

add_test(NAME engine.cli.help COMMAND sideman-engine --help)
set_tests_properties(engine.cli.help PROPERTIES
    LABELS integration
    PASS_REGULAR_EXPRESSION "Usage: ${SIDEMAN_ENGINE_NAME} \\[--idle-timeout <seconds>\\] \\[--study\\] \\| --probe \\| --estimate-key <wav> \\[options\\] \\| --version \\| --help")
