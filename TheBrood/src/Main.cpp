// The Brood: something enormous lives in this street, and it has children.
#include "Pillar.h"
#include "Pillar/EntryPoint.h"
#include "Platform/Environment.h"

#include "ChapterWalk.h"

#include <imgui.h>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <string>

// Shows her from all sides, for looking at the model
class ModelRoom : public Pillar::Layer
{
public:
	ModelRoom() : Layer("ModelRoom") {}

	void OnAttach() override
	{
		using namespace Pillar;
		m_Scene = std::make_unique<Scene>("Model");
		m_HasStreet = m_Street.Load(*m_Scene, false);
		// Across the road and looking to the left, like in the drawing
		m_Mother.Load(*m_Scene, glm::vec3(0.0f), glm::radians(90.0f));
		m_Effects.Init();
		m_Effects.Backdrop->SetEnabled(true);
		Look(0);
		PIL_INFO("0 to 9 other views, G print, H street, right mouse button + W A S D Q E fly, M mouth, B eyes");
	}

	void OnUpdate(float dt) override
	{
		using namespace Pillar;
		if (Input::IsKeyJustPressed(PIL_KEY_ESCAPE))
			Application::Get().Close();
		for (int i = 0; i < 9; ++i)
			if (Input::IsKeyJustPressed(PIL_KEY_1 + i))
				Look(i);
		if (Input::IsKeyJustPressed(PIL_KEY_0))
			Look(9);
		if (Input::IsKeyJustPressed(PIL_KEY_G))
			m_Effects.Gradient->SetEnabled(!m_Effects.Gradient->IsEnabled());
		if (Input::IsKeyJustPressed(PIL_KEY_H))
			m_Street.ShowStreet(m_ShowStreet = !m_ShowStreet);
		m_Mother.MouthOpen += (float(Input::IsKeyDown(PIL_KEY_M)) - m_Mother.MouthOpen) * std::min(dt * 3.0f, 1.0f);
		m_Mother.EyesOpen += (float(!Input::IsKeyDown(PIL_KEY_B)) - m_Mother.EyesOpen) * std::min(dt * 5.0f, 1.0f);
		m_Camera.OnUpdate(dt);
		m_Mother.Update(std::min(dt, 0.1f));
		m_Scene->OnUpdate(std::min(dt, 0.1f));
		const SceneView view = m_Camera.GetView();
		m_Effects.Backdrop->SetView(view, m_ShowStreet);
		m_Effects.Render(*m_Scene, view, glm::vec4(0.0f));
	}

	void OnDetach() override
	{
		m_Camera.SetLooking(false);
		m_Mother = {};
		m_Street = {};
		m_Scene.reset();
	}

private:
	void Look(int number)
	{
		struct Place { glm::vec3 Eye, At; };
		// As if she looked along -Z
		static const Place places[] = {
			{ { -34.0f, 3.6f, 0.0f }, { 0.0f, 8.6f, 0.0f } }, { { -2.2f, 10.8f, -19.0f }, { 0.0f, 11.2f, -9.8f } }, { { -17.0f, 10.5f, 2.0f }, { 0.0f, 11.6f, 3.4f } },
			{ { 34.0f, 12.0f, -14.0f }, { 0.0f, 8.8f, 1.0f } }, { { -10.5f, 2.6f, -12.0f }, { -4.9f, 1.4f, -7.2f } }, { { -13.0f, 3.2f, 3.0f }, { -4.4f, 2.4f, 7.8f } },
			{ { 17.0f, 16.0f, -3.0f }, { 0.0f, 12.8f, 2.4f } }, { { -22.0f, 8.0f, -26.0f }, { 0.0f, 9.0f, 0.0f } }, { { -9.5f, 11.8f, -13.5f }, { 0.0f, 12.0f, -8.0f } },
			{ { -1.2f, 10.9f, -14.6f }, { 0.0f, 10.8f, -10.8f } },
		};
		const Place& place = places[number];
		const auto turned = [](const glm::vec3& p) { return glm::vec3(p.z, p.y, -p.x); };
		m_Camera.Eye = turned(place.Eye);
		const glm::vec3 way = glm::normalize(turned(place.At) - m_Camera.Eye);
		m_Camera.Yaw = std::atan2(way.x, -way.z);
		m_Camera.Pitch = std::asin(way.y);
	}

	std::unique_ptr<Pillar::Scene> m_Scene;
	MatriarchStreet m_Street;
	MotherBody m_Mother;
	ScreenEffects m_Effects;
	DemoCamera m_Camera;
	bool m_HasStreet = false, m_ShowStreet = true;
};

// Plays one chapter.
class ChapterRoom : public Pillar::Layer
{
public:
	explicit ChapterRoom(int number) : Layer("ChapterRoom"), m_Number(number) {}

	void OnAttach() override { m_Chapter = std::make_unique<ChapterWalk>(); }
	void OnDetach() override
	{
		m_Chapter->World.Camera.SetLooking(false);
		m_Chapter.reset();
	}

	void OnUpdate(float dt) override
	{
		using namespace Pillar;
		if (Input::IsKeyJustPressed(PIL_KEY_ESCAPE))
			Application::Get().Close();
		if (Input::IsKeyJustPressed(PIL_KEY_G))
			m_Chapter->World.Level->Effects.Gradient->SetEnabled(!m_Chapter->World.Level->Effects.Gradient->IsEnabled());
		m_Chapter->OnUpdate(std::min(dt, 0.1f));
		m_Chapter->World.Level->Render(m_Chapter->GetView());
	}

	void OnImGuiRender() override
	{
		if (Pillar::Input::IsKeyJustPressed(PIL_KEY_F1))
			m_ShowsText = !m_ShowsText;
		if (!m_ShowsText)
			return;
		ImGui::SetNextWindowPos({ 16.0f, 16.0f }, ImGuiCond_FirstUseEver);
		ImGui::Begin("The Brood", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
		m_Chapter->OnGui();
		ImGui::TextDisabled("%s", m_Chapter->GetHint());
		ImGui::End();
	}

private:
	std::unique_ptr<Chapter> m_Chapter;
	int m_Number;
	bool m_ShowsText = true;
};

class TheBrood : public Pillar::Application
{
public:
	TheBrood()
	{
		const char* room = std::getenv("BROOD_ROOM");
		if (room && std::string(room) == "model")
			PushLayer(new ModelRoom());
		else
			PushLayer(new ChapterRoom(1));
	}
};

Pillar::Application* Pillar::CreateApplication()
{
	return new TheBrood();
}
