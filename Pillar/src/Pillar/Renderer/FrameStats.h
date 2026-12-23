#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Pillar {

    struct PassStats
    {
        std::string Name; // RenderPassInfo::Name
        float GpuMs = 0.0f;
    };

    // What one frame cost. Renderer::GetStats() returns the newest fully measured frame, which is
    // a few frames old because the GPU finishes later than the CPU.
    struct FrameStats
    {
        uint64_t Frame = 0; // Renderer::GetFrameIndex() at the time. 0 means nothing is measured yet.

        float FrameMs = 0.0f; // From this BeginFrame to the next: the time that sets the frame rate.
        float CpuMs = 0.0f;   // BeginFrame to EndFrame without WaitMs: game code and draw recording.
        float WaitMs = 0.0f;  // Blocked on the GPU or on the screen. High with VSync on, which is normal.
        float GpuMs = 0.0f;   // From the start of the first pass to the end of the last.
        bool HasGpuTimes = false; // False if the driver cannot time its work.
        std::vector<PassStats> Passes; // In recording order. Passes after the first 128 are not timed.

        // Work recorded through CommandList. ImGui issues its own draws, so only its GPU time is included.
        uint32_t DrawCalls = 0;
        uint64_t Triangles = 0;
        uint32_t PipelineBinds = 0;
        uint32_t DescriptorBinds = 0;
        uint64_t UploadedBytes = 0; // Buffer and texture data copied since the previous frame ended.
    };

}
