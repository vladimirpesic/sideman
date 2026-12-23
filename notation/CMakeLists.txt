# sideman-notation (plan §8.10, §9.2): notes, quantiser, notation model, MIDI and MusicXML writers, and the key-profile
# matcher shared by the key estimator (§8.11) and the score's key (P8.4). Deterministic, no GUI, no ggml; never called
# from the audio thread (.claude/rules/notation.md).

add_library(sideman-notation STATIC
    src/KeyProfiles.cpp)

target_include_directories(sideman-notation PUBLIC src)
sideman_enable_warnings(sideman-notation)

if(SIDEMAN_BUILD_TESTS)
    sideman_add_catch2_tests(sideman-notation-tests
        LABEL unit
        PREFIX notation
        SOURCES
            tests/KeyProfileTests.cpp
        LIBRARIES
            sideman-notation)
endif()
