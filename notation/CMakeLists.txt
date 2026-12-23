# sideman-notation (plan §8.10, §9.2): notes, quantiser, notation model, MIDI and MusicXML writers, and the key-profile
# matcher shared by the key estimator (§8.11) and the score's key (P8.4). Deterministic, no GUI, no ggml; never called
# from the audio thread (.claude/rules/notation.md).

add_library(sideman-notation STATIC
    src/KeyProfiles.cpp
    src/Midi.cpp
    src/MusicXml.cpp
    src/NotesJson.cpp
    src/Quantiser.cpp
    src/Spelling.cpp)

target_include_directories(sideman-notation PUBLIC src)
target_link_libraries(sideman-notation PUBLIC sideman-common)
sideman_enable_warnings(sideman-notation)

if(SIDEMAN_BUILD_TESTS)
    sideman_add_catch2_tests(sideman-notation-tests
        LABEL unit
        PREFIX notation
        FIXTURE notation_files
        SOURCES
            tests/KeyProfileTests.cpp
            tests/NotationTests.cpp
        LIBRARIES
            sideman-notation
            juce::juce_audio_basics)
    # The scores and MIDI files the tests write, checked afterwards by tools/ci/validate_musicxml.py and check_smf.py.
    target_compile_definitions(sideman-notation-tests PRIVATE
        SIDEMAN_TEST_OUTPUT_DIRECTORY="${PROJECT_BINARY_DIR}/test-output/notation")

    # The files the tests wrote, checked by the CI tools (plan §8.10.2), and those tools' own tests.
    find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
    add_test(NAME notation.files
        COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/tools/ci/validate_musicxml.py"
            "${PROJECT_BINARY_DIR}/test-output/notation")
    add_test(NAME notation.midi_files
        COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/tools/ci/check_smf.py"
            "${PROJECT_BINARY_DIR}/test-output/notation")
    add_test(NAME notation.checks
        COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/tools/ci/test_notation_checks.py")
    set_tests_properties(notation.files notation.midi_files PROPERTIES LABELS unit FIXTURES_REQUIRED notation_files)
    set_tests_properties(notation.checks PROPERTIES LABELS unit)
endif()
