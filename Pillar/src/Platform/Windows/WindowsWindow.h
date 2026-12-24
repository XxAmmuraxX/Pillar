#pragma once
#include <string>
#include <memory>
#include "Pillar/Window.h"

struct GLFWwindow; // forward declaration to avoid including GLFW in header

namespace Pillar
{
	class PIL_API WindowsWindow : public Window
	{
	public:
		WindowsWindow(const WindowProps& props);
		virtual ~WindowsWindow();
		void PollEvents() override;
		RendererAPI GetRendererAPI() const override { return m_Data.Properties.API; }
		Extent2D GetFramebufferSize() const override;
		inline unsigned int GetWidth() const override { return m_Data.Properties.Width; }
		inline unsigned int GetHeight() const override { return m_Data.Properties.Height; }
		void SetTitle(const std::string& title) override;
		void SetIcon(const std::string& iconPath) override;
		void SetResizable(bool resizable) override;
		void SetFullscreen(bool fullscreen) override;
		bool IsFullscreen() const override { return m_Data.Properties.Fullscreen; }
		float GetContentScaleX() const override;
		float GetContentScaleY() const override;
		void SetEventCallback(const EventCallbackFn& callback) override { m_Data.EventCallback = callback; }
		void SetVSync(bool enabled) override;
		bool IsVSync() const override;
		inline virtual void* GetNativeWindow() const override { return m_Window; }
	private:
		virtual void Init(const WindowProps& props);
		virtual void Shutdown();
		
		GLFWwindow* m_Window = nullptr;
		
		struct WindowData
		{
			WindowProps Properties;
			int WindowPosX = 0, WindowPosY = 0;
			int WindowedWidth = 0, WindowedHeight = 0;
			EventCallbackFn EventCallback;
		};
		WindowData m_Data;
	};
}