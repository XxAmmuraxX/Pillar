#pragma once

#include "Pillar/Core.h"

#include <cstdint>
#include <memory>

namespace Pillar {

    // A long list that shaders only read, declared with PIL_STORAGE_BUFFER(set, binding). It can hold
    // many megabytes, where a UniformBuffer ends at 64 KB on some GPUs, but a UniformBuffer is
    // faster for a few numbers. Always dynamic: follows the upload contract in Buffer.h, so write
    // everything that a frame reads during that frame.
    class PIL_API StorageBuffer
    {
    public:
        virtual ~StorageBuffer() = default;

        virtual void SetData(const void* data, uint32_t size, uint32_t offset = 0) = 0;
        virtual uint32_t GetSize() const = 0;

        static std::shared_ptr<StorageBuffer> Create(uint32_t size);
    };

}
