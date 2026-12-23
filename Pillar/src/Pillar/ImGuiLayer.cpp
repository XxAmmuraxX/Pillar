#include "ImGuiLayer.h"

#include "imgui.h"

#include "Pillar/Application.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Renderer.h"
#include <stdexcept>
#include "Platform/ImGuiBackend.h"

namespace Pillar {

    ImGuiLayer::ImGuiLayer()
        : Layer("ImGuiLayer")
    {
    }

    ImGuiLayer::~ImGuiLayer() = default;

    void ImGuiLayer::OnAttach()
    {
        PIL_CORE_INFO("ImGuiLayer::OnAttach");

        // Setup Dear ImGui context
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO(); (void)io;
        
        // Enable Keyboard Controls
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        
        // Enable Gamepad Controls
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        
        // Enable Docking
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        
        // Configure ImGui ini file for docking layout persistence
        io.IniFilename = "imgui.ini";

        // Setup Dear ImGui style
        ImGui::StyleColorsDark();

        // When viewports are enabled we tweak WindowRounding/WindowBg
        // so platform windows can look identical to regular ones.
        ImGuiStyle& style = ImGui::GetStyle();
        if (m_ViewportsEnabled)
        {
            io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
            style.WindowRounding = 0.0f;
            style.Colors[ImGuiCol_WindowBg].w = 1.0f;
        }

        Application& app = Application::Get();

        // Setup Platform/Renderer backends
        m_RendererBackend = ImGuiRendererBackend::Create(app.GetWindow());
        m_Commands = CommandList::Create();
        if (!m_RendererBackend || !m_Commands)
            throw std::runtime_error("Unable to initialize the ImGui renderer");
    }

    void ImGuiLayer::SetViewportsEnabled(bool enabled)
    {
        m_ViewportsEnabled = enabled;
        if (!ImGui::GetCurrentContext())
        {
            return;
        }

        ImGuiIO& io = ImGui::GetIO();
        if (enabled)
        {
            io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
            ImGuiStyle& style = ImGui::GetStyle();
            style.WindowRounding = 0.0f;
            style.Colors[ImGuiCol_WindowBg].w = 1.0f;
        }
        else
        {
            io.ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable;
        }
    }

    void ImGuiLayer::OnDetach()
    {
        PIL_CORE_INFO("ImGuiLayer::OnDetach");

        m_Commands.reset();
        m_RendererBackend.reset();
        ImGui::DestroyContext();
    }

    void ImGuiLayer::OnUpdate(float deltaTime)
    {
        m_Time += deltaTime;
    }

    void ImGuiLayer::OnImGuiRender()
    {
        // ImGuiLayer no longer creates its own dockspace
        // The application layer (EditorLayer, SceneDemoLayer, etc.) should handle dockspace setup
        // This allows different applications to have different layouts
    }

    void ImGuiLayer::Begin()
    {
        m_RendererBackend->NewFrame();
        ImGui::NewFrame();
    }

    void ImGuiLayer::End()
    {
        ImGuiIO& io = ImGui::GetIO();

        // Rendering
        ImGui::Render();
        m_Commands->Begin();
        RenderPassInfo pass;
        pass.Name = "ImGui";
        pass.DiscardDepth = true; // The frame's last pass.
        m_Commands->BeginRenderPass(pass);
        m_RendererBackend->RenderDrawData(*m_Commands, ImGui::GetDrawData());
        m_Commands->EndRenderPass();
        m_Commands->End();
        Renderer::Submit(*m_Commands);

        // Update and Render additional Platform Windows
        if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
            m_RendererBackend->RenderPlatformWindows();
    }

    void ImGuiLayer::OnEvent(Event& event)
    {
        if (m_BlockEvents)
        {
            ImGuiIO& io = ImGui::GetIO();
            event.Handled |= event.IsInCategory(EventCategoryMouse) && io.WantCaptureMouse;
            event.Handled |= event.IsInCategory(EventCategoryKeyboard) && io.WantCaptureKeyboard;
        }
    }

    ImGuiContext* ImGuiLayer::GetImGuiContext()
    {
        return ImGui::GetCurrentContext();
    }

}
