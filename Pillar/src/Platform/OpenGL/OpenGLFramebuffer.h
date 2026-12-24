#pragma once

#include "Pillar/Renderer/Framebuffer.h"
#include <cstdint>

namespace Pillar {

    class OpenGLFramebuffer : public Framebuffer
    {
    public:
        OpenGLFramebuffer(const FramebufferSpecification& spec);
        virtual ~OpenGLFramebuffer();

        void Invalidate();  // Recreate framebuffer with current specification

        virtual void Resize(uint32_t width, uint32_t height) override;

        virtual std::uintptr_t GetColorAttachmentImGuiTextureID() const override { return m_Specification.Attachments.Samples == 1 ? m_ColorAttachment : 0; }
        uint32_t GetOpenGLColorAttachmentID() const { return m_ColorAttachment; }
        uint32_t GetOpenGLDepthAttachmentID() const { return m_DepthAttachment; }
        uint32_t GetOpenGLFramebufferID() const { return m_RendererID; }
        
        virtual const FramebufferSpecification& GetSpecification() const override { return m_Specification; }
        
        virtual uint32_t GetWidth() const override { return m_Specification.Width; }
        virtual uint32_t GetHeight() const override { return m_Specification.Height; }

    private:
        void Release();

        uint32_t m_RendererID = 0;
        uint32_t m_ColorAttachment = 0;
        uint32_t m_DepthAttachment = 0;
        FramebufferSpecification m_Specification;
    };

}
