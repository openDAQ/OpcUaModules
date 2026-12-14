set(MODULE_NAME opcuaserver)
set(TEST_APP test_${MODULE_NAME})

set(SRC_Cpp main.cpp
            common_test_functions.h
            test_opcuaserver.cpp
            test_opcuaservernode.cpp
            test_opcuaservernodefactory.cpp
            test_opcuaserverlock.cpp
            test_opcuasession.cpp
            test_opcuaserialexecutor.cpp
)

add_executable(${TEST_APP} ${SRC_Cpp})

target_link_libraries(${TEST_APP} PRIVATE ${OPENDAQ_SDK_TARGET_NAMESPACE}::${MODULE_NAME}
                                          ${OPENDAQ_SDK_TARGET_NAMESPACE}::opendaq_utils
                                          ${OPENDAQ_SDK_TARGET_NAMESPACE}::opendaq_test_utils gtest
                                          ${OPENDAQ_SDK_TARGET_NAMESPACE}::opcuaclient
                                          ${OPENDAQ_SDK_TARGET_NAMESPACE}::opcua_daq_types
)

add_test(NAME ${TEST_APP}
         COMMAND $<TARGET_FILE_NAME:${TEST_APP}>
         WORKING_DIRECTORY $<TARGET_FILE_DIR:${TEST_APP}>
)

if(COMMAND setup_target_for_coverage AND OPENDAQ_ENABLE_COVERAGE)
    setup_target_for_coverage(${MODULE_NAME}coverage ${TEST_APP} ${MODULE_NAME}coverage)
endif()
