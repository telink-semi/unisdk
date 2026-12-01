# SPDX-License-Identifier: Apache-2.0
#
# Every module is picked up automatically - see telink_add_modules() in
# cmake/modules/extensions.cmake. TLK_PROJECT_MODULES: from the project's
# own modules/ (where tlkpkg installs them) instead of this directory.

# TODO: temporary - ble_controller is a west checkout of the upstream repo,
# whose CMakeLists.txt doesn't guard itself on its Kconfig symbol yet, so
# guard it here. Drop this once it returns early when the symbol is off.
if(NOT CONFIG_TLK_BLE_CONTROLLER)
    list(APPEND TLK_MODULES_SKIP ble_controller)
endif()

option(TLK_PROJECT_MODULES "Take the modules from the project's modules/ instead of the SDK's" OFF)

if(TLK_PROJECT_MODULES)
    if(IS_DIRECTORY ${APPLICATION_SOURCE_DIR}/modules)
        telink_add_modules(${APPLICATION_SOURCE_DIR}/modules ${CMAKE_BINARY_DIR}/project_modules)
    endif()
else()
    telink_add_modules(${CMAKE_CURRENT_SOURCE_DIR})
endif()
