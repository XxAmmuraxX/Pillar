#include "WindowsWindow.h"
#include "WindowsInput.h"
#include "Platform/GraphicsBackend.h"
#include "Pillar/Events/ApplicationEvent.h"
#include "Pillar/Events/KeyEvent.h"
#include "Pillar/Events/MouseEvent.h"
#include "Pillar/Logger.h"
#include "stb_image.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <stdexcept>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
	#ifndef NOMINMAX
		#define NOMINMAX
	#endif
	#define GLFW_EXPOSE_NATIVE_WIN32
	#include <GLFW/glfw3native.h>
#endif

namespace Pillar
{
	WindowStart WindowProps::GetLaunchStart()
	{
		const char* start = std::getenv("PILLAR_WINDOW");
		if (start && std::strcmp(start, "behind") == 0)
			return WindowStart::Behind;
		return start && std::strcmp(start, "hidden") == 0 ? WindowStart::Hidden : WindowStart::InFront;
	}

	static bool s_GLFWInitialized = false;
	static unsigned int s_GLFWWindowCount = 0;

	static void ReleaseGLFW()
	{
		if (s_GLFWInitialized && s_GLFWWindowCount == 0)
		{
			glfwTerminate();
			s_GLFWInitialized = false;
		}
	}

	WindowsWindow::WindowsWindow(const WindowProps& props)
	{
		Init(props);
	}

	WindowsWindow::~WindowsWindow()
	{
		Shutdown();
	}

	void WindowsWindow::Init(const WindowProps& props)
	{
		const auto& backend = GetGraphicsBackend(props.API);
		m_Data.Properties = props;
		// GLFW creates a windowed window first; fullscreen is applied below.
		m_Data.Properties.Fullscreen = false;

		Logger::Init();
		PIL_CORE_INFO("Creating window {0} ({1}, {2})", props.Title, props.Width, props.Height);

		if (!s_GLFWInitialized)
		{
			glfwSetErrorCallback([](int error, const char* description)
				{
					PIL_CORE_ERROR("GLFW Error ({0}): {1}", error, description);
				});
			if (glfwInit() != GLFW_TRUE)
			{
				PIL_CORE_ERROR("Could not initialize GLFW");
				glfwTerminate();
				throw std::runtime_error("Could not initialize GLFW");
			}
			s_GLFWInitialized = true;
		}

		// Hints are process-global. A backend must explicitly opt in to a client context.
		glfwDefaultWindowHints();
		glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
		glfwWindowHint(GLFW_RESIZABLE, props.Resizable ? GLFW_TRUE : GLFW_FALSE);
		if (props.Start != WindowStart::InFront)
		{
			glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
			glfwWindowHint(GLFW_FOCUSED, GLFW_FALSE);
			glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
		}
		if (backend.ConfigureWindow)
			backend.ConfigureWindow();

		m_Window = glfwCreateWindow((int)m_Data.Properties.Width, (int)m_Data.Properties.Height, m_Data.Properties.Title.c_str(), nullptr, nullptr);
		if (!m_Window)
		{
			PIL_CORE_ERROR("Failed to create GLFW window");
			ReleaseGLFW();
			throw std::runtime_error("Failed to create GLFW window");
		}
		++s_GLFWWindowCount;
		if (props.Start == WindowStart::Behind)
		{
#ifdef _WIN32
			SetWindowPos(glfwGetWin32Window(m_Window), HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#endif
			glfwShowWindow(m_Window);
		}

		glfwSetWindowUserPointer(m_Window, &m_Data);
		m_Data.EventCallback = [](Event&) {};

		glfwGetWindowPos(m_Window, &m_Data.WindowPosX, &m_Data.WindowPosY);
		m_Data.WindowedWidth = static_cast<int>(m_Data.Properties.Width);
		m_Data.WindowedHeight = static_cast<int>(m_Data.Properties.Height);

		if (props.Fullscreen)
		{
			SetFullscreen(true);
		}

		// Setting up GLFW callbacks
		glfwSetWindowSizeCallback(m_Window, [](GLFWwindow* window, int width, int height)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				data.Properties.Width = width;
				data.Properties.Height = height;
			});

		glfwSetFramebufferSizeCallback(m_Window, [](GLFWwindow* window, int width, int height)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				WindowResizeEvent event(width, height);
				data.EventCallback(event);
			});

		glfwSetWindowCloseCallback(m_Window, [](GLFWwindow* window)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				WindowCloseEvent event;
				data.EventCallback(event);
			});

		glfwSetKeyCallback(m_Window, [](GLFWwindow* window, int key, int scancode, int action, int mods)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				switch (action)
				{
					case GLFW_PRESS:
					{
						KeyPressedEvent event(key, 0);
						data.EventCallback(event);
						break;
					}
					case GLFW_RELEASE:
					{
						KeyReleasedEvent event(key);
						data.EventCallback(event);
						break;
					}
					case GLFW_REPEAT:
					{
						KeyPressedEvent event(key, 1);
						data.EventCallback(event);
						break;
					}
				}
			});

		glfwSetCharCallback(m_Window, [](GLFWwindow*, unsigned int)
			{
				// Character callback can be used for text input if needed
				// For now, we'll just log it via the key events
			});

		glfwSetMouseButtonCallback(m_Window, [](GLFWwindow* window, int button, int action, int mods)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				switch (action)
				{
					case GLFW_PRESS:
					{
						MouseButtonPressedEvent event(button);
						data.EventCallback(event);
						break;
					}
					case GLFW_RELEASE:
					{
						MouseButtonReleasedEvent event(button);
						data.EventCallback(event);
						break;
					}
				}
			});

		glfwSetCursorPosCallback(m_Window, [](GLFWwindow* window, double xPos, double yPos)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				MouseMovedEvent event((float)xPos, (float)yPos);
				data.EventCallback(event);
			});

		glfwSetScrollCallback(m_Window, [](GLFWwindow* window, double xOffset, double yOffset)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				MouseScrolledEvent event((float)xOffset, (float)yOffset);
				WindowsInput::AccumulateScroll((float)xOffset, (float)yOffset);
				data.EventCallback(event);
			});

		glfwSetWindowFocusCallback(m_Window, [](GLFWwindow* window, int focused)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				if (focused)
				{
					WindowFocusEvent event;
					data.EventCallback(event);
				}
				else
				{
					WindowLostFocusEvent event;
					data.EventCallback(event);
				}
			});

		glfwSetWindowPosCallback(m_Window, [](GLFWwindow* window, int xPos, int yPos)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				WindowMovedEvent event;
				data.WindowPosX = xPos;
				data.WindowPosY = yPos;
				data.EventCallback(event);
			});

	}

	void WindowsWindow::Shutdown()
	{
		if (m_Window)
		{
			glfwDestroyWindow(m_Window);
			m_Window = nullptr;
			--s_GLFWWindowCount;
			ReleaseGLFW();
		}
	}

	Extent2D WindowsWindow::GetFramebufferSize() const
	{
		if (glfwGetWindowAttrib(m_Window, GLFW_ICONIFIED))
			return {};

		int width = 0, height = 0;
		glfwGetFramebufferSize(m_Window, &width, &height);
		return { static_cast<uint32_t>(width), static_cast<uint32_t>(height) };
	}

	void WindowsWindow::SetTitle(const std::string& title)
	{
		m_Data.Properties.Title = title;
		if (m_Window)
		{
			glfwSetWindowTitle(m_Window, m_Data.Properties.Title.c_str());
		}
	}

	void WindowsWindow::SetIcon(const std::string& iconPath)
	{
		if (!m_Window)
		{
			PIL_CORE_ERROR("Cannot set a window icon without a valid GLFW window");
			return;
		}

		int width = 0, height = 0, channels = 0;
		if (!stbi_info(iconPath.c_str(), &width, &height, nullptr) ||
			width <= 0 || height <= 0 ||
			static_cast<uint64_t>(width) * static_cast<uint64_t>(height) > 16u * 1024u * 1024u)
		{
			PIL_CORE_WARN("Window icon dimensions are invalid or exceed the 16-megapixel limit: {0}", iconPath);
			return;
		}

		stbi_set_flip_vertically_on_load_thread(0);
		stbi_uc* pixels = stbi_load(iconPath.c_str(), &width, &height, &channels, 4);
		if (!pixels)
		{
			PIL_CORE_WARN("Failed to load window icon: {0}", iconPath);
			return;
		}

		GLFWimage image;
		image.width = width;
		image.height = height;
		image.pixels = pixels;
		glfwSetWindowIcon(m_Window, 1, &image);
		stbi_image_free(pixels);
	}

	void WindowsWindow::SetResizable(bool resizable)
	{
		m_Data.Properties.Resizable = resizable;
		if (m_Window)
		{
			glfwSetWindowAttrib(m_Window, GLFW_RESIZABLE, resizable ? GLFW_TRUE : GLFW_FALSE);
		}
	}

	void WindowsWindow::SetFullscreen(bool fullscreen)
	{
		if (!m_Window)
		{
			PIL_CORE_ERROR("Cannot change fullscreen mode without a valid GLFW window");
			return;
		}

		if (fullscreen == m_Data.Properties.Fullscreen)
		{
			return;
		}

		if (fullscreen)
		{
			glfwGetWindowPos(m_Window, &m_Data.WindowPosX, &m_Data.WindowPosY);
			glfwGetWindowSize(m_Window, &m_Data.WindowedWidth, &m_Data.WindowedHeight);
			GLFWmonitor* monitor = glfwGetPrimaryMonitor();
			if (!monitor)
			{
				PIL_CORE_ERROR("Cannot enter fullscreen mode: no primary monitor is available");
				return;
			}
			const GLFWvidmode* mode = glfwGetVideoMode(monitor);
			if (!mode)
			{
				PIL_CORE_ERROR("Cannot enter fullscreen mode: primary monitor has no video mode");
				return;
			}
			glfwSetWindowMonitor(m_Window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
			m_Data.Properties.Width = mode->width;
			m_Data.Properties.Height = mode->height;
		}
		else
		{
			glfwSetWindowMonitor(m_Window, nullptr, m_Data.WindowPosX, m_Data.WindowPosY, m_Data.WindowedWidth, m_Data.WindowedHeight, 0);
			m_Data.Properties.Width = static_cast<unsigned int>(m_Data.WindowedWidth);
			m_Data.Properties.Height = static_cast<unsigned int>(m_Data.WindowedHeight);
		}

		m_Data.Properties.Fullscreen = fullscreen;
	}

	float WindowsWindow::GetContentScaleX() const
	{
		if (!m_Window)
		{
			return 1.0f;
		}

		float scaleX = 1.0f, scaleY = 1.0f;
		glfwGetWindowContentScale(m_Window, &scaleX, &scaleY);
		return scaleX;
	}

	float WindowsWindow::GetContentScaleY() const
	{
		if (!m_Window)
		{
			return 1.0f;
		}

		float scaleX = 1.0f, scaleY = 1.0f;
		glfwGetWindowContentScale(m_Window, &scaleX, &scaleY);
		return scaleY;
	}

	void WindowsWindow::SetVSync(bool enabled)
	{
		m_Data.Properties.VSync = enabled;
	}

	bool WindowsWindow::IsVSync() const
	{
		return m_Data.Properties.VSync;
	}

	void WindowsWindow::PollEvents()
	{
		glfwPollEvents();
	}
}
