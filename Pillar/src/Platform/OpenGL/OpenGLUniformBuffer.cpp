#include "Platform/OpenGL/OpenGLUniformBuffer.h"
#include "Pillar/Renderer/Renderer.h"

namespace Pillar {

    void OpenGLUniformBuffer::SetData(const void* data, uint32_t size, uint32_t offset)
    {
        if (m_Data.Write(data, size, offset))
            Renderer::CountUpload(size);
    }

    void OpenGLStorageBuffer::SetData(const void* data, uint32_t size, uint32_t offset)
    {
        if (m_Data.Write(data, size, offset))
            Renderer::CountUpload(size);
    }

}
