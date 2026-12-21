# T1 checks of the committed fixture corpus (plan §10.3, task P0.6): the audio and ground truth, and that a fresh
# composition reproduces the committed MIDI and ground truth exactly.

find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
set(songs "${PROJECT_SOURCE_DIR}/fixtures/songs")

add_test(NAME fixtures.verify
    COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/verify_fixtures.py" "${songs}")
add_test(NAME fixtures.compose_reproducible
    COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/compose_fixtures.py" --check "${songs}")
set_tests_properties(fixtures.verify fixtures.compose_reproducible PROPERTIES LABELS unit)
