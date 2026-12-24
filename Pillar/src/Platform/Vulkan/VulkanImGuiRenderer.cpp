#include "VulkanCommandList.h"
#include "Platform/ImGuiBackend.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Window.h"
#include "imgui.h"
#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_vulkan.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>

namespace Pillar::VK {

    class ImGuiBackend final : public ImGuiRendererBackend
    {
    public:
        explicit ImGuiBackend(Window& window) : GPU(static_cast<Device&>(*Renderer::GetDevice()))
        {
            if (!ImGui_ImplGlfw_InitForVulkan(static_cast<GLFWwindow*>(window.GetNativeWindow()), true))
                throw std::runtime_error("Failed to initialize the ImGui platform backend");

            ImGui_ImplVulkan_InitInfo info{};
            info.ApiVersion = VK_API_VERSION_1_3;
            info.Instance = GPU.Instance;
            info.PhysicalDevice = GPU.Physical;
            info.Device = GPU.Handle;
            info.QueueFamily = GPU.Family;
            info.Queue = GPU.Queue;
            info.MinImageCount = GPU.Chain->MinImages;
            info.ImageCount = std::max(info.MinImageCount, static_cast<uint32_t>(GPU.Chain->Images.size()));
            info.DescriptorPoolSize = 2048;
            info.PipelineCache = GPU.Pipelines.Handle;
            info.UseDynamicRendering = true;
            auto& main = info.PipelineInfoMain.PipelineRenderingCreateInfo;
            main.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
            main.colorAttachmentCount = 1;
            main.pColorAttachmentFormats = &GPU.Chain->Format;
            main.depthAttachmentFormat = main.stencilAttachmentFormat =
                GPU.FormatOf(GPU.Chain->GetFormats().DepthStencil);
            if (!ImGui_ImplVulkan_Init(&info))
            {
                ImGui_ImplGlfw_Shutdown();
                throw std::runtime_error("Failed to initialize the ImGui Vulkan backend");
            }
            GPU.ImGuiActive = true;
        }

        ~ImGuiBackend() override
        {
            GPU.WaitIdle();
            GPU.AfterSubmit = {};
            GPU.ImGuiActive = false;
            GPU.GuiTextures.clear();
            ImGui_ImplVulkan_Shutdown();
            ImGui_ImplGlfw_Shutdown();
        }

        void NewFrame() override
        {
            ImGui_ImplVulkan_NewFrame();
            ImGui_ImplGlfw_NewFrame();
        }

        void RenderDrawData(CommandList& commands, ImDrawData* data) override
        {
            ImGui_ImplVulkan_RenderDrawData(data, static_cast<VulkanCommandList&>(commands).Handle);
        }

        void RenderPlatformWindows() override
        {
            ImGui::UpdatePlatformWindows();
            if (ImGui::GetPlatformIO().Viewports.Size > 1)
            {
                // Detached windows can sample targets written in the main submission.
                GPU.AfterSubmit = [] { ImGui::RenderPlatformWindowsDefault(); };
            }
        }

    private:
        Device& GPU;
    };

    std::unique_ptr<ImGuiRendererBackend> CreateImGui(Window& window)
    {
        return std::make_unique<ImGuiBackend>(window);
    }

    uintptr_t Device::ImGuiTexture(VkImageView view)
    {
        if (!ImGuiActive)
            return 0;
        auto& set = GuiTextures[view];
        if (!set)
            set = ImGui_ImplVulkan_AddTexture(view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        return reinterpret_cast<uintptr_t>(set);
    }

    void Device::RemoveImGuiTexture(VkImageView view)
    {
        auto it = GuiTextures.find(view);
        if (it != GuiTextures.end())
        {
            ImGui_ImplVulkan_RemoveTexture(it->second);
            GuiTextures.erase(it);
        }
    }

}
