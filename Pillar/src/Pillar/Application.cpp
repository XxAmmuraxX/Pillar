#include "Application.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Logger.h"
#include "Pillar/Utils/AssetManager.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Audio/AudioEngine.h"
#include "Platform/Environment.h"
#include <stdexcept>
#include <chrono>
#include <thread>
#include "Pillar/Input.h"
#include "Pillar/Time.h"

namespace Pillar
{

	Application* Application::s_Instance = nullptr;
	std::vector<std::string> Application::s_Arguments;

	// Only default-constructed applications use the launch override.
	static WindowProps LaunchWindowProps()
	{
		WindowProps props;
		if (ReadEnvironmentVariable("PILLAR_RENDERER") == "vulkan")
			props.API = RendererAPI::Vulkan;
		return props;
	}

	Application::Application() : Application(LaunchWindowProps()) {}

	Application::Application(const WindowProps& props)
	{
		PIL_CORE_ASSERT(!s_Instance, "Application already exists!");
		m_Window = Window::Create(props);
		m_Window->SetEventCallback(BIND_EVENT_FN(OnEvent));
		if (!Renderer::Init(*m_Window))
			throw std::runtime_error("Application requires a graphics-capable window");

		s_Instance = this;
		try
		{
			Input::ResetWindowState();
			const auto assets = std::filesystem::u8path(AssetManager::GetAssetsDirectory());
			if (std::error_code error; std::filesystem::is_directory(assets, error))
				AssetRegistry::Get().Open(assets);
			AudioEngine::Init();
			m_ImGuiLayer = new ImGuiLayer();
			PushOverlay(m_ImGuiLayer);
		}
		catch (...)
		{
			m_LayerStack.Clear();
			AssetRegistry::Get().Close();
			AudioEngine::Shutdown();
			Renderer::Shutdown();
			s_Instance = nullptr;
			throw;
		}
	}

	Application::~Application()
	{
		// Layers and UI own resources that may still be referenced by submitted frames.
		if (auto* device = Renderer::GetDevice())
			device->WaitIdle();
		m_LayerStack.Clear();
		m_ImGuiLayer = nullptr;

		AssetRegistry::Get().Close();
		Renderer::Shutdown();
		AudioEngine::Shutdown();
		s_Instance = nullptr;
	}

	Application& Application::Get()
	{
		return *s_Instance;
	}

	Application* Application::GetInstancePtr()
	{
		return s_Instance;
	}

	void Application::OnEvent(Event& e)
	{
		EventDispatcher dispatcher(e);
		dispatcher.Dispatch<WindowCloseEvent>(BIND_EVENT_FN(OnWindowClose));

		// Propagate to layers in reverse order (top-most first)
		for (auto it = m_LayerStack.rbegin(); it != m_LayerStack.rend(); ++it)
		{
			(*it)->OnEvent(e);
			if (e.Handled)
				break;
		}
	}

	bool Application::OnWindowClose(WindowCloseEvent& e)
	{
		Close();
		return true;
	}

	void Application::Close()
	{
		m_Running = false;
	}

	void Application::PushLayer(Layer* layer)
	{
		m_LayerStack.PushLayer(layer);
	}
	
	void Application::PushOverlay(Layer* overlay)
	{
		m_LayerStack.PushOverlay(overlay);
	}

	void Application::Run()
	{

		PIL_CORE_INFO("Application is running...");
		auto lastTime = std::chrono::steady_clock::now();
		while (m_Running)
		{
			// Delta time
			auto now = std::chrono::steady_clock::now();
			std::chrono::duration<float> dt = now - lastTime;
			lastTime = now;
			float unscaledDeltaTime = dt.count();
			Time::Tick(unscaledDeltaTime);
			float deltaTime = Time::GetDeltaTime();

			m_Window->PollEvents();
			Input::OnUpdate();

			if (!m_Running)
				break;

			RenderPassInfo mainPass;
			mainPass.ClearColor = true;
			mainPass.ClearColorValue = { 0.1f, 0.1f, 0.1f, 1.0f };
			mainPass.ClearDepth = true;
			mainPass.ClearStencil = true;
			mainPass.Name = "Clear window";
			const auto result = Renderer::BeginFrame(mainPass);
			if (result == FrameResult::Skipped)
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(16));
				lastTime = std::chrono::steady_clock::now();
				continue;
			}
			if (result == FrameResult::Error)
			{
				PIL_CORE_ERROR("Application stopped because the renderer could not begin a frame");
				m_Running = false;
				break;
			}

			AssetRegistry::Get().FinishPreloads();

			for (Layer* layer : m_LayerStack)
			{
				layer->OnUpdate(deltaTime);
			}

			// Render ImGui
			m_ImGuiLayer->Begin();
			for (Layer* layer : m_LayerStack)
			{
				layer->OnImGuiRender();
			}
			m_ImGuiLayer->End();

			if (Renderer::EndFrame() == FrameResult::Error)
			{
				PIL_CORE_ERROR("Application stopped because the renderer could not end a frame");
				m_Running = false;
				break;
			}
		}
	}
}

