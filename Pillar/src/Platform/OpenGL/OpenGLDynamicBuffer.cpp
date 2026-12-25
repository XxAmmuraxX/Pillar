#include "Platform/OpenGL/OpenGLDynamicBuffer.h"
#include "Platform/OpenGL/OpenGLGraphicsDevice.h"
#include "Platform/OpenGL/OpenGLState.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/UniformBuffer.h"
#include "Pillar/Logger.h"

#include <glad/gl.h>
#include <cstring>

namespace Pillar {

    OpenGLDynamicBuffer::OpenGLDynamicBuffer(OpenGLGraphicsDevice& device, uint32_t size)
        : m_Device(device), m_Size(size)
    {
        // Uniforms and storage may only be bound at multiples of this.
        constexpr uint32_t alignment = UniformBuffer::OffsetAlignment;
        m_PartSize = (size + alignment - 1) / alignment * alignment;
        const auto total = static_cast<GLsizeiptr>(m_PartSize) * OpenGLGraphicsDevice::FramesInFlight;
        constexpr GLbitfield access = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
        glCreateBuffers(1, &m_ID);
        glNamedBufferStorage(m_ID, total, nullptr, access);
        m_Memory = static_cast<uint8_t*>(glMapNamedBufferRange(m_ID, 0, total, access));
    }

    OpenGLDynamicBuffer::~OpenGLDynamicBuffer()
    {
        // Draws that were already issued keep the memory alive until they are done.
        glDeleteBuffers(1, &m_ID);
        glDeleteBuffers(1, &m_OrdinaryID);
        OpenGLState::Forget();
    }

    bool OpenGLDynamicBuffer::UsesMemory() const
    {
        return m_Memory && Renderer::GetFrameOptions().MappedBuffers;
    }

    uint32_t OpenGLDynamicBuffer::GetPartOffset() const
    {
        return m_Device.GetFramePart() * m_PartSize;
    }

    // Not the mapped buffer itself: NVIDIA's driver needs many times longer to write into that one.
    uint32_t OpenGLDynamicBuffer::GetOrdinaryBuffer() const
    {
        if (!m_OrdinaryID)
        {
            glCreateBuffers(1, &m_OrdinaryID);
            glNamedBufferStorage(m_OrdinaryID, m_Size, nullptr, GL_DYNAMIC_STORAGE_BIT);
            // Every part has what was written between frames.
            glCopyNamedBufferSubData(m_ID, m_OrdinaryID, GetPartOffset(), 0, m_Size);
        }
        return m_OrdinaryID;
    }

    bool OpenGLDynamicBuffer::Write(const void* data, uint32_t size, uint32_t offset)
    {
        if (static_cast<uint64_t>(offset) + size > m_Size)
        {
            PIL_CORE_ERROR("Dynamic buffer write out of range (offset {} + size {} > {})", offset, size, m_Size);
            return false;
        }

        if (!Renderer::IsFrameActive())
        {
            // Any later frame may read this.
            m_Device.WaitIdle();
            for (uint32_t part = 0; m_Memory && part < OpenGLGraphicsDevice::FramesInFlight; ++part)
                std::memcpy(m_Memory + part * m_PartSize + offset, data, size);
            if (m_OrdinaryID || !m_Memory)
                glNamedBufferSubData(GetOrdinaryBuffer(), offset, size, data);
            return true;
        }

        const uint64_t frame = Renderer::GetFrameIndex();
        if (frame != m_Frame)
        {
            m_Frame = frame;
            m_WriteEnd = 0;
        }
        if (offset < m_WriteEnd)
        {
            PIL_CORE_ERROR("Dynamic buffer write would replace data already written this frame (offset {} < {}); "
                "append at a new offset instead", offset, m_WriteEnd);
            return false;
        }
        m_WriteEnd = offset + size;
        if (UsesMemory())
            std::memcpy(m_Memory + GetPartOffset() + offset, data, size);
        else
            glNamedBufferSubData(GetOrdinaryBuffer(), offset, size, data);
        return true;
    }

}
