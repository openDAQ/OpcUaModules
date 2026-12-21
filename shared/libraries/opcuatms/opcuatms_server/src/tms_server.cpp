#include <opendaq/packet.h>
#include <opendaq/reader_factory.h>
#include <opcuatms_server/tms_server.h>
#include <open62541/di_nodeids.h>
#include <opendaq/device_info_factory.h>
#include <opendaq/device_info_internal_ptr.h>
#include <coreobjects/property_factory.h>
#ifndef DAQMODULES_OPCUA_SDK_3_40
#include <opendaq/transport_option_factory.h>
#endif

using namespace daq::opcua;
using namespace daq::opcua::tms;

BEGIN_NAMESPACE_OPENDAQ_OPCUA

TmsServer::~TmsServer()
{
    tmsContext = nullptr;
    stop();
}

TmsServer::TmsServer(const InstancePtr& instance)
    : TmsServer(instance.getRootDevice(), instance.getContext())
{
}

TmsServer::TmsServer(const DevicePtr& device, const ContextPtr& context)
    : device(device)
    , context(context)
{
}

void TmsServer::setOpcUaPort(uint16_t port)
{
    this->opcUaPort = port;
}

void TmsServer::setOpcUaPath(const std::string& path)
{
    this->opcUaPath = path;
}

#ifndef DAQMODULES_OPCUA_SDK_3_40
DictPtr<IString, ITransportOption> TmsServer::TransportOptionsAt(Int port)
{
    auto options = Dict<IString, ITransportOption>();
    // TODO: Lock in the transport option ID before the openDAQ 3.50 release
    options.set("tcp", TransportOptionBuilder("tcp").setPort(port).setDescription("OPC UA TCP").build());
    return options;
}
#endif

void TmsServer::start()
{
    if (!device.assigned())
        DAQ_THROW_EXCEPTION(InvalidStateException, "Device is not set.");
    if (!context.assigned())
        DAQ_THROW_EXCEPTION(InvalidStateException, "Context is not set.");

    auto info = device.getInfo();
    if (info.hasServerCapability("OpenDAQOPCUAConfiguration"))
        DAQ_THROW_EXCEPTION(InvalidStateException, fmt::format("Device \"{}\" already has an OpenDAQOPCUAConfiguration server capability.", info.getName()));

    server = std::make_shared<OpcUaServer>();
    server->setPort(opcUaPort);
    server->setAuthenticationProvider(context.getAuthenticationProvider());
    server->setClientConnectedHandler(
        [this](const std::string& clientId)
        {
            const auto loggerComponent = context.getLogger().getOrAddComponent("TmsServer");
            LOG_I("New client connected, ID: {}", clientId);
            std::lock_guard<std::mutex> lock(connectedClientsMutex);
            registeredClientIds.insert({clientId, 0});
        }
    );
    server->setClientInfoHandler([this](const OpcUaServer::ClientConnectionInfo& connInfo) { addConnectedClientInfo(connInfo); });
    server->setClientDisconnectedHandler([this](const std::string& clientId) { removeConnectedClientInfo(clientId); });
    server->setAllowBrowsingNodeCallback(TmsServerObject::AllowBrowsingNodeCallback);
    server->setGetUserAccessLevelCallback(TmsServerObject::GetUserAccessLevelCallback);
    server->setGetUserRightsMaskCallback(TmsServerObject::GetUserRightsMaskCallback);
    server->setGetUserExecutableCallback(TmsServerObject::GetUserExecutableCallback);
    server->prepare();

    tmsContext = std::make_shared<TmsServerContext>(context, device);

    auto serverCapability = ServerCapability("OpenDAQOPCUAConfiguration", "OpenDAQOPCUA", ProtocolType::Configuration);
    serverCapability.setPrefix("daq.opcua");
    serverCapability.setConnectionType("TCP/IP");
#ifdef DAQMODULES_OPCUA_SDK_3_40
    serverCapability.setPort(opcUaPort);
#else
    serverCapability.setAvailableTransportOptions(TransportOptionsAt(opcUaPort));
#endif
    serverCapability.addProperty(StringProperty("Path", opcUaPath == "/" ? "" : opcUaPath));
    info.asPtr<IDeviceInfoInternal>(true).addServerCapability(serverCapability);

    tmsDevice = std::make_unique<TmsServerDevice>(device, server, context, tmsContext);
    tmsDevice->registerOpcUaNode(OpcUaNodeId(NAMESPACE_DI, UA_DIID_DEVICESET));
    tmsDevice->createNonhierarchicalReferences();

    running = true;
    server->start();
}

void TmsServer::addConnectedClientInfo(const OpcUaServer::ClientConnectionInfo& connInfo)
{
    if (!running.load())
        return;

    std::lock_guard<std::mutex> lock(connectedClientsMutex);
    const auto it = registeredClientIds.find(connInfo.clientId);
    if (it == registeredClientIds.end())
        return;

    const auto loggerComponent = context.getLogger().getOrAddComponent("TmsServer");
    LOG_I("Client address resolved, ID: {}, address: {}, hostname: {}",
          connInfo.clientId,
          connInfo.address,
          connInfo.hostname);

    SizeT clientNumber = 0;
    if (device.assigned() && !device.isRemoved())
    {
        device.getInfo().asPtr<IDeviceInfoInternal>().addConnectedClient(
            &clientNumber,
            ConnectedClientInfo(connInfo.address,
                                ProtocolType::Configuration,
                                "OpenDAQOPCUA",
                                "Control",
                                connInfo.hostname));
    }
    it->second = clientNumber;
}

void TmsServer::removeConnectedClientInfo(const std::string& clientId)
{
    if (!running.load())
        return;

    std::lock_guard<std::mutex> lock(connectedClientsMutex);
    const auto it = registeredClientIds.find(clientId);
    if (it == registeredClientIds.end())
        return;

    const auto loggerComponent = context.getLogger().getOrAddComponent("TmsServer");
    LOG_I("Client disconnected, ID: {}", clientId);
    if (device.assigned() && !device.isRemoved() && it->second != 0)
        device.getInfo().asPtr<IDeviceInfoInternal>(true).removeConnectedClient(it->second);
    registeredClientIds.erase(it);
}

void TmsServer::stop()
{
    running = false;

    {
        std::lock_guard<std::mutex> lock(connectedClientsMutex);
        if (device.assigned() && !device.isRemoved())
        {
            const auto info = device.getInfo();
            const auto infoInternal = info.asPtr<IDeviceInfoInternal>();
            if (info.hasServerCapability("OpenDAQOPCUAConfiguration"))
                infoInternal.removeServerCapability("OpenDAQOPCUAConfiguration");
            for (const auto& [_, clientNumber] : registeredClientIds)
            {
                if (clientNumber != 0)
                    infoInternal.removeConnectedClient(clientNumber);
            }
        }
        registeredClientIds.clear();
    }

    tmsDevice.reset();
    tmsContext.reset();

    if (server)
        server->stop();

    server.reset();
}

END_NAMESPACE_OPENDAQ_OPCUA
