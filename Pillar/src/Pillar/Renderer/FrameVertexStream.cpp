#include "Pillar/Renderer/FrameVertexStream.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/Renderer.h"

#include <algorithm>

namespace Pillar {

    FrameVertexStream::FrameVertexStream(uint32_t vertexStride, uint32_t initialVertexCapacity)
        : m_Stride(vertexStride), m_Capacity(std::max<uint32_t>(initialVertexCapacity, 1))
    {
        m_Buffer = VertexBuffer::Create(m_Capacity * m_Stride);
    }

    uint32_t FrameVertexStream::Upload(const void* vertices, uint32_t vertexCount)
    {
        // Outside a frame nothing can be in flight from this stream, so start at the beginning.
        const uint64_t frame = Renderer::GetFrameIndex();
        if (!Renderer::IsFrameActive() || frame != m_Frame)
        {
            m_Frame = frame;
            m_Used = 0;
        }

        if (m_Used + vertexCount > m_Capacity)
        {
            // A fresh buffer has no writes yet; size it for this frame's total so later frames fit.
            uint32_t capacity = m_Capacity;
            while (capacity < m_Used + vertexCount)
                capacity *= 2;
            m_Buffer = VertexBuffer::Create(capacity * m_Stride);
            m_Capacity = capacity;
            m_Used = 0;
        }

        const uint32_t first = m_Used;
        m_Buffer->SetData(vertices, vertexCount * m_Stride, first * m_Stride);
        m_Used += vertexCount;
        return first;
    }

}
