#pragma once

#include <cstdint>

namespace Pillar {

    class OpenGLGraphicsDevice;

    // Memory for data that changes every frame, following the upload contract in Buffer.h. It is
    // mapped for as long as it lives. Every frame in flight has a part of its own, so the CPU can
    // write one while the GPU still reads the other. Without RendererOptions::MappedBuffers, or if
    // the driver refuses to map, an ordinary buffer takes its place.
    class OpenGLDynamicBuffer
    {
    public:
        OpenGLDynamicBuffer(OpenGLGraphicsDevice& device, uint32_t size);
        ~OpenGLDynamicBuffer();

        OpenGLDynamicBuffer(const OpenGLDynamicBuffer&) = delete;
        OpenGLDynamicBuffer& operator=(const OpenGLDynamicBuffer&) = delete;

        // False if the range is outside the buffer or was already written this frame.
        bool Write(const void* data, uint32_t size, uint32_t offset);

        uint32_t GetSize() const { return m_Size; }
        // Where the current frame finds its data. Can differ from frame to frame.
        uint32_t GetID() const { return UsesMemory() ? m_ID : GetOrdinaryBuffer(); }
        uint32_t GetOffset() const { return UsesMemory() ? GetPartOffset() : 0; }

    private:
        bool UsesMemory() const;
        uint32_t GetPartOffset() const;
        uint32_t GetOrdinaryBuffer() const;

        OpenGLGraphicsDevice& m_Device;
        uint32_t m_ID = 0;
        uint32_t m_Size = 0;
        uint32_t m_PartSize = 0;
        uint8_t* m_Memory = nullptr;
        mutable uint32_t m_OrdinaryID = 0; // Made on first use
        uint64_t m_Frame = 0;
        uint32_t m_WriteEnd = 0;
    };

}
