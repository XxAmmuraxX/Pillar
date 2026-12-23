#pragma once

#include <cstddef>
#include <functional>

namespace Pillar {

    // Calls work(0) to work(count - 1) on several threads, in any order, and returns when all are
    // done. At most half of the logical processors are used, so that the computer stays responsive.
    // If a call throws, calls that have not begun are left out and the exception is passed on.
    void ParallelFor(size_t count, const std::function<void(size_t)>& work);

}
