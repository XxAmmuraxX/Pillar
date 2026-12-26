#include "Platform/OpenGL/OpenGLPixelReads.h"

#include <glad/gl.h>

namespace Pillar {

    OpenGLPixelReads::~OpenGLPixelReads()
    {
        Delete(m_Recorded);
        for (auto& frame : m_Frames)
        {
            glDeleteSync(frame.Fence);
            Delete(frame.Reads);
        }
    }

    void OpenGLPixelReads::Delete(std::vector<Read>& reads)
    {
        for (const auto& read : reads)
            glDeleteBuffers(1, &read.Buffer);
        reads.clear();
    }

    void OpenGLPixelReads::Copy(uint32_t framebuffer, uint32_t x, uint32_t y, std::shared_ptr<PixelReadback> result)
    {
        GLenum components = GL_RGBA, type = GL_UNSIGNED_BYTE;
        switch (result->Format)
        {
            case RenderFormat::RGBA16F:    type = GL_HALF_FLOAT; break;
            case RenderFormat::RG16F:      components = GL_RG; type = GL_HALF_FLOAT; break;
            case RenderFormat::R32F:       components = GL_RED; type = GL_FLOAT; break;
            case RenderFormat::R11G11B10F: components = GL_RGB; type = GL_UNSIGNED_INT_10F_11F_11F_REV; break;
            case RenderFormat::R32UInt:    components = GL_RED_INTEGER; type = GL_UNSIGNED_INT; break;
            default: break;
        }
        const auto width = static_cast<GLsizei>(result->Size.Width), height = static_cast<GLsizei>(result->Size.Height);

        GLuint buffer = 0;
        glCreateBuffers(1, &buffer);
        glNamedBufferData(buffer, GLsizeiptr(width) * height * BytesPerPixel(result->Format), nullptr, GL_STREAM_READ);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
        glReadPixels(static_cast<GLint>(x), static_cast<GLint>(y), width, height, components, type, nullptr);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        m_Recorded.push_back({ buffer, std::move(result) });
    }

    void OpenGLPixelReads::EndFrame()
    {
        if (m_Recorded.empty())
            return;
        m_Frames.push_back({ glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0), std::move(m_Recorded) });
        m_Recorded.clear();
    }

    void OpenGLPixelReads::Poll()
    {
        for (; !m_Frames.empty(); m_Frames.pop_front())
        {
            auto& frame = m_Frames.front();
            if (glClientWaitSync(frame.Fence, 0, 0) == GL_TIMEOUT_EXPIRED)
                return;
            glDeleteSync(frame.Fence);
            for (const auto& [buffer, result] : frame.Reads)
            {
                result->Data.resize(size_t(result->Size.Width) * result->Size.Height * BytesPerPixel(result->Format));
                glGetNamedBufferSubData(buffer, 0, static_cast<GLsizeiptr>(result->Data.size()), result->Data.data());
            }
            Delete(frame.Reads);
        }
    }

}
