#include "Pillar/Assets/ParallelFor.h"
#include <algorithm>
#include <atomic>
#include <exception>
#include <mutex>
#include <system_error>
#include <thread>
#include <vector>

namespace Pillar {

    void ParallelFor(size_t count, const std::function<void(size_t)>& work)
    {
        std::atomic<size_t> next{ 0 };
        std::exception_ptr failure;
        std::mutex failureMutex;
        const auto run = [&] {
            for (size_t i = next++; i < count; i = next++)
            {
                try
                {
                    work(i);
                }
                catch (...)
                {
                    const std::lock_guard lock(failureMutex);
                    if (!failure)
                        failure = std::current_exception();
                    next = count;
                }
            }
        };

        // This thread works too.
        const size_t threads = std::min<size_t>(count, std::max(1u, std::thread::hardware_concurrency() / 2));
        std::vector<std::thread> helpers;
        try
        {
            while (helpers.size() + 1 < threads)
                helpers.emplace_back(run);
        }
        catch (const std::system_error&)
        {
            // The system has no more threads to give. Those that started finish the work.
        }
        run();
        for (std::thread& helper : helpers)
            helper.join();
        if (failure)
            std::rethrow_exception(failure);
    }

}
