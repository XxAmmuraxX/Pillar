#include <gtest/gtest.h>
// DrawOrderTests: sorting by key and leaving out what the camera can't see. No graphics device needed.
#include "Pillar/Renderer/Projection.h"
#include "Pillar/Renderer/SortKeys.h"
#include "Pillar/Renderer/ViewVolume.h"

#include <algorithm>
#include <limits>
#include <random>

using namespace Pillar;

TEST(DrawOrderTests, SortMatchesTheStandardLibrary)
{
    std::mt19937_64 random(7);
    std::vector<SortItem> scratch;
    for (const size_t count : { 0, 1, 2, 511, 512, 513, 20000 })
    {
        // All bits, few different keys, only the upper bytes, and already in order.
        for (int kind = 0; kind < 4; ++kind)
        {
            std::vector<SortItem> items(count);
            for (size_t i = 0; i < count; ++i)
            {
                const uint64_t number = random();
                items[i] = { kind == 0 ? number : kind == 1 ? number % 5 : kind == 2 ? number & 0xffff000000000000ull : i,
                             static_cast<uint32_t>(i) };
            }
            auto expected = items;
            std::stable_sort(expected.begin(), expected.end(), [](const SortItem& a, const SortItem& b) { return a.Key < b.Key; });
            SortByKey(items, scratch);
            ASSERT_EQ(items.size(), count);
            for (size_t i = 0; i < count; ++i)
                ASSERT_TRUE(items[i].Key == expected[i].Key && items[i].Index == expected[i].Index)
                    << count << " items, kind " << kind << ", place " << i;
        }
    }
}

TEST(DrawOrderTests, NumbersKeepTheOrderOfTheFloats)
{
    const float values[] = { -std::numeric_limits<float>::infinity(), -1e30f, -2.0f, -1.0f, -1e-30f, 0.0f, 1e-30f, 1.0f, 2.0f, 1e30f,
                             std::numeric_limits<float>::infinity() };
    for (size_t i = 1; i < std::size(values); ++i)
        EXPECT_LT(ToOrderedBits(values[i - 1]), ToOrderedBits(values[i])) << values[i];
    EXPECT_EQ(ToOrderedBits(-0.0f), ToOrderedBits(0.0f));
}

TEST(DrawOrderTests, ViewVolumeKeepsWhatTheCameraSees)
{
    // Ten units to each side, looking along -Z from depth 5 to -5.
    const ViewVolume box(OrthographicProjection(-10.0f, 10.0f, -10.0f, 10.0f, -5.0f, 5.0f));
    EXPECT_TRUE(box.Touches({ 0, 0, 0 }, 0.0f));
    EXPECT_TRUE(box.Touches({ 10.5f, 0, 0 }, 1.0f));
    EXPECT_FALSE(box.Touches({ 11.5f, 0, 0 }, 1.0f));
    EXPECT_FALSE(box.Touches({ 0, -11.5f, 0 }, 1.0f));
    EXPECT_TRUE(box.Touches({ 0, 0, 5.5f }, 1.0f));
    EXPECT_FALSE(box.Touches({ 0, 0, 6.5f }, 1.0f));
    EXPECT_FALSE(box.Touches({ 0, 0, -6.5f }, 1.0f));

    const ViewVolume pyramid(PerspectiveProjection(glm::radians(90.0f), 1.0f, 0.1f));
    EXPECT_TRUE(pyramid.Touches({ 0, 0, -1e6f }, 1.0f)); // There is no far end
    EXPECT_FALSE(pyramid.Touches({ 0, 0, 5 }, 1.0f));
    EXPECT_TRUE(pyramid.Touches({ 90, 0, -100 }, 1.0f));
    EXPECT_FALSE(pyramid.Touches({ 110, 0, -100 }, 1.0f));

    EXPECT_TRUE(ViewVolume().Touches({ 1e9f, 0, 0 }, 0.0f)); // Without a camera nothing is left out
}
