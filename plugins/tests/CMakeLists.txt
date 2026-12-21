# Plugin-side tests (plan §10.2): T1 unit tests of sideman-common.

sideman_add_catch2_tests(sideman-common-tests
    LABEL unit
    PREFIX common
    SOURCES
        unit/DiscoveryFileTests.cpp
        unit/EngineClientTests.cpp
        unit/JsonTests.cpp
        unit/StorageLocationsTests.cpp
    LIBRARIES
        sideman-common)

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
    target_sources(sideman-testhost PRIVATE testhost/Main.cpp)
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
            juce::juce_audio_processors
        PUBLIC
            juce::juce_recommended_config_flags)
    sideman_enable_warnings(sideman-testhost)
    add_dependencies(sideman-testhost Sideman_VST3_engine)

    set(bundle "$<TARGET_FILE_DIR:Sideman_VST3>/../..")
    add_test(NAME plugin.hostload.vst3 COMMAND sideman-testhost "${bundle}")
    # The editor needs a display; on Linux CI it runs under Xvfb.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT DEFINED ENV{DISPLAY})
        find_program(SIDEMAN_XVFB_RUN xvfb-run REQUIRED)
        add_test(NAME plugin.hostload.vst3.editor COMMAND "${SIDEMAN_XVFB_RUN}" -a $<TARGET_FILE:sideman-testhost> --with-editor "${bundle}")
    else()
        add_test(NAME plugin.hostload.vst3.editor COMMAND sideman-testhost --with-editor "${bundle}")
    endif()
    set_tests_properties(plugin.hostload.vst3 plugin.hostload.vst3.editor PROPERTIES LABELS hostload)

    # AU (macOS): the host finds AU plugins through the system's component registry, so these tests use the installed
    # bundle (development presets install it after every build; CI installs it before testing).
    if(APPLE)
        set(SIDEMAN_TEST_AU_COMPONENT "$ENV{HOME}/Library/Audio/Plug-Ins/Components/${SIDEMAN_PRODUCT_NAME}.component"
            CACHE FILEPATH "Installed AU bundle that the host-load tests load")
        add_test(NAME plugin.hostload.au COMMAND sideman-testhost "${SIDEMAN_TEST_AU_COMPONENT}")
        add_test(NAME plugin.hostload.au.editor COMMAND sideman-testhost --with-editor "${SIDEMAN_TEST_AU_COMPONENT}")
        set_tests_properties(plugin.hostload.au plugin.hostload.au.editor PROPERTIES LABELS hostload)
    endif()
endif()
