#include <opcua_client_module/opcua_client_module_impl.h>
#include <opcua_client_module/version.h>
#include <opcuatms_client/tms_client.h>
#include <coretypes/version_info_factory.h>
#include <coreobjects/property_object_factory.h>
#include <coreobjects/property_factory.h>
#include <opendaq/custom_log.h>
#include <opendaq/device_type_factory.h>
#include <opendaq/mirrored_signal_config_ptr.h>
#include <opendaq/search_filter_factory.h>
#include <opendaq/address_info_factory.h>
#include <opendaq/mirrored_device_config_ptr.h>
#include <opendaq/device_private_ptr.h>
#ifndef DAQMODULES_OPCUA_SDK_3_40
#include <opendaq/authentication_method_factory.h>
#include <opendaq/security_exceptions.h>
#include <opendaq/transport_option_factory.h>
#include <opendaq/utils/connection_string_fields.h>
#endif
#include <discovery_common/daq_discovery_common.h>
#include <regex>

BEGIN_NAMESPACE_OPENDAQ_OPCUA_CLIENT_MODULE
static const char* DaqOpcUaDeviceTypeId = "OpenDAQOPCUAConfiguration";
static const char* DaqOpcUaDevicePrefix = "daq.opcua";
static const char* OpcUaScheme = "opc.tcp";
static constexpr Int DefaultPort = 4840;

static const std::regex RegexIpv6Hostname(R"(^(.+://)?(\[[a-fA-F0-9:]+(?:\%[a-zA-Z0-9_\.-~]+)?\])(?::(\d+))?(/.*)?$)");
static const std::regex RegexIpv4Hostname(R"(^(.+://)?([^:/\s]+)(?::(\d+))?(/.*)?$)");

using namespace discovery;
using namespace daq::opcua;

#ifndef DAQMODULES_OPCUA_SDK_3_40

namespace
{

// TODO: Lock in the transport option ID before the openDAQ 3.50 release
constexpr const char* TcpTransportId = "tcp";

// The option with the given port, alone in a dictionary: the options of the type, of a discovered device or of a connection
DictPtr<IString, ITransportOption> TransportOptionsAt(Int port)
{
    auto options = Dict<IString, ITransportOption>();
    options.set(TcpTransportId, TransportOptionBuilder(TcpTransportId).setPort(port).setDescription("OPC UA TCP").build());
    return options;
}

// The module manager always passes the transport option it resolved
TransportOptionPtr RequiredTransportOption(const ConnectionParamsPtr& params)
{
    const TransportOptionPtr option = params.getTransportOption();
    if (!option.assigned())
    {
        DAQ_THROW_EXCEPTION(InvalidParameterException,
                            R"(Connection parameters of "{}" have no transport option, set one with IConnectionParamsBuilder)",
                            params.getConnectionString());
    }

    return option;
}

// A Port changed in the config comes first, and must not differ from a port set in the transport config.
Int ConnectionPort(const ConnectionParamsPtr& params,
                   const PropertyObjectPtr& config,
                   const TransportOptionPtr& option,
                   [[maybe_unused]] const LoggerComponentPtr& loggerComponent)
{
    const Int configPort = config.getPropertyValue("Port");
    if (configPort != DefaultPort)
    {
        const StringPtr connectionString = params.getConnectionString();
        if (params.getPortExplicit() && configPort != option.getPort())
        {
            DAQ_THROW_EXCEPTION(InvalidParameterException,
                                R"(Config property "Port" of "{}" is {}, but the transport config sets port {}, set only the latter)",
                                connectionString,
                                configPort,
                                option.getPort());
        }

        LOG_D(R"(Connecting to "{}" at port {} set by the deprecated "Port" config property (port of the transport option: {}))",
              connectionString,
              configPort,
              option.getPort());
        return configPort;
    }
    return option.getPort();
}

// The connection string with the port it names replaced by the port the connection uses
StringPtr ReplacePort(const StringPtr& connectionString, Int port)
{
    auto fields = daq::utils::ConnectionStringFields::tryParse(connectionString.toStdString());
    if (!fields.has_value() || !fields->port.has_value())
        return connectionString;

    fields->port = static_cast<uint16_t>(port);
    return String(fields->toString());
}

}

#endif

OpcUaClientModule::OpcUaClientModule(ContextPtr context)
    : Module("OpenDAQOPCUAClientModule",
            daq::VersionInfo(OPCUA_CLIENT_MODULE_MAJOR_VERSION, OPCUA_CLIENT_MODULE_MINOR_VERSION, OPCUA_CLIENT_MODULE_PATCH_VERSION),
            std::move(context),
            "OpenDAQOPCUAClientModule")
    , discoveryClient(
        {"OPENDAQ"}
    )
{
    loggerComponent = this->context.getLogger().getOrAddComponent("OPCUAClient");
    discoveryClient.initMdnsClient(List<IString>("_opcua-tcp._tcp.local."));
}

ListPtr<IDeviceInfo> OpcUaClientModule::onGetAvailableDevices()
{
    auto availableDevices = List<IDeviceInfo>();
    for (const auto& device : discoveryClient.discoverMdnsDevices())
        availableDevices.pushBack(populateDiscoveredDevice(device));
    return availableDevices;
}

DictPtr<IString, IDeviceType> OpcUaClientModule::onGetAvailableDeviceTypes()
{
    auto result = Dict<IString, IDeviceType>();

    auto deviceType = createDeviceType();
    result.set(deviceType.getId(), deviceType);
    return result;
}

#ifdef DAQMODULES_OPCUA_SDK_3_40

DevicePtr OpcUaClientModule::onCreateDevice(const StringPtr& connectionString,
                                            const ComponentPtr& parent,
                                            const PropertyObjectPtr& config)
{

#else

DevicePtr OpcUaClientModule::onCreateDevice(const StringPtr& /*connectionString*/,
                                            const ComponentPtr& /*parent*/,
                                            const PropertyObjectPtr& /*config*/)
{
    DAQ_THROW_EXCEPTION(NotImplementedException,
                        "The OPC UA client requires login parameters, even for anonymous access. Use createDevice2 to pass them.");
}

DevicePtr OpcUaClientModule::onCreateDevice2(const ComponentPtr& parent, const ConnectionParamsPtr& params)
{
    const LoginParametersPtr loginParameters = params.getLoginParameters();
    if (!loginParameters.assigned())
        return Module::onCreateDevice2(parent, params);

    const StringPtr connectionString = params.getConnectionString();
    const PropertyObjectPtr config = params.getConfig();

#endif

    if (!connectionString.assigned())
        DAQ_THROW_EXCEPTION(ArgumentNullException, "Connection string is null");

    const PropertyObjectPtr configPtr = config.assigned() ? populateDefaultConfig(config) : createDefaultConfig();

    if (!acceptsConnectionParameters(connectionString, configPtr))
        DAQ_THROW_EXCEPTION(InvalidParameterException);

    if (!context.assigned())
        DAQ_THROW_EXCEPTION(InvalidParameterException, "Context is not available.");

    std::string host;
    std::string hostType;
#ifdef DAQMODULES_OPCUA_SDK_3_40
    int port;
#else
    const TransportOptionPtr transportOption = RequiredTransportOption(params);
    int port = static_cast<int>(ConnectionPort(params, configPtr, transportOption, loggerComponent));
#endif
    auto formedConnectionString = formConnectionString(connectionString, configPtr, host, port, hostType);

    std::scoped_lock lock(sync);

    auto endpoint = OpcUaEndpoint(formedConnectionString);

#ifdef DAQMODULES_OPCUA_SDK_3_40
    endpoint.setUsername(configPtr.getPropertyValue("Username"));
    endpoint.setPassword(configPtr.getPropertyValue("Password"));
#else
    // The credentials come from the login parameters only - the "Username"/"Password" config properties are ignored
    const auto credentials = GetLoginCredentials(loginParameters);
    // no credentials - anonymous connection
    if (credentials.hasKey("UserName"))
    {
        endpoint.setUsername(credentials.get("UserName"));
        endpoint.setPassword(credentials.get("Password"));
    }
#endif

    TmsClient client(context, parent, endpoint);
    auto device = client.connect();

    auto deviceType = createDeviceType();
    checkErrorInfo(deviceType.asPtr<IComponentTypePrivate>()->setModuleInfo(moduleInfo));
    device.asPtr<IMirroredDeviceConfig>().setMirroredDeviceType(deviceType);

    // Set the connection info for the device
    DeviceInfoPtr deviceInfo = device.getInfo();
    deviceInfo.asPtr<IPropertyObjectProtected>().setProtectedPropertyValue("connectionString", connectionString);
    ServerCapabilityConfigPtr connectionInfo = deviceInfo.getConfigurationConnectionInfo();

#ifdef DAQMODULES_OPCUA_SDK_3_40
    const StringPtr connectedString = connectionString;
    connectionInfo.setPort(port);
#else
    // The connection info lists only the option the connection uses, at the port it is connected to
    const StringPtr connectedString = ReplacePort(connectionString, port);
    connectionInfo.setAvailableTransportOptions(TransportOptionsAt(port));
#endif

    const auto addressInfo = AddressInfoBuilder().setAddress(host)
                                                 .setReachabilityStatus(AddressReachabilityStatus::Reachable)
                                                 .setType(hostType)
                                                 .setConnectionString(connectedString)
                                                 .build();

    connectionInfo.setProtocolId(DaqOpcUaDeviceTypeId)
                  .setProtocolName("OpenDAQOPCUA")
                  .setProtocolType(ProtocolType::Configuration)
                  .setConnectionType("TCP/IP")
                  .addAddress(host)
                  .setPrefix(DaqOpcUaDevicePrefix)
                  .setConnectionString(connectedString)
                  .addAddressInfo(addressInfo)
                  .freeze();

    device.asPtr<IDevicePrivate>(true).setAsRoot();
    return device;
}

#ifndef DAQMODULES_OPCUA_SDK_3_40

DictPtr<IString, IString> OpcUaClientModule::GetLoginCredentials(const LoginParametersPtr& loginParameters)
{
    const StringPtr methodId = loginParameters.getAuthenticationMethod().getId();
    // "Anonymous" method - no credentials, connect anonymously
    if (methodId == StandardAnonymousId)
        return Dict<IString, IString>();

    if (methodId == StandardUserNamePasswordId)
    {
        const DictPtr<IString, IString> credentials = loginParameters.getCredentials();
        if (!credentials.assigned() || !credentials.hasKey("UserName") || !credentials.hasKey("Password"))
            DAQ_THROW_EXCEPTION(CredentialsRequiredException, "Authentication method \"{}\" requires the \"UserName\" and \"Password\" credentials", methodId);
        return credentials;
    }

    DAQ_THROW_EXCEPTION(NotSupportedException, "Authentication method \"{}\" is not supported by the OPC UA client", methodId);
}

#endif

PropertyObjectPtr OpcUaClientModule::populateDefaultConfig(const PropertyObjectPtr& config)
{
    const auto defConfig = createDefaultConfig();
    for (const auto& prop : defConfig.getAllProperties())
    {
        const auto name = prop.getName();
        if (config.hasProperty(name))
            defConfig.setPropertyValue(name, config.getPropertyValue(name));
    }

    return defConfig;
}

DeviceInfoPtr OpcUaClientModule::populateDiscoveredDevice(const MdnsDiscoveredDevice& discoveredDevice)
{
    auto cap = ServerCapability(DaqOpcUaDeviceTypeId, "OpenDAQOPCUA", ProtocolType::Configuration);

    for (const auto& ipAddress : discoveredDevice.ipv4Addresses)
    {
        auto connectionStringIpv4 = fmt::format("{}://{}:{}{}",
                                                DaqOpcUaDevicePrefix,
                                                ipAddress,
                                                discoveredDevice.servicePort,
                                                discoveredDevice.getPropertyOrDefault("path", "/"));
        cap.addConnectionString(connectionStringIpv4);
        cap.addAddress(ipAddress);

        const auto addressInfo = AddressInfoBuilder().setAddress(ipAddress)
                                     .setReachabilityStatus(AddressReachabilityStatus::Unknown)
                                     .setType("IPv4")
                                     .setConnectionString(connectionStringIpv4)
                                     .build();
        cap.addAddressInfo(addressInfo);
    }

    for (const auto& ipAddress : discoveredDevice.ipv6Addresses)
    {
        auto connectionStringIpv6 = fmt::format("{}://{}:{}{}",
                                                DaqOpcUaDevicePrefix,
                                                ipAddress,
                                                discoveredDevice.servicePort,
                                                discoveredDevice.getPropertyOrDefault("path", "/"));
        cap.addConnectionString(connectionStringIpv6);
        cap.addAddress(ipAddress);

        const auto addressInfo = AddressInfoBuilder().setAddress(ipAddress)
                                     .setReachabilityStatus(AddressReachabilityStatus::Unknown)
                                     .setType("IPv6")
                                     .setConnectionString(connectionStringIpv6)
                                     .build();
        cap.addAddressInfo(addressInfo);
    }

    cap.setConnectionType("TCP/IP");
    cap.setPrefix(DaqOpcUaDevicePrefix);
    cap.setProtocolVersion(discoveredDevice.getPropertyOrDefault("protocolVersion", ""));
#ifdef DAQMODULES_OPCUA_SDK_3_40
    if (discoveredDevice.servicePort > 0)
        cap.setPort(discoveredDevice.servicePort);
#else
    if (discoveredDevice.servicePort > 0)
        cap.setAvailableTransportOptions(TransportOptionsAt(discoveredDevice.servicePort));
    for (const auto& id : discovery_common::DiscoveryUtils::populateAuthenticationMethods(discoveredDevice.getPropertyOrDefault("authMethods", "")))
        cap.addAuthenticationMethod(id);
#endif

    return populateDiscoveredDeviceInfo(DiscoveryClient::populateDiscoveredInfoProperties, discoveredDevice, cap, createDeviceType());
}

StringPtr OpcUaClientModule::formConnectionString(const StringPtr& connectionString, const PropertyObjectPtr& config, std::string& host, int& port, std::string& hostType)
{
    std::string urlString = connectionString.toStdString();
    std::smatch match;

    std::string prefix = "";
    std::string path = "/";

    if (config.assigned() )
    {
#ifdef DAQMODULES_OPCUA_SDK_3_40
        if (config.hasProperty("Port"))
            port = config.getPropertyValue("Port");
#endif

        if (config.hasProperty("Path"))
            path = String(config.getPropertyValue("Path")).toStdString();
    }

    bool parsed = false;
    parsed = std::regex_search(urlString, match, RegexIpv6Hostname);
    hostType = "IPv6";

    if (!parsed)
    {
        parsed = std::regex_search(urlString, match, RegexIpv4Hostname);
        hostType = "IPv4";
    }

    if (parsed)
    {
        prefix = match[1];
        host = match[2];

#ifdef DAQMODULES_OPCUA_SDK_3_40
        if (match[3].matched)
            port = std::stoi(match[3]);
#endif

        if (match[4].matched)
            path = match[4];
    }
    else
        DAQ_THROW_EXCEPTION(InvalidParameterException, "Host name not found in url: {}", connectionString);

    if (prefix != std::string(DaqOpcUaDevicePrefix) + "://")
        DAQ_THROW_EXCEPTION(InvalidParameterException, "OpcUa does not support connection string with prefix {}", prefix);

    return std::string(OpcUaScheme) + "://" + host + ":" + std::to_string(port) + path;
}

bool OpcUaClientModule::acceptsConnectionParameters(const StringPtr& connectionString, const PropertyObjectPtr& config)
{
    std::string connStr = connectionString;
    auto found = connStr.find(std::string(DaqOpcUaDevicePrefix) + "://");
    return found == 0;
}

Bool OpcUaClientModule::onCompleteServerCapability(const ServerCapabilityPtr& source, const ServerCapabilityConfigPtr& target)
{
    if (target.getProtocolId() != "OpenDAQOPCUAConfiguration")
        return false;

    if (source.getConnectionType() != "TCP/IP")
        return false;

    if (!source.getAddresses().assigned() || !source.getAddresses().getCount())
    {
        LOG_W("Source server capability address is not available when filling in missing OPC UA capability information.")
        return false;
    }

    const auto addrInfos = source.getAddressInfo();
    if (!addrInfos.assigned() || !addrInfos.getCount())
    {
        LOG_W("Source server capability addressInfo is not available when filling in missing OPC UA capability information.")
        return false;
    }

    auto port = target.getPort();
    if (port == -1)
    {
        port = 4840;
        target.setPort(port);
        LOG_W("OPC UA server capability is missing port. Defaulting to 4840.")
    }

    const auto path = target.hasProperty("Path") ? target.getPropertyValue("Path") : "";
    const auto targetAddress = target.getAddresses();
    for (const auto& addrInfo : addrInfos)
    {
        const auto address = addrInfo.getAddress();
        if (auto it = std::find(targetAddress.begin(), targetAddress.end(), address); it != targetAddress.end())
            continue;

        const auto prefix = target.getPrefix();
        StringPtr connectionString;
        if (source.getPrefix() == prefix)
            connectionString = addrInfo.getConnectionString();
        else
            connectionString = fmt::format("{}://{}:{}{}", prefix, address, port, path);

        const auto targetAddrInfo = AddressInfoBuilder()
                                        .setAddress(address)
                                        .setReachabilityStatus(addrInfo.getReachabilityStatus())
                                        .setType(addrInfo.getType())
                                        .setConnectionString(connectionString)
                                        .build();

        target.addAddressInfo(targetAddrInfo)
              .setConnectionString(connectionString)
              .addAddress(address);
    }

    return true;
}

DeviceTypePtr OpcUaClientModule::createDeviceType()
{
    return DeviceTypeBuilder()
        .setId(DaqOpcUaDeviceTypeId)
        .setName("OpcUa enabled device")
        .setDescription("Network device connected over OpcUa protocol")
        .setConnectionStringPrefix(DaqOpcUaDevicePrefix)
        .setDefaultConfig(createDefaultConfig())
#ifndef DAQMODULES_OPCUA_SDK_3_40
        .addAuthenticationMethod(StandardAnonymousAuthenticationMethod())
        .addAuthenticationMethod(StandardUserNamePasswordAuthenticationMethod())
        .setAvailableTransportOptions(TransportOptionsAt(DefaultPort))
#endif
        .build();
}

PropertyObjectPtr OpcUaClientModule::createDefaultConfig()
{
    auto config = PropertyObject();

#ifdef DAQMODULES_OPCUA_SDK_3_40
    config.addProperty(StringProperty("Username", ""));
    config.addProperty(StringProperty("Password", ""));
#else
    config.addProperty(StringPropertyBuilder("Username", "")
                           .setDescription("Deprecated: supply the credential through the authentication config instead")
                           .build());
    config.addProperty(StringPropertyBuilder("Password", "")
                           .setDescription("Deprecated: supply the credential through the authentication config instead")
                           .build());
#endif
#ifdef DAQMODULES_OPCUA_SDK_3_40
    config.addProperty(IntProperty("Port", DefaultPort));
#else
    config.addProperty(IntPropertyBuilder("Port", DefaultPort)
                           .setDescription("Deprecated: set the port through the transport config instead. A changed value is the "
                                           "port to connect at, and the add fails when the transport config sets another port")
                           .build());
#endif

    return config;
}

END_NAMESPACE_OPENDAQ_OPCUA_CLIENT_MODULE
