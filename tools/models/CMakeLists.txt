# T1 check of the model manifest (plan P0.7): complete, pinned to a commit, every file with a size and a SHA-256.

find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
add_test(NAME models.manifest_valid
    COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/fetch_models.py" --validate
            --manifest "${PROJECT_SOURCE_DIR}/engine/models/manifest.json")
set_tests_properties(models.manifest_valid PROPERTIES LABELS unit)
