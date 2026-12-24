#include "Platform/OpenGL/OpenGLTexture.h"
#include "Platform/OpenGL/OpenGLState.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Logger.h"
#include <glad/gl.h>
#include <algorithm>

namespace Pillar {

    static GLenum ToGLFormat(TextureFormat format)
    {
        switch (format)
        {
            case TextureFormat::BC4: return GL_COMPRESSED_RED_RGTC1;
            case TextureFormat::BC5: return GL_COMPRESSED_RG_RGTC2;
            case TextureFormat::BC7: return GL_COMPRESSED_RGBA_BPTC_UNORM;
            default:                 return GL_RGBA8;
        }
    }

    OpenGLTexture2D::OpenGLTexture2D(uint32_t width, uint32_t height, const TextureSettings& settings, TextureFormat format)
        : m_Width(width), m_Height(height), m_Levels(settings.Mipmaps ? MipLevelCount(width, height) : 1), m_Format(format)
    {
        glCreateTextures(GL_TEXTURE_2D, 1, &m_RendererID);
        glTextureStorage2D(m_RendererID, m_Levels, ToGLFormat(format), m_Width, m_Height);

        glTextureParameteri(m_RendererID, GL_TEXTURE_MIN_FILTER, settings.Mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        glTextureParameteri(m_RendererID, GL_TEXTURE_MAG_FILTER, settings.Magnification == TextureFilter::Linear ? GL_LINEAR : GL_NEAREST);
        // Part of OpenGL 4.6 and an extension that every desktop driver has before that.
        if (settings.IsAnisotropic() && (GLAD_GL_VERSION_4_6 || GLAD_GL_ARB_texture_filter_anisotropic || GLAD_GL_EXT_texture_filter_anisotropic))
        {
            GLfloat most = 1.0f;
            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &most);
            glTextureParameterf(m_RendererID, GL_TEXTURE_MAX_ANISOTROPY, std::min(static_cast<GLfloat>(settings.MaxAnisotropy), most));
        }

        glTextureParameteri(m_RendererID, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTextureParameteri(m_RendererID, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }

    OpenGLTexture2D::~OpenGLTexture2D()
    {
        glDeleteTextures(1, &m_RendererID);
        OpenGLState::Forget();
    }

    void OpenGLTexture2D::SetData(const void* data, uint32_t size)
    {
        if (!data || m_Format != TextureFormat::RGBA8 || size != static_cast<uint64_t>(m_Width) * m_Height * 4)
        {
            PIL_CORE_ERROR("Texture2D::SetData requires an RGBA8 texture and its complete image");
            return;
        }
        glTextureSubImage2D(m_RendererID, 0, 0, 0, m_Width, m_Height, GL_RGBA, GL_UNSIGNED_BYTE, data);
        if (m_Levels > 1)
            glGenerateTextureMipmap(m_RendererID);
        Renderer::CountUpload(size);
    }

    void OpenGLTexture2D::SetLevels(const std::vector<std::vector<uint8_t>>& levels)
    {
        for (uint32_t level = 0; level < m_Levels; ++level)
        {
            const auto width = static_cast<GLsizei>(std::max(m_Width >> level, 1u));
            const auto height = static_cast<GLsizei>(std::max(m_Height >> level, 1u));
            const auto& data = levels[level];
            if (m_Format == TextureFormat::RGBA8)
                glTextureSubImage2D(m_RendererID, level, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
            else
                glCompressedTextureSubImage2D(m_RendererID, level, 0, 0, width, height, ToGLFormat(m_Format),
                    static_cast<GLsizei>(data.size()), data.data());
            Renderer::CountUpload(data.size());
        }
    }

}
