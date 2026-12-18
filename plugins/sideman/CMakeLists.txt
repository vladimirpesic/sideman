# The Sideman plugin (plan §8.2, §9.2): VST3 on all platforms, AU on macOS.

set(sideman_formats VST3)
if(APPLE)
    list(APPEND sideman_formats AU)
endif()

juce_add_plugin(Sideman
    PRODUCT_NAME "${SIDEMAN_PRODUCT_NAME}"
    VERSION "${SIDEMAN_VERSION}"
    COMPANY_NAME "${SIDEMAN_COMPANY_NAME}"
    COMPANY_COPYRIGHT "${SIDEMAN_COPYRIGHT}"
    BUNDLE_ID "${SIDEMAN_BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE "${SIDEMAN_MANUFACTURER_CODE}"
    PLUGIN_CODE "${SIDEMAN_PLUGIN_CODE}"
    FORMATS ${sideman_formats}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES "${SIDEMAN_VST3_CATEGORIES}"
    AU_MAIN_TYPE "${SIDEMAN_AU_MAIN_TYPE}"
    NEEDS_CURL FALSE
    NEEDS_WEB_BROWSER FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Sideman PRIVATE
    SidemanCore.cpp
    SidemanEditor.cpp
    SidemanProcessor.cpp)

target_include_directories(Sideman PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

# Plan §9.2. On Linux JUCE derives JUCE_USE_CURL=0 and JUCE_WEB_BROWSER=0 from the options above.
target_compile_definitions(Sideman PUBLIC
    JUCE_JACK=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISABLE_JUCE_VERSION_PRINTING=1)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(Sideman PUBLIC JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
endif()

target_link_libraries(Sideman
    PRIVATE
        sideman-common
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

sideman_enable_warnings(Sideman)
sideman_embed_engine(Sideman)
