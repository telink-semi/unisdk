# SDK body: added by cmake/modules/application.cmake (via find_package(Telink)) from an
# application's CMakeLists.txt. Not a standalone project - configure a sample.

# find_package(Telink) runs before the application's project(): the toolchain
# is set by then, so the languages (ASM for startup code) are enabled here
project(${TARGET_NAME} LANGUAGES ASM C CXX)

# Include the sources
# Startup file: the core's own (packages/<CORE>/startup/cstartup_flash.S, shared by all its SoC
# series and CPU cores), otherwise the common one
set(TLK_CORE_STARTUP_FILE "${CMAKE_CURRENT_SOURCE_DIR}/packages/${CONFIG_TLK_CORE}/startup/cstartup_flash.S")
if(EXISTS "${TLK_CORE_STARTUP_FILE}")
    list(APPEND SOURCES "${TLK_CORE_STARTUP_FILE}")
else()
    list(APPEND SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/core/common/startup/cstartup_flash.S")
endif()

if (CONFIG_TLK_PM_RAM_RETENTION_ENABLE)
    list(APPEND SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/core/common/startup/tl_context.S")
endif()


# Override TLK_ARTIFACT_NAME based on Kconfig setting
if(CONFIG_TLK_USE_CUSTOM_ARTIFACT_NAME)
    if(CONFIG_TLK_CUSTOM_ARTIFACT_NAME)
        set(TLK_ARTIFACT_NAME "${CONFIG_TLK_CUSTOM_ARTIFACT_NAME}")
    else()
        get_filename_component(TLK_ARTIFACT_NAME "${APPLICATION_SOURCE_DIR}" NAME)
    endif()
endif()

message(STATUS "Output artifact: ${TLK_ARTIFACT_NAME}")


# === Main Executable ===

# Executable target settings
add_executable(${TARGET_NAME} ${SOURCES})

set_target_properties(${TARGET_NAME} PROPERTIES
    SUFFIX ".elf"
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
    OUTPUT_NAME "${TLK_ARTIFACT_NAME}"
)

# Ensure the target depends on preprocess_linker target defined in linker.cmake
add_dependencies(${TARGET_NAME} preprocess_linker)

# Ensure the target depends on generate_git_version target defined in version.cmake
add_dependencies(${TARGET_NAME} generate_git_version)

# Apply compiler and linker options using the functions from respective modules
telink_apply_compiler_options(${TARGET_NAME})
telink_apply_linker_options(${TARGET_NAME})
target_include_directories(${TARGET_NAME} PRIVATE .)

add_dependencies(${TARGET_NAME} generate_autoconf)
add_dependencies(${TARGET_NAME} check_pinmux)

# Include paths, searched in this order (<generated> is build/generated/<SERIES>):
#   1. ./core                                  - the SDK's own headers (include/, api/include/, multicore/include/)
#   2. <generated>/<CPU>                       - dev mode: headers from the CPU core's own YAML (yaml_helper.cmake)
#   3. <generated>                             - dev mode: headers from the YAML shared by the series' cores
#   4. packages/<CORE>/soc/<SERIES>/<CPU>      - hand-written headers of the CPU core; in the SDK also 2, exported
#   5. packages/<CORE>/soc/<SERIES>            - hand-written headers of the series; in the SDK also 3, exported
# Of two headers of the same name the generated one wins over a hand-written one, the CPU core's one over the series'.
target_include_directories(${TARGET_NAME} PRIVATE ./core)                                            # Path to root headers (e.g. api/include/*.h)

if(NOT IS_SDK_MODE)
    add_dependencies(${TARGET_NAME} generate_headers)

    target_include_directories(${TARGET_NAME} PRIVATE ${GENERATED_SERIES_DIR}/${CONFIG_TLK_CPU}) # Path to generated soc series CPU core header files from YAML files
    target_include_directories(${TARGET_NAME} PRIVATE ${GENERATED_SERIES_DIR}) # Path to generated soc series header files from YAML files
endif()

target_include_directories(${TARGET_NAME} PRIVATE ./packages/${CONFIG_TLK_CORE}/soc/${CONFIG_TLK_SOC_SERIES}/${CONFIG_TLK_CPU}) # Path to soc series CPU core header files
target_include_directories(${TARGET_NAME} PRIVATE ./packages/${CONFIG_TLK_CORE}/soc/${CONFIG_TLK_SOC_SERIES}) # Path to soc series header files


# Library target settings

# Base name for all SOC libraries. Must follow the pattern "telink-unisdk-<SOC_SERIES>-<CPU>":
# scripts/tlkpkg/mcu/mcu_export.py collects them by it.
if(CONFIG_TLK_TOOLCHAIN_TYPE STREQUAL "zephyr")
    set(TARGET_SOC_LIBRARY "telink-unisdk-${CONFIG_TLK_SOC_SERIES}-${CONFIG_TLK_CPU}-zephyr")
else()
    set(TARGET_SOC_LIBRARY "telink-unisdk-${CONFIG_TLK_SOC_SERIES}-${CONFIG_TLK_CPU}")
endif()


#! Wrap the interdependent static libraries in a linker group so the
#! single-pass BFD linker can resolve backward references between them
#! (e.g. BLE HAL → RF/SKE symbols provided by the SOC libraries).
#! The group is closed after the module (BLE) libraries are linked.
target_link_libraries(${TARGET_NAME} PRIVATE "-Wl,--start-group")

#! Main SOC lib last — provides symbols for all driver libs above
telink_add_library(${TARGET_SOC_LIBRARY})

# Set the include directories to the libraries
if(NOT IS_SDK_MODE)
    telink_libraries_include_directories(PRIVATE .)
    telink_libraries_include_directories(PRIVATE ./core)                                            # Path to root headers (e.g. api/include/*.h)

    # The same order as the target's
    telink_libraries_include_directories(PRIVATE ${GENERATED_SERIES_DIR}/${CONFIG_TLK_CPU}) # Path to generated soc series CPU core header files from YAML files
    telink_libraries_include_directories(PRIVATE ${GENERATED_SERIES_DIR}) # Path to generated soc series header files from YAML files

    telink_libraries_include_directories(PRIVATE ./packages/${CONFIG_TLK_CORE}/soc/${CONFIG_TLK_SOC_SERIES}/${CONFIG_TLK_CPU}) # Path to soc series CPU core header files
    telink_libraries_include_directories(PRIVATE ./packages/${CONFIG_TLK_CORE}/soc/${CONFIG_TLK_SOC_SERIES}) # Path to soc series header files
endif()

add_subdirectory(common)
add_subdirectory(core)
add_subdirectory(packages)
add_subdirectory(system)
add_subdirectory(modules)

#! Close the linker group opened above. The resolver now repeatedly
#! scans all archives inside the group until every symbol is resolved.
target_link_libraries(${TARGET_NAME} PRIVATE "-Wl,--end-group")


# Collect the sources from all registered SOC libraries
telink_declare_libraries_target(${TARGET_SOC_LIBRARY})
