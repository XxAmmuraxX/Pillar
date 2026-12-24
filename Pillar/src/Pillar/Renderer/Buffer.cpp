#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/Renderer.h"

namespace Pillar {

    std::shared_ptr<VertexBuffer> VertexBuffer::Create(const void* vertices, uint32_t size)
    {
        auto* device = Renderer::GetDevice();
        return device ? device->CreateVertexBuffer(vertices, size) : nullptr;
    }

    std::shared_ptr<VertexBuffer> VertexBuffer::Create(uint32_t size)
    {
        auto* device = Renderer::GetDevice();
        return device ? device->CreateVertexBuffer(size) : nullptr;
    }

    std::shared_ptr<IndexBuffer> IndexBuffer::Create(const uint32_t* indices, uint32_t count)
    {
        auto* device = Renderer::GetDevice();
        return device ? device->CreateIndexBuffer(indices, count) : nullptr;
    }

    std::shared_ptr<IndexBuffer> IndexBuffer::Create(const uint16_t* indices, uint32_t count)
    {
        auto* device = Renderer::GetDevice();
        return device ? device->CreateIndexBuffer(indices, count) : nullptr;
    }

}
