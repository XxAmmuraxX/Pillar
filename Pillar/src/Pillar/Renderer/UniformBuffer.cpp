#include "Pillar/Renderer/UniformBuffer.h"
#include "Pillar/Renderer/Renderer.h"

namespace Pillar {

    std::shared_ptr<UniformBuffer> UniformBuffer::Create(uint32_t size)
    {
        auto* device = Renderer::GetDevice();
        return device ? device->CreateUniformBuffer(size) : nullptr;
    }

}
