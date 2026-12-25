#include "Pillar/Renderer/UniformBuffer.h"
#include "Pillar/Renderer/StorageBuffer.h"
#include "Pillar/Renderer/Renderer.h"

namespace Pillar {

    std::shared_ptr<UniformBuffer> UniformBuffer::Create(uint32_t size)
    {
        auto* device = Renderer::GetDevice();
        return device ? device->CreateUniformBuffer(size) : nullptr;
    }

    std::shared_ptr<StorageBuffer> StorageBuffer::Create(uint32_t size)
    {
        auto* device = Renderer::GetDevice();
        return device ? device->CreateStorageBuffer(size) : nullptr;
    }

}
