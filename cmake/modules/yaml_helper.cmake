# SPDX-License-Identifier: Apache-2.0

include_guard(GLOBAL)

set(PROPERTIES_GEN_SCRIPT "scripts.generators.properties_gen")  # Script to generate property headers
set(REGISTERS_GEN_SCRIPT  "scripts.generators.registers_gen")   # Script to generate register headers


# Property and register YAML -> tlk_<name>.h headers of the selected SoC series and CPU. The target is the
# SoC series: all it needs is merged into its own dir, so what the whole package has is repeated in every series.
#
# 1. The YAML is taken from these levels of packages/<CORE>/, from the most common to the most specific:
#      1. properties/, registers/                          - the whole package
#      2. <CPU>/properties/, registers/                    - one CPU of the package
#      3. soc/<SERIES>/properties/, registers/             - one SoC series
#      4. soc/<SERIES>/<CPU>/properties/, registers/       - one CPU of the SoC series
# 2. The files of the same name are merged in this order (scripts/generators/*_gen.py): a later level overrides
#    the keys it has, the others stay. E.g. soc/<SERIES>/properties/uart.yaml changes only what it sets.
# 3. The merged file becomes one header in GENERATED_SERIES_DIR (build/generated/<SERIES>, given by the orchestrator):
#      <CPU>/<properties|registers>/tlk_<name>.h  - if level 2 or 4 has the file (the CPU's own)
#      <properties|registers>/tlk_<name>.h        - otherwise (the same for all the series' CPUs)
# 4. The MCU export copies GENERATED_SERIES_DIR into the package's soc/<SERIES> as is
#    (scripts/tlkpkg/mcu/mcu_export.py).
tlk_yaml_levels(${CONFIG_TLK_CPU} YAML_LEVEL_DIRS YAML_CPU_LEVEL_DIRS)


# Create a list of all property YAML files for selected CORE, SOC, CPU
set(PROPERTY_YAML_FILES "")

# Create a list of all headers that have to be generated for selected CORE, SOC, CPU
set(HEADERS_TO_GENERATE "")

# One header per YAML file name of the levels, from its files in level order. Sets <KIND>_<name>_HEADER
# (properties_chip_HEADER for linker.cmake)
macro(add_level_headers_to_gen KIND SCRIPT)
    set(yaml_names "")

    foreach(level_dir IN LISTS YAML_LEVEL_DIRS)
        # CONFIGURE_DEPENDS: an added or removed YAML file reconfigures
        file(GLOB yaml_files CONFIGURE_DEPENDS "${level_dir}/${KIND}/*.yaml")

        foreach(yaml_file IN LISTS yaml_files)
            get_filename_component(yaml_name "${yaml_file}" NAME_WE)
            list(APPEND yaml_names "${yaml_name}")
            list(APPEND ${KIND}_${yaml_name}_FILES "${yaml_file}")

            if(level_dir IN_LIST YAML_CPU_LEVEL_DIRS)
                set(${KIND}_${yaml_name}_CPU ON)
            endif()
        endforeach()

        if("${KIND}" STREQUAL "properties")
            list(APPEND PROPERTY_YAML_FILES ${yaml_files})
        endif()
    endforeach()

    list(REMOVE_DUPLICATES yaml_names)
    string(REPLACE "." "/" script_path "${SCRIPT}")

    foreach(yaml_name IN LISTS yaml_names)
        set(header_dir "${GENERATED_SERIES_DIR}")

        if(${KIND}_${yaml_name}_CPU)
            string(APPEND header_dir "/${CONFIG_TLK_CPU}")
        endif()

        set(${KIND}_${yaml_name}_HEADER "${header_dir}/${KIND}/tlk_${yaml_name}.h")

        # The script merges the files in the given order
        add_custom_command(
            OUTPUT "${${KIND}_${yaml_name}_HEADER}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${header_dir}/${KIND}"
            COMMAND ${PYTHON_EXECUTABLE} -m "${SCRIPT}" ${${KIND}_${yaml_name}_FILES} "${${KIND}_${yaml_name}_HEADER}"
            DEPENDS
                ${${KIND}_${yaml_name}_FILES}
                "${TELINK_BASE}/${script_path}.py"
            COMMENT "Generating ${${KIND}_${yaml_name}_HEADER}"
            VERBATIM
            WORKING_DIRECTORY "${TELINK_BASE}"
        )

        list(APPEND HEADERS_TO_GENERATE "${${KIND}_${yaml_name}_HEADER}")
    endforeach()
endmacro()


# list of all property YAML files and all headers that have to be generated
add_level_headers_to_gen(properties ${PROPERTIES_GEN_SCRIPT})
add_level_headers_to_gen(registers ${REGISTERS_GEN_SCRIPT})

# Custom target which depends on all headers that have to be generated for selected CORE, SOC, CPU
add_custom_target(
    generate_headers
    DEPENDS ${HEADERS_TO_GENERATE}
    COMMENT "Generating header files from YAML files"
)
