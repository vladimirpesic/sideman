# Plugin-side code (plan §8.2, §9.1).
add_subdirectory(common)
add_subdirectory(reaper)

if(SIDEMAN_BUILD_PLUGINS)
    add_subdirectory(sideman)
    add_subdirectory(gallery)
endif()

if(SIDEMAN_BUILD_TESTS)
    add_subdirectory(tests)
endif()
