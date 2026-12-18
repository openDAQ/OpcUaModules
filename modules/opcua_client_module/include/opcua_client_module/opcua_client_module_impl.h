/*
 * Copyright 2022-2025 openDAQ d.o.o.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#pragma once
#include <opcua_client_module/common.h>
#include <opendaq/module_impl.h>
#include <daq_discovery/daq_discovery_client.h>
#include <opendaq/device_ptr.h>

BEGIN_NAMESPACE_OPENDAQ_OPCUA_CLIENT_MODULE

class OpcUaClientModule final : public Module
{
public:
    OpcUaClientModule(ContextPtr context);

    ListPtr<IDeviceInfo> onGetAvailableDevices() override;
    DictPtr<IString, IDeviceType> onGetAvailableDeviceTypes() override;
    DevicePtr onCreateDevice(const StringPtr& connectionString,
                             const ComponentPtr& parent,
                             const PropertyObjectPtr& config) override;
#ifndef DAQMODULES_OPCUA_SDK_3_40
    DevicePtr onCreateDevice2(const ComponentPtr& parent, const ConnectionParamsPtr& params) override;
#endif
    bool acceptsConnectionParameters(const StringPtr& connectionString, const PropertyObjectPtr& config);
    Bool onCompleteServerCapability(const ServerCapabilityPtr& source, const ServerCapabilityConfigPtr& target) override;

private:
#ifndef DAQMODULES_OPCUA_SDK_3_40
    static DictPtr<IString, IString> GetLoginCredentials(const LoginParametersPtr& loginParameters);
#endif

    // openDAQ 3.50: the caller passes the port to connect at in `port`. 3.40: `port` is set from the connection string, else from "Port"
    StringPtr formConnectionString(const StringPtr& connectionString, const PropertyObjectPtr& config, std::string& host, int& port, std::string& hostType);
    static DeviceTypePtr createDeviceType();
    static PropertyObjectPtr createDefaultConfig();
    static PropertyObjectPtr populateDefaultConfig(const PropertyObjectPtr& config);
    static DeviceInfoPtr populateDiscoveredDevice(const discovery::MdnsDiscoveredDevice& discoveredDevice);
    discovery::DiscoveryClient discoveryClient;

    std::mutex sync;
};

END_NAMESPACE_OPENDAQ_OPCUA_CLIENT_MODULE
