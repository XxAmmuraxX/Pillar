#include "Pillar/Renderer/SortKeys.h"
#include <algorithm>
#include <array>

namespace Pillar {

    void SortByKey(std::vector<SortItem>& items, std::vector<SortItem>& scratch)
    {
        const auto comesFirst = [](const SortItem& a, const SortItem& b) { return a.Key < b.Key; };
        if (std::is_sorted(items.begin(), items.end(), comesFirst))
            return;
        if (items.size() < 512)
        {
            std::stable_sort(items.begin(), items.end(), comesFirst);
            return;
        }

        // Radix sort: deal the items into 256 piles by the last byte of their key and stack the
        // piles, then do the same with the next byte. No item is ever compared with another.
        std::array<std::array<uint32_t, 256>, 8> counts{};
        for (const SortItem& item : items)
            for (uint32_t byte = 0; byte < 8; ++byte)
                ++counts[byte][item.Key >> byte * 8 & 0xff];

        scratch.resize(items.size());
        for (uint32_t byte = 0; byte < 8; ++byte)
        {
            auto& count = counts[byte];
            const uint32_t shift = byte * 8;
            if (count[items[0].Key >> shift & 0xff] == items.size())
                continue; // The same in every key, so this round would change nothing.
            uint32_t place = 0;
            for (uint32_t& pile : count)
            {
                const uint32_t size = pile;
                pile = place;
                place += size;
            }
            for (const SortItem& item : items)
                scratch[count[item.Key >> shift & 0xff]++] = item;
            items.swap(scratch);
        }
    }

}
