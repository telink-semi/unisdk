# SPDX-License-Identifier: Apache-2.0
#
# The orchestrator project, build/ (cmake/orchestrator): chip.config, Kconfig, build.config, then one
# application project per CPU (D25, N22) in build/<CPU> (cmake/modules/application.cmake).
# Included by cmake/TelinkConfig.cmake.
#
# Options of the orchestrator project:
#   SOC_SERIES, SOC, BOARD - the hardware, applied to chip.config
#   APP                    - the application of every CPU
#   APP_<CPU>              - the application of one CPU, over APP. none: no application, the CPU is on and
#                            runs the service (system/multicore/service)

include_guard(GLOBAL)

include(ExternalProject)
include(kconfig)

set(MENUCONFIG_SCRIPT ${TELINK_BASE}/scripts/menuconfig.py)


# === chip.config ===
set(CHIP_CONFIG_FILE ${CMAKE_BINARY_DIR}/chip.config)

# At least one MCU package is required: packages/Kconfig.mcu builds the "SoC Series" choice from
# packages/*/Kconfig.core, so without one chip.config stays empty
file(GLOB MCU_KCONFIG_CORES ${TELINK_BASE}/packages/*/Kconfig.core)
if(NOT MCU_KCONFIG_CORES)
    message(FATAL_ERROR "No MCU package installed in ${TELINK_BASE}/packages.")
endif()

# SOC_SERIES, SOC and BOARD are applied once: unset, the next configure keeps chip.config
set(CHIP_CONFIG_FLAGS "")

foreach(option IN ITEMS SOC_SERIES SOC BOARD)
    if(${option})
        string(TOLOWER "--${option}" flag)
        string(REPLACE "_" "-" flag "${flag}")
        list(APPEND CHIP_CONFIG_FLAGS ${flag} ${${option}})
    endif()
    unset(${option} CACHE)
endforeach()

if(NOT EXISTS ${CHIP_CONFIG_FILE} OR CHIP_CONFIG_FLAGS)
    message(STATUS "Making chip.config")

    execute_process(
        COMMAND ${PYTHON_EXECUTABLE} ${TELINK_BASE}/scripts/generators/chip_config_gen.py
                ${TELINK_BASE}/Kconfig.chip ${CHIP_CONFIG_FILE} ${CHIP_CONFIG_FLAGS}
        WORKING_DIRECTORY ${TELINK_BASE}
        RESULT_VARIABLE result
    )
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "chip.config generation failed")
    endif()
endif()

parse_configs(${CHIP_CONFIG_FILE})

if(NOT CONFIG_TLK_SOC_SERIES OR NOT CONFIG_TLK_SOC)
    message(FATAL_ERROR "No SoC series or SoC in ${CHIP_CONFIG_FILE}: make config-chip")
endif()
if(CONFIG_TLK_BOARD_IS_SELECTED)
    message(STATUS "Hardware: ${CONFIG_TLK_SOC_SERIES} series, ${CONFIG_TLK_SOC} SoC, ${CONFIG_TLK_BOARD} board")
else()
    message(STATUS "Hardware: ${CONFIG_TLK_SOC_SERIES} series, ${CONFIG_TLK_SOC} SoC, no board")
endif()

# The hardware menu
add_custom_target(
    config_chip
    COMMAND ${CMAKE_COMMAND} -E env KCONFIG_CONFIG=${CHIP_CONFIG_FILE}
            ${PYTHON_EXECUTABLE} ${MENUCONFIG_SCRIPT} ${TELINK_BASE}/Kconfig.chip
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    USES_TERMINAL
    VERBATIM
)
# === chip.config ===


# === CPUs ===
# The master first. TODO: take the CPUs of a multi-core chip from its YAML, TL322X only for now
if(CONFIG_TLK_MULTICORE)
    set(TLK_CPUS D25 N22)
    set(N22_KCONFIG_PREFIX TLK_N22_)
else()
    set(TLK_CPUS ${CONFIG_TLK_CPU})
endif()

list(GET TLK_CPUS 0 master)

# For the VS Code extension: an application can be given to each of them
set(TLK_CHIP_CPUS ${TLK_CPUS} CACHE INTERNAL "CPUs of the chip, the master first")
# === CPUs ===


# === Applications ===
# APP and APP_<CPU> are taken once and kept in the cache as APPLICATION_SOURCE_DIR and
# APPLICATION_SOURCE_DIR_<CPU>. One kept is never replaced, make cmake starts from zero.
# The service is no application: APP_<CPU>=none keeps it, an application given later replaces it.
set(CPU_SERVICE_DIR ${TELINK_BASE}/system/multicore/service)

# Keep APP_DIR as the CPU's own application. A CPU already configured ran the service until now: drop
# that application project
function(tlk_keep_application CPU APP_DIR)
    set(APPLICATION_SOURCE_DIR_${CPU} "${APP_DIR}" CACHE PATH "The application of ${CPU}" FORCE)
    if(APP_DIR STREQUAL CPU_SERVICE_DIR)
        return()
    endif()
    if(EXISTS ${CMAKE_BINARY_DIR}/${CPU}/CMakeCache.txt)
        message(STATUS "${CPU}: the service is replaced by the application")
        file(REMOVE_RECURSE ${CMAKE_BINARY_DIR}/${CPU} ${CMAKE_BINARY_DIR}/_cpus/${CPU})
    endif()
endfunction()

get_cmake_property(app_vars CACHE_VARIABLES)
list(FILTER app_vars INCLUDE REGEX "^APP(_[A-Z0-9]+)?$")
foreach(var IN LISTS app_vars)
    set(app_dir "${${var}}")
    unset(${var} CACHE)
    if(NOT app_dir)
        continue()
    endif()

    string(REGEX REPLACE "^APP_?" "" cpu "${var}")
    string(REGEX REPLACE "^APP" "APPLICATION_SOURCE_DIR" kept "${var}")
    if(cpu AND NOT cpu IN_LIST TLK_CPUS)
        message(FATAL_ERROR "${var}: ${CONFIG_TLK_SOC_SERIES} has no ${cpu} (CPUs: ${TLK_CPUS})")
    elseif(${kept} AND NOT ${kept} STREQUAL CPU_SERVICE_DIR)
        message(WARNING "${var} is ignored, already set to ${${kept}}. Another application: make cmake")
    elseif(app_dir STREQUAL "none")
        if(NOT cpu)
            message(FATAL_ERROR "APP=none: only one CPU can be without an application, APP_<CPU>=none")
        endif()
        tlk_keep_application(${cpu} "${CPU_SERVICE_DIR}")
    elseif(NOT EXISTS "${app_dir}/CMakeLists.txt")
        message(FATAL_ERROR "${var}: no application in ${app_dir}")
    elseif(cpu)
        tlk_keep_application(${cpu} "${app_dir}")
    else()
        set(APPLICATION_SOURCE_DIR "${app_dir}" CACHE PATH "The application of every CPU" FORCE)
    endif()
endforeach()

# <CPU>_APP_DIR - the application of the CPU: its own, otherwise the common one, otherwise the service
foreach(cpu IN LISTS TLK_CPUS)
    set(${cpu}_APP_DIR "${APPLICATION_SOURCE_DIR}")
    if(APPLICATION_SOURCE_DIR_${cpu})
        set(${cpu}_APP_DIR "${APPLICATION_SOURCE_DIR_${cpu}}")
    elseif(NOT APPLICATION_SOURCE_DIR)
        set(${cpu}_APP_DIR "${CPU_SERVICE_DIR}")
    endif()
endforeach()
# === Applications ===


# === Kconfig ===
# The dirs of Kconfig.build (described there), the same for every CPU. On a multi-core chip they are the
# series' dirs, its Kconfig.build switches them to <CPU>/kconfig/ of each CPU.
set(KCONFIG_SOC_SERIES_DIR "${TELINK_BASE}/packages/${CONFIG_TLK_CORE}/soc/${CONFIG_TLK_SOC_SERIES}")
# The application projects get it from here
set(GENERATED_SERIES_DIR "${CMAKE_BINARY_DIR}/generated/${CONFIG_TLK_SOC_SERIES}")

if(IS_SDK_MODE) # The firmware is already parsed in the package
    set(KCONFIG_BINARY_DIR "${KCONFIG_SOC_SERIES_DIR}")
else()
    set(KCONFIG_BINARY_DIR "${GENERATED_SERIES_DIR}")
endif()
set(KCONFIG_MODULES_DIR "${GENERATED_SERIES_DIR}")
set(KCONFIG_APPLICATION_DIR "${GENERATED_SERIES_DIR}")

if(NOT CONFIG_TLK_MULTICORE)
    string(APPEND KCONFIG_BINARY_DIR "/kconfig")
    string(APPEND KCONFIG_MODULES_DIR "/kconfig/modules")
    set(KCONFIG_APPLICATION_DIR "${${master}_APP_DIR}") # Read as it is
endif()

# The environment of Kconfig.build, also saved to build/kconfig.env for the scripts
set(KCONFIG_ENV
    KCONFIG_SDK_DIR=${TELINK_BASE}
    KCONFIG_SOC_SERIES_DIR=${KCONFIG_SOC_SERIES_DIR}
    KCONFIG_BINARY_DIR=${KCONFIG_BINARY_DIR}
    KCONFIG_MODULES_DIR=${KCONFIG_MODULES_DIR}
    KCONFIG_APPLICATION_DIR=${KCONFIG_APPLICATION_DIR}
)
list(TRANSFORM KCONFIG_ENV REPLACE "^([A-Z_]+)=(.*)$" "\\1=\"\\2\"" OUTPUT_VARIABLE kconfig_env_lines)
list(JOIN kconfig_env_lines "\n" kconfig_env_text)
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/kconfig.env CONTENT "${kconfig_env_text}\n" @ONLY)

# The same dirs of each CPU, <CPU>_KCONFIG_*_DIR: what its Kconfig is parsed into
foreach(cpu IN LISTS TLK_CPUS)
    if(CONFIG_TLK_MULTICORE)
        set(${cpu}_KCONFIG_BINARY_DIR      "${KCONFIG_BINARY_DIR}/${cpu}/kconfig")
        set(${cpu}_KCONFIG_MODULES_DIR     "${KCONFIG_MODULES_DIR}/${cpu}/kconfig/modules")
        set(${cpu}_KCONFIG_APPLICATION_DIR "${KCONFIG_APPLICATION_DIR}/${cpu}/kconfig/app")
    else()
        set(${cpu}_KCONFIG_BINARY_DIR  "${KCONFIG_BINARY_DIR}")
        set(${cpu}_KCONFIG_MODULES_DIR "${KCONFIG_MODULES_DIR}")
    endif()
endforeach()

# Parse the Kconfig of each CPU with its prefix (cmake/modules/kconfig.cmake)
set(KCONFIG_BUILD_FILE ${TELINK_BASE}/Kconfig.build)
set(KCONFIG_FILES ${KCONFIG_BUILD_FILE} ${TELINK_BASE}/Kconfig.firmware ${KCONFIG_SOC_SERIES_DIR}/Kconfig.build)

foreach(cpu IN LISTS TLK_CPUS)
    set(prefix "")
    if(${cpu}_KCONFIG_PREFIX)
        set(prefix PREFIX ${${cpu}_KCONFIG_PREFIX})
    endif()

    # 1. The firmware, core/configs and system also filled from the CPU's YAML
    if(NOT IS_SDK_MODE)
        set(out "${${cpu}_KCONFIG_BINARY_DIR}")
        tlk_kconfig_properties(${cpu} properties)

        tlk_kconfig_parse("${TELINK_BASE}/core/api"     "${out}/core/api"     ${prefix})
        tlk_kconfig_parse("${TELINK_BASE}/core/configs" "${out}/core/configs" ${prefix} PROPERTIES "${properties}")
        tlk_kconfig_parse("${TELINK_BASE}/system"       "${out}/system"       ${prefix} PROPERTIES "${properties}")
    endif()

    # 2. The modules
    set(modules_dir "${TELINK_BASE}/modules")
    if(TLK_PROJECT_MODULES)
        set(modules_dir "${${cpu}_APP_DIR}/modules")
    endif()
    tlk_kconfig_parse("${modules_dir}" "${${cpu}_KCONFIG_MODULES_DIR}" ${prefix})

    # 3. The application, only for the prefixes of a multi-core chip
    if(CONFIG_TLK_MULTICORE)
        tlk_kconfig_parse("${${cpu}_APP_DIR}" "${${cpu}_KCONFIG_APPLICATION_DIR}" ${prefix})
    endif()
endforeach()

# Only the parsing: what the VS Code extension's Build Config editor needs before it reads build.config
add_custom_target(parse_kconfig DEPENDS ${KCONFIG_FILES})
# === Kconfig ===


# === build.config ===
# Made only by its targets, both after the parsed Kconfig: the menu or the defaults with prj.conf
set(BUILD_CONFIG_FILE ${CMAKE_BINARY_DIR}/build.config)

add_custom_target(
    config_build
    COMMAND ${CMAKE_COMMAND} -E env KCONFIG_CONFIG=${BUILD_CONFIG_FILE} ${KCONFIG_ENV}
            ${PYTHON_EXECUTABLE} ${MENUCONFIG_SCRIPT} ${KCONFIG_BUILD_FILE}
    DEPENDS ${KCONFIG_FILES}
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    USES_TERMINAL
    VERBATIM
)

# prj.conf of the applications: read as it is on a single-core chip, parsed with the CPU's prefix on a
# multi-core one. A slave with its own application (APP_<CPU>), or none, is turned on
set(PRJ_CONF_FILES "")
set(BUILD_CONFIG_INPUTS "")
foreach(cpu IN LISTS TLK_CPUS)
    if(NOT cpu STREQUAL master)
        if(NOT APPLICATION_SOURCE_DIR_${cpu})
            continue()
        endif()
        list(APPEND BUILD_CONFIG_INPUTS --set TLK_CPU_${cpu}=y)
    endif()

    set(prj_conf "${${cpu}_APP_DIR}/prj.conf")
    if(NOT EXISTS "${prj_conf}")
        continue()
    endif()
    if(CONFIG_TLK_MULTICORE)
        set(parsed_prj_conf "${${cpu}_KCONFIG_APPLICATION_DIR}/prj.conf")
        tlk_prj_conf_parse("${prj_conf}" "${parsed_prj_conf}" "${${cpu}_KCONFIG_PREFIX}")
        set(prj_conf "${parsed_prj_conf}")
    endif()
    list(APPEND PRJ_CONF_FILES "${prj_conf}")
    list(APPEND BUILD_CONFIG_INPUTS --input "${prj_conf}")
endforeach()

add_custom_target(
    config_build_default
    COMMAND ${CMAKE_COMMAND} -E env ${KCONFIG_ENV}
            ${PYTHON_EXECUTABLE} ${TELINK_BASE}/scripts/generators/build_config_gen.py
            ${KCONFIG_BUILD_FILE} ${BUILD_CONFIG_FILE} ${BUILD_CONFIG_INPUTS}
    DEPENDS ${KCONFIG_FILES} ${PRJ_CONF_FILES}
    WORKING_DIRECTORY ${TELINK_BASE}
    COMMENT "Making the default build.config"
    VERBATIM
)

# Before any target CMake runs again if chip.config or build.config changed. A file that doesn't exist
# yet can't be a dependency, the glob notices when build.config appears
file(GLOB build_config CONFIGURE_DEPENDS ${BUILD_CONFIG_FILE})
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CHIP_CONFIG_FILE} ${build_config})

set(TLK_CPUS_BUILT "" CACHE INTERNAL "CPUs configured, the master first")
if(NOT EXISTS ${BUILD_CONFIG_FILE})
    message(STATUS "No build.config yet: no CPU is configured")
    add_custom_target(
        no_build_config ALL
        COMMAND ${CMAKE_COMMAND} -E echo "No build.config: make config-build (the menu) or make cmake (the defaults)"
        COMMAND ${CMAKE_COMMAND} -E false
        VERBATIM
    )
    return()
endif()

parse_configs(${BUILD_CONFIG_FILE})
# === build.config ===


# === Application projects ===
# For each CPU:
# 1. The master is always on, a slave only if build.config turns it on (TLK_CPU_<CPU>). One that is off
#    is skipped, its application stays in the cache
# 2. Its application. The common one becomes its own, without any it runs the service - a warning, unless
#    it was asked for (APP_<CPU>=none)
# 3. Its build.config. Single-core: build.config itself. Multi-core: <CPU>/build.config, made from
#    build.config - only this CPU's symbols, and CONFIG_TLK_CPU (a single-core chip has it in chip.config)
# 4. The application project in build/<CPU>, reconfigured when its build.config changes
set(APPLICATION_CMAKE_ARGS
    -DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
    -DCMAKE_PREFIX_PATH=${TELINK_BASE}
    -DPython3_EXECUTABLE=${PYTHON_EXECUTABLE}
    -DCHIP_CONFIG_FILE=${CHIP_CONFIG_FILE}
)
if(NOT IS_SDK_MODE) # The headers from YAML, an SDK has them in its packages
    list(APPEND APPLICATION_CMAKE_ARGS -DGENERATED_SERIES_DIR=${GENERATED_SERIES_DIR})
endif()
if(DEFINED CONFIG_TLK_TOOLCHAIN_TYPE)
    list(APPEND APPLICATION_CMAKE_ARGS -DCONFIG_TLK_TOOLCHAIN_TYPE=${CONFIG_TLK_TOOLCHAIN_TYPE})
endif()
if(DEFINED TLK_EXPORT_MODULE_LIBRARIES)
    list(APPEND APPLICATION_CMAKE_ARGS -DTLK_EXPORT_MODULE_LIBRARIES=${TLK_EXPORT_MODULE_LIBRARIES})
endif()
if(DEFINED TLK_PROJECT_MODULES)
    list(APPEND APPLICATION_CMAKE_ARGS -DTLK_PROJECT_MODULES=${TLK_PROJECT_MODULES})
endif()

set(cpus_built "")
foreach(cpu IN LISTS TLK_CPUS)
    # 1.
    if(NOT cpu STREQUAL master AND NOT CONFIG_TLK_CPU_${cpu})
        continue()
    endif()

    # 2.
    if(NOT APPLICATION_SOURCE_DIR_${cpu} AND ${cpu}_APP_DIR STREQUAL CPU_SERVICE_DIR)
        message(WARNING "${cpu} has no application, it runs the service. Give it one: make reconfigure APP_${cpu}=<app>")
    elseif(NOT APPLICATION_SOURCE_DIR_${cpu})
        tlk_keep_application(${cpu} "${${cpu}_APP_DIR}")
    endif()
    message(STATUS "${cpu}: ${${cpu}_APP_DIR}")

    # 3.
    set(cpu_config ${BUILD_CONFIG_FILE})
    set(cpu_config_target "")
    if(CONFIG_TLK_MULTICORE)
        set(cpu_config ${CMAKE_BINARY_DIR}/${cpu}/build.config)
        set(cpu_config_target cpu_${cpu}_build_config)
        set(prefix "")
        if(${cpu}_KCONFIG_PREFIX)
            set(prefix --prefix ${${cpu}_KCONFIG_PREFIX})
        endif()

        # TODO: hack - every CPU keeps TLK_CPU_N22 (the D25 must know the N22 is on), until a Kconfig file for it
        add_custom_command(
            OUTPUT ${cpu_config}
            COMMAND ${CMAKE_COMMAND} -E env ${KCONFIG_ENV}
                    ${PYTHON_EXECUTABLE} ${TELINK_BASE}/scripts/generators/cpu_build_config_gen.py
                    ${KCONFIG_BUILD_FILE} ${BUILD_CONFIG_FILE} ${cpu_config}
                    --kconfig ${TELINK_BASE}/Kconfig.firmware
                    --env KCONFIG_BINARY_DIR=${${cpu}_KCONFIG_BINARY_DIR}
                          KCONFIG_MODULES_DIR=${${cpu}_KCONFIG_MODULES_DIR}
                          KCONFIG_APPLICATION_DIR=${${cpu}_KCONFIG_APPLICATION_DIR}
                    ${prefix}
                    --keep TLK_CPU_N22
                    --set TLK_CPU=${cpu}
            DEPENDS ${BUILD_CONFIG_FILE} ${KCONFIG_FILES} ${TELINK_BASE}/scripts/generators/cpu_build_config_gen.py
            WORKING_DIRECTORY ${TELINK_BASE}
            COMMENT "Making ${cpu}/build.config"
            VERBATIM
        )
        add_custom_target(${cpu_config_target} DEPENDS ${cpu_config})
    endif()

    # 4.
    ExternalProject_Add(cpu_${cpu}
        SOURCE_DIR ${${cpu}_APP_DIR}
        BINARY_DIR ${CMAKE_BINARY_DIR}/${cpu}
        PREFIX ${CMAKE_BINARY_DIR}/_cpus/${cpu}
        CMAKE_GENERATOR ${CMAKE_GENERATOR}
        CMAKE_ARGS ${APPLICATION_CMAKE_ARGS} -DCPU_BUILD_CONFIG_FILE=${cpu_config}
        CONFIGURE_HANDLED_BY_BUILD TRUE
        BUILD_ALWAYS TRUE
        INSTALL_COMMAND ""
        STEP_TARGETS configure
        USES_TERMINAL_CONFIGURE TRUE
        USES_TERMINAL_BUILD TRUE
        DEPENDS ${cpu_config_target}
    )
    list(APPEND cpus_built ${cpu})
endforeach()

# For the Makefile
set(TLK_CPUS_BUILT ${cpus_built} CACHE INTERNAL "CPUs configured, the master first")
message(STATUS "CPUs: ${cpus_built}")

# Targets that run a target of every application project, configured first:
# 1. configure_cpus: only configures. Its build.ninja is made again if its build.config changed
# 2. The pinmux targets
list(TRANSFORM cpus_built PREPEND "cpu_" OUTPUT_VARIABLE cpu_configures)
list(TRANSFORM cpu_configures APPEND "-configure")

function(tlk_add_cpus_target NAME CPU_TARGET)
    set(commands "")
    foreach(cpu IN LISTS cpus_built)
        list(APPEND commands COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}/${cpu} --target ${CPU_TARGET})
    endforeach()
    add_custom_target(${NAME} ${commands} USES_TERMINAL VERBATIM)
    add_dependencies(${NAME} ${cpu_configures})
endfunction()

tlk_add_cpus_target(configure_cpus         build.ninja)
tlk_add_cpus_target(autogenerate_dotpinmux autogenerate_dotpinmux)
tlk_add_cpus_target(update_dotpinmux       update_dotpinmux)
# === Application projects ===
