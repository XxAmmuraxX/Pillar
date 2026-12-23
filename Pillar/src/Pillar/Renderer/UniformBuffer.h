#pragma once

#include "Pillar/Core.h"

#include <cstdint>
#include <memory>

namespace Pillar {

    // GPU buffer holding shader constants (std140 layout), declared in shaders with
    // PIL_UNIFORM_BUFFER(set, binding). Always dynamic: follows the upload contract in Buffer.h.
    // To use several values per frame, write each to its own OffsetAlignment-aligned range and
    // describe that range with DescriptorWrite::Uniform(binding, buffer, offset, size).
    class PIL_API UniformBuffer
    {
    public:
        // Largest minimum offset alignment allowed by OpenGL and Vulkan implementations.
        static constexpr uint32_t OffsetAlignment = 256;

        virtual ~UniformBuffer() = default;

        virtual void SetData(const void* data, uint32_t size, uint32_t offset = 0) = 0;

        virtual uint32_t GetSize() const = 0;

        static std::shared_ptr<UniformBuffer> Create(uint32_t size);
    };

}
