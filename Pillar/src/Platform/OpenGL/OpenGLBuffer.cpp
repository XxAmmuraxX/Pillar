#include "Platform/OpenGL/OpenGLBuffer.h"
#include "Platform/OpenGL/OpenGLState.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Logger.h"
#include <glad/gl.h>

namespace Pillar {

    // ===== OpenGLVertexBuffer =====

    OpenGLVertexBuffer::OpenGLVertexBuffer(const void* vertices, uint32_t size)
        : m_Size(size)
    {
        glCreateBuffers(1, &m_RendererID);
        glNamedBufferStorage(m_RendererID, size, vertices, 0);
        Renderer::CountUpload(size);
    }

    OpenGLVertexBuffer::OpenGLVertexBuffer(OpenGLGraphicsDevice& device, uint32_t size)
        : m_Size(size), m_Dynamic(std::make_unique<OpenGLDynamicBuffer>(device, size))
    {
    }

    OpenGLVertexBuffer::~OpenGLVertexBuffer()
    {
        glDeleteBuffers(1, &m_RendererID);
        OpenGLState::Forget();
    }

    void OpenGLVertexBuffer::SetData(const void* data, uint32_t size, uint32_t offset)
    {
        if (!m_Dynamic)
        {
            PIL_CORE_ERROR("VertexBuffer::SetData called on an immutable buffer; create it with VertexBuffer::Create(size)");
            return;
        }
        if (m_Dynamic->Write(data, size, offset))
            Renderer::CountUpload(size);
    }

    // ===== OpenGLIndexBuffer =====

    OpenGLIndexBuffer::OpenGLIndexBuffer(const void* indices, uint32_t count, uint32_t indexSize)
        : m_Count(count), m_IndexSize(indexSize)
    {
        const GLsizeiptr size = static_cast<GLsizeiptr>(count) * indexSize;
        glCreateBuffers(1, &m_RendererID);
        glNamedBufferStorage(m_RendererID, size, indices, 0);
        Renderer::CountUpload(size);
    }

    OpenGLIndexBuffer::~OpenGLIndexBuffer()
    {
        glDeleteBuffers(1, &m_RendererID);
        OpenGLState::Forget();
    }

}
