# SPDX-License-Identifier: Apache-2.0

include_guard(GLOBAL)

function(set_ifndef variable value)
  if(NOT ${variable})
    set(${variable} ${value} ${ARGN} PARENT_SCOPE)
  endif()
endfunction()

function(add_sources_ifdef config src)
    if(${config})
        target_sources(${TARGET_NAME} PRIVATE ${src})
    endif()
endfunction()

function(add_sources src)
    target_sources(${TARGET_NAME} PRIVATE ${src})
endfunction()

function(json_to_list JSON_ARRAY_STRING OUTPUT_LIST)
    string(JSON ARRAY_TYPE TYPE "${JSON_ARRAY_STRING}")
    if(NOT ARRAY_TYPE STREQUAL "ARRAY")
        message(FATAL_ERROR "Error: The input is not a valid JSON array, is ${ARRAY_TYPE}.")
    endif()

    string(JSON ARRAY_LENGTH LENGTH "${JSON_ARRAY_STRING}")
    if(ARRAY_LENGTH GREATER 0)
        math(EXPR LAST_INDEX "${ARRAY_LENGTH} - 1")
        foreach(INDEX RANGE 0 ${LAST_INDEX})
            string(JSON ELEMENT GET "${JSON_ARRAY_STRING}" ${INDEX})
            string(CONFIGURE "${ELEMENT}" ELEMENT)
            string(REPLACE " " ";" ELEMENT "${ELEMENT}")
            separate_arguments(ELEMENT UNIX_COMMAND "${ELEMENT}")
            foreach(ELEMENT_ITEM ${ELEMENT})
                list(APPEND LOCAL_OUTPUT_LIST ${ELEMENT_ITEM})
            endforeach()
        endforeach()
    endif()

    if(DEFINED ARGV2)
        string(JOIN " " LOCAL_OUTPUT_STRING ${LOCAL_OUTPUT_LIST})
        set(${ARGV2} "${LOCAL_OUTPUT_STRING}" PARENT_SCOPE)
    endif()

    set(${OUTPUT_LIST} "${LOCAL_OUTPUT_LIST}" PARENT_SCOPE)

endfunction()

# Execute all commands from the CMD_LIST separately via `execute_process`
function(run_commands_separately CMD_LIST WORKING_DIRECTORY)
    set(_prev_cmd "")

    foreach(_item IN LISTS ${CMD_LIST})
        if(_item STREQUAL "COMMAND")
            if(_prev_cmd)
                execute_process(
                    COMMAND ${_prev_cmd}
                    WORKING_DIRECTORY ${WORKING_DIRECTORY}
                    RESULT_VARIABLE RESULT
                )
            endif()
            set(_prev_cmd "")
        else()
            list(APPEND _prev_cmd "${_item}")
        endif()
    endforeach()

    if(_prev_cmd)
        execute_process(
            COMMAND ${_prev_cmd}
            WORKING_DIRECTORY ${WORKING_DIRECTORY}
            RESULT_VARIABLE RESULT
        )
    endif()
endfunction()

# Parse .config into CMake variables
macro(parse_configs FILE)
    if(EXISTS ${FILE})
        message(STATUS "Parsing Cmake variables from ${FILE}")
        file(STRINGS ${FILE} config_lines)

        foreach(line IN LISTS config_lines)
            if(line MATCHES "^(CONFIG_[A-Za-z0-9_]+)=(.*)$")
                set(name  "${CMAKE_MATCH_1}")
                set(value "${CMAKE_MATCH_2}")

                # Boolean (y/n) as 1/0
                if(value STREQUAL "y")
                    set(${name} 1)
                elseif(value STREQUAL "n")
                    set(${name} 0)

                # String with quotes: CONFIG_NAME="Value"
                elseif(value MATCHES "^\"(.*)\"$")
                    set(${name} "${CMAKE_MATCH_1}")

                # Numbers or other bare values
                else()
                    set(${name} "${value}")
                endif()
            endif()
        endforeach()
    endif()
endmacro()

# The dirs of the package with the YAML (properties/, registers/) of CPU, from the most common level to
# the most specific one (cmake/modules/yaml_helper.cmake): all of them in LEVELS, the CPU's own in CPU_LEVELS
function(tlk_yaml_levels CPU LEVELS CPU_LEVELS)
    set(package_dir "${TELINK_BASE}/packages/${CONFIG_TLK_CORE}")
    set(series_dir "${package_dir}/soc/${CONFIG_TLK_SOC_SERIES}")

    set(${LEVELS} "${package_dir}" "${package_dir}/${CPU}" "${series_dir}" "${series_dir}/${CPU}" PARENT_SCOPE)
    set(${CPU_LEVELS} "${package_dir}/${CPU}" "${series_dir}/${CPU}" PARENT_SCOPE)
endfunction()

# Adds every module found directly under MODULES_DIR - any subdirectory with
# its own CMakeLists.txt. Nothing lists the modules: each one is a drop-in
# (e.g. a tlkpkg install or a west project) and guards itself on its own
# Kconfig symbol, so a module that isn't enabled adds nothing. The Kconfig
# side does the same discovery with `orsource "*/Kconfig"`, see modules/Kconfig.
# BINARY_DIR is only needed when MODULES_DIR is outside the current source tree.
# Modules named in the caller's TLK_MODULES_SKIP list are left out.
function(telink_add_modules MODULES_DIR)
    set(BINARY_DIR ${ARGV1})
    file(GLOB module_cmakes CONFIGURE_DEPENDS "${MODULES_DIR}/*/CMakeLists.txt")
    foreach(module_cmake IN LISTS module_cmakes)
        get_filename_component(module_dir ${module_cmake} DIRECTORY)
        get_filename_component(module_name ${module_dir} NAME)
        if(module_name IN_LIST TLK_MODULES_SKIP)
            continue()
        endif()
        if(BINARY_DIR)
            add_subdirectory(${module_dir} ${BINARY_DIR}/${module_name})
        else()
            add_subdirectory(${module_dir})
        endif()
    endforeach()
endfunction()
