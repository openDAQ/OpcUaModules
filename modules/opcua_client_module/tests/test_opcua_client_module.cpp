#include <opcua_client_module/module_dll.h>
#include <opcua_client_module/version.h>
#include <opendaq/module_ptr.h>
#ifndef DAQMODULES_OPCUA_SDK_3_40
#include <opendaq/connection_params_factory.h>
#include <opendaq/login_parameters_factory.h>
#include <opendaq/authentication_method_factory.h>
#include <opendaq/transport_option_factory.h>
#include <opendaq/config_provider_factory.h>
#include <opendaq/connection_string_config.h>
#include <opendaq/instance_factory.h>
#include <opcuatms_server/tms_server.h>
#endif
#include <coretypes/common.h>
#include <coreobjects/property_factory.h>
#include <coreobjects/property_object_factory.h>
#include <opendaq/device_info_factory.h>
#include <opendaq/context_factory.h>

#include <testutils/testutils.h>

using OpcUaClientModuleTest = testing::Test;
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
                            .setComponentType(module.getAvailableDeviceTypes().get("OpenDAQOPCUAConfiguration"))
                            .setConnectionString(connectionString)
                            .setLoginParameters(loginParameters)
                            .build();
    return module.createDevice2(nullptr, params);
#endif
}

TEST_F(OpcUaClientModuleTest, CreateModule)
{
    IModule* module = nullptr;
    ErrCode errCode = createModule(&module, NullContext());
    ASSERT_TRUE(OPENDAQ_SUCCEEDED(errCode));

    ASSERT_NE(module, nullptr);
    module->releaseRef();
}

TEST_F(OpcUaClientModuleTest, ModuleName)
{
    auto module = CreateModule();
    ASSERT_EQ(module.getModuleInfo().getName(), "OpenDAQOPCUAClientModule");
}

TEST_F(OpcUaClientModuleTest, VersionAvailable)
{
    auto module = CreateModule();
    ASSERT_TRUE(module.getModuleInfo().getVersionInfo().assigned());
}

TEST_F(OpcUaClientModuleTest, VersionCorrect)
{
    auto module = CreateModule();
    auto version = module.getModuleInfo().getVersionInfo();

    ASSERT_EQ(version.getMajor(), OPCUA_CLIENT_MODULE_MAJOR_VERSION);
    ASSERT_EQ(version.getMinor(), OPCUA_CLIENT_MODULE_MINOR_VERSION);
    ASSERT_EQ(version.getPatch(), OPCUA_CLIENT_MODULE_PATCH_VERSION);
}

TEST_F(OpcUaClientModuleTest, EnumerateDevices)
{
    auto module = CreateModule();

    ListPtr<IDeviceInfo> deviceInfo;
    ASSERT_NO_THROW(deviceInfo = module.getAvailableDevices());
}

//TEST_F(OpcUaClientModuleTest, CreateConnectionString)
//{
//    auto context = NullContext();
//    ModulePtr module;
//    createModule(&module, context);
//
//    StringPtr connectionString;
//
//    ServerCapabilityConfigPtr serverCapabilityIgnored = ServerCapability("test", "test", ProtocolType::Unknown);
//    ASSERT_NO_THROW(connectionString = module.createConnectionString(serverCapabilityIgnored));
//    ASSERT_FALSE(connectionString.assigned());
//
//    ServerCapabilityConfigPtr serverCapability = ServerCapability("OpenDAQOPCUAConfiguration", "OpenDAQOPCUA", ProtocolType::Configuration);
//    ASSERT_THROW(module.createConnectionString(serverCapability), InvalidParameterException);
//
//    serverCapability.addAddress("123.123.123.123");
//    ASSERT_EQ(module.createConnectionString(serverCapability), "daq.opcua://123.123.123.123:4840");
//
//    serverCapability.setPort(1234);
//    ASSERT_NO_THROW(connectionString = module.createConnectionString(serverCapability));
//    ASSERT_EQ(connectionString, "daq.opcua://123.123.123.123:1234");
//}

TEST_F(OpcUaClientModuleTest, CreateDeviceConnectionStringNull)
{
    auto module = CreateModule();

    DevicePtr device;
    ASSERT_THROW(device = module.createDevice(nullptr, nullptr), ArgumentNullException);
}

TEST_F(OpcUaClientModuleTest, CreateDeviceConnectionStringEmpty)
{
    auto module = CreateModule();

    ASSERT_THROW(createAnonymousDevice(module, ""), InvalidParameterException);
}

TEST_F(OpcUaClientModuleTest, CreateDeviceConnectionStringInvalid)
{
    auto module = CreateModule();

    ASSERT_THROW(createAnonymousDevice(module, "fdfdfdfdde"), InvalidParameterException);
}

TEST_F(OpcUaClientModuleTest, CreateDeviceConnectionStringInvalidId)
{
    auto module = CreateModule();

    ASSERT_THROW(createAnonymousDevice(module, "daqref://devicett3axxr1"), InvalidParameterException);
}

#ifndef DAQMODULES_OPCUA_SDK_3_40

TEST_F(OpcUaClientModuleTest, PlainCreateNotImplemented)
{
    auto module = CreateModule();

    ASSERT_THROW(module.createDevice("daq.opcua://127.0.0.1", nullptr), NotImplementedException);
}

TEST_F(OpcUaClientModuleTest, DeviceTypeTransportOptions)
{
    const auto options = CreateModule().getAvailableDeviceTypes().get("OpenDAQOPCUAConfiguration").getAvailableTransportOptions();
    ASSERT_EQ(options.getKeyList(), List<IString>("tcp"));
    ASSERT_EQ(options.get("tcp").getPort(), 4840);
    ASSERT_EQ(options.get("tcp").getSecurityMode(), SecurityMode::None);
}

// The module manager always passes the transport option it resolved
TEST_F(OpcUaClientModuleTest, CreateDeviceWithoutTransportOption)
{
    auto module = CreateModule();

    ASSERT_THROW(createAnonymousDevice(module, "daq.opcua://127.0.0.1"), InvalidParameterException);
}

// A changed "Port" config property must not differ from a port set in the transport config
TEST_F(OpcUaClientModuleTest, ChangedPortPropertyAndTransportConfigPort)
{
    auto module = CreateModule();
    const auto deviceType = module.getAvailableDeviceTypes().get("OpenDAQOPCUAConfiguration");
    auto config = deviceType.createDefaultConfig();
    config.setPropertyValue("Port", 4841);

    const auto params = ConnectionParamsBuilder()
                            .setComponentType(deviceType)
                            .setConnectionString("daq.opcua://127.0.0.1:4842")
                            .setConfig(config)
                            .setTransportOption(TransportOptionBuilder("tcp").setPort(4842).build())
                            .setPortExplicit(True)
                            .setLoginParameters(
                                LoginParametersBuilder().setAuthenticationMethod(StandardAnonymousAuthenticationMethod()).build())
                            .build();
    ASSERT_THROW(module.createDevice2(nullptr, params), InvalidParameterException);
}

// Connects to a server on a port other than the default of the transport option
class OpcUaClientModuleConnectTest : public testing::Test
{
protected:
    static constexpr Int ServerPort = 4844;
    static constexpr const char* Host = "daq.opcua://127.0.0.1";

    // Instances with no modules but the OPC UA client module on the client - no module folder is scanned, nor devices on add
    void SetUp() override
    {
        serverInstance = InstanceBuilder().setModulePath("[[none]]").build();
        server = std::make_unique<daq::opcua::TmsServer>(serverInstance);
        server->setOpcUaPort(static_cast<uint16_t>(ServerPort));
        server->start();

        instance = InstanceBuilder()
                       .addConfigProvider(CmdLineArgsConfigProvider(List<IString>("-CModuleManager_ScanOnAdd=false")))
                       .setModulePath("[[none]]")
                       .build();

        ModulePtr module;
        createModule(&module, instance.getContext());
        instance.getModuleManager().addModule(module);
    }

    void TearDown() override
    {
        // remove the devices while the server is still up
        instance.release();
        server->stop();
    }

    static void expectConnectedAtServerPort(const DevicePtr& device)
    {
        ASSERT_TRUE(device.assigned());
        const auto connectionInfo = device.getInfo().getConfigurationConnectionInfo();
        ASSERT_EQ(connectionInfo.getPort(), ServerPort);
        ASSERT_EQ(getAddressPort(connectionInfo.getConnectionString()), ServerPort);
        const auto connectedOptions = connectionInfo.getAvailableTransportOptions();
        ASSERT_EQ(connectedOptions.getKeyList(), List<IString>("tcp"));
        ASSERT_EQ(connectedOptions.get("tcp").getPort(), ServerPort);

        // the capability the server publishes names the served port and is given the address of the connection
        ASSERT_TRUE(device.getInfo().hasServerCapability("OpenDAQOPCUAConfiguration"));
        const auto capability = device.getInfo().getServerCapability("OpenDAQOPCUAConfiguration");
        ASSERT_EQ(capability.getPort(), ServerPort);
        ASSERT_EQ(capability.getAddresses().getCount(), 1u);
        ASSERT_EQ(getAddressPort(capability.getConnectionString()), ServerPort);
    }

    InstancePtr serverInstance;
    std::unique_ptr<daq::opcua::TmsServer> server;
    InstancePtr instance;
};

TEST_F(OpcUaClientModuleConnectTest, ConnectionStringPort)
{
    expectConnectedAtServerPort(instance.addDevice(fmt::format("{}:{}", Host, ServerPort)));
}

TEST_F(OpcUaClientModuleConnectTest, TransportConfigPort)
{
    const auto config = instance.createAddDeviceConfig(DeviceInfo(Host));
    ASSERT_EQ(config.getTransportConfig().getTransportOption().getId(), "tcp");
    config.getTransportConfig().setPort(ServerPort);

    expectConnectedAtServerPort(instance.addDevice("", config.asPtr<IPropertyObject>()));
}

// A changed "Port" config property is the port to connect at, whatever the connection string names
TEST_F(OpcUaClientModuleConnectTest, ChangedPortProperty)
{
    const auto config = instance.createAddDeviceConfig(DeviceInfo(fmt::format("{}:{}", Host, ServerPort + 1)));
    config.getTypeConfig().setPropertyValue("Port", ServerPort);

    expectConnectedAtServerPort(instance.addDevice("", config.asPtr<IPropertyObject>()));
}

#endif

TEST_F(OpcUaClientModuleTest, GetAvailableComponentTypes)
{
    const auto module = CreateModule();

    DictPtr<IString, IFunctionBlockType> functionBlockTypes;
    ASSERT_NO_THROW(functionBlockTypes = module.getAvailableFunctionBlockTypes());
    ASSERT_EQ(functionBlockTypes.getCount(), 0u);

    DictPtr<IString, IDeviceType> deviceTypes;
    ASSERT_NO_THROW(deviceTypes = module.getAvailableDeviceTypes());
    ASSERT_EQ(deviceTypes.getCount(), 1u);
    ASSERT_TRUE(deviceTypes.hasKey("OpenDAQOPCUAConfiguration"));
    ASSERT_EQ(deviceTypes.get("OpenDAQOPCUAConfiguration").getId(), "OpenDAQOPCUAConfiguration");

    DictPtr<IString, IServerType> serverTypes;
    ASSERT_NO_THROW(serverTypes = module.getAvailableServerTypes());
    ASSERT_EQ(serverTypes.getCount(), 0u);

    // Check module info for module
    ModuleInfoPtr moduleInfo;
    ASSERT_NO_THROW(moduleInfo = module.getModuleInfo());
    ASSERT_NE(moduleInfo, nullptr);
    ASSERT_EQ(moduleInfo.getName(), "OpenDAQOPCUAClientModule");
    ASSERT_EQ(moduleInfo.getId(), "OpenDAQOPCUAClientModule");

    // Check version info for module
    VersionInfoPtr versionInfoModule;
    ASSERT_NO_THROW(versionInfoModule = moduleInfo.getVersionInfo());
    ASSERT_NE(versionInfoModule, nullptr);
    ASSERT_EQ(versionInfoModule.getMajor(), OPCUA_CLIENT_MODULE_MAJOR_VERSION);
    ASSERT_EQ(versionInfoModule.getMinor(), OPCUA_CLIENT_MODULE_MINOR_VERSION);
    ASSERT_EQ(versionInfoModule.getPatch(), OPCUA_CLIENT_MODULE_PATCH_VERSION);

    // Check module and version info for device types
    for (const auto& deviceType : deviceTypes)
    {
        ModuleInfoPtr moduleInfoDeviceType;
        ASSERT_NO_THROW(moduleInfoDeviceType = deviceType.second.getModuleInfo());
        ASSERT_NE(moduleInfoDeviceType, nullptr);
        ASSERT_EQ(moduleInfoDeviceType.getName(), "OpenDAQOPCUAClientModule");
        ASSERT_EQ(moduleInfoDeviceType.getId(), "OpenDAQOPCUAClientModule");

        VersionInfoPtr versionInfoDeviceType;
        ASSERT_NO_THROW(versionInfoDeviceType = moduleInfoDeviceType.getVersionInfo());
        ASSERT_NE(versionInfoDeviceType, nullptr);
        ASSERT_EQ(versionInfoDeviceType.getMajor(), OPCUA_CLIENT_MODULE_MAJOR_VERSION);
        ASSERT_EQ(versionInfoDeviceType.getMinor(), OPCUA_CLIENT_MODULE_MINOR_VERSION);
        ASSERT_EQ(versionInfoDeviceType.getPatch(), OPCUA_CLIENT_MODULE_PATCH_VERSION);
    }
}

TEST_F(OpcUaClientModuleTest, DefaultDeviceConfig)
{
    const auto module = CreateModule();

    DictPtr<IString, IDeviceType> deviceTypes;
    ASSERT_NO_THROW(deviceTypes = module.getAvailableDeviceTypes());
    ASSERT_EQ(deviceTypes.getCount(), 1u);
    ASSERT_TRUE(deviceTypes.hasKey("OpenDAQOPCUAConfiguration"));
    auto config = deviceTypes.get("OpenDAQOPCUAConfiguration").createDefaultConfig();
    ASSERT_TRUE(config.assigned());
    ASSERT_EQ(config.getAllProperties().getCount(), 3u);
}

TEST_F(OpcUaClientModuleTest, CreateFunctionBlockIdNull)
{
    auto module = CreateModule();

    FunctionBlockPtr functionBlock;
    ASSERT_THROW(functionBlock = module.createFunctionBlock(nullptr, nullptr, "fb"), ArgumentNullException);
}

TEST_F(OpcUaClientModuleTest, CreateFunctionBlockIdEmpty)
{
    auto module = CreateModule();

    ASSERT_THROW(module.createFunctionBlock("", nullptr, "fb"), NotFoundException);
}
