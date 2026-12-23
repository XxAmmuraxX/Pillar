#pragma once

#include <cstddef>
#include <cstdint>

namespace Pillar {

    // 64-bit FNV-1a. Tells contents apart, but offers no protection against deliberate forgery.
    // Pass the previous result to continue with more data.
    inline uint64_t HashBytes(const void* data, size_t size, uint64_t hash = 0xcbf29ce484222325ull)
    {
        const auto* bytes = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < size; ++i)
            hash = (hash ^ bytes[i]) * 0x100000001b3ull;
        return hash;
    }

}
