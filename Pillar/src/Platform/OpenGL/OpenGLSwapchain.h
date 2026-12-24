#pragma once

#include "Pillar/Renderer/Swapchain.h"

struct GLFWwindow;

namespace Pillar {

    class Window;

    class OpenGLSwapchain final : public Swapchain
    {
    public:
        static void ConfigureWindow();
        explicit OpenGLSwapchain(Window& window);
        ~OpenGLSwapchain() override;

        bool MakeCurrent();
        FrameResult Acquire() override;
        Extent2D GetExtent() const override { return m_Extent; }
        AttachmentFormats GetFormats() const override { return WindowAttachmentFormats; }
        FrameResult Present() override;
        PresentMode GetPresentMode() const override { return m_SwapInterval == 0 ? PresentMode::Immediate : PresentMode::VSync; }

    private:
        Window& m_Window;
        GLFWwindow* m_Handle;
        Extent2D m_Extent;
        int m_SwapInterval = -1;
    };

}
