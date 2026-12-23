# Puts the engine and the licence notices into each plugin package (plan §7, §8.3, §9.5):
#   <bundle>/Contents/Resources/engine/<platform>/sideman-engine[.exe] + ggml libraries and backend modules
#   <bundle>/Contents/Resources/licenses/THIRD_PARTY_NOTICES.md
#   <bundle>/Contents/Resources/docs/USER_GUIDE.md, DAW_SETUP.md, TROUBLESHOOTING.md (opened from the plugin, plan §14)
#     (VST3 on every platform, AU, and CLAP on macOS)
#   Sideman/Resources/… beside Sideman/Sideman.clap (CLAP on Windows and Linux: a single file)
# and, for development presets, installs the packages to the per-user plugin folders afterwards. JUCE's own
# COPY_PLUGIN_AFTER_BUILD copies before the engine is embedded, so this module performs that copy itself (ADR-026).

option(SIDEMAN_COPY_PLUGIN_AFTER_BUILD "Install the built plugins to the per-user plugin folders (development)" OFF)

# Appends every MODULE library (ggml backends loaded at run time) defined in `directory` and below to `out_var`.
function(sideman_collect_module_libraries directory out_var)
    set(modules ${${out_var}})
    get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target IN LISTS targets)
        get_target_property(type ${target} TYPE)
        if(type STREQUAL "MODULE_LIBRARY")
            list(APPEND modules ${target})
        endif()
    endforeach()
    get_property(subdirectories DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
    foreach(subdirectory IN LISTS subdirectories)
        sideman_collect_module_libraries("${subdirectory}" modules)
    endforeach()
    set(${out_var} ${modules} PARENT_SCOPE)
endfunction()

# The files that make up the engine at run time, as generator expressions, and the targets that produce them.
function(sideman_engine_runtime out_files out_targets)
    set(files "$<TARGET_FILE:sideman-engine>")
    set(targets sideman-engine)
    if(GGML_BACKEND_DL)
        # ggml and ggml-base are shared libraries; the engine needs them under their SONAME (Linux) or DLL name.
        foreach(library ggml ggml-base)
            if(WIN32)
                list(APPEND files "$<TARGET_FILE:${library}>")
            else()
                list(APPEND files "$<TARGET_SONAME_FILE:${library}>")
            endif()
            list(APPEND targets ${library})
        endforeach()
        set(backends "")
        sideman_collect_module_libraries("${GGML_SOURCE_DIR}" backends)
        foreach(backend IN LISTS backends)
            list(APPEND files "$<TARGET_FILE:${backend}>")
            list(APPEND targets ${backend})
        endforeach()
    endif()
    set(${out_files} ${files} PARENT_SCOPE)
    set(${out_targets} ${targets} PARENT_SCOPE)
endfunction()

# sideman_embed_engine(<plugin target>): embeds the engine into every format of the JUCE plugin target.
function(sideman_embed_engine plugin)
    sideman_engine_platform_folder(platform)
    if(SIDEMAN_BUILD_ENGINE)
        sideman_engine_runtime(engine_files engine_targets)
    endif()

    foreach(format VST3 AU CLAP)
        set(package_target ${plugin}_${format})
        if(NOT TARGET ${package_target})
            continue()
        endif()

        # `resources_parent` holds Resources/: <bundle>/Contents for a bundle (<bundle>/Contents/<binary folder>/<binary>),
        # the plugin's own folder for a single-file CLAP. `package` is what gets installed.
        if(format STREQUAL "CLAP" AND NOT APPLE)
            set(resources_parent "$<TARGET_FILE_DIR:${package_target}>")
            set(package "${resources_parent}")
            set(package_name "${SIDEMAN_PRODUCT_NAME}")
        else()
            set(resources_parent "$<TARGET_FILE_DIR:${package_target}>/..")
            set(package "${resources_parent}/..")
            if(format STREQUAL "AU")
                set(package_name "${SIDEMAN_PRODUCT_NAME}.component")
            elseif(format STREQUAL "CLAP")
                set(package_name "${SIDEMAN_PRODUCT_NAME}.clap")
            else()
                set(package_name "${SIDEMAN_PRODUCT_NAME}.vst3")
            endif()
        endif()
        set(destination "${resources_parent}/Resources/engine/${platform}")
        set(licenses "${resources_parent}/Resources/licenses")
        set(notices "${PROJECT_SOURCE_DIR}/docs/THIRD_PARTY_NOTICES.md")
        set(documents_folder "${resources_parent}/Resources/docs")
        set(documents "${PROJECT_SOURCE_DIR}/docs/USER_GUIDE.md" "${PROJECT_SOURCE_DIR}/docs/DAW_SETUP.md"
            "${PROJECT_SOURCE_DIR}/docs/TROUBLESHOOTING.md")
        set(stamp "${CMAKE_CURRENT_BINARY_DIR}/${package_target}_engine.stamp")

        if(SIDEMAN_BUILD_ENGINE)
            set(copy_engine COMMAND "${CMAKE_COMMAND}" -E copy ${engine_files} "${destination}")
            set(depends ${package_target} ${engine_targets} "${notices}" ${documents})
        else()
            set(copy_engine COMMAND "${CMAKE_COMMAND}" -E copy_directory "${SIDEMAN_ENGINE_PREBUILT_DIR}" "${destination}")
            set(depends ${package_target} "${notices}" ${documents})
        endif()

        set(install_package "")
        if(SIDEMAN_COPY_PLUGIN_AFTER_BUILD)
            sideman_user_plugin_folder(${format} plugin_folder)
            set(installed "${plugin_folder}/${package_name}")
            set(install_package
                COMMAND "${CMAKE_COMMAND}" -E rm -rf "${installed}"
                COMMAND "${CMAKE_COMMAND}" -E copy_directory "${package}" "${installed}")
        endif()

        add_custom_command(OUTPUT "${stamp}"
            COMMAND "${CMAKE_COMMAND}" -E rm -rf "${destination}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${destination}"
            ${copy_engine}
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${licenses}"
            COMMAND "${CMAKE_COMMAND}" -E copy "${notices}" "${licenses}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${documents_folder}"
            COMMAND "${CMAKE_COMMAND}" -E copy ${documents} "${documents_folder}"
            ${install_package}
            COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
            DEPENDS ${depends}
            COMMENT "Embedding the engine, the licence notices and the user documents in the ${format} plugin"
            VERBATIM)
        add_custom_target(${package_target}_engine ALL DEPENDS "${stamp}")
    endforeach()
endfunction()

# The per-user plugin folder of the build machine for `format` (VST3, AU or CLAP).
function(sideman_user_plugin_folder format out_var)
    if(format STREQUAL "AU")
        set(folder "$ENV{HOME}/Library/Audio/Plug-Ins/Components")
    elseif(WIN32)
        file(TO_CMAKE_PATH "$ENV{LOCALAPPDATA}/Programs/Common/${format}" folder)
    elseif(APPLE)
        set(folder "$ENV{HOME}/Library/Audio/Plug-Ins/${format}")
    elseif(format STREQUAL "CLAP")
        set(folder "$ENV{HOME}/.clap")
    else()
        set(folder "$ENV{HOME}/.vst3")
    endif()
    set(${out_var} "${folder}" PARENT_SCOPE)
endfunction()
