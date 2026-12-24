#include "Platform/GraphicsBackend.h"
#include "Platform/Environment.h"
#include "Platform/OpenGL/OpenGLGraphicsDevice.h"
#include "Platform/OpenGL/OpenGLImGuiRenderer.h"
#include "Pillar/Window.h"
#ifdef PIL_VULKAN
#include "Platform/Vulkan/VulkanDevice.h"
#endif
#include <stdexcept>

namespace Pillar {

    const GraphicsBackend& GetGraphicsBackend(RendererAPI api)
    {
        static const GraphicsBackend none{};
        static const GraphicsBackend openGL{
            OpenGLSwapchain::ConfigureWindow,
            [](Window& window) -> std::unique_ptr<GraphicsDevice> { return std::make_unique<OpenGLGraphicsDevice>(window); },
            [](Window& window) -> std::unique_ptr<ImGuiRendererBackend> { return std::make_unique<OpenGLImGuiRenderer>(window); }
        };

#ifdef PIL_VULKAN
        static const GraphicsBackend vulkan{
            nullptr, // GLFW_NO_API
            [](Window& window) -> std::unique_ptr<GraphicsDevice> { return std::make_unique<VK::Device>(window); },
            VK::CreateImGui
        };
#endif
        switch (api)
        {
            case RendererAPI::None: return none;
            case RendererAPI::OpenGL: return openGL;
            case RendererAPI::Vulkan:
#ifdef PIL_VULKAN
                return vulkan;
#else
                throw std::runtime_error("Vulkan support requires PILLAR_ENABLE_VULKAN=ON");
#endif
        }
        throw std::invalid_argument("Unknown graphics API");
    }

    RendererAPI GraphicsDevice::GetLaunchAPI()
    {
        return ReadEnvironmentVariable("PILLAR_RENDERER") == "vulkan" ? RendererAPI::Vulkan : DefaultAPI;
    }

    bool GraphicsDevice::IsBackendBuilt(RendererAPI api)
    {
#ifdef PIL_VULKAN
        if (api == RendererAPI::Vulkan)
            return true;
#endif
        return api == RendererAPI::OpenGL;
    }

    bool GraphicsDevice::PrefersIntegratedGpu()
    {
        return ReadEnvironmentVariable("PILLAR_GPU") == "integrated";
    }

    std::unique_ptr<GraphicsDevice> GraphicsDevice::Create(Window& window)
    {
        auto create = GetGraphicsBackend(window.GetRendererAPI()).CreateDevice;
        return create ? create(window) : nullptr;
    }

}
