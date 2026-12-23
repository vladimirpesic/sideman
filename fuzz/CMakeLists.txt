# T10 fuzz targets (plan §10.2, task P10.3): libFuzzer with AddressSanitizer and UndefinedBehaviorSanitizer, built by
# the fuzz preset (SIDEMAN_FUZZ). Each reads one kind of untrusted input: a WAV file, an API request body checked
# against the request schemas, a saved plugin state, a notes JSON (then written as MIDI and MusicXML), the
# transcriber's weights. Run: build/fuzz/fuzz/<target>_artefacts/RelWithDebInfo/<target> -max_total_time=600 <corpus>
# (the nightly workflow does, with the seeds under fuzz/corpus/).

function(sideman_add_fuzzer target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES;LIBRARIES")
    juce_add_console_app(${target} PRODUCT_NAME "${target}")
    target_sources(${target} PRIVATE ${arg_SOURCES})
    target_compile_definitions(${target} PRIVATE JUCE_DISABLE_JUCE_VERSION_PRINTING=1)
    target_link_libraries(${target}
        PRIVATE
            ${arg_LIBRARIES}
            juce::juce_core
        PUBLIC
            juce::juce_recommended_config_flags)
    # A fuzzer is a plain executable: the static sanitizer runtime (after the instrumentation's -shared-libsan, so it
    # wins) keeps the runtime first in the library list without LD_PRELOAD.
    target_link_options(${target} PRIVATE -fsanitize=fuzzer -static-libsan)
    sideman_enable_warnings(${target})
endfunction()

sideman_add_fuzzer(sideman-fuzz-state SOURCES StateFuzzer.cpp LIBRARIES sideman-common)
sideman_add_fuzzer(sideman-fuzz-notes SOURCES NotesFuzzer.cpp LIBRARIES sideman-notation)
if(SIDEMAN_BUILD_ENGINE)
    sideman_add_fuzzer(sideman-fuzz-wav SOURCES WavFuzzer.cpp LIBRARIES sideman-engine-core)
    sideman_add_fuzzer(sideman-fuzz-request SOURCES RequestFuzzer.cpp LIBRARIES sideman-engine-core)
    sideman_add_fuzzer(sideman-fuzz-weights SOURCES WeightsFuzzer.cpp LIBRARIES sideman-engine-core)
endif()
