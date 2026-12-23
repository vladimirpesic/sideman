# T1 tests of the release tools (task P9.1): the release notes taken from CHANGELOG.md.

find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)

add_test(NAME release.notes
    COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/test_notes.py")
set_tests_properties(release.notes PROPERTIES LABELS unit)
