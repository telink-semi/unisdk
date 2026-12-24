# SPDX-License-Identifier: Apache-2.0
#
# Kconfig parsing for one CPU, called by the orchestrator (cmake/modules/orchestrator.cmake) for each
# CPU. These are build commands: their outputs go to KCONFIG_FILES, which the build.config targets and
# every <CPU>/build.config (multi-core) depend on.

include_guard(GLOBAL)

set(KCONFIG_TREE_GEN_SCRIPT "${TELINK_BASE}/scripts/generators/kconfig_tree_gen.py")
set(YAML_CACHE_GEN_SCRIPT "${TELINK_BASE}/scripts/generators/yaml_cache_gen.py")


# The properties of the CPU: the YAML of all its levels merged into one file, its path goes to PKL
# (scripts/generators/yaml_cache_gen.py):
#   <SERIES>/<CPU>/_attributes/ - if the CPU has any property YAML of its own
#   <SERIES>/_attributes/       - otherwise, one for all such CPUs
function(tlk_kconfig_properties CPU PKL)
    tlk_yaml_levels(${CPU} level_dirs cpu_level_dirs)
    set(attributes_dir "${GENERATED_SERIES_DIR}/_attributes")
    set(yaml_files "")
    foreach(level_dir IN LISTS level_dirs)
        file(GLOB level_yamls CONFIGURE_DEPENDS "${level_dir}/properties/*.yaml")
        list(APPEND yaml_files ${level_yamls})

        if(level_yamls AND level_dir IN_LIST cpu_level_dirs)
            set(attributes_dir "${GENERATED_SERIES_DIR}/${CPU}/_attributes")
        endif()
    endforeach()

    set(pkl "${attributes_dir}/properties.pkl")
    set(${PKL} "${pkl}" PARENT_SCOPE)

    get_source_file_property(is_made "${pkl}" GENERATED)
    if(is_made) # By another CPU without its own YAML
        return()
    endif()

    add_custom_command(
        OUTPUT "${pkl}"
        COMMAND ${PYTHON_EXECUTABLE} ${YAML_CACHE_GEN_SCRIPT} "${pkl}" ${yaml_files}
        DEPENDS ${yaml_files} ${YAML_CACHE_GEN_SCRIPT}
        WORKING_DIRECTORY ${TELINK_BASE}
        COMMENT "Merging ${pkl}"
        VERBATIM
    )
endfunction()


# The Kconfig of SRC_DIR (and what it sources) into OUT_DIR: with PREFIX on its symbols, master:
# marks removed, and its templates filled from PROPERTIES first if given
# (scripts/generators/kconfig_tree_gen.py). OUT_DIR/Kconfig is the output.
function(tlk_kconfig_parse SRC_DIR OUT_DIR)
    cmake_parse_arguments(PARSE_ARGV 2 ARG "" "PREFIX;PROPERTIES" "")
    # No Kconfig (e.g. an application without one): drop what an earlier one left
    if(NOT SRC_DIR OR NOT EXISTS "${SRC_DIR}/Kconfig")
        file(REMOVE "${OUT_DIR}/Kconfig")
        return()
    endif()

    # Not in the build directory: a project has it inside, with the parsed Kconfig - the output
    file(GLOB src_files CONFIGURE_DEPENDS "${SRC_DIR}/Kconfig*")
    file(GLOB src_subdirs LIST_DIRECTORIES true "${SRC_DIR}/*")
    foreach(subdir IN LISTS src_subdirs)
        # Windows: the drive letter may differ in case
        set(subdir_key "${subdir}")
        set(binary_dir_key "${CMAKE_BINARY_DIR}")
        if(CMAKE_HOST_WIN32)
            string(TOLOWER "${subdir_key}" subdir_key)
            string(TOLOWER "${binary_dir_key}" binary_dir_key)
        endif()
        if(IS_DIRECTORY "${subdir}" AND NOT subdir_key STREQUAL binary_dir_key)
            file(GLOB_RECURSE subdir_files CONFIGURE_DEPENDS "${subdir}/Kconfig*")
            list(APPEND src_files ${subdir_files})
        endif()
    endforeach()
    set(args "")
    if(ARG_PREFIX)
        list(APPEND args --prefix ${ARG_PREFIX})
    endif()
    if(ARG_PROPERTIES)
        list(APPEND args --properties "${ARG_PROPERTIES}" --yaml-dir "${SRC_DIR}" "${OUT_DIR}")
    else()
        list(APPEND args --dir "${SRC_DIR}" "${OUT_DIR}")
    endif()

    add_custom_command(
        OUTPUT "${OUT_DIR}/Kconfig"
        COMMAND ${PYTHON_EXECUTABLE} ${KCONFIG_TREE_GEN_SCRIPT} ${args}
        DEPENDS ${src_files} ${ARG_PROPERTIES} ${KCONFIG_TREE_GEN_SCRIPT}
        WORKING_DIRECTORY ${TELINK_BASE}
        COMMENT "Parsing ${OUT_DIR}/Kconfig"
        VERBATIM
    )
    set(KCONFIG_FILES ${KCONFIG_FILES} "${OUT_DIR}/Kconfig" PARENT_SCOPE)
endfunction()


# prj.conf SRC into OUT, PREFIX (may be empty) on its symbols: CONFIG_TLK_GPIO -> CONFIG_TLK_N22_GPIO
function(tlk_prj_conf_parse SRC OUT PREFIX)
    if(NOT PREFIX)
        set(PREFIX TLK_)
    endif()
    set(rename "import sys, pathlib; src, out, prefix = sys.argv[1:]; text = pathlib.Path(src).read_text('utf-8'); pathlib.Path(out).write_text(text.replace('CONFIG_TLK_', 'CONFIG_' + prefix), 'utf-8')")
    get_filename_component(out_dir "${OUT}" DIRECTORY)

    add_custom_command(
        OUTPUT "${OUT}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${out_dir}"
        COMMAND ${PYTHON_EXECUTABLE} -c "${rename}" "${SRC}" "${OUT}" "${PREFIX}"
        DEPENDS "${SRC}"
        COMMENT "Parsing ${OUT}"
        VERBATIM
    )
endfunction()
