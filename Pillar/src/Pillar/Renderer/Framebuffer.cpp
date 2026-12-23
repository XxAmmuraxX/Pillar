#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Logger.h"

namespace Pillar {

    std::shared_ptr<Framebuffer> Framebuffer::Create(const FramebufferSpecification& spec)
    {
        auto* device = Renderer::GetDevice();
        return device ? device->CreateFramebuffer(spec) : nullptr;
    }

    std::shared_ptr<Framebuffer> GraphicsDevice::CreateFramebuffer(const FramebufferSpecification& spec)
    {
        if (!spec.Width || !spec.Height || spec.Width > Framebuffer::MaxSize || spec.Height > Framebuffer::MaxSize)
        {
            PIL_CORE_ERROR("Framebuffer of {}x{} pixels: each side must have 1 to {}", spec.Width, spec.Height, Framebuffer::MaxSize);
            return nullptr;
        }
        const RenderFormat color = spec.Attachments.Color, depth = spec.Attachments.DepthStencil;
        if ((color == RenderFormat::None && depth == RenderFormat::None) || IsDepthFormat(color) ||
            (depth != RenderFormat::None && !IsDepthFormat(depth)))
        {
            PIL_CORE_ERROR("Framebuffer needs a colour format, a depth format or one of each");
            return nullptr;
        }
        if (spec.Attachments.Samples != 1 && spec.Attachments.Samples != 4)
        {
            PIL_CORE_ERROR("A framebuffer has 1 or 4 samples per pixel, not {}", spec.Attachments.Samples);
            return nullptr;
        }
        return CreateFramebufferImpl(spec);
    }

}
