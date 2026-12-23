#pragma once

#include "Pillar/Renderer/PixelReadback.h"

#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

struct __GLsync;

namespace Pillar {

    // Pixel copies that the GPU still has to make. Each has a buffer of its own, which is only
    // read once the fence of its frame says that reading will not wait.
    class OpenGLPixelReads
    {
    public:
        OpenGLPixelReads() = default;
        ~OpenGLPixelReads();
        OpenGLPixelReads(const OpenGLPixelReads&) = delete;
        OpenGLPixelReads& operator=(const OpenGLPixelReads&) = delete;

        // Leaves the framebuffer bound for reading.
        void Copy(uint32_t framebuffer, uint32_t x, uint32_t y, std::shared_ptr<PixelReadback> result);
        void EndFrame();
        void AbortFrame() { Delete(m_Recorded); }
        // Hands over the pixels of every frame that the GPU has finished.
        void Poll();

    private:
        struct Read
        {
            uint32_t Buffer;
            std::shared_ptr<PixelReadback> Result;
        };
        struct Frame
        {
            __GLsync* Fence;
            std::vector<Read> Reads;
        };
        static void Delete(std::vector<Read>& reads);

        std::vector<Read> m_Recorded; // In the current frame.
        std::deque<Frame> m_Frames;   // Oldest first.
    };

}
