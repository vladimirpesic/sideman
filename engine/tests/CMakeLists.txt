# Engine tests (plan §10.2). Integration tests run the real engine binary.

string(REGEX REPLACE "([][+.*?()^$|\\\\])" "\\\\\\1" escaped_version "${SIDEMAN_VERSION_STRING}")

add_test(NAME engine.cli.version COMMAND sideman-engine --version)
set_tests_properties(engine.cli.version PROPERTIES
    LABELS integration
    PASS_REGULAR_EXPRESSION "^${SIDEMAN_ENGINE_NAME} ${escaped_version} \\(protocol ${SIDEMAN_ENGINE_PROTOCOL}\\)\n$")

add_test(NAME engine.cli.help COMMAND sideman-engine --help)
set_tests_properties(engine.cli.help PROPERTIES
    LABELS integration
    PASS_REGULAR_EXPRESSION "Usage: ${SIDEMAN_ENGINE_NAME} \\[--version \\| --help\\]")
