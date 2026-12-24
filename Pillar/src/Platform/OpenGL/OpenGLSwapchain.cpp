#include "Platform/OpenGL/OpenGLSwapchain.h"
#include "Pillar/Window.h"
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <stdexcept>

namespace Pillar {

    void OpenGLSwapchain::ConfigureWindow()
    {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_RED_BITS, 8);
        glfwWindowHint(GLFW_GREEN_BITS, 8);
        glfwWindowHint(GLFW_BLUE_BITS, 8);
        glfwWindowHint(GLFW_ALPHA_BITS, 8);
        glfwWindowHint(GLFW_DEPTH_BITS, 24);
        glfwWindowHint(GLFW_STENCIL_BITS, 8);
    }

    OpenGLSwapchain::OpenGLSwapchain(Window& window)
        : m_Window(window), m_Handle(static_cast<GLFWwindow*>(window.GetNativeWindow()))
    {
        if (!m_Handle || !MakeCurrent())
            throw std::runtime_error("Could not activate the OpenGL window context");

        const int version = gladLoadGL(glfwGetProcAddress);
        if (version < GLAD_MAKE_VERSION(4, 5))
        {
            glfwMakeContextCurrent(nullptr);
            throw std::runtime_error("Failed to load OpenGL 4.5 or newer");
        }
    }

    OpenGLSwapchain::~OpenGLSwapchain()
    {
        if (glfwGetCurrentContext() == m_Handle)
            glfwMakeContextCurrent(nullptr);
    }

    bool OpenGLSwapchain::MakeCurrent()
    {
        if (glfwGetCurrentContext() != m_Handle)
            glfwMakeContextCurrent(m_Handle);
        return glfwGetCurrentContext() == m_Handle;
    }

    FrameResult OpenGLSwapchain::Acquire()
    {
        m_Extent = m_Window.GetFramebufferSize();
        if (m_Extent.IsEmpty())
            return FrameResult::Skipped;

        const int interval = m_Window.IsVSync() && !m_Uncapped ? 1 : 0;
        if (interval != m_SwapInterval)
        {
            glfwSwapInterval(interval);
            m_SwapInterval = interval;
        }
        return FrameResult::Success;
    }

    FrameResult OpenGLSwapchain::Present()
    {
        if (glfwGetCurrentContext() != m_Handle)
            return FrameResult::Error;

        const auto size = m_Window.GetFramebufferSize();
        if (size.Width != m_Extent.Width || size.Height != m_Extent.Height)
            return FrameResult::Skipped;

        glfwSwapBuffers(m_Handle);
        return FrameResult::Success;
    }

}
