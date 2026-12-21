set(LIB_NAME opcua_server_module)
set(MODULE_HEADERS_DIR ../include/${TARGET_FOLDER_NAME})

set(SRC_Include common.h
                module_dll.h
                opcua_server_module_impl.h
                opcua_server_impl.h
)

set(SRC_Srcs module_dll.cpp
             opcua_server_module_impl.cpp
             opcua_server_impl.cpp
)

opendaq_prepend_include(${TARGET_FOLDER_NAME} SRC_Include)

source_group("module" FILES ${MODULE_HEADERS_DIR}/opcua_server_module_impl.h
                            ${MODULE_HEADERS_DIR}/opcua_server_impl.h
                            ${MODULE_HEADERS_DIR}/module_dll.h
                            module_dll.cpp
                            opcua_server_module_impl.cpp
                            opcua_server_impl.cpp
)


add_library(${LIB_NAME} SHARED ${SRC_Include}
                               ${SRC_Srcs}
                               opcua_server.natvis
)

add_library(${OPENDAQ_SDK_TARGET_NAMESPACE}::${LIB_NAME} ALIAS ${LIB_NAME})
opendaq_target_pch(${LIB_NAME} <opendaq/opendaq.h>)


target_link_libraries(${LIB_NAME} PUBLIC  ${OPENDAQ_SDK_TARGET_NAMESPACE}::opendaq
                                  PRIVATE ${OPENDAQ_SDK_TARGET_NAMESPACE}::opcuatms_server
)

if (${REPO_OPTION_PREFIX}_SDK_3_40)
    target_compile_definitions(${LIB_NAME} PUBLIC ${REPO_OPTION_PREFIX}_SDK_3_40)
endif()

if (MSVC)
    target_compile_options(${LIB_NAME} PRIVATE /bigobj)
endif()

target_include_directories(${LIB_NAME} PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../include>
                                              $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/../include>
                                              $<INSTALL_INTERFACE:include>
)

opendaq_set_module_properties(${LIB_NAME} ${PROJECT_VERSION_MAJOR})
opendaq_generate_version_header(${LIB_NAME})
