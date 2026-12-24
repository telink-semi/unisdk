# SPDX-License-Identifier: Apache-2.0
#
# Every module is picked up automatically - see telink_add_modules() in
# cmake/modules/extensions.cmake. TLK_PROJECT_MODULES: from the project's
# own modules/ (where tlkpkg installs them) instead of this directory.

option(TLK_PROJECT_MODULES "Take the modules from the project's modules/ instead of the SDK's" OFF)

if(TLK_PROJECT_MODULES)
    if(IS_DIRECTORY ${APPLICATION_SOURCE_DIR}/modules)
        telink_add_modules(${APPLICATION_SOURCE_DIR}/modules ${CMAKE_BINARY_DIR}/project_modules)
    endif()
else()
    telink_add_modules(${CMAKE_CURRENT_SOURCE_DIR})
endif()
