#include "Platform/ImGuiBackend.h"
#include "Platform/GraphicsBackend.h"
#include "Pillar/Window.h"

namespace Pillar {

    std::unique_ptr<ImGuiRendererBackend> ImGuiRendererBackend::Create(Window& window)
    {
        auto create = GetGraphicsBackend(window.GetRendererAPI()).CreateImGui;
        return create ? create(window) : nullptr;
    }

}
