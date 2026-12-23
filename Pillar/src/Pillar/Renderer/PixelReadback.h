#pragma once

#include "Pillar/Renderer/RenderFormat.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace Pillar {

    // Pixels copied from a framebuffer to the CPU by CommandList::ReadPixels.
    //
    // They arrive during a later Renderer::BeginFrame, usually the second one after the copy, or
    // during GraphicsDevice::WaitIdle. If the frame that copied them is discarded they never do.
    struct PixelReadback
    {
        RenderFormat Format = RenderFormat::None;
        Extent2D Size;
        std::vector<uint8_t> Data; // Bottom row first, no gaps between rows. Empty until it arrives.

        bool IsReady() const { return !Data.empty(); }

        // One pixel of a finished copy. T is as large as the format: uint32_t for R32UInt.
        template<typename T>
        T At(uint32_t x, uint32_t y) const
        {
            T pixel{};
            std::memcpy(&pixel, Data.data() + (size_t(y) * Size.Width + x) * sizeof(T), sizeof(T));
            return pixel;
        }
    };

}
