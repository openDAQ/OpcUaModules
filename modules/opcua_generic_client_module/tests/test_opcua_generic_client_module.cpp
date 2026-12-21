#include <opcua_generic_client_module/module_dll.h>
#include <opcua_generic_client_module/version.h>
#include <opendaq/module_ptr.h>
#ifndef DAQMODULES_OPCUA_SDK_3_40
#include <opendaq/connection_params_factory.h>
#include <opendaq/login_parameters_factory.h>
#include <opendaq/authentication_method_factory.h>
#endif
#include <coretypes/common.h>
#include <coreobjects/property_factory.h>
#include <coreobjects/property_object_factory.h>
#include <opendaq/device_info_factory.h>
#include <opendaq/context_factory.h>

#include <testutils/testutils.h>

using OpcUaGenericClientModuleTest = testing::Test;
using namespace daq;

static ModulePtr CreateModule()
{
    ModulePtr module;
    createModule(&module, NullContext());
    return module;
}

static DevicePtr createAnonymousDevice(const ModulePtr& module, const StringPtr& connectionString)
{
#ifdef DAQMODULES_OPCUA_SDK_3_40
    return module.createDevice(connectionString, nullptr);
#else
    const auto loginParameters = LoginParametersBuilder().setAuthenticationMethod(StandardAnonymousAuthenticationMethod()).build();
    const auto params = ConnectionParamsBuilder()
                            .setComponentType(module.getAvailableDeviceTypes().get("OPCUAGeneric"))
                            .setConnectionString(connectionString)
                            .setLoginParameters(loginParameters)
                            .build();
    return module.createDevice2(nullptr, params);
#endif
}

TEST_F(OpcUaGenericClientModuleTest, CreateModule)
{
    IModule* module = nullptr;
    ErrCode errCode = createModule(&module, NullContext());
    ASSERT_TRUE(OPENDAQ_SUCCEEDED(errCode));

    ASSERT_NE(module, nullptr);
    module->releaseRef();
}

TEST_F(OpcUaGenericClientModuleTest, ModuleName)
{
    auto module = CreateModule();
    ASSERT_EQ(module.getModuleInfo().getName(), "OpenDAQOPCUAGenericClientModule");
}

TEST_F(OpcUaGenericClientModuleTest, VersionAvailable)
{
    auto module = CreateModule();
    ASSERT_TRUE(module.getModuleInfo().getVersionInfo().assigned());
}

TEST_F(OpcUaGenericClientModuleTest, VersionCorrect)
{
    auto module = CreateModule();
    auto version = module.getModuleInfo().getVersionInfo();

    ASSERT_EQ(version.getMajor(), OPCUA_GENERIC_CLIENT_MODULE_MAJOR_VERSION);
    ASSERT_EQ(version.getMinor(), OPCUA_GENERIC_CLIENT_MODULE_MINOR_VERSION);
    ASSERT_EQ(version.getPatch(), OPCUA_GENERIC_CLIENT_MODULE_PATCH_VERSION);
}

TEST_F(OpcUaGenericClientModuleTest, EnumerateDevices)
{
    auto module = CreateModule();

    ListPtr<IDeviceInfo> deviceInfo;
    ASSERT_NO_THROW(deviceInfo = module.getAvailableDevices());
}

TEST_F(OpcUaGenericClientModuleTest, CreateDeviceConnectionStringNull)
{
    auto module = CreateModule();

    DevicePtr device;
    ASSERT_THROW(device = module.createDevice(nullptr, nullptr), ArgumentNullException);
}

TEST_F(OpcUaGenericClientModuleTest, CreateDeviceConnectionStringEmpty)
{
    auto module = CreateModule();

    ASSERT_THROW(createAnonymousDevice(module, ""), InvalidParameterException);
}

TEST_F(OpcUaGenericClientModuleTest, CreateDeviceConnectionStringInvalid)
{
    auto module = CreateModule();

    ASSERT_THROW(createAnonymousDevice(module, "fdfdfdfdde"), InvalidParameterException);
}

TEST_F(OpcUaGenericClientModuleTest, CreateDeviceConnectionStringInvalidId)
{
    auto module = CreateModule();

    ASSERT_THROW(createAnonymousDevice(module, "daqref://devicett3axxr1"), InvalidParameterException);
}

#ifndef DAQMODULES_OPCUA_SDK_3_40

TEST_F(OpcUaGenericClientModuleTest, PlainCreateNotImplemented)
{
    auto module = CreateModule();

    ASSERT_THROW(module.createDevice("daq.opcua.generic://127.0.0.1", nullptr), NotImplementedException);
}

TEST_F(OpcUaGenericClientModuleTest, DeviceTypeTransportOptions)
{
    const auto options = CreateModule().getAvailableDeviceTypes().get("OPCUAGeneric").getAvailableTransportOptions();
    ASSERT_EQ(options.getKeyList(), List<IString>("tcp"));
    ASSERT_EQ(options.get("tcp").getPort(), 4840);
    ASSERT_EQ(options.get("tcp").getSecurityMode(), SecurityMode::None);
}

// The module manager always passes the transport option it resolved
TEST_F(OpcUaGenericClientModuleTest, CreateDeviceWithoutTransportOption)
{
    auto module = CreateModule();

    ASSERT_THROW(createAnonymousDevice(module, "daq.opcua.generic://127.0.0.1"), InvalidParameterException);
}

#endif

TEST_F(OpcUaGenericClientModuleTest, GetAvailableComponentTypes)
{
    const auto module = CreateModule();

    DictPtr<IString, IFunctionBlockType> functionBlockTypes;
    ASSERT_NO_THROW(functionBlockTypes = module.getAvailableFunctionBlockTypes());
    ASSERT_EQ(functionBlockTypes.getCount(), 0u);

    DictPtr<IString, IDeviceType> deviceTypes;
    ASSERT_NO_THROW(deviceTypes = module.getAvailableDeviceTypes());
    ASSERT_EQ(deviceTypes.getCount(), 1u);
    ASSERT_TRUE(deviceTypes.hasKey("OPCUAGeneric"));
    ASSERT_EQ(deviceTypes.get("OPCUAGeneric").getId(), "OPCUAGeneric");

    DictPtr<IString, IServerType> serverTypes;
    ASSERT_NO_THROW(serverTypes = module.getAvailableServerTypes());
    ASSERT_EQ(serverTypes.getCount(), 0u);

    // Check module info for module
    ModuleInfoPtr moduleInfo;
    ASSERT_NO_THROW(moduleInfo = module.getModuleInfo());
    ASSERT_NE(moduleInfo, nullptr);
    ASSERT_EQ(moduleInfo.getName(), "OpenDAQOPCUAGenericClientModule");
    ASSERT_EQ(moduleInfo.getId(), "OpenDAQOPCUAGenericClientModule");

    // Check version info for module
    VersionInfoPtr versionInfoModule;
    ASSERT_NO_THROW(versionInfoModule = moduleInfo.getVersionInfo());
    ASSERT_NE(versionInfoModule, nullptr);
    ASSERT_EQ(versionInfoModule.getMajor(), OPCUA_GENERIC_CLIENT_MODULE_MAJOR_VERSION);
    ASSERT_EQ(versionInfoModule.getMinor(), OPCUA_GENERIC_CLIENT_MODULE_MINOR_VERSION);
    ASSERT_EQ(versionInfoModule.getPatch(), OPCUA_GENERIC_CLIENT_MODULE_PATCH_VERSION);

    // Check module and version info for device types
    for (const auto& deviceType : deviceTypes)
    {
        ModuleInfoPtr moduleInfoDeviceType;
        ASSERT_NO_THROW(moduleInfoDeviceType = deviceType.second.getModuleInfo());
        ASSERT_NE(moduleInfoDeviceType, nullptr);
        ASSERT_EQ(moduleInfoDeviceType.getName(), "OpenDAQOPCUAGenericClientModule");
        ASSERT_EQ(moduleInfoDeviceType.getId(), "OpenDAQOPCUAGenericClientModule");

        VersionInfoPtr versionInfoDeviceType;
        ASSERT_NO_THROW(versionInfoDeviceType = moduleInfoDeviceType.getVersionInfo());
        ASSERT_NE(versionInfoDeviceType, nullptr);
        ASSERT_EQ(versionInfoDeviceType.getMajor(), OPCUA_GENERIC_CLIENT_MODULE_MAJOR_VERSION);
        ASSERT_EQ(versionInfoDeviceType.getMinor(), OPCUA_GENERIC_CLIENT_MODULE_MINOR_VERSION);
        ASSERT_EQ(versionInfoDeviceType.getPatch(), OPCUA_GENERIC_CLIENT_MODULE_PATCH_VERSION);
    }
}

TEST_F(OpcUaGenericClientModuleTest, DefaultDeviceConfig)
{
    const auto module = CreateModule();

    DictPtr<IString, IDeviceType> deviceTypes;
    ASSERT_NO_THROW(deviceTypes = module.getAvailableDeviceTypes());
    ASSERT_EQ(deviceTypes.getCount(), 1u);
    ASSERT_TRUE(deviceTypes.hasKey("OPCUAGeneric"));
    auto config = deviceTypes.get("OPCUAGeneric").createDefaultConfig();
    ASSERT_TRUE(config.assigned());
    ASSERT_EQ(config.getAllProperties().getCount(), 7u);
}

TEST_F(OpcUaGenericClientModuleTest, CreateFunctionBlockIdNull)
{
    auto module = CreateModule();

    FunctionBlockPtr functionBlock;
    ASSERT_THROW(functionBlock = module.createFunctionBlock(nullptr, nullptr, "fb"), ArgumentNullException);
}

TEST_F(OpcUaGenericClientModuleTest, CreateFunctionBlockIdEmpty)
{
    auto module = CreateModule();

    ASSERT_THROW(module.createFunctionBlock("", nullptr, "fb"), NotFoundException);
}
