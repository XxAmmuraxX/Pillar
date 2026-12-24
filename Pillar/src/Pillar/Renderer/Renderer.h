#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/FrameProfiler.h"
#include "Pillar/Renderer/GraphicsDevice.h"
#include <chrono>
#include <cstdint>
#include <memory>

namespace Pillar {

    struct RenderPassInfo;

    // Speed-ups that can be switched off, for measuring what each one saves and for finding out
    // which one breaks something. A change takes effect at the next BeginFrame.
    struct RendererOptions
    {
        // Send one small record per sprite, from which the GPU makes the four corners.
        bool InstancedSprites = true;
        // OpenGL: write what changes every frame straight into memory that the GPU reads, instead
        // of handing it to the driver.
        bool MappedBuffers = true;
        // OpenGL: remember what is bound and skip calls that would change nothing. When this is
        // off, every command list also puts back the state it found. Turn it off if OpenGL calls
        // of your own rely on state that you set before the engine drew something.
        bool StateCache = true;
    };

    // Owns one device and submits work for one frame at a time. The native window
    // must outlive the renderer. Application manages both lifetimes for clients.
    class PIL_API Renderer
    {
    public:
        static bool Init(Window& window);
        static void Shutdown();

        // A null main target acquires the window. An explicit target is offscreen
        // and never acquires or presents. Only Success opens a frame.
        static FrameResult BeginFrame(const RenderPassInfo& mainPass);
        // Submit each ended list once, in recording order, before it is reused.
        static bool Submit(CommandList& commands);
        // Always closes the frame, even when presentation needs to be retried.
        static FrameResult EndFrame();

        static RendererOptions& GetOptions() { return s_Options; }
        // What the current frame uses.
        static const RendererOptions& GetFrameOptions() { return s_FrameOptions; }

        static bool IsInitialized() { return s_Device != nullptr; }
        static bool IsFrameActive() { return !s_Frame.Extent.IsEmpty(); }
        // Increments on every successful BeginFrame; dynamic buffers use it to scope their per-frame writes.
        static uint64_t GetFrameIndex() { return s_FrameIndex; }
        static uint32_t GetFrameWidth() { return s_Frame.Extent.Width; }
        static uint32_t GetFrameHeight() { return s_Frame.Extent.Height; }
        static Framebuffer* GetFrameTarget() { return s_Frame.Target; }
        // Borrowed for the current renderer lifetime. Null before Init and after Shutdown.
        static GraphicsDevice* GetDevice() { return s_Device.get(); }
        // Timings and counts of the newest fully measured frame.
        static const FrameStats& GetStats() { return s_Profiler.Latest(); }
        // Backends report every copy into a buffer or texture here.
        static void CountUpload(uint64_t bytes) { s_Profiler.Current.UploadedBytes += bytes; }
        static RendererAPI GetAPI() { return s_Device ? s_Device->GetAPI() : GraphicsDevice::DefaultAPI; }

    private:
        friend class CommandList;
        struct FrameState
        {
            Framebuffer* Target = nullptr;
            Extent2D Extent;
            uint32_t Recorded = 0;
            uint32_t Submitted = 0;
            bool SubmissionFailed = false;
            // Keep resources alive through submission, including temporary sets.
            std::vector<std::shared_ptr<const DescriptorSet>> Descriptors;
        };

        static std::unique_ptr<GraphicsDevice> s_Device;
        static std::unique_ptr<CommandList> s_MainCommands;
        static uint64_t s_FrameIndex;
        static FrameState s_Frame;
        static RendererOptions s_Options;
        static RendererOptions s_FrameOptions;
        static FrameProfiler s_Profiler;
        static std::chrono::steady_clock::time_point s_FrameStart;
    };

}
