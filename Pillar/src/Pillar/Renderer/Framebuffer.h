#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/RenderFormat.h"
#include <memory>
#include <cstdint>

namespace Pillar {

    struct FramebufferSpecification
    {
        uint32_t Width = 1280;
        uint32_t Height = 720;
        // Defaults match WindowAttachmentFormats so the same pipelines draw to both.
        AttachmentFormats Attachments;
    };

    class PIL_API Framebuffer
    {
    public:
        static constexpr uint32_t MaxSize = 8192; // Pixels on a side

        virtual ~Framebuffer() = default;

        virtual void Resize(uint32_t width, uint32_t height) = 0;

        virtual std::uintptr_t GetColorAttachmentImGuiTextureID() const = 0;
        
        virtual const FramebufferSpecification& GetSpecification() const = 0;
        
        virtual uint32_t GetWidth() const = 0;
        virtual uint32_t GetHeight() const = 0;

        // Null if a side is empty or too long, if there is no attachment, or if a format is in the wrong place.
        static std::shared_ptr<Framebuffer> Create(const FramebufferSpecification& spec);

    protected:
        friend class CommandList;
        // Whether the last pass kept its depth. Backends reset this when they replace the attachments.
        bool m_DepthReadable = false;
    };

}
