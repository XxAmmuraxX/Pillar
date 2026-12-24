#include "Pillar/Assets/ParallelFor.h"
#include <algorithm>
#include <atomic>
#include <exception>
#include <execution>
#include <mutex>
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

        // This thread works too. The others belong to the system and wait for work between calls,
        // which is quick enough to use them several times per frame.
        static const size_t most = std::max(1u, std::thread::hardware_concurrency() / 2);
        if (count <= 1 || most == 1)
            run();
        else
        {
            const std::vector<char> threads(std::min(count, most));
            std::for_each(std::execution::par, threads.begin(), threads.end(), [&](char) { run(); });
        }
        if (failure)
            std::rethrow_exception(failure);
    }

    void ParallelForRanges(size_t count, size_t rangeSize, const std::function<void(size_t, size_t)>& work)
    {
        ParallelFor((count + rangeSize - 1) / rangeSize, [&](size_t range) {
            work(range * rangeSize, std::min(count, (range + 1) * rangeSize));
        });
    }

}
