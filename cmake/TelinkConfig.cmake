# SPDX-License-Identifier: Apache-2.0
#
# The Telink package, loaded by find_package(Telink): the settings of the build system, then the
# project being configured: the orchestrator's (cmake/modules/orchestrator.cmake) or an application's
# (cmake/modules/application.cmake).

cmake_minimum_required(VERSION 3.20.0)

message(STATUS "UNISDK Cmake configuration entry from: ${CMAKE_CURRENT_SOURCE_DIR}")
message(STATUS "Cmake binary dir: ${CMAKE_BINARY_DIR}")
message(STATUS "CMake version: ${CMAKE_VERSION}")

# === Settings ===
# The SDK is the directory above this file. Cached for scripts/tlkpkg/kconfig_web.py
get_filename_component(TELINK_BASE "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(TELINK_BASE ${TELINK_BASE} CACHE PATH "Telink base directory" FORCE)

list(PREPEND CMAKE_MODULE_PATH ${TELINK_BASE}/cmake/modules)

# SRC (source checkout, builds the libraries) or SDK (export, links the prebuilt ones)
file(STRINGS "${TELINK_BASE}/version.yaml" SDK_TYPE REGEX "^type:")
string(TOUPPER "${SDK_TYPE}" SDK_TYPE)

if(SDK_TYPE MATCHES "^TYPE:[ \t]*[\"']?SRC")
    set(IS_SDK_MODE 0)
    message(STATUS "DEV SRC mode")
elseif(SDK_TYPE MATCHES "^TYPE:[ \t]*[\"']?SDK")
    set(IS_SDK_MODE 1)
    message(STATUS "DEV SDK mode")
else()
    message(FATAL_ERROR "${TELINK_BASE}/version.yaml must have 'type: SRC' or 'type: SDK'")
endif()

# The executable's target. Its output name can be changed by CONFIG_TLK_USE_CUSTOM_ARTIFACT_NAME
# (root CMakeLists.txt)
set(TARGET_NAME Telink)
set(TLK_ARTIFACT_NAME "Telink")
# === Settings ===

include(python)
include(extensions)

# The orchestrator project (cmake/orchestrator) or an application project, one per CPU
if(PROJECT_NAME STREQUAL "Telink_Orchestrator")
    message(STATUS "Orchestrator Cmake configuration")
    include(orchestrator)
else()
    message(STATUS "Application Cmake configuration")
    include(application)
endif()
