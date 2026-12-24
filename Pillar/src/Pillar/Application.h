#pragma once
#include "Core.h"
#include "Window.h"
#include "Pillar/Events/ApplicationEvent.h"
#include "Pillar/LayerStack.h"
#include "Pillar/ImGuiLayer.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Pillar
{

	class PIL_API Application
	{
	public:
		Application();
		explicit Application(const WindowProps& props);
		virtual ~Application();

		void Run();
		void OnEvent(Event& e);
		void Close();

		// Layers API
		void PushLayer(Layer* layer);
		void PushOverlay(Layer* overlay);

		inline Window& GetWindow() { return *m_Window; }
		inline const LayerStack& GetLayerStack() const { return m_LayerStack; }
		inline ImGuiLayer* GetImGuiLayer() { return m_ImGuiLayer; }

		static Application& Get();
		// What the program was started with, without the program itself. In UTF-8.
		static const std::vector<std::string>& GetArguments() { return s_Arguments; }
		static void SetArguments(std::vector<std::string> arguments) { s_Arguments = std::move(arguments); }
		static Application* GetInstancePtr();

	private:
		bool OnWindowClose(WindowCloseEvent& e);
		std::unique_ptr<Window> m_Window;
		ImGuiLayer* m_ImGuiLayer = nullptr;
		bool m_Running = true;
		LayerStack m_LayerStack;

		static Application* s_Instance;
		static std::vector<std::string> s_Arguments;
	};

	Application* CreateApplication();
}
