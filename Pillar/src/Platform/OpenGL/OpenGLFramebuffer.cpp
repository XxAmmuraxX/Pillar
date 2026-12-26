#include "OpenGLFramebuffer.h"
#include "Platform/OpenGL/OpenGLState.h"
#include "Pillar/Logger.h"
#include <glad/gl.h>

namespace Pillar {

    static GLenum ToGLFormat(RenderFormat format)
    {
        switch (format)
        {
            case RenderFormat::RGBA8:        return GL_RGBA8;
            case RenderFormat::RGBA16F:      return GL_RGBA16F;
            case RenderFormat::RG16F:        return GL_RG16F;
            case RenderFormat::R32F:         return GL_R32F;
            case RenderFormat::R11G11B10F:   return GL_R11F_G11F_B10F;
            case RenderFormat::R32UInt:      return GL_R32UI;
            case RenderFormat::Depth:        return GL_DEPTH_COMPONENT32F;
            case RenderFormat::DepthStencil: return GL_DEPTH32F_STENCIL8;
            case RenderFormat::None:         break;
        }
        return GL_NONE;
    }

    static GLuint CreateAttachment(RenderFormat format, uint32_t samples, uint32_t width, uint32_t height)
    {
        GLuint texture = 0;
        if (samples > 1)
        {
            // Color and depth must both have their samples in the same, fixed places.
            glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE, 1, &texture);
            glTextureStorage2DMultisample(texture, samples, ToGLFormat(format), width, height, GL_TRUE);
            return texture;
        }
        glCreateTextures(GL_TEXTURE_2D, 1, &texture);
        glTextureStorage2D(texture, 1, ToGLFormat(format), width, height);
        // Mixing two depths or two whole numbers gives a value that belongs to neither pixel.
        const GLint filter = IsDepthFormat(format) || format == RenderFormat::R32UInt ? GL_NEAREST : GL_LINEAR;
        glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, filter);
        glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, filter);
        glTextureParameteri(texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return texture;
    }

    OpenGLFramebuffer::OpenGLFramebuffer(const FramebufferSpecification& spec)
        : m_Specification(spec)
    {
        Invalidate();
    }

    OpenGLFramebuffer::~OpenGLFramebuffer()
    {
        Release();
    }

    void OpenGLFramebuffer::Release()
    {
        glDeleteFramebuffers(1, &m_RendererID);
        glDeleteTextures(1, &m_ColorAttachment);
        glDeleteTextures(1, &m_DepthAttachment);
        m_ColorAttachment = 0;
        m_DepthAttachment = 0;
        OpenGLState::Forget();
    }

    void OpenGLFramebuffer::Invalidate()
    {
        Release();
        m_DepthReadable = false;
        glCreateFramebuffers(1, &m_RendererID);

        const AttachmentFormats& formats = m_Specification.Attachments;
        if (formats.Color != RenderFormat::None)
        {
            m_ColorAttachment = CreateAttachment(formats.Color, formats.Samples, m_Specification.Width, m_Specification.Height);
            glNamedFramebufferTexture(m_RendererID, GL_COLOR_ATTACHMENT0, m_ColorAttachment, 0);
        }
        else
        {
            glNamedFramebufferDrawBuffer(m_RendererID, GL_NONE);
            glNamedFramebufferReadBuffer(m_RendererID, GL_NONE);
        }

        if (formats.DepthStencil != RenderFormat::None)
        {
            const bool stencil = formats.DepthStencil == RenderFormat::DepthStencil;
            m_DepthAttachment = CreateAttachment(formats.DepthStencil, formats.Samples, m_Specification.Width, m_Specification.Height);
            glNamedFramebufferTexture(m_RendererID, stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT,
                m_DepthAttachment, 0);
        }

        // Check framebuffer completeness
        if (glCheckNamedFramebufferStatus(m_RendererID, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            PIL_CORE_ERROR("Framebuffer is incomplete!");
        }

        PIL_CORE_INFO("Framebuffer created: {}x{}", m_Specification.Width, m_Specification.Height);
    }

    void OpenGLFramebuffer::Resize(uint32_t width, uint32_t height)
    {
        if (width == 0 || height == 0 || width > MaxSize || height > MaxSize)
        {
            PIL_CORE_WARN("Attempted to resize framebuffer to {}x{}", width, height);
            return;
        }

        m_Specification.Width = width;
        m_Specification.Height = height;

        Invalidate();
    }

}
