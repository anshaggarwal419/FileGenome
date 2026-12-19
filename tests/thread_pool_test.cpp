
#include <iostream>
#include <vector>
#include <future>
#include <atomic>
#include <stdexcept>
#include <chrono>
#include <thread>

#include "ThreadPool.h"

using namespace std;

int main() {

    atomic<int> completed{0};

    // Create a pool of four workers
    ThreadPool pool(4);

    vector<future<int>> results;

    // Submit ten tasks
    for (int i = 1; i <= 10; i++) {

        results.push_back(
            pool.submit([i, &completed]() {

                // Simulate processing work
                this_thread::sleep_for(
                    chrono::milliseconds(40)
                );

                completed++;

                return i * i;
            })
        );
    }

    // Retrieve completed task results
    int sum = 0;

    for (size_t i = 0; i < results.size(); i++) {

        int result = results[i].get();

        cout << "Task " << i + 1
             << " result: " << result << endl;

        sum += result;
    }

    cout << "\nCompleted tasks: "
         << completed.load() << endl;

    cout << "Sum of squares: "
         << sum << endl;

    if (completed.load() != 10 || sum != 385) {

        cerr << "Thread pool result test failed!\n";

        return 1;
    }

    // Verify exception propagation
    future<int> failedTask =
        pool.submit([]() -> int {

            throw runtime_error("Test exception");
        });

    bool exceptionReceived = false;

    try {

        failedTask.get();
    }

    catch (const runtime_error &) {

        exceptionReceived = true;
    }

    if (!exceptionReceived) {

        cerr << "Exception handling test failed!\n";

        return 1;
    }

    cout << "Exception propagation: Passed\n";

    cout << "Thread pool test passed successfully!\n";

    return 0;
}
