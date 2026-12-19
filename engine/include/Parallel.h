
#ifndef PARALLEL_H
#define PARALLEL_H

#include "ThreadPool.h"

#include <atomic>
#include <algorithm>
#include <thread>
#include <vector>
#include <future>
#include <cstdlib>
#include <string>

// Get requested maximum number of workers
inline std::size_t getWorkerLimit() {

    const char *setting =
        std::getenv("FILEGENOME_THREADS");

    if (!setting)
        return 4;

    try {

        std::string value(setting);

        std::size_t used = 0;

        unsigned long count =
            std::stoul(value, &used);

        if (used == value.size() &&
            count >= 1 && count <= 4) {

            return count;
        }
    }

    catch (const std::exception &) {
        // Invalid setting: use default
    }

    return 4;
}

// Execute independent indexed tasks in parallel
template <typename F>

std::size_t parallelFor(
    std::size_t count,
    F &&function) {

    if (count == 0)
        return 0;

    std::size_t available =
        std::thread::hardware_concurrency();

    if (available == 0)
        available = 1;

    // Limit number of workers
    std::size_t workerCount = std::min({

        count,
        available,
        getWorkerLimit()
    });

    // Sequential mode
    if (workerCount == 1) {

        for (std::size_t i = 0; i < count; i++) {

            function(i);
        }

        return 1;
    }

    // Shared atomic task index
    std::atomic<std::size_t> nextIndex{0};

    ThreadPool pool(workerCount);

    std::vector<std::future<void>> results;

    // Submit one loop per worker
    for (std::size_t worker = 0;
         worker < workerCount; worker++) {

        results.push_back(
            pool.submit([&]() {

                while (true) {

                    std::size_t index =
                        nextIndex.fetch_add(
                            1,
                            std::memory_order_relaxed
                        );

                    if (index >= count)
                        return;

                    function(index);
                }
            })
        );
    }

    // Wait until workers are finished
    for (std::future<void> &result : results) {

        result.get();
    }

    return workerCount;
}

#endif
