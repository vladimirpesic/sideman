# T1 tests of the prompt study runner (plan §6.11, task P5.6, ADR-060): the settings study's runs, descriptions, keys
# and seeds, the songs without the part, and the resumable records.

find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)

add_test(NAME prompts.evaluate
    COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/test_evaluate.py")
set_tests_properties(prompts.evaluate PROPERTIES LABELS unit)
