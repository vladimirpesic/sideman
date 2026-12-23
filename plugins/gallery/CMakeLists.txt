# sideman-gallery (task P6.5): the UI kit's components in their states and both themes, for the owner's review and the
# T7 baselines. A development tool, never installed or shipped.

juce_add_gui_app(sideman-gallery PRODUCT_NAME "Sideman Gallery")
target_sources(sideman-gallery PRIVATE
    Gallery.cpp
    ../sideman/ui/AdaptiveQuality.cpp
    ../sideman/ui/BalanceDots.cpp
    ../sideman/ui/Banner.cpp
    ../sideman/ui/Buttons.cpp
    ../sideman/ui/CheckLine.cpp
    ../sideman/ui/DescriptionChip.cpp
    ../sideman/ui/InstrumentTiles.cpp
    ../sideman/ui/Motion.cpp
    ../sideman/ui/NotesChip.cpp
    ../sideman/ui/PhaseList.cpp
    ../sideman/ui/ProgressRing.cpp
    ../sideman/ui/SegmentedControl.cpp
    ../sideman/ui/SidemanLookAndFeel.cpp
    ../sideman/ui/Skeleton.cpp
    ../sideman/ui/SongChip.cpp
    ../sideman/ui/SuggestionCard.cpp
    ../sideman/ui/Theme.cpp
    ../sideman/ui/Toggle.cpp
    ../sideman/ui/ValueSlider.cpp)
if(APPLE)
    target_sources(sideman-gallery PRIVATE ../sideman/ui/Motion_mac.mm)
endif()
target_include_directories(sideman-gallery PRIVATE "${PROJECT_SOURCE_DIR}/plugins/sideman")
target_include_directories(sideman-gallery SYSTEM PRIVATE "${SIDEMAN_JUCE_MODULES_DIR}")
target_compile_definitions(sideman-gallery PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_link_libraries(sideman-gallery
    PRIVATE
        SidemanAssets
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags)
sideman_enable_warnings(sideman-gallery)

# sideman-editor-preview: the plugin window from the plugin's own processor and editor (for the owner's review and the
# T7 renders). A development tool, never installed or shipped.
juce_add_gui_app(sideman-editor-preview PRODUCT_NAME "Sideman Editor Preview")
target_sources(sideman-editor-preview PRIVATE EditorPreview.cpp ${SIDEMAN_PLUGIN_SOURCES})
if(APPLE)
    target_sources(sideman-editor-preview PRIVATE ../sideman/ui/Motion_mac.mm)
endif()
target_include_directories(sideman-editor-preview PRIVATE "${PROJECT_SOURCE_DIR}/plugins/sideman")
target_compile_definitions(sideman-editor-preview PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_link_libraries(sideman-editor-preview
    PRIVATE
        sideman-common
        sideman-notation
        sideman-reaper
        SidemanAssets
        clap_juce_extensions
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags)
sideman_enable_warnings(sideman-editor-preview)
