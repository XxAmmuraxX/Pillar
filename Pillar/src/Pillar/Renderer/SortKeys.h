#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace Pillar {

    // Things to draw are sorted as one 64-bit number each, so sorting never touches the things.
    struct SortItem
    {
        uint64_t Key;
        uint32_t Index; // Into whatever is being sorted
        // For meshes: which MeshList the index belongs to, and the detail level to draw.
        uint16_t List = 0, Level = 0;
    };

    // Whole numbers in the same order as the floats.
    inline uint32_t ToOrderedBits(float value)
    {
        value += 0.0f; // -0 becomes 0
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits & 0x80000000u ? ~bits : bits | 0x80000000u;
    }

    // Smallest key first. Items with equal keys keep their order. Scratch is working memory to
    // keep from frame to frame.
    void SortByKey(std::vector<SortItem>& items, std::vector<SortItem>& scratch);

}
