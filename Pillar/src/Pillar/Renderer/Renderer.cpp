#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Renderer2D.h"
#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Renderer/Lighting2D.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/ShaderLibrary.h"
#include "Pillar/Utils/AssetManager.h"
#include "Pillar/Logger.h"

namespace Pillar {

    std::unique_ptr<GraphicsDevice> Renderer::s_Device;
    std::unique_ptr<CommandList> Renderer::s_MainCommands;
    uint64_t Renderer::s_FrameIndex = 0;
    Renderer::FrameState Renderer::s_Frame;
    RendererOptions Renderer::s_Options;
    RendererOptions Renderer::s_FrameOptions;
    FrameProfiler Renderer::s_Profiler;
    std::chrono::steady_clock::time_point Renderer::s_FrameStart;

    static float MillisecondsSince(std::chrono::steady_clock::time_point start)
    {
        return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
    }

    bool Renderer::Init(Window& window)
    {
        if (s_Device)
        {
            PIL_CORE_ERROR("Renderer is already initialized");
            return false;
        }

        s_Device = GraphicsDevice::Create(window);
        if (!s_Device)
        {
            PIL_CORE_ERROR("No graphics device for the selected window API");
            return false;
        }

        try
        {
            s_MainCommands = s_Device->CreateCommandList();
            if (!s_MainCommands)
            {
                Shutdown();
                return false;
            }
            Renderer2D::Init();
            Lighting2D::Init();
        }
        catch (...)
        {
            Shutdown();
            throw;
        }
        return true;
    }

    FrameResult Renderer::BeginFrame(const RenderPassInfo& mainPass)
    {
        if (!s_Device || IsFrameActive())
        {
            PIL_CORE_ERROR("BeginFrame requires an initialized renderer with no active frame");
            return FrameResult::Error;
        }

        s_Profiler.SetFrameTime(MillisecondsSince(s_FrameStart));
        s_FrameOptions = s_Options;
        const auto start = std::chrono::steady_clock::now();
        if (!s_Device->BeginFrame())
            return FrameResult::Error;

        Extent2D extent;
        if (mainPass.Target)
            extent = { mainPass.Target->GetWidth(), mainPass.Target->GetHeight() };
        else
        {
            auto& swapchain = s_Device->GetSwapchain();
            const auto result = swapchain.Acquire();
            if (result != FrameResult::Success)
            {
                s_Device->AbortFrame();
                return result;
            }
            extent = swapchain.GetExtent();
        }
        if (extent.IsEmpty())
        {
            s_Device->AbortFrame();
            return FrameResult::Skipped;
        }

        s_Frame.Target = mainPass.Target;
        s_Frame.Extent = extent;
        ++s_FrameIndex;
        s_FrameStart = start;
        s_Profiler.Current.Frame = s_FrameIndex;
        s_Profiler.Current.WaitMs = MillisecondsSince(start);

        GpuTimestamps timestamps;
        while (s_Device->PollTimestamps(timestamps))
            s_Profiler.Resolve(timestamps);

        s_MainCommands->Begin();
        s_MainCommands->BeginRenderPass(mainPass);
        s_MainCommands->EndRenderPass();
        s_MainCommands->End();
        if (!Submit(*s_MainCommands))
        {
            s_Device->AbortFrame();
            s_Profiler.Discard();
            s_Frame = {};
            return FrameResult::Error;
        }
        return FrameResult::Success;
    }

    bool Renderer::Submit(CommandList& commands)
    {
        if (!IsFrameActive() || s_Frame.SubmissionFailed || commands.IsRecording() ||
            &commands.m_Device != s_Device.get() || commands.m_Frame != s_FrameIndex ||
            commands.m_Sequence != s_Frame.Submitted)
        {
            PIL_CORE_ERROR("Submit requires the next ended command list from this frame and device");
            return false;
        }

        if (!s_Device->Submit(commands))
        {
            PIL_CORE_ERROR("Graphics device failed to submit a command list");
            s_Frame.SubmissionFailed = true;
            return false;
        }
        ++s_Frame.Submitted;
        return true;
    }

    FrameResult Renderer::EndFrame()
    {
        if (!IsFrameActive())
        {
            PIL_CORE_ERROR("EndFrame called without an active frame");
            return FrameResult::Error;
        }

        FrameResult result = FrameResult::Success;
        // Immediate and deferred backends must agree on which draws are presented.
        if (s_Frame.Recorded != s_Frame.Submitted)
        {
            PIL_CORE_ERROR("EndFrame called with unsubmitted command lists");
            s_Frame.SubmissionFailed = true;
        }
        if (s_Frame.SubmissionFailed || !s_Device->EndFrame())
        {
            s_Device->AbortFrame();
            s_Profiler.Discard();
            result = FrameResult::Error;
        }
        else
        {
            auto& stats = s_Profiler.Current;
            if (!s_Frame.Target)
            {
                const auto presentStart = std::chrono::steady_clock::now();
                result = s_Device->GetSwapchain().Present();
                stats.WaitMs += MillisecondsSince(presentStart);
            }
            stats.CpuMs = MillisecondsSince(s_FrameStart) - stats.WaitMs;
            s_Profiler.Close();
        }

        s_Frame = {};
        return result;
    }

    void Renderer::Shutdown()
    {
        if (!s_Device)
            return;

        if (IsFrameActive())
        {
            s_Device->AbortFrame();
            s_Frame = {};
        }
        s_Device->WaitIdle();
        Renderer3D::Shutdown();
        Lighting2D::Shutdown();
        Renderer2D::Shutdown();
        ShaderLibrary::GetInstance().Clear();
        AssetManager::ReleaseMissingTexture();
        s_MainCommands.reset();
        s_Device.reset();
        s_Profiler = {};
    }

}
