# SPDX-License-Identifier: Apache-2.0

# Entry point of the Telink package: find_package(Telink) loads this file.
# The SDK is found through CMAKE_PREFIX_PATH (or Telink_DIR), so the SDK root
# is always the directory above this file.
set(TELINK_PACKAGE_INCLUDED TRUE)
set(TARGET_NAME Telink)

# TELINK_BASE in the cache is the one source of the SDK path.
# With CMAKE_PREFIX_PATH, Telink_DIR is dropped so every configure finds the
# SDK there again: switching the SDK is just a reconfigure with another path.
# Older setups pass -DTelink_DIR instead and keep it.
if(CMAKE_PREFIX_PATH)
  unset(Telink_DIR CACHE)
endif()
get_filename_component(TELINK_BASE "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(TELINK_BASE ${TELINK_BASE} CACHE PATH "Telink base directory" FORCE)

list(PREPEND CMAKE_MODULE_PATH ${TELINK_BASE}/cmake/modules)

if(NOT DEFINED APPLICATION_SOURCE_DIR)
  set(APPLICATION_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR} CACHE PATH
      "Application Source Directory"
  )
endif()

if(NOT DEFINED APPLICATION_BINARY_DIR)
  set(APPLICATION_BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR} CACHE PATH
      "Application Binary Directory"
  )
endif()

message(NOTICE "Loading Telink default modules")
include(telink_default NO_POLICY_SCOPE)
