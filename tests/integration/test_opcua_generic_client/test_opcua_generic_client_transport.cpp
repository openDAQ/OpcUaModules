#include <opcua_generic_client_module/module_dll.h>
#include <opendaq/config_provider_factory.h>
#include <opendaq/device_info_factory.h>
#include <opendaq/instance_factory.h>
#include <testutils/testutils.h>
#include "opcua_test_server.h"

using namespace daq;

class GenericOpcuaClientTransportTest : public testing::Test
{
protected:
    // Not the default port of the transport option, so a connection made there took the port from the add
    static constexpr UA_UInt16 ServerPort = 4843;
    static constexpr const char* Host = "daq.opcua.generic://127.0.0.1";
    static constexpr const char* ConnectionString = "daq.opcua.generic://127.0.0.1:4843";
    static constexpr const char* TcpTransport = "tcp";

    // An instance with no modules but the generic OPC UA client module - no module folder is scanned, nor devices on add
    void SetUp() override
    {
        instance = InstanceBuilder()
                       .addConfigProvider(CmdLineArgsConfigProvider(List<IString>("-CModuleManager_ScanOnAdd=false")))
                       .setModulePath("[[none]]")
                       .build();

        ModulePtr module;
        createModule(&module, instance.getContext());
        instance.getModuleManager().addModule(module);

        server.start(true, "user", "password");
    }

    void TearDown() override
    {
        // remove the devices while the server is still up
        instance.release();
        server.stop();
    }

    static void expectConnectedAtServerPort(const DevicePtr& device)
    {
        ASSERT_TRUE(device.assigned());
        const auto connectionInfo = device.getInfo().getConfigurationConnectionInfo();
        ASSERT_EQ(connectionInfo.getPort(), ServerPort);
        const auto connectedOptions = connectionInfo.getAvailableTransportOptions();
        ASSERT_EQ(connectedOptions.getKeyList(), List<IString>(TcpTransport));
        ASSERT_EQ(connectedOptions.get(TcpTransport).getPort(), ServerPort);
    }

    InstancePtr instance;
    OpcUaTestServer server{ServerPort};
};

TEST_F(GenericOpcuaClientTransportTest, ConnectionStringPort)
{
    expectConnectedAtServerPort(instance.addDevice(ConnectionString));
}

TEST_F(GenericOpcuaClientTransportTest, TransportConfigPort)
{
    const auto config = instance.createAddDeviceConfig(DeviceInfo(Host));
    ASSERT_EQ(config.getTransportConfig().getTransportOption().getId(), TcpTransport);
    config.getTransportConfig().setPort(ServerPort);

    expectConnectedAtServerPort(instance.addDevice("", config.asPtr<IPropertyObject>()));
}
