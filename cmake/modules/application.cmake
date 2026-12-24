# SPDX-License-Identifier: Apache-2.0
#
# An application project, build/<CPU>: the application of one CPU, its own CMakeLists.txt. Here: the
# build modules and the SDK for that CPU. Included by cmake/TelinkConfig.cmake.
#
# Given by the orchestrator (cmake/modules/orchestrator.cmake), all required:
#   CHIP_CONFIG_FILE      - chip.config: the hardware
#   CPU_BUILD_CONFIG_FILE - this CPU's build.config: the software (single-core: build/build.config,
#                           multi-core: build/<CPU>/build.config)
#   GENERATED_SERIES_DIR  - where the headers from YAML go (SRC only, an SDK has them in its packages)
# CONFIG_TLK_CPU, which CPU it is, comes from chip.config (single-core) or build.config (multi-core).

include_guard(GLOBAL)

# Required parameters for an application Cmake configuration
set(APPLICATION_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(APPLICATION_PARAMETERS CHIP_CONFIG_FILE CPU_BUILD_CONFIG_FILE)

if(NOT IS_SDK_MODE)
    list(APPEND APPLICATION_PARAMETERS GENERATED_SERIES_DIR)
endif()

foreach(parameter IN LISTS APPLICATION_PARAMETERS)
    if(NOT ${parameter})
        message(FATAL_ERROR "${parameter} is not set. The orchestrator gives it, an application is not "
                            "configured on its own: make cmake APP=<app>")
    endif()
endforeach()

include(autoconf)

if(NOT IS_SDK_MODE)
    include(yaml_helper)
endif()
include(version)
include(compiler)
include(pinmux)
include(linker)
include(library)

add_subdirectory(${TELINK_BASE} ${CMAKE_BINARY_DIR}/telink)
