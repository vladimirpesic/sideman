# Puts the engine into each plugin bundle (plan §8.3, §9.5):
#   <bundle>/Contents/Resources/engine/<platform>/sideman-engine[.exe] + ggml libraries and backend modules
# and, for development presets, installs the bundles to the per-user plugin folders afterwards (VST3; AU on macOS). JUCE's own
# COPY_PLUGIN_AFTER_BUILD copies before the engine is embedded, so this module performs that copy itself (ADR-026).

option(SIDEMAN_COPY_PLUGIN_AFTER_BUILD "Install the built VST3 bundle to the per-user VST3 folder (development)" OFF)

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

# sideman_embed_engine(<plugin target>): embeds the engine into every format bundle of the JUCE plugin target.
function(sideman_embed_engine plugin)
    sideman_engine_platform_folder(platform)
    if(SIDEMAN_BUILD_ENGINE)
        sideman_engine_runtime(engine_files engine_targets)
    endif()

    foreach(format VST3 AU)
        set(bundle_target ${plugin}_${format})
        if(NOT TARGET ${bundle_target})
            continue()
        endif()

        # <bundle>/Contents/<binary folder>/<binary> on every platform.
        set(contents "$<TARGET_FILE_DIR:${bundle_target}>/..")
        set(destination "${contents}/Resources/engine/${platform}")
        set(stamp "${CMAKE_CURRENT_BINARY_DIR}/${bundle_target}_engine.stamp")

        if(SIDEMAN_BUILD_ENGINE)
            set(copy_engine COMMAND "${CMAKE_COMMAND}" -E copy ${engine_files} "${destination}")
            set(depends ${bundle_target} ${engine_targets})
        else()
            set(copy_engine COMMAND "${CMAKE_COMMAND}" -E copy_directory "${SIDEMAN_ENGINE_PREBUILT_DIR}" "${destination}")
            set(depends ${bundle_target})
        endif()

        set(install_bundle "")
        if(SIDEMAN_COPY_PLUGIN_AFTER_BUILD)
            sideman_user_plugin_folder(${format} plugin_folder)
            if(format STREQUAL "AU")
                set(installed "${plugin_folder}/${SIDEMAN_PRODUCT_NAME}.component")
            else()
                set(installed "${plugin_folder}/${SIDEMAN_PRODUCT_NAME}.vst3")
            endif()
            set(install_bundle
                COMMAND "${CMAKE_COMMAND}" -E rm -rf "${installed}"
                COMMAND "${CMAKE_COMMAND}" -E copy_directory "${contents}/.." "${installed}")
        endif()

        add_custom_command(OUTPUT "${stamp}"
            COMMAND "${CMAKE_COMMAND}" -E rm -rf "${destination}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${destination}"
            ${copy_engine}
            ${install_bundle}
            COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
            DEPENDS ${depends}
            COMMENT "Embedding the engine in the ${format} bundle"
            VERBATIM)
        add_custom_target(${bundle_target}_engine ALL DEPENDS "${stamp}")
    endforeach()
endfunction()

# The per-user plugin folder of the build machine for `format` (VST3 or AU).
function(sideman_user_plugin_folder format out_var)
    if(format STREQUAL "AU")
        set(folder "$ENV{HOME}/Library/Audio/Plug-Ins/Components")
    elseif(WIN32)
        file(TO_CMAKE_PATH "$ENV{LOCALAPPDATA}/Programs/Common/VST3" folder)
    elseif(APPLE)
        set(folder "$ENV{HOME}/Library/Audio/Plug-Ins/VST3")
    else()
        set(folder "$ENV{HOME}/.vst3")
    endif()
    set(${out_var} "${folder}" PARENT_SCOPE)
endfunction()
