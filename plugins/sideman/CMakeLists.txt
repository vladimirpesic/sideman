# The Sideman plugin (plan §8.2, §9.2): VST3 and CLAP on all platforms, AU on macOS.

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

# The design's font and icons (plan §5.2, P1.2), embedded as SidemanAssets, with the content library's templates for
# the starting points shown before the engine answers (UX_SPEC §5.4).
file(GLOB sideman_icon_files CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/design/icons/lucide/*.svg"
    "${PROJECT_SOURCE_DIR}/design/icons/sideman/*.svg")
list(SORT sideman_icon_files)
juce_add_binary_data(SidemanAssets
    HEADER_NAME SidemanAssets.h
    NAMESPACE SidemanAssets
    SOURCES
        "${PROJECT_SOURCE_DIR}/design/fonts/InterVariable.ttf"
        "${PROJECT_SOURCE_DIR}/engine/prompts/templates.json"
        ${sideman_icon_files})

# The vocabulary's track keywords (UX_SPEC §6.6, ADR-069), built in so a new instance chooses its instrument from its
# track's name without the engine.
include("${PROJECT_SOURCE_DIR}/cmake/TrackKeywords.cmake")
sideman_track_keywords("${PROJECT_SOURCE_DIR}/engine/prompts/vocabulary.json"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/TrackKeywords.cpp")

# The plugin's own sources; the editor preview (plugins/gallery) builds the same window from them.
set(SIDEMAN_PLUGIN_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/SidemanCore.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SidemanEditor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ModelSetup.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Preferences.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Session.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/editor/DescribeRegion.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/editor/DescriptionText.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/editor/GenerateRegion.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/editor/GuidePanel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/editor/HeaderBar.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/editor/ListenRegion.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/editor/SettingsPanel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/editor/TakesRegion.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/editor/Tour.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/editor/WelcomeCard.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SidemanProcessor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/SongRecorder.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/StartingPoints.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/TakeEmbedding.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/TakePlayer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/TrackName.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/TrackKeywords.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/AdaptiveQuality.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/BalanceDots.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/Banner.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/Buttons.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/CheckLine.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/Format.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/DescriptionChip.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/InstrumentTiles.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/Motion.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/NotesChip.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/PhaseList.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/PhraseMenu.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/Popovers.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/PianoRoll.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/ProgressRing.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/SegmentedControl.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/SidemanLookAndFeel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/Skeleton.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/SongChip.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/SuggestionCard.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/Theme.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/Toast.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/Toggle.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/ValueSlider.cpp")
set(SIDEMAN_PLUGIN_SOURCES "${SIDEMAN_PLUGIN_SOURCES}" PARENT_SCOPE)
target_sources(Sideman PRIVATE ${SIDEMAN_PLUGIN_SOURCES})
if(APPLE)
    target_sources(Sideman PRIVATE ui/Motion_mac.mm)
endif()

target_include_directories(Sideman PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
sideman_juce_flac_without_function_check()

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
        sideman-notation
        sideman-reaper
        SidemanAssets
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# CLAP (F-18): clap-juce-extensions adds Sideman_CLAP, built from the same processor and editor.
clap_juce_extensions_plugin(TARGET Sideman
    CLAP_ID "${SIDEMAN_BUNDLE_ID}"
    CLAP_FEATURES audio-effect stereo mono)
# On Windows and Linux a CLAP is a single file, installed in its own folder with the engine in Resources/ beside it; it is
# built into a Sideman/ folder with that layout (plan §9.5). On macOS it is a bundle like the VST3 and the AU.
if(NOT APPLE)
    set(clap_folder "$<GENEX_EVAL:$<TARGET_PROPERTY:Sideman,LIBRARY_OUTPUT_DIRECTORY>>/CLAP/${SIDEMAN_PRODUCT_NAME}")
    set_target_properties(Sideman_CLAP PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${clap_folder}"
        RUNTIME_OUTPUT_DIRECTORY "${clap_folder}"
        ARCHIVE_OUTPUT_DIRECTORY "${clap_folder}"
        JUCE_PLUGIN_ARTEFACT_FILE "${clap_folder}/${SIDEMAN_PRODUCT_NAME}.clap")
endif()

sideman_enable_warnings(Sideman)
sideman_embed_engine(Sideman)
