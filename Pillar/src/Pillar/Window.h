#pragma once


#include <string>
#include <functional>
#include <memory>

#include "Pillar/Core.h"
#include "Pillar/Renderer/GraphicsDevice.h"
#include "Pillar/Events/Event.h"

namespace Pillar
{
	// Where a window is when it appears
	enum class WindowStart
	{
		InFront, // It gets the keyboard, as somebody expects who has just started the program.
		Behind,  // Below all other windows, for programs that start by themselves while somebody does something else
		Hidden   // Nobody sees it. Everything else works, such as drawing into framebuffers.
	};

	struct WindowProps
	{
		std::string Title;
		unsigned int Width;
		unsigned int Height;
		bool VSync;
		bool Fullscreen;
		bool Resizable;
		// OpenGL, unless the environment variable PILLAR_RENDERER is "vulkan" when the program starts.
		RendererAPI API = GraphicsDevice::GetLaunchAPI();
		// InFront, unless the environment variable PILLAR_WINDOW is "behind" or "hidden" when the program starts.
		WindowStart Start = GetLaunchStart();
		WindowProps(const std::string& title = "Pillar Engine",
			unsigned int width = 1280,
			unsigned int height = 720,
			bool vsync = true,
			bool fullscreen = false,
			bool resizable = true)
			: Title(title), Width(width), Height(height), VSync(vsync), Fullscreen(fullscreen), Resizable(resizable) {
		}

		PIL_API static WindowStart GetLaunchStart();
	};

	class PIL_API Window
	{
		public:
		using EventCallbackFn = std::function<void(Event&)>;
		virtual ~Window() {}
		virtual void PollEvents() = 0;
		virtual RendererAPI GetRendererAPI() const = 0;
		// Drawable pixels can differ from logical window coordinates. Empty while minimized.
		virtual Extent2D GetFramebufferSize() const = 0;
		virtual unsigned int GetWidth() const = 0;
		virtual unsigned int GetHeight() const = 0;
		virtual void SetTitle(const std::string& title) = 0;
		virtual void SetIcon(const std::string& iconPath) = 0;
		virtual void SetResizable(bool resizable) = 0;
		virtual void SetFullscreen(bool fullscreen) = 0;
		virtual bool IsFullscreen() const = 0;
		virtual float GetContentScaleX() const = 0;
		virtual float GetContentScaleY() const = 0;
		virtual void SetEventCallback(const EventCallbackFn& callback) = 0;
		// The swapchain applies this preference when acquiring the next window frame.
		virtual void SetVSync(bool enabled) = 0;
		virtual bool IsVSync() const = 0;
		virtual void* GetNativeWindow() const = 0;
		static std::unique_ptr<Window> Create(const WindowProps& props = WindowProps());
	};
}