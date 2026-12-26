#pragma once

#include <cstdint>

namespace Pillar {

    struct Extent2D
    {
        uint32_t Width = 0;
        uint32_t Height = 0;
        bool IsEmpty() const { return Width == 0 || Height == 0; }
    };

    enum class RenderFormat : uint8_t
    {
        None,
        RGBA8,
        RGBA16F,
        RG16F,      // Two numbers, for data
        R32F,       // One precise number, such as a distance
        R11G11B10F, // Bright colours in half the memory of RGBA16F. No alpha, no negative values.
        // Whole numbers, such as object ids: the fragment shader writes a uint. Pipelines cannot
        // blend into it, shaders and ImGui cannot sample it, and passes clear it to
        // RenderPassInfo::ClearIntegerValue.
        R32UInt,
        // The device picks the most precise depth it can store: 32-bit float wherever possible.
        // An OpenGL window is the exception and usually has 24-bit depth, so draw 3D that
        // spans long distances into a framebuffer.
        Depth,
        DepthStencil
    };

    constexpr bool IsDepthFormat(RenderFormat format)
    {
        return format == RenderFormat::Depth || format == RenderFormat::DepthStencil;
    }

    constexpr uint32_t BytesPerPixel(RenderFormat colorFormat)
    {
        return colorFormat == RenderFormat::RGBA16F ? 8 : 4;
    }

    // Attachment formats of a render target. Pipelines declare the formats they render
    // into and may only be bound inside passes whose target has identical formats.
    struct AttachmentFormats
    {
        RenderFormat Color = RenderFormat::RGBA8;
        RenderFormat DepthStencil = RenderFormat::DepthStencil;
        // 4 stores four samples in every pixel, for smooth edges. Shaders read such a target with
        // sampler2DMS, and only they can: it can't be shown, read back or stretched.
        uint8_t Samples = 1;

        bool operator==(const AttachmentFormats& other) const
        {
            return Color == other.Color && DepthStencil == other.DepthStencil && Samples == other.Samples;
        }
        bool operator!=(const AttachmentFormats& other) const { return !(*this == other); }
    };

    // Formats of the window (swapchain) target. Backends create the window surface with these.
    inline constexpr AttachmentFormats WindowAttachmentFormats{};

}
