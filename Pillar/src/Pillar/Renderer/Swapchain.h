#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/RenderFormat.h"

namespace Pillar {

    // Skipped means a temporary surface change. Retry on the next event loop iteration.
    enum class FrameResult { Success, Skipped, Error };

    // When a finished frame reaches the screen.
    enum class PresentMode
    {
        VSync,    // At the screen's next refresh. Frames queue up, so rendering slows down to its rate.
        Mailbox,  // At the next refresh too, but a newer frame replaces one that still waits.
        Immediate // At once, even if the picture tears.
    };

    // Owned by the device. Acquire updates the drawable extent and applies pending
    // presentation changes (e.g. VSync). A successful acquisition is consumed by
    // Present or released by GraphicsDevice::AbortFrame.
    class PIL_API Swapchain
    {
    public:
        virtual ~Swapchain() = default;
        virtual FrameResult Acquire() = 0;
        virtual Extent2D GetExtent() const = 0;
        virtual AttachmentFormats GetFormats() const = 0;
        virtual FrameResult Present() = 0;

        // For measuring: asks for Immediate whatever Window::SetVSync says, because Mailbox can hide
        // what a frame costs. Off by default. Takes effect at the next acquisition, like VSync.
        void SetUncapped(bool uncapped) { m_Uncapped = uncapped; }
        // The mode in use. A GPU that lacks the wanted one gets the next best. OpenGL reports what
        // was asked for, as it cannot tell whether the driver's own settings override it.
        virtual PresentMode GetPresentMode() const = 0;

    protected:
        bool m_Uncapped = false;
    };

}
