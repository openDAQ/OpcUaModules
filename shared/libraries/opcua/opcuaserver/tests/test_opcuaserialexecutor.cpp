#include <opcuaserver/opcuaserialexecutor.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <future>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <thread>
#include <vector>
#include "gtest/gtest.h"

BEGIN_NAMESPACE_OPENDAQ_OPCUA

// In every test the executor is declared after the objects its tasks touch, so that it is destroyed, and its
// worker joined, before them.

static constexpr auto Timeout = std::chrono::seconds(10);

using OpcUaSerialExecutorTest = testing::Test;

TEST_F(OpcUaSerialExecutorTest, RunsTasksInPostOrder)
{
    constexpr int taskCount = 100;
    std::vector<int> order;
    std::promise<void> allDone;
    OpcUaSerialExecutor executor;

    for (int i = 0; i < taskCount; ++i)
        executor.post([&order, i] { order.push_back(i); });
    executor.post([&allDone] { allDone.set_value(); });

    ASSERT_EQ(allDone.get_future().wait_for(Timeout), std::future_status::ready);
    std::vector<int> expected(taskCount);
    std::iota(expected.begin(), expected.end(), 0);
    ASSERT_EQ(order, expected);
}

TEST_F(OpcUaSerialExecutorTest, PostRightAfterDrainLosesNoTask)
{
    // Each task is posted as soon as the previous one has run, while the worker is on its way to find the queue
    // empty: the moment when a post can be left with no worker to run it.
    constexpr int iterations = 10000;
    std::mutex mutex;
    std::condition_variable cv;
    int done = 0;
    OpcUaSerialExecutor executor;

    for (int i = 1; i <= iterations; ++i)
    {
        executor.post(
            [&]
            {
                std::lock_guard<std::mutex> lock(mutex);
                ++done;
                cv.notify_one();
            });

        std::unique_lock<std::mutex> lock(mutex);
        ASSERT_TRUE(cv.wait_for(lock, Timeout, [&] { return done == i; })) << "Task " << i << " never ran";
    }
}

TEST_F(OpcUaSerialExecutorTest, RunsOneTaskAtATimeWhenPostedFromSeveralThreads)
{
    constexpr int producerCount = 4;
    constexpr int tasksPerProducer = 250;
    std::atomic<int> running{0};
    std::atomic<bool> overlapped{false};
    std::atomic<int> done{0};
    std::promise<void> allDone;
    OpcUaSerialExecutor executor;

    std::vector<std::thread> producers;
    for (int p = 0; p < producerCount; ++p)
    {
        producers.emplace_back(
            [&]
            {
                for (int i = 0; i < tasksPerProducer; ++i)
                {
                    executor.post(
                        [&]
                        {
                            if (++running != 1)
                                overlapped = true;
                            --running;
                            if (++done == producerCount * tasksPerProducer)
                                allDone.set_value();
                        });
                }
            });
    }
    for (auto& producer : producers)
        producer.join();

    ASSERT_EQ(allDone.get_future().wait_for(Timeout), std::future_status::ready);
    ASSERT_FALSE(overlapped);
}

TEST_F(OpcUaSerialExecutorTest, ThrowingTaskDoesNotStopQueue)
{
    std::promise<void> nextTaskRan;
    OpcUaSerialExecutor executor;

    executor.post([] { throw std::runtime_error("task failure"); });
    executor.post([&nextTaskRan] { nextTaskRan.set_value(); });

    ASSERT_EQ(nextTaskRan.get_future().wait_for(Timeout), std::future_status::ready);
}

TEST_F(OpcUaSerialExecutorTest, StopDropsPendingTasksAndWaitsForRunningOne)
{
    std::promise<void> firstStarted;
    std::promise<void> releaseFirst;
    std::atomic<bool> firstFinished{false};
    std::atomic<bool> secondRan{false};
    // Releases the first task when the second one is destroyed without having run, which only stop() does:
    // stop() can therefore return only after it has dropped the second task.
    std::shared_ptr<void> releaseOnDrop(nullptr, [&releaseFirst](void*) { releaseFirst.set_value(); });
    OpcUaSerialExecutor executor;

    executor.post(
        [&firstStarted, &firstFinished, release = releaseFirst.get_future().share()]
        {
            firstStarted.set_value();
            release.wait();
            firstFinished = true;
        });
    executor.post([&secondRan, guard = std::move(releaseOnDrop)] { secondRan = true; });
    ASSERT_EQ(firstStarted.get_future().wait_for(Timeout), std::future_status::ready);

    auto stopped = std::async(std::launch::async, [&executor] { executor.stop(); });

    ASSERT_EQ(stopped.wait_for(Timeout), std::future_status::ready);
    ASSERT_TRUE(firstFinished);
    ASSERT_FALSE(secondRan);
}

TEST_F(OpcUaSerialExecutorTest, PostAfterStopIsIgnored)
{
    std::atomic<bool> ran{false};
    std::atomic<bool> destroyed{false};
    std::shared_ptr<void> guard(nullptr, [&destroyed](void*) { destroyed = true; });
    OpcUaSerialExecutor executor;

    executor.stop();
    executor.post([&ran, guard = std::move(guard)] { ran = true; });

    // A worker destroys a task only after running it, so this holds only if post() discarded the task itself.
    ASSERT_TRUE(destroyed);
    ASSERT_FALSE(ran);
}

TEST_F(OpcUaSerialExecutorTest, StartAcceptsTasksAgain)
{
    std::promise<void> ran;
    OpcUaSerialExecutor executor;

    executor.stop();
    executor.start();
    executor.post([&ran] { ran.set_value(); });

    ASSERT_EQ(ran.get_future().wait_for(Timeout), std::future_status::ready);
}

END_NAMESPACE_OPENDAQ_OPCUA
