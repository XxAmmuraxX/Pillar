#pragma once
#include <memory>

struct ImDrawData;

namespace Pillar {

    class CommandList;
    class Window;

    // Owns the matching platform and renderer bindings for the selected window.
    class ImGuiRendererBackend
    {
    public:
        virtual ~ImGuiRendererBackend() = default;
        virtual void NewFrame() = 0;
        virtual void RenderDrawData(CommandList& commands, ImDrawData* drawData) = 0;
        virtual void RenderPlatformWindows() = 0;

        static std::unique_ptr<ImGuiRendererBackend> Create(Window& window);
    };

}
