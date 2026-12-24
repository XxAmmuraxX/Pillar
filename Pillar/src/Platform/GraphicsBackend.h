#pragma once

#include "Pillar/Renderer/GraphicsDevice.h"

namespace Pillar {

    class ImGuiRendererBackend;

    // Select all integration points from the same API before creating the window.
    // ConfigureWindow is optional for backends that use a native surface directly.
    struct GraphicsBackend
    {
        void (*ConfigureWindow)();
        std::unique_ptr<GraphicsDevice> (*CreateDevice)(Window&);
        std::unique_ptr<ImGuiRendererBackend> (*CreateImGui)(Window&);
    };

    const GraphicsBackend& GetGraphicsBackend(RendererAPI api);

}
