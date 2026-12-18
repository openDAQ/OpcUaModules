set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
cmake_minimum_required(VERSION 3.25)

set(REPO_NAME OpcUaModules)
set(REPO_OPTION_PREFIX DAQMODULES_OPCUA)

list(APPEND CMAKE_MESSAGE_CONTEXT ${REPO_NAME})
add_subdirectory(cmake)

# Names the install components of the modules: openDAQ_<module>_Runtime / _Development
set(SDK_NAME "${OPENDAQ_SDK_NAME}")

opendaq_read_file_contents("${CMAKE_CURRENT_LIST_DIR}/module_version" module_version)
opendaq_get_version_major_minor_patch("${module_version}" ${REPO_OPTION_PREFIX}_VERSION)

# 32-bit Linux cross-compilation setup (must be before any project())
if (NOT DEFINED PROJECT_SOURCE_DIR AND OPENDAQ_FORCE_COMPILE_32BIT AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    opendaq_32bit_build_linux_early_setup()
endif()

project(${REPO_NAME} VERSION ${${REPO_OPTION_PREFIX}_VERSION} LANGUAGES CXX)

opendaq_common_early_setup()

if (PROJECT_IS_TOP_LEVEL)
    message(STATUS "Building ${REPO_NAME} version ${${REPO_OPTION_PREFIX}_VERSION} standalone")
else()
    message(STATUS "Building ${REPO_NAME} version ${${REPO_OPTION_PREFIX}_VERSION} as submodule")
endif()

# options
set(OPENDAQ_ENABLE_UNITY_LIBS ON CACHE BOOL "Unity builds for libraries")
opendaq_setup_common_build_options()
opendaq_setup_project_specific_build_options(${REPO_OPTION_PREFIX})
option(${REPO_OPTION_PREFIX}_ENABLE_EXAMPLE_APP "Enable ${REPO_NAME} example applications" ${PROJECT_IS_TOP_LEVEL})
option(${REPO_OPTION_PREFIX}_ENABLE_TESTS "Enable ${REPO_NAME} testing" ${PROJECT_IS_TOP_LEVEL})
option(${REPO_OPTION_PREFIX}_ENABLE_CLIENT "Enable ${REPO_NAME} client module" ${PROJECT_IS_TOP_LEVEL})
option(${REPO_OPTION_PREFIX}_ENABLE_GENERIC_CLIENT "Enable ${REPO_NAME} client module" ${PROJECT_IS_TOP_LEVEL})
option(${REPO_OPTION_PREFIX}_ENABLE_SERVER "Enable ${REPO_NAME} server module" ${PROJECT_IS_TOP_LEVEL})
option(OPCUA_ENABLE_ENCRYPTION "Enable OpcUa encryption" OFF)
cmake_dependent_option(OPENDAQ_ENABLE_OPCUA_INTEGRATION_TESTS "Enable ${REPO_NAME} integration testing" ${PROJECT_IS_TOP_LEVEL} "${REPO_OPTION_PREFIX}_ENABLE_TESTS" OFF)

opendaq_common_compile_targets_settings()
opendaq_setup_compiler_flags(${REPO_OPTION_PREFIX})

# The core's deprecated API (ISyncComponent) warns but does not fail the build; MSVC's /WX has no per-warning
# exception, so there C4996 is silenced
if (MSVC)
    add_compile_options(/wd4996)
else()
    add_compile_options(-Wno-error=deprecated-declarations)
endif()

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|AppleClang" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 10)
    add_compile_options(-Wno-unknown-warning-option)
endif()

if (${REPO_OPTION_PREFIX}_ENABLE_TESTS)
    message(STATUS "Unit tests in ${REPO_NAME} are ENABLED")
    enable_testing()
else()
    message(STATUS "Unit tests in ${REPO_NAME} are DISABLED")
endif()

include("${PROJECT_SOURCE_DIR}/external/boost/Boost.cmake")
if (NOT TARGET "${OPENDAQ_SDK_TARGET_NAMESPACE}::${OPENDAQ_SDK_TARGET_NAME}")
    if (PROJECT_IS_TOP_LEVEL)
        find_package(${OPENDAQ_SDK_NAME} GLOBAL)
    endif()
    if (NOT ${OPENDAQ_SDK_NAME}_FOUND)
        include(FetchContent)
        set(OPENDAQ_ENABLE_TESTS OFF CACHE BOOL "")

        opendaq_read_file_contents("${CMAKE_CURRENT_LIST_DIR}/opendaq_ref" OPENDAQ_REF)
        opendaq_get_custom_fetch_content_params(${OPENDAQ_SDK_NAME} FC_PARAMS)

        FetchContent_Declare(
            ${OPENDAQ_SDK_NAME}
            GIT_REPOSITORY https://github.com/openDAQ/openDAQ.git
            GIT_TAG ${OPENDAQ_REF}
            GIT_PROGRESS   ON
            ${FC_PARAMS}
        )
        FetchContent_MakeAvailable(${OPENDAQ_SDK_NAME})
    else()
        message(STATUS "Found installed ${OPENDAQ_SDK_NAME} version: ${${OPENDAQ_SDK_NAME}_VERSION}")
        set(OPENDAQ_PACKAGE_VERSION "${${OPENDAQ_SDK_NAME}_VERSION}" CACHE INTERNAL "${OPENDAQ_SDK_NAME} SDK version")
        set(OPENDAQ_ALWAYS_FETCH_FMT OFF CACHE BOOL "" FORCE)
        if (TARGET fmt::fmt-header-only AND TARGET fmt::fmt)
            set_property(TARGET fmt::fmt-header-only PROPERTY INTERFACE_COMPILE_DEFINITIONS "")
            target_link_libraries(fmt::fmt-header-only INTERFACE fmt::fmt)
        endif()
    endif()
endif()

if (${OPENDAQ_SDK_NAME}_FOUND)
    set(sdk_version "${${OPENDAQ_SDK_NAME}_VERSION}")
else()
    set(sdk_version "${OPENDAQ_PACKAGE_VERSION}")
endif()
if (NOT sdk_version)
    message(FATAL_ERROR "Cannot determine the ${OPENDAQ_SDK_NAME} version to build ${REPO_NAME} against")
endif()

# The authentication API is released in openDAQ 3.50, but the SDK in development already has it and is versioned 3.41.0.
# TODO: compare with 3.50 instead of 3.41 once openDAQ 3.50 is released.
if (sdk_version VERSION_LESS 3.41)
    set(${REPO_OPTION_PREFIX}_SDK_3_40 ON)
    message(STATUS "Building ${REPO_NAME} against ${OPENDAQ_SDK_NAME} ${sdk_version}: the authentication API needs 3.50 and is disabled")
else()
    set(${REPO_OPTION_PREFIX}_SDK_3_40 OFF)
endif()

add_subdirectory(external/boost)

add_subdirectory(external)
add_subdirectory(shared)
add_subdirectory(modules)

if (OPENDAQ_ENABLE_OPCUA_INTEGRATION_TESTS)
    add_subdirectory(tests)
endif()

if (PROJECT_IS_TOP_LEVEL)
    include(cmake/Packing.cmake)
endif()
