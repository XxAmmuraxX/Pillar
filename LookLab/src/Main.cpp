// The look lab: places in the style of well-known games, for judging and adjusting the light. See README.md.
#include "Pillar.h"
#include "Pillar/EntryPoint.h"
#include "Pillar/Renderer/LiveShaders.h"

#include "Lab.h"

#include <imgui.h>

#include <cstdlib>
#include <filesystem>
#include <memory>

class LabRoom : public Pillar::Layer
{
public:
	LabRoom() : Layer("LabRoom") {}

	void OnAttach() override
	{
		ImGuiIO& io = ImGui::GetIO();
		io.IniFilename = nullptr;
		for (const char* file : { "C:/Windows/Fonts/segoeui.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf" })
			if (std::filesystem::exists(file) && io.Fonts->Fonts.empty())
				io.Fonts->AddFontFromFileTTF(file, 16.0f);
		io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard; // The arrow keys and Enter belong to the lab.
		ImGui::GetStyle().WindowRounding = 6.0f;
		ImGui::GetStyle().FrameRounding = 3.0f;
		m_Lab = std::make_unique<Lab>(std::filesystem::u8path(LOOKLAB_FOLDER));
	}
	void OnDetach() override { m_Lab.reset(); }

	void OnUpdate(float dt) override
	{
		m_Lab->Update(dt);
		if (m_Lab->WantsToClose())
			Pillar::Application::Get().Close();
		m_Lab->Draw();
		if (m_Pictures < 3 && ++m_Pictures == 3)
			LiveWork::ShowWindowAgain();
	}
	void OnImGuiRender() override { m_Lab->DrawPanel(); }

private:
	std::unique_ptr<Lab> m_Lab;
	int m_Pictures = 0;
};

class LookLab : public Pillar::Application
{
public:
	explicit LookLab(Pillar::RendererAPI api) : Application(MakeWindow(api)) { PushLayer(new LabRoom()); }

private:
	static Pillar::WindowProps MakeWindow(Pillar::RendererAPI api)
	{
		Pillar::WindowProps window("Look lab", 1600, 900);
		window.API = api;
		return window;
	}
};

Pillar::Application* Pillar::CreateApplication()
{
	if (!std::getenv("LAB_PICTURES") && !std::getenv("LAB_FILM"))
	{
		LiveWork::MakeRoomForBuild();
		Pillar::LiveShaders::WatchEngine(PIL_SHADER_HEADER);
	}
	// Vulkan can show everything that the lab has a switch for, OpenGL all but rays. PILLAR_RENDERER can choose, too.
	using Pillar::RendererAPI;
	if (!std::getenv("PILLAR_RENDERER") && Pillar::GraphicsDevice::IsBackendBuilt(RendererAPI::Vulkan))
	{
		try
		{
			return new LookLab(RendererAPI::Vulkan);
		}
		catch (const std::exception& problem)
		{
			PIL_WARN("Vulkan doesn't work here, so the lab uses OpenGL: {}", problem.what());
		}
	}
	return new LookLab(Pillar::GraphicsDevice::GetLaunchAPI());
}
