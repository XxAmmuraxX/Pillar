#include <gtest/gtest.h>

#include "Pillar/Assets/ParallelFor.h"

#include <atomic>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace Pillar;

TEST(ParallelForTests, EveryNumberComesUpOnce)
{
    for (size_t count : { 0, 1, 2, 1000 })
    {
        std::vector<std::atomic<int>> calls(count);
        ParallelFor(count, [&](size_t i) { ++calls[i]; });
        for (const auto& number : calls)
            EXPECT_EQ(number, 1);
    }
}

TEST(ParallelForTests, RangesCoverEverythingOnce)
{
    for (size_t count : { 0, 1, 99, 100, 101, 12345 })
    {
        std::vector<std::atomic<int>> calls(count);
        ParallelForRanges(count, 100, [&](size_t begin, size_t end) {
            EXPECT_EQ(begin % 100, 0u); // So the caller can tell which range it is
            EXPECT_LE(end - begin, 100u);
            for (size_t i = begin; i < end; ++i)
                ++calls[i];
        });
        for (const auto& number : calls)
            EXPECT_EQ(number, 1);
    }
}

TEST(ParallelForTests, LittleWorkStaysOnThisThread)
{
    const std::thread::id here = std::this_thread::get_id();
    ParallelForRanges(100, 100, [&](size_t, size_t) { EXPECT_EQ(std::this_thread::get_id(), here); });
}

TEST(ParallelForTests, CanBeUsedInsideItself)
{
    std::atomic<int> calls{ 0 };
    ParallelFor(20, [&](size_t) { ParallelFor(20, [&](size_t) { ++calls; }); });
    EXPECT_EQ(calls, 400);
}

TEST(ParallelForTests, ExceptionsReachTheCaller)
{
    EXPECT_THROW(ParallelFor(100, [](size_t i) {
        if (i == 7)
            throw std::runtime_error("no");
    }), std::runtime_error);
}
