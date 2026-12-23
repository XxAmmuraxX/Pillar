#pragma once

#include "Pillar/Core.h"
#include <cstdint>
#include <memory>

namespace Pillar {

    class VertexBuffer;

    // Per-frame linear allocator over a dynamic VertexBuffer, following the upload contract in
    // Buffer.h: every Upload in a frame lands after the previous one, so draws recorded earlier
    // in the frame keep their vertices. Draw with the returned first vertex.
    class PIL_API FrameVertexStream
    {
    public:
        FrameVertexStream(uint32_t vertexStride, uint32_t initialVertexCapacity);

        // Copies vertexCount vertices into the stream and returns the index of the first one in
        // GetBuffer(). May replace the buffer with a larger one; bind GetBuffer() after uploading.
        uint32_t Upload(const void* vertices, uint32_t vertexCount);

        VertexBuffer& GetBuffer() const { return *m_Buffer; }
        uint32_t GetVertexCapacity() const { return m_Capacity; }

    private:
        std::shared_ptr<VertexBuffer> m_Buffer;
        uint32_t m_Stride = 0;
        uint32_t m_Capacity = 0;
        uint32_t m_Used = 0;
        uint64_t m_Frame = 0;
    };

}
