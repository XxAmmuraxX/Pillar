#pragma once

#include "Pillar/Renderer/GraphicsDevice.h"

#include <array>
#include <cstdint>

namespace Pillar {

    // GPU timestamps for the last few frames. Reading a result too early would make the CPU
    // wait for the GPU, so results are only collected once the driver says they are ready.
    class OpenGLTimestamps
    {
    public:
        OpenGLTimestamps();
        ~OpenGLTimestamps();
        OpenGLTimestamps(const OpenGLTimestamps&) = delete;
        OpenGLTimestamps& operator=(const OpenGLTimestamps&) = delete;

        void Write(uint32_t index);
        void EndFrame(uint64_t frame);
        void AbortFrame();
        bool Poll(GpuTimestamps& result);

    private:
        struct Slot
        {
            std::array<uint32_t, GraphicsDevice::MaxTimestamps> Queries{};
            uint32_t Count = 0;
            uint32_t Last = 0;  // Written last, so it is ready last.
            uint64_t Frame = 0; // 0 when there is nothing to read.
        };

        std::array<Slot, 4> m_Slots;
        uint32_t m_Current = 0;
        bool m_Supported = false;
    };

}
