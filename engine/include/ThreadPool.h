
#ifndef THREADPOOL_H
#define THREADPOOL_H

#include <thread>
#include <vector>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <future>
#include <memory>
#include <type_traits>
#include <utility>
#include <stdexcept>
#include <cstddef>

class ThreadPool {

private:

    // Worker threads
    std::vector<std::thread> workers;

    // Pending tasks
    std::queue<std::function<void()>> tasks;

    // Synchronization tools
    std::mutex queueMutex;

    std::condition_variable condition;

    // Shutdown flag
    bool stopping = false;

    void workerLoop();

    void stopAndJoin();

public:

    explicit ThreadPool(std::size_t threadCount);

    ~ThreadPool();

    // Prevent copying of thread pool resources
    ThreadPool(const ThreadPool &) = delete;

    ThreadPool &operator=(const ThreadPool &) = delete;

    // Submit any zero-argument callable task
    template <typename F>

    std::future<
        std::invoke_result_t<std::decay_t<F>&>
    > submit(F &&function) {

        using Result =
            std::invoke_result_t<std::decay_t<F>&>;

        // Wrap task with future support
        std::shared_ptr<std::packaged_task<Result()>>
            task = std::make_shared<
                std::packaged_task<Result()>
            >(std::forward<F>(function));

        std::future<Result> result =
            task->get_future();

        {
            std::lock_guard<std::mutex>
                lock(queueMutex);

            if (stopping) {

                throw std::runtime_error(
                    "Cannot submit to stopped thread pool"
                );
            }

            tasks.emplace([task]() {

                (*task)();
            });
        }

        // Wake one waiting worker
        condition.notify_one();

        return result;
    }
};

#endif
