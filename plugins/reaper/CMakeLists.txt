# sideman-reaper: REAPER's extension API for the plugin (task P6.2, plan Appendix B), shared by the plugin and the T8
# probe. It uses the VST3 SDK's interface headers (inside JUCE) and REAPER's VST3 interface header from the reaper-sdk
# (as copied into JUCE's examples, zlib-style licence); it calls only virtual functions of those interfaces, so the
# formats without VST3 code link it too.

add_library(sideman-reaper STATIC ReaperBridge.cpp)
target_include_directories(sideman-reaper PUBLIC "${PROJECT_SOURCE_DIR}/plugins")
target_include_directories(sideman-reaper SYSTEM PRIVATE
    "${SIDEMAN_JUCE_MODULES_DIR}/juce_audio_processors_headless/format_types/VST3_SDK"
    "${SIDEMAN_EXTERNAL_DIR}/JUCE/examples/Plugins/extern")
target_link_libraries(sideman-reaper PUBLIC sideman-common)

sideman_enable_warnings(sideman-reaper)
