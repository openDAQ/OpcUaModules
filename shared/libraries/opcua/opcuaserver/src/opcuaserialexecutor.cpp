#include "opcuaserver/opcuaserialexecutor.h"

BEGIN_NAMESPACE_OPENDAQ_OPCUA

OpcUaSerialExecutor::~OpcUaSerialExecutor()
{
    stop();
}

void OpcUaSerialExecutor::post(Task task)
{
    std::thread finishedWorker;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (stopped)
            return;

        tasks.push_back(std::move(task));
        if (workerActive)
            return;

        workerActive = true;
        finishedWorker = std::move(worker);
        worker = std::thread([this] { run(); });
    }

    // The previous worker has already left its last critical section, so this join returns promptly.
    if (finishedWorker.joinable())
        finishedWorker.join();
}

void OpcUaSerialExecutor::stop()
{
    std::deque<Task> droppedTasks;
    std::thread runningWorker;
    {
        std::lock_guard<std::mutex> lock(mutex);
        stopped = true;
        droppedTasks.swap(tasks);
        runningWorker = std::move(worker);
    }

    // Destroyed outside the lock: the destructors of captured objects may call back into this executor.
    droppedTasks.clear();

    if (runningWorker.joinable())
        runningWorker.join();
}

void OpcUaSerialExecutor::start()
{
    std::lock_guard<std::mutex> lock(mutex);
    stopped = false;
}

void OpcUaSerialExecutor::run()
{
    while (true)
    {
        Task task;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (tasks.empty())
            {
                // Cleared in the same critical section that found the queue empty: a task posted after the lock
                // is released must see the worker as gone and start a new one.
                workerActive = false;
                return;
            }
            task = std::move(tasks.front());
            tasks.pop_front();
        }

        try
        {
            task();
        }
        catch (...)
        {
        }
    }
}

END_NAMESPACE_OPENDAQ_OPCUA
