# SPDX-License-Identifier: Apache-2.0
#
# The configuration of this application project, given by the orchestrator (cmake/modules/orchestrator.cmake):
# chip.config (CHIP_CONFIG_FILE) and this CPU's build.config (CPU_BUILD_CONFIG_FILE), read into CMake
# variables and into autoconf.h.

include_guard(GLOBAL)

set(CONFIG_FILES ${CHIP_CONFIG_FILE} ${CPU_BUILD_CONFIG_FILE})

foreach(config_file IN LISTS CONFIG_FILES)
    if(NOT EXISTS "${config_file}")
        message(FATAL_ERROR "No ${config_file}")
    endif()

    parse_configs(${config_file})
endforeach()

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CONFIG_FILES})

if(NOT CONFIG_TLK_CPU)
    message(FATAL_ERROR "No CONFIG_TLK_CPU in ${CHIP_CONFIG_FILE} (single-core) or ${CPU_BUILD_CONFIG_FILE} (multi-core)")
endif()


# === Auto-generated file: autoconf.h ===
set(AUTOCONF_GEN_SCRIPT "${TELINK_BASE}/scripts/generators/config_h_gen.py") # Script to generate configs header from the config files
set(AUTOCONF_H ${CMAKE_BINARY_DIR}/autoconf.h)

# Custom command to automatically update autoconf.h if the config files change
add_custom_command(
    OUTPUT  ${AUTOCONF_H}
    COMMAND ${PYTHON_EXECUTABLE} ${AUTOCONF_GEN_SCRIPT} ${AUTOCONF_H} ${CONFIG_FILES}
    DEPENDS ${CONFIG_FILES}
    COMMENT "Generating ${CONFIG_TLK_CPU}/autoconf.h"
    VERBATIM
)

# Custom target for automatically update autoconf.h
add_custom_target(
    generate_autoconf
    DEPENDS ${AUTOCONF_H}
    COMMENT "Generating autoconf.h"
)
# === Auto-generated file: autoconf.h ===
