/*
 * Copyright 2022-2026 openDAQ d.o.o.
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

#include <deque>
#include <functional>
#include <mutex>
#include <thread>

#include <opcuashared/opcua.h>

BEGIN_NAMESPACE_OPENDAQ_OPCUA

/// Runs posted tasks one at a time, in posting order, on a thread that exists only while there are tasks to run.
/// An exception thrown by a task is swallowed; the following tasks still run.
class OpcUaSerialExecutor
{
public:
    using Task = std::function<void()>;

    OpcUaSerialExecutor() = default;
    OpcUaSerialExecutor(const OpcUaSerialExecutor&) = delete;
    OpcUaSerialExecutor& operator=(const OpcUaSerialExecutor&) = delete;

    ~OpcUaSerialExecutor();

    void post(Task task);
    void stop();
    void start();

private:
    void run();

    std::mutex mutex;
    std::deque<Task> tasks;
    std::thread worker;
    bool workerActive = false;
    bool stopped = false;
};

END_NAMESPACE_OPENDAQ_OPCUA
