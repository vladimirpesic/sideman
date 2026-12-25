# Plugin-side tests (plan §10.2): T1 unit tests of sideman-common.

sideman_add_catch2_tests(sideman-common-tests
    LABEL unit
    PREFIX common
    SOURCES
        unit/DesignTokensTests.cpp
        unit/DiscoveryFileTests.cpp
        unit/EngineClientTests.cpp
        unit/EnginePackageTests.cpp
        unit/FormatTests.cpp
        unit/HostContextTests.cpp
        unit/JobTrackerTests.cpp
        unit/MotionTests.cpp
        unit/JsonTests.cpp
        unit/ModelSetupTests.cpp
        unit/PreferencesTests.cpp
        unit/SongRecorderTests.cpp
        unit/StorageLocationsTests.cpp
        unit/TakePlayerTests.cpp
        unit/TakeStateTests.cpp
        ../sideman/ModelSetup.cpp
        ../sideman/Preferences.cpp
        ../sideman/SidemanCore.cpp
        ../sideman/SongRecorder.cpp
        ../sideman/TakeEmbedding.cpp
        ../sideman/TakePlayer.cpp
        ../sideman/ui/Format.cpp
        ../sideman/ui/Motion.cpp
    LIBRARIES
        sideman-common
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_events)
target_include_directories(sideman-common-tests PRIVATE "${PROJECT_SOURCE_DIR}/plugins/sideman")
sideman_juce_flac_without_function_check()
if(APPLE)
    target_sources(sideman-common-tests PRIVATE ../sideman/ui/Motion_mac.mm)
    target_link_libraries(sideman-common-tests PRIVATE "-framework AppKit")
endif()
target_compile_definitions(sideman-common-tests PRIVATE
    SIDEMAN_TEST_DATA_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}/data"
    SIDEMAN_TEST_FIXTURES_DIRECTORY="${PROJECT_SOURCE_DIR}/fixtures")

# T5 host-load test (plan §10.2): sideman-testhost loads the built plugin bundle like a DAW and checks it.
if(SIDEMAN_BUILD_PLUGINS)
    # On macOS the host also loads the AU. PLUGINHOST_AU defines JUCE_PLUGINHOST_AU and links the frameworks the AU host
    # code needs (AudioUnit, CoreAudioKit).
    if(APPLE)
        set(host_au TRUE)
    else()
        set(host_au FALSE)
    endif()
    juce_add_console_app(sideman-testhost PRODUCT_NAME "sideman-testhost" PLUGINHOST_AU ${host_au})
    target_sources(sideman-testhost PRIVATE
        testhost/ClapChecks.cpp
        testhost/ClapHost.cpp
        testhost/EngineChecks.cpp
        testhost/Main.cpp)
    if(APPLE)
        target_sources(sideman-testhost PRIVATE testhost/AudioUnitChecks.cpp)
    endif()
    target_compile_definitions(sideman-testhost PRIVATE
        JUCE_PLUGINHOST_VST3=1
        JUCE_JACK=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_DISABLE_JUCE_VERSION_PRINTING=1)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_definitions(sideman-testhost PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    endif()
    target_include_directories(sideman-testhost PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/support")
    target_include_directories(sideman-testhost SYSTEM PRIVATE "${SIDEMAN_JUCE_MODULES_DIR}")
    target_link_libraries(sideman-testhost
        PRIVATE
            sideman-common
            clap
            juce::juce_audio_processors
        PUBLIC
            juce::juce_recommended_config_flags)
    sideman_enable_warnings(sideman-testhost)
    add_dependencies(sideman-testhost Sideman_VST3_engine Sideman_CLAP_engine)

    # plugin.hostload.<name> loads `plugin`; plugin.hostload.<name>.editor also opens its editor, which needs a display:
    # on Linux without one (CI) it runs under Xvfb.
    function(sideman_add_hostload_tests name plugin)
        add_test(NAME plugin.hostload.${name} COMMAND sideman-testhost "${plugin}")
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT DEFINED ENV{DISPLAY})
            find_program(SIDEMAN_XVFB_RUN xvfb-run REQUIRED)
            add_test(NAME plugin.hostload.${name}.editor
                COMMAND "${SIDEMAN_XVFB_RUN}" -a $<TARGET_FILE:sideman-testhost> --with-editor "${plugin}")
        else()
            add_test(NAME plugin.hostload.${name}.editor COMMAND sideman-testhost --with-editor "${plugin}")
        endif()
        set_tests_properties(plugin.hostload.${name} plugin.hostload.${name}.editor PROPERTIES LABELS hostload)
    endfunction()

    sideman_add_hostload_tests(vst3 "$<TARGET_FILE_DIR:Sideman_VST3>/../..")

    # CLAP, hosted through the CLAP C API: the bundle on macOS, the single file in its Sideman/ folder elsewhere.
    if(APPLE)
        sideman_add_hostload_tests(clap "$<TARGET_FILE_DIR:Sideman_CLAP>/../..")
    else()
        sideman_add_hostload_tests(clap "$<TARGET_FILE:Sideman_CLAP>")
    endif()

    # AU (macOS): the host finds AU plugins through the system's component registry, so these tests use the installed
    # bundle (development presets install it after every build; CI installs it before testing).
    if(APPLE)
        set(SIDEMAN_TEST_AU_COMPONENT "$ENV{HOME}/Library/Audio/Plug-Ins/Components/${SIDEMAN_PRODUCT_NAME}.component"
            CACHE FILEPATH "Installed AU bundle that the host-load tests load")
        sideman_add_hostload_tests(au "${SIDEMAN_TEST_AU_COMPONENT}")
    endif()
endif()

# T8 (plan §10.2, task P6.2): the ReaperBridge probe, a test-only VST3 and CLAP that tools/reaper/acceptance.py loads in
# REAPER. Never installed or shipped.
if(SIDEMAN_BUILD_PLUGINS)
    juce_add_plugin(SidemanReaperProbe
        PRODUCT_NAME "Sideman Reaper Probe"
        VERSION "${SIDEMAN_VERSION}"
        COMPANY_NAME "${SIDEMAN_COMPANY_NAME}"
        BUNDLE_ID "${SIDEMAN_BUNDLE_ID}.reaperprobe"
        PLUGIN_MANUFACTURER_CODE "${SIDEMAN_MANUFACTURER_CODE}"
        PLUGIN_CODE "Srpb"
        FORMATS VST3
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        VST3_CATEGORIES Fx
        NEEDS_CURL FALSE
        NEEDS_WEB_BROWSER FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(SidemanReaperProbe PRIVATE reaperprobe/ReaperProbe.cpp)
    # The CLAP version checks the bridge's CLAP route (ADR-055).
    clap_juce_extensions_plugin(TARGET SidemanReaperProbe
        CLAP_ID "${SIDEMAN_BUNDLE_ID}.reaperprobe"
        CLAP_FEATURES audio-effect stereo)
    target_compile_definitions(SidemanReaperProbe PUBLIC JUCE_JACK=0 JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISABLE_JUCE_VERSION_PRINTING=1 JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    target_link_libraries(SidemanReaperProbe
        PRIVATE
            sideman-reaper
            juce::juce_audio_formats
            juce::juce_audio_processors
        PUBLIC
            juce::juce_recommended_config_flags)
endif()

# T1 tests of the plugin's UI kit (task P6.5): theme, type and icons, with the embedded assets, and the components, run
# in one JUCE GUI session (support/GuiTestSession.cpp).
if(SIDEMAN_BUILD_PLUGINS)
    sideman_add_catch2_tests(sideman-ui-tests
        LABEL unit
        PREFIX ui
        SOURCES
            unit/AdaptiveQualityTests.cpp
            unit/BalanceDotsTests.cpp
            unit/BannerTests.cpp
            unit/ButtonTests.cpp
            unit/CheckLineTests.cpp
            unit/DescriptionChipTests.cpp
            unit/InstrumentTilesTests.cpp
            unit/PhaseListTests.cpp
            unit/PhraseMenuTests.cpp
            unit/PianoRollTests.cpp
            unit/ProgressRingTests.cpp
            unit/SegmentedControlTests.cpp
            unit/SongChipTests.cpp
            unit/SuggestionCardTests.cpp
            unit/ThemeTests.cpp
            unit/ToggleTests.cpp
            unit/ValueSliderTests.cpp
            support/GuiTestSession.cpp
            ../sideman/ui/AdaptiveQuality.cpp
            ../sideman/ui/BalanceDots.cpp
            ../sideman/ui/Banner.cpp
            ../sideman/ui/Buttons.cpp
            ../sideman/ui/CheckLine.cpp
            ../sideman/ui/DescriptionChip.cpp
            ../sideman/ui/InstrumentTiles.cpp
            ../sideman/ui/Motion.cpp
            ../sideman/ui/PhaseList.cpp
            ../sideman/ui/PhraseMenu.cpp
            ../sideman/ui/PianoRoll.cpp
            ../sideman/ui/ProgressRing.cpp
            ../sideman/ui/SegmentedControl.cpp
            ../sideman/ui/SidemanLookAndFeel.cpp
            ../sideman/ui/Skeleton.cpp
            ../sideman/ui/SongChip.cpp
            ../sideman/ui/SuggestionCard.cpp
            ../sideman/ui/Theme.cpp
            ../sideman/ui/Toggle.cpp
            ../sideman/ui/ValueSlider.cpp
        LIBRARIES
            sideman-notation
            SidemanAssets
            juce::juce_gui_basics)
    target_include_directories(sideman-ui-tests PRIVATE "${PROJECT_SOURCE_DIR}/plugins/sideman")
    target_include_directories(sideman-ui-tests SYSTEM PRIVATE "${SIDEMAN_JUCE_MODULES_DIR}")
    if(APPLE)
        target_sources(sideman-ui-tests PRIVATE ../sideman/ui/Motion_mac.mm)
    endif()
endif()

# T3 real-model test of the plugin's session (plan §10.2): the plugin's Session, SidemanCore and TakePlayer with the
# real engine and the real model files (ctest -L realmodel); only where this build makes the engine.
if(SIDEMAN_BUILD_PLUGINS AND SIDEMAN_BUILD_ENGINE)
    # T2 tests of the plugin's session and model setup with the real engine and no model files (notes, P8.7; deleting
    # a component, P7.7).
    sideman_add_catch2_tests(sideman-plugin-integration-tests
        LABEL integration
        PREFIX plugin
        SOURCES
            integration/ModelSetupEngineTests.cpp
            integration/SessionNotesTests.cpp
            integration/SessionPlaybackTests.cpp
            ../sideman/ModelSetup.cpp
            ../sideman/Preferences.cpp
            ../sideman/Session.cpp
            ../sideman/SidemanCore.cpp
            ../sideman/SongRecorder.cpp
            ../sideman/TakeEmbedding.cpp
            ../sideman/TakePlayer.cpp
            ../sideman/TrackName.cpp
            "${PROJECT_BINARY_DIR}/plugins/sideman/generated/TrackKeywords.cpp"
        LIBRARIES
            sideman-common
            sideman-notation
            sideman-reaper
            juce::juce_audio_basics
            juce::juce_audio_formats
            juce::juce_events)
    target_include_directories(sideman-plugin-integration-tests PRIVATE "${PROJECT_SOURCE_DIR}/plugins/sideman")
    target_compile_definitions(sideman-plugin-integration-tests PRIVATE
        JUCE_MODAL_LOOPS_PERMITTED=1
        SIDEMAN_TEST_ENGINE_PATH="$<TARGET_FILE:sideman-engine>"
        SIDEMAN_TEST_FIXTURES_DIRECTORY="${PROJECT_SOURCE_DIR}/fixtures")
    add_dependencies(sideman-plugin-integration-tests sideman-engine)

    sideman_add_catch2_tests(sideman-plugin-realmodel-tests
        LABEL realmodel
        PREFIX plugin
        SOURCES
            realmodel/SessionRealModelTests.cpp
            ../sideman/Preferences.cpp
            ../sideman/Session.cpp
            ../sideman/SidemanCore.cpp
            ../sideman/SongRecorder.cpp
            ../sideman/TakeEmbedding.cpp
            ../sideman/TakePlayer.cpp
            ../sideman/TrackName.cpp
            "${PROJECT_BINARY_DIR}/plugins/sideman/generated/TrackKeywords.cpp"
        LIBRARIES
            sideman-common
            sideman-notation
            sideman-reaper
            juce::juce_audio_basics
            juce::juce_audio_formats
            juce::juce_events)
    target_include_directories(sideman-plugin-realmodel-tests PRIVATE "${PROJECT_SOURCE_DIR}/plugins/sideman")
    target_compile_definitions(sideman-plugin-realmodel-tests PRIVATE
        JUCE_MODAL_LOOPS_PERMITTED=1
        SIDEMAN_TEST_ENGINE_PATH="$<TARGET_FILE:sideman-engine>"
        SIDEMAN_TEST_FIXTURES_DIRECTORY="${PROJECT_SOURCE_DIR}/fixtures")
    add_dependencies(sideman-plugin-realmodel-tests sideman-engine)
endif()

# T6 package test (tasks P9.1, P9.4): the Linux release package from the plugins this build made, installed for a user
# into a temporary home by install.sh and uninstalled again.
if(SIDEMAN_BUILD_PLUGINS AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
    add_test(NAME installer.linux.package
        COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/tools/release/test_package_linux.py"
            "$<TARGET_FILE_DIR:Sideman_VST3>/../.." "$<TARGET_FILE_DIR:Sideman_CLAP>")
    set_tests_properties(installer.linux.package PROPERTIES LABELS integration)
endif()

# T7 tooltip coverage (task P7.9): the plugin window from the plugin's own sources, walked in its states.
if(SIDEMAN_BUILD_PLUGINS)
    sideman_add_catch2_tests(sideman-editor-tests
        LABEL unit
        PREFIX editor
        SOURCES
            editor/BudgetTests.cpp
            editor/DescribeTests.cpp
            editor/DescriptionTextTests.cpp
            editor/GrabChoiceTests.cpp
            editor/MovedProjectTests.cpp
            editor/PopoverTests.cpp
            editor/ScaleTests.cpp
            editor/ShortcutTests.cpp
            editor/SongCardTests.cpp
            editor/TooltipCoverageTests.cpp
            editor/TrackNameTests.cpp
            support/GuiTestSession.cpp
            ${SIDEMAN_PLUGIN_SOURCES}
        LIBRARIES
            sideman-common
            sideman-notation
            sideman-reaper
            SidemanAssets
            clap_juce_extensions
            juce::juce_audio_formats
            juce::juce_audio_processors
            juce::juce_gui_basics)
    target_include_directories(sideman-editor-tests PRIVATE "${PROJECT_SOURCE_DIR}/plugins/sideman")
    target_compile_definitions(sideman-editor-tests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0
        JUCE_MODAL_LOOPS_PERMITTED=1)
    if(APPLE)
        target_sources(sideman-editor-tests PRIVATE ../sideman/ui/Motion_mac.mm)
    endif()
    # The carousel with the real engine (no model files): where this build makes the engine.
    if(SIDEMAN_BUILD_ENGINE)
        target_sources(sideman-editor-tests PRIVATE editor/SuggestionArrivalTests.cpp)
        target_compile_definitions(sideman-editor-tests PRIVATE SIDEMAN_TEST_ENGINE_PATH="$<TARGET_FILE:sideman-engine>")
        add_dependencies(sideman-editor-tests sideman-engine)
    endif()
endif()
