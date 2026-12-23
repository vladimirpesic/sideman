# sideman-common: code shared by the plugin and the engine (plan §9.2): storage locations, engine discovery,
# engine launcher and client, JSON, results, host position and tempo map.
#
# It is compiled against JUCE's headers only. JUCE module code is compiled into each final binary (engine, plugin,
# tests) that links the modules, so linking this library never duplicates JUCE symbols.

add_library(sideman-common STATIC
    AtomicFile.cpp
    DiscoveryFile.cpp
    EngineClient.cpp
    EngineLauncher.cpp
    HostContext.cpp
    JobTracker.cpp
    Json.cpp
    Sha256.cpp
    StateCodec.cpp
    StorageLocations.cpp
    TakeStore.cpp
    TempoMap.cpp
    Time.cpp)

target_include_directories(sideman-common PUBLIC
    "${PROJECT_SOURCE_DIR}/plugins"
    "${PROJECT_BINARY_DIR}/generated")
target_include_directories(sideman-common SYSTEM PUBLIC "${SIDEMAN_JUCE_MODULES_DIR}")
target_include_directories(sideman-common SYSTEM PRIVATE
    "${SIDEMAN_ACESTEP_DIR}/vendor/cpp-httplib"
    "${SIDEMAN_ACESTEP_DIR}/vendor/yyjson")
target_compile_definitions(sideman-common PUBLIC
    $<TARGET_PROPERTY:juce_core,INTERFACE_COMPILE_DEFINITIONS>
    # <windows.h> must not define min/max macros (they break std::numeric_limits<T>::max() and std::min).
    $<$<PLATFORM_ID:Windows>:NOMINMAX>)
target_link_libraries(sideman-common
    PRIVATE
        httplib
        yyjson
    PUBLIC
        juce::juce_recommended_config_flags)

sideman_enable_warnings(sideman-common)
