# sideman-engine: the shared background process that runs the models (plan §8.1, §8.3, §9.2).

# The engine's code, as a library so that its unit tests link exactly what ships. Compiled against JUCE's headers;
# JUCE module code is compiled into the executables (see plugins/common/CMakeLists.txt).
# The API's JSON Schemas (engine/src/http/schemas/) are embedded as text; editing a schema re-runs the configuration.
file(GLOB sideman_engine_schemas CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/http/schemas/*.json")
list(SORT sideman_engine_schemas)
set(SIDEMAN_SCHEMA_ENTRIES "")
foreach(schema IN LISTS sideman_engine_schemas)
    file(READ "${schema}" schema_text)
    get_filename_component(schema_name "${schema}" NAME)
    string(LENGTH "${schema_text}" schema_length)
    if(schema_length GREATER 16000)
        # MSVC limits one string literal to 16 KB.
        message(FATAL_ERROR "${schema_name} is larger than 16 000 bytes; split it with $defs")
    endif()
    string(APPEND SIDEMAN_SCHEMA_ENTRIES
        "        SchemaText{\"${schema_name}\", R\"sideman_schema(${schema_text})sideman_schema\"},\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${schema}")
endforeach()
configure_file(src/http/SchemaTexts.cpp.in "${CMAKE_CURRENT_BINARY_DIR}/generated/SchemaTexts.cpp" @ONLY)

# The model manifest (task P0.7) is embedded the same way; the engine downloads only what it lists (plan §8.9).
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/models/manifest.json" SIDEMAN_MANIFEST_TEXT)
string(LENGTH "${SIDEMAN_MANIFEST_TEXT}" manifest_length)
if(manifest_length GREATER 16000)
    message(FATAL_ERROR "engine/models/manifest.json is larger than 16 000 bytes, the limit of one MSVC string literal")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/models/manifest.json")
configure_file(src/models/EmbeddedManifest.cpp.in "${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedManifest.cpp" @ONLY)

# The prompt library (plan §6.3: vocabulary, templates, guidance) and its schemas are built into the engine.
include("${PROJECT_SOURCE_DIR}/cmake/EmbedText.cmake")
# The transcriber's instrument profiles (plan §8.10.4) are embedded with them.
file(GLOB sideman_prompt_files CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/prompts/*.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/prompts/schema/*.json")
list(SORT sideman_prompt_files)
sideman_embed_text_files("${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedTexts.cpp" ${sideman_prompt_files}
    "${CMAKE_CURRENT_SOURCE_DIR}/transcribe/instrument_profiles.json")

# The transcriber's weights (plan §8.10.3, task P8.1), checked against their recorded SHA-256 and embedded.
set(sideman_transcriber_weights "${CMAKE_CURRENT_SOURCE_DIR}/transcribe/basic_pitch.weights")
file(SHA256 "${sideman_transcriber_weights}" sideman_weights_sha256)
file(STRINGS "${sideman_transcriber_weights}.sha256" sideman_weights_record LIMIT_COUNT 1)
string(SUBSTRING "${sideman_weights_record}" 0 64 sideman_weights_expected)
if(NOT sideman_weights_sha256 STREQUAL sideman_weights_expected)
    message(FATAL_ERROR "engine/transcribe/basic_pitch.weights does not match basic_pitch.weights.sha256")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${sideman_transcriber_weights}" "${sideman_transcriber_weights}.sha256")
juce_add_binary_data(sideman-transcriber-weights
    HEADER_NAME TranscriberWeights.h
    NAMESPACE TranscriberWeights
    SOURCES "${sideman_transcriber_weights}")

add_library(sideman-engine-core STATIC
    src/ace/AceAdapter.cpp
    src/app/Backends.cpp
    src/app/EngineApp.cpp
    src/app/InstanceLock.cpp
    src/app/KeyCommand.cpp
    src/app/Log.cpp
    src/app/SessionToken.cpp
    src/app/StandardErrorCapture.cpp
    src/audio/Dominance.cpp
    src/audio/KeyEstimator.cpp
    src/audio/Loudness.cpp
    src/audio/Onsets.cpp
    src/audio/PostProcess.cpp
    src/audio/Resampler.cpp
    src/audio/Tempo.cpp
    src/audio/WavFile.cpp
    src/http/Auth.cpp
    src/http/HttpServer.cpp
    src/http/JobRoutes.cpp
    src/http/JsonSchema.cpp
    src/http/ModelRoutes.cpp
    src/http/PromptRoutes.cpp
    src/http/Schemas.cpp
    src/http/SystemRoutes.cpp
    src/jobs/AudioJobs.cpp
    src/jobs/GenerationRequest.cpp
    src/jobs/Scheduler.cpp
    src/jobs/TranscribeJob.cpp
    src/models/Downloader.cpp
    src/models/Manifest.cpp
    src/models/ModelDownloads.cpp
    src/models/ModelManager.cpp
    src/prompts/EmbeddedTexts.cpp
    src/prompts/Guidance.cpp
    src/prompts/PolishFilter.cpp
    src/prompts/Suggestions.cpp
    src/prompts/Templates.cpp
    src/prompts/Vocabulary.cpp
    src/storage/CacheStore.cpp
    src/storage/PathGuard.cpp
    src/system/Hardware.cpp
    src/system/Settings.cpp
    src/system/Tiers.cpp
    src/system/Timings.cpp
    src/transcribe/FrontEnd.cpp
    src/transcribe/Network.cpp
    src/transcribe/NoteCreation.cpp
    src/transcribe/TakeNotes.cpp
    src/transcribe/Transcriber.cpp
    src/transcribe/Weights.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/generated/SchemaTexts.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedManifest.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedTexts.cpp")

target_include_directories(sideman-engine-core PUBLIC src)
# acestep.cpp's headers (src/, and its root and binary directory for "mp3/…" and version.h, ADR-024) are third-party
# code: included as system headers so that Sideman's warnings apply to Sideman's code only.
target_include_directories(sideman-engine-core SYSTEM PRIVATE
    "${SIDEMAN_ACESTEP_DIR}/vendor/cpp-httplib"
    "${GGML_SOURCE_DIR}/include"
    "${SIDEMAN_ACESTEP_DIR}/src"
    "${SIDEMAN_ACESTEP_DIR}"
    "${SIDEMAN_ACESTEP_BINARY_DIR}"
    "${SIDEMAN_EXTERNAL_DIR}/signalsmith-stretch/include"
    "${SIDEMAN_EXTERNAL_DIR}/signalsmith-linear/include")
# acestep.cpp builds ggml with GGML_MAX_NAME=128; code that includes ggml headers must agree (ADR-024).
target_compile_definitions(sideman-engine-core PRIVATE GGML_MAX_NAME=128)
target_link_libraries(sideman-engine-core
    PUBLIC
        sideman-common
        sideman-notation
    PRIVATE
        acestep-core
        sideman-r8brain
        sideman-transcriber-weights
        httplib
        ggml
        ggml-base)
if(WIN32)
    target_link_libraries(sideman-engine-core PRIVATE bcrypt)
elseif(APPLE)
    # NSURLIsExcludedFromBackupKey for the models folder (plan §8.9).
    target_link_libraries(sideman-engine-core PRIVATE "-framework CoreFoundation")
endif()
sideman_enable_warnings(sideman-engine-core)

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

target_link_libraries(sideman-engine
    PRIVATE
        sideman-engine-core
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# The engine lives beside ggml's shared libraries and backend modules, which acestep.cpp writes to the build root and
# which ggml loads from the executable's directory; it finds the libraries relative to itself (plan §9.4).
set_target_properties(sideman-engine PROPERTIES
    OUTPUT_NAME "${SIDEMAN_ENGINE_NAME}"
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}"
    BUILD_RPATH_USE_ORIGIN ON
    INSTALL_RPATH "$ORIGIN")

sideman_enable_warnings(sideman-engine)

if(SIDEMAN_BUILD_TESTS)
    add_subdirectory(tests)
endif()
