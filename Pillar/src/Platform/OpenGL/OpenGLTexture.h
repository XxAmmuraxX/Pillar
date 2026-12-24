#pragma once

#include "Pillar/Renderer/Texture.h"
#include <cstdint>

namespace Pillar {

    class OpenGLTexture2D : public Texture2D
    {
    public:
        OpenGLTexture2D(uint32_t width, uint32_t height, const TextureSettings& settings, TextureFormat format = TextureFormat::RGBA8);
        virtual ~OpenGLTexture2D();

        virtual uint32_t GetWidth() const override { return m_Width; }
        virtual uint32_t GetHeight() const override { return m_Height; }
        virtual std::uintptr_t GetImGuiTextureID() const override { return static_cast<std::uintptr_t>(m_RendererID); }
        uint32_t GetOpenGLTextureID() const { return m_RendererID; }

        virtual void SetData(const void* data, uint32_t size) override;
        void SetLevels(const std::vector<std::vector<uint8_t>>& levels);

    private:
        uint32_t m_Width, m_Height;
        uint32_t m_Levels;
        TextureFormat m_Format;
        uint32_t m_RendererID;
    };

}
