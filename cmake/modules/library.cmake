set(TARGET_LIBRARY_BUILD_DIR "${CMAKE_BINARY_DIR}/libraries") # Output directory for libraries buiding
set(LIBRARY_BASE_DIR "${TELINK_BASE}/packages/${CONFIG_TLK_CORE}/libraries") # Prebuilt libraries of the installed MCU package (SDK mode)
set(TELINK_SOC_LIBS "") # Accumulates all SOC library targets registered via telink_add_library()

# Declares a static SOC library.
# Dev mode:     always creates and builds the library target.
# Exported SDK: links the prebuilt .a only if CONDITION config variable is set (absent = always link).
#
# Usage: telink_add_library(<name> [CONDITION <config_var>])
macro(telink_add_library LIB_NAME)
    if(NOT IS_SDK_MODE)
        add_library(${LIB_NAME} STATIC EXCLUDE_FROM_ALL)

        message(STATUS "DEV SRC: Library to build: ${LIB_NAME}")

        set_target_properties(${LIB_NAME} PROPERTIES
            ARCHIVE_OUTPUT_DIRECTORY ${TARGET_LIBRARY_BUILD_DIR}
        )

        add_dependencies(${LIB_NAME} generate_headers)
        # telink_apply_compiler_options() below force-includes AUTOCONF_H, PINMUX_H and
        # GIT_VERSION_H via --imacros; without these dependencies nothing generates those
        # headers before compiling this target, which then races their generation.
        add_dependencies(${LIB_NAME} generate_autoconf check_pinmux generate_git_version)

        add_custom_command(TARGET ${LIB_NAME} POST_BUILD
            COMMAND ${CMAKE_STRIP} -g $<TARGET_FILE:${LIB_NAME}>
            COMMAND ${CMAKE_RANLIB} $<TARGET_FILE:${LIB_NAME}>
            COMMENT "DEV SRC: Stripping and reindexing ${LIB_NAME}"
        )

        telink_apply_compiler_options(${LIB_NAME})

        list(APPEND TELINK_SOC_LIBS ${LIB_NAME})
    else()
        cmake_parse_arguments(LINK "" "CONDITION" "" ${ARGN})

        # If CONDITION not provided → always link.
        # If provided → check the value of that config variable (e.g. CONFIG_TLK_PM = y/n).
        if (NOT DEFINED LINK_CONDITION OR DEFINED ${LINK_CONDITION})
            message(STATUS "SDK: Linking library: ${LIB_NAME}")

            target_link_libraries(${TARGET_NAME} PRIVATE
                "${LIBRARY_BASE_DIR}/lib${LIB_NAME}.a"
            )
        endif()
    endif()
endmacro()

# Applies include directories to all registered SOC libraries.
# Usage: telink_libraries_include_directories(PRIVATE <path> ...)
macro(telink_libraries_include_directories)
    if(NOT IS_SDK_MODE)
        foreach(_lib IN LISTS TELINK_SOC_LIBS)
            target_include_directories(${_lib} ${ARGN})
        endforeach()
    endif()
endmacro()


# Applies compile options to all registered SOC libraries.
# Usage: telink_libraries_compile_options(PRIVATE <options> ...)
macro(telink_libraries_compile_options)
    if(NOT IS_SDK_MODE)
        foreach(_lib IN LISTS TELINK_SOC_LIBS)
            target_compile_options(${_lib} ${ARGN})
        endforeach()
    endif()
endmacro()


# Creates an "umbrella" target 'build_soc_libraries' that builds all registered SOC libraries at once,
# then collects their sources, deduplicates them, and writes the result to
# <file_prefix>_sources.txt in the libraries build directory.
#
# Call once after all telink_add_library() declarations.
# Usage: telink_create_soc_libraries_target(<file_prefix>)
#        cmake --build build --target build_soc_libraries
macro(telink_declare_libraries_target SOC_LIB_NAME)
    if(NOT IS_SDK_MODE)
        add_custom_target(build_soc_libraries
            DEPENDS ${TELINK_SOC_LIBS}
            COMMENT "DEV SRC: Building all SOC libraries"
        )

        set(_all_sources "")

        foreach(_lib IN LISTS TELINK_SOC_LIBS)
            get_target_property(_srcs ${_lib} SOURCES)

            if (_srcs)
                list(APPEND _all_sources ${_srcs})
            endif()
        endforeach()

        list(REMOVE_DUPLICATES _all_sources)
        list(JOIN _all_sources "\n" _content)

        file(WRITE
            "${TARGET_LIBRARY_BUILD_DIR}/${SOC_LIB_NAME}_sources.txt"
            "${_content}\n"
        )

        unset(_all_sources)
    endif()
endmacro()


# Declares a module's static library, built from the sources the `library: files:` of its
# tlkpkg.yaml matches (scripts/tlkpkg/modules/module_library.py), with the main target's
# compiler options, include directories and compile definitions. The module is the nearest
# directory up from the calling CMakeLists.txt with a tlkpkg.yaml or a manifest.yaml:
# Module from source (tlkpkg.yaml): builds the library and links it.
# Installed module (manifest.yaml): links the prebuilt
#   <module>/libraries/lib<name>-<TLK_TOOLCHAIN_VERSION>.a that export-module packed.
#
# Usage: telink_add_module_library(<name>)
function(telink_add_module_library LIB_NAME)
    set(_module_dir "${CMAKE_CURRENT_SOURCE_DIR}")
    while(NOT EXISTS "${_module_dir}/tlkpkg.yaml" AND NOT EXISTS "${_module_dir}/manifest.yaml")
        get_filename_component(_parent "${_module_dir}" DIRECTORY)
        if(_parent STREQUAL _module_dir)
            message(FATAL_ERROR "telink_add_module_library(${LIB_NAME}): no tlkpkg.yaml or manifest.yaml "
                                "in ${CMAKE_CURRENT_SOURCE_DIR} or above")
        endif()
        set(_module_dir "${_parent}")
    endwhile()

    if(NOT TLK_TOOLCHAIN_VERSION)
        message(FATAL_ERROR "telink_add_module_library(${LIB_NAME}): TLK_TOOLCHAIN_VERSION is not set by toolchain discovery")
    endif()
    # One library per toolchain
    set(_output_name "${LIB_NAME}-${TLK_TOOLCHAIN_VERSION}")

    if(NOT EXISTS "${_module_dir}/tlkpkg.yaml")
        set(_archive "${_module_dir}/libraries/lib${_output_name}.a")
        if(NOT EXISTS "${_archive}")
            message(FATAL_ERROR "${_archive} not found - the installed module has no ${LIB_NAME} library for "
                                "toolchain ${TLK_TOOLCHAIN_VERSION} (export-module builds one per toolchain)")
        endif()
        message(STATUS "SDK: Linking module library: ${_archive}")
        target_link_libraries(${TARGET_NAME} PRIVATE "${_archive}")
        return()
    endif()

    execute_process(
        COMMAND ${PYTHON_EXECUTABLE} "${TELINK_BASE}/scripts/tlkpkg/modules/module_library.py" "${_module_dir}"
        OUTPUT_VARIABLE _sources
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_VARIABLE _error
        RESULT_VARIABLE _result
    )
    if(NOT _result EQUAL 0)
        message(FATAL_ERROR "telink_add_module_library(${LIB_NAME}): ${_error}")
    endif()
    # Re-run on a change of the patterns. A source added under them needs a reconfigure, as with file(GLOB).
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_module_dir}/tlkpkg.yaml")

    add_library(${LIB_NAME} STATIC ${_sources})
    message(STATUS "DEV SRC: Module library to build: ${LIB_NAME} (${_output_name})")

    set_target_properties(${LIB_NAME} PROPERTIES
        OUTPUT_NAME ${_output_name}
        ARCHIVE_OUTPUT_DIRECTORY ${TARGET_LIBRARY_BUILD_DIR}
    )

    # Same as telink_add_library(): the --imacros headers must exist before compiling.
    foreach(_dep generate_headers generate_autoconf check_pinmux generate_git_version)
        if(TARGET ${_dep})
            add_dependencies(${LIB_NAME} ${_dep})
        endif()
    endforeach()

    telink_apply_compiler_options(${LIB_NAME})
    # Generator expressions: everything added to the main target, also after this call.
    target_include_directories(${LIB_NAME} PRIVATE $<TARGET_PROPERTY:${TARGET_NAME},INCLUDE_DIRECTORIES>)
    target_compile_definitions(${LIB_NAME} PRIVATE $<TARGET_PROPERTY:${TARGET_NAME},COMPILE_DEFINITIONS>)

    # Set by export-module (scripts/tlkpkg/modules/module_build.py) - kept for debugging otherwise.
    if(TLK_EXPORT_MODULE_LIBRARIES)
        add_custom_command(TARGET ${LIB_NAME} POST_BUILD
            COMMAND ${CMAKE_STRIP} -g $<TARGET_FILE:${LIB_NAME}>
            COMMAND ${CMAKE_RANLIB} $<TARGET_FILE:${LIB_NAME}>
            COMMENT "Stripping and reindexing ${LIB_NAME}"
        )
    endif()

    # For module_build.py: the target to build, and the archive it produces.
    get_filename_component(_module_name "${_module_dir}" NAME)
    file(GENERATE
        OUTPUT "${CMAKE_BINARY_DIR}/module_libraries/${_module_name}.txt"
        CONTENT "${LIB_NAME}\n$<TARGET_FILE:${LIB_NAME}>\n"
    )

    target_link_libraries(${TARGET_NAME} PRIVATE ${LIB_NAME})
endfunction()
