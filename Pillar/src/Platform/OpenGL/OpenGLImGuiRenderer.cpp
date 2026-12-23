#include "Platform/OpenGL/OpenGLImGuiRenderer.h"
#include "Platform/OpenGL/OpenGLState.h"
#include "Pillar/Window.h"

#include "imgui.h"
#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_opengl3.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <stdexcept>

namespace Pillar {

    OpenGLImGuiRenderer::OpenGLImGuiRenderer(Window& window)
    {
        if (!ImGui_ImplGlfw_InitForOpenGL(static_cast<GLFWwindow*>(window.GetNativeWindow()), true))
            throw std::runtime_error("Failed to initialize the ImGui platform backend");
        if (!ImGui_ImplOpenGL3_Init("#version 410"))
        {
            ImGui_ImplGlfw_Shutdown();
            throw std::runtime_error("Failed to initialize the ImGui OpenGL backend");
        }
    }

    OpenGLImGuiRenderer::~OpenGLImGuiRenderer()
    {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
    }

    void OpenGLImGuiRenderer::NewFrame()
    {
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
    }

    void OpenGLImGuiRenderer::RenderDrawData(CommandList&, ImDrawData* drawData)
    {
        // The immediate backend already bound the target for this pass.
        ImGui_ImplOpenGL3_RenderDrawData(drawData);
        OpenGLState::Forget();
    }

    void OpenGLImGuiRenderer::RenderPlatformWindows()
    {
        auto* current = glfwGetCurrentContext();
        ImGui::UpdatePlatformWindows();
        ImGui::RenderPlatformWindowsDefault();
        glfwMakeContextCurrent(current);
    }

}
