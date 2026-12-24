# SPDX-License-Identifier: Apache-2.0

include_guard(GLOBAL)

include(extensions)
include(python)

# Linker configuration
set(CMAKE_C_LINK_EXECUTABLE "<CMAKE_C_COMPILER> <FLAGS> <CMAKE_C_LINK_FLAGS> <LINK_FLAGS> <OBJECTS> -o <TARGET> <LINK_LIBRARIES>")
set(CMAKE_VERBOSE_MAKEFILE ON)
set(CMAKE_SKIP_RPATH True)
set(CMAKE_LINK_LIBRARY_SUFFIX "")

# Read the settings
if(CONFIG_TLK_TOOLCHAIN_TYPE STREQUAL "zephyr")
    set(SETTINGS_FILE "${TELINK_BASE}/common/build_settings_zephyr.json")
else()
    set(SETTINGS_FILE "${TELINK_BASE}/common/build_settings.json")
endif()
file(READ "${SETTINGS_FILE}" TARGET_JSON)

string(JSON LINKER_OPTS GET ${TARGET_JSON} linker_options)

if(LINKER_OPTS)
    json_to_list(${LINKER_OPTS} LINKER_OPTS_LIST)
endif()

# The CPU flags (TLK_CPU_FLAGS, compiler.cmake): the link needs the same ones as the compiles.
if(TLK_CPU_FLAGS)
    list(APPEND LINKER_OPTS_LIST ${TLK_CPU_FLAGS})
endif()

# Apply toolchain-specific extra flags (e.g. -march/-mabi for the hardware-FPU
# toolchain variant) after the JSON-based options, so they override the ABI
# implied by -mcpu there. The linker driver invocation needs the same flags as
# the compiler to select the matching libgcc/libc multilib.
if(TLK_TOOLCHAIN_EXTRA_FLAGS)
    list(APPEND LINKER_OPTS_LIST ${TLK_TOOLCHAIN_EXTRA_FLAGS})
endif()

# Set path to hardware-specific properties "chip" header file.
# Macros from this header are needed for common linker script.

if(CONFIG_TLK_CORE)
    # tlk_chip.h of this CPU or of the SoC series (yaml_helper.cmake), searched in this order
    if(NOT IS_SDK_MODE)
        set(CHIP_H ${properties_chip_HEADER})
    else()
        foreach(level_dir soc/${CONFIG_TLK_SOC_SERIES}/${CONFIG_TLK_CPU} soc/${CONFIG_TLK_SOC_SERIES})
            set(CHIP_H ${TELINK_BASE}/packages/${CONFIG_TLK_CORE}/${level_dir}/properties/tlk_chip.h)

            if(EXISTS ${CHIP_H})
                break()
            endif()
        endforeach()
    endif()

    message(STATUS "Detected Chip Header: ${CHIP_H}")
else()
    message(FATAL_ERROR
        "CONFIG_TLK_CORE is not defined! \n"
        "This variable is required to set the path for properties/chip.h \n"
        "Please check if it exists in your .config file or if the Kconfig parsing was successful."
    )
endif()

# The boot mailbox size comes from the mcuboot module, so its header is only
# needed when mcuboot is enabled, and it lives wherever the modules are taken
# from (see modules/CMakeLists.txt).
set(LINKER_IMACROS --imacros=${AUTOCONF_H} --imacros=${CHIP_H})
set(LINKER_IMACROS_DEPS ${CHIP_H} ${AUTOCONF_H})
if(CONFIG_TLK_MCUBOOT)
    if(TLK_PROJECT_MODULES)
        set(MCUBOOT_MODULE_DIR ${APPLICATION_SOURCE_DIR}/modules/mcuboot)
    else()
        set(MCUBOOT_MODULE_DIR ${TELINK_BASE}/modules/mcuboot)
    endif()
    set(MCUBOOT_RECOVERY_H ${MCUBOOT_MODULE_DIR}/include/tlk_mcuboot_recovery.h)
    if(NOT EXISTS ${MCUBOOT_RECOVERY_H})
        message(FATAL_ERROR "CONFIG_TLK_MCUBOOT is enabled but ${MCUBOOT_RECOVERY_H} is missing")
    endif()
    list(APPEND LINKER_IMACROS --imacros=${MCUBOOT_RECOVERY_H})
    list(APPEND LINKER_IMACROS_DEPS ${MCUBOOT_RECOVERY_H})
endif()

add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/flash_boot.ld
    COMMAND ${CMAKE_C_COMPILER} -E -P -x c ${LINKER_IMACROS} ${TELINK_BASE}/core/common/startup/flash_boot.link -o ${CMAKE_BINARY_DIR}/flash_boot.ld
    DEPENDS ${TELINK_BASE}/core/common/startup/flash_boot.link ${LINKER_IMACROS_DEPS}
    COMMENT "Preprocessing linker script"
)

add_custom_target(preprocess_linker ALL
    DEPENDS ${CMAKE_BINARY_DIR}/flash_boot.ld ${CHIP_H} ${AUTOCONF_H}
)

# Add linker options for output files
list(APPEND LINKER_OPTS_LIST "-${CONFIG_TLK_OPTIMIZATION_LEVEL}")
list(APPEND LINKER_OPTS_LIST "-T${CMAKE_BINARY_DIR}/flash_boot.ld")
list(APPEND LINKER_OPTS_LIST "-Wl,-Map=${CMAKE_BINARY_DIR}/${TLK_ARTIFACT_NAME}.map")

# Function to apply linker options to a target
function(telink_apply_linker_options target)
    set_property(TARGET ${target} APPEND PROPERTY
        LINK_DEPENDS ${CMAKE_BINARY_DIR}/flash_boot.ld
    )
    target_link_options(${target} PRIVATE ${LINKER_OPTS_LIST})

    # Add post-build commands
    string(JSON OBJ_COPY GET ${TARGET_JSON} obj_copy)
    if(OBJ_COPY)
        json_to_list(${OBJ_COPY} OBJ_COPY_LIST)
        add_custom_command(TARGET ${target} POST_BUILD COMMAND ${CMAKE_OBJCOPY} ${OBJ_COPY_LIST} ${CMAKE_BINARY_DIR}/${TLK_ARTIFACT_NAME}.elf ${CMAKE_BINARY_DIR}/${TLK_ARTIFACT_NAME}.bin)
    endif()

    string(JSON OBJ_DUMP GET ${TARGET_JSON} obj_dump)
    if(OBJ_DUMP)
        json_to_list(${OBJ_DUMP} OBJ_DUMP_LIST)
        add_custom_command(TARGET ${target} POST_BUILD COMMAND ${CMAKE_OBJDUMP} ${OBJ_DUMP_LIST} ${CMAKE_BINARY_DIR}/${TLK_ARTIFACT_NAME}.elf > ${CMAKE_BINARY_DIR}/${TLK_ARTIFACT_NAME}.lst)
    endif()

    string(JSON PRINT_SIZE GET ${TARGET_JSON} print_size)
    if(PRINT_SIZE)
        json_to_list(${PRINT_SIZE} PRINT_SIZE_LIST)
        add_custom_command(TARGET ${target} POST_BUILD COMMAND ${CMAKE_PRINTSIZE} ${PRINT_SIZE_LIST} ${CMAKE_BINARY_DIR}/${TLK_ARTIFACT_NAME}.elf)
    endif()

    # Add firmware check script
    set(CHECK_FW_SCRIPT_PATH "${TELINK_BASE}/scripts/tlk_check_fw.py")
    add_custom_command(TARGET ${target} POST_BUILD COMMAND ${PYTHON_EXECUTABLE} ${CHECK_FW_SCRIPT_PATH} ${CMAKE_BINARY_DIR}/${TLK_ARTIFACT_NAME}.bin)
endfunction()
