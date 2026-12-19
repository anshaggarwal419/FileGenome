
#include "ThreadPool.h"
#include <algorithm>

using namespace std;

// Constructor
ThreadPool::ThreadPool(size_t threadCount) {

    threadCount = max<size_t>(1, threadCount);

    try {

        // Create reusable worker threads
        for (size_t i = 0; i < threadCount; i++) {

            workers.emplace_back(
                &ThreadPool::workerLoop,
                this
            );
        }
    }

    catch (...) {

        // Clean up any successfully created threads
        stopAndJoin();

        throw;
    }
}

// Main function executed by workers
void ThreadPool::workerLoop() {

    while (true) {

        function<void()> task;

        {
            unique_lock<mutex> lock(queueMutex);

            // Wait until work becomes available
            condition.wait(lock, [this]() {

                return stopping || !tasks.empty();
            });

            // Exit after remaining tasks are finished
            if (stopping && tasks.empty()) {

                return;
            }

            // Retrieve next task
            task = move(tasks.front());

            tasks.pop();
        }

        // Execute task outside the queue lock
        task();
    }
}

// Stop workers and wait for completion
void ThreadPool::stopAndJoin() {

    {
        lock_guard<mutex> lock(queueMutex);

        stopping = true;
    }

    // Wake all workers
    condition.notify_all();

    // Wait for all threads to finish
    for (thread &worker : workers) {

        if (worker.joinable()) {

            worker.join();
        }
    }
}

// Destructor
ThreadPool::~ThreadPool() {

    stopAndJoin();
}
