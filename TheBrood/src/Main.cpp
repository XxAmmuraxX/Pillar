// The Brood: something enormous lives in this street, and it has children.
#include "Pillar.h"
#include "Pillar/EntryPoint.h"
#include "Platform/Environment.h"

#include "ChapterBirth.h"
#include "ChapterChild.h"
#include "ChapterGame.h"
#include "ChapterHunt.h"
#include "ChapterLook.h"
#include "ChapterWalk.h"
#include "ChildBody.h"

#include <imgui.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <memory>
#include <string>

// Shows her and one of her children from all sides, for looking at the models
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
		m_Child.Load(*m_Scene, s_ChildPlace, glm::radians(90.0f));
		m_Effects.Init();
		m_Effects.Backdrop->SetEnabled(true);
		Look(0);
		PIL_INFO("C mother or child, 0 to 9 other views, L ink lines, P and G print, H street, right mouse button + W A S D Q E fly, M mouth, B eyes");
	}

	void OnUpdate(float dt) override
	{
		using namespace Pillar;
		if (Keys::JustPressed(PIL_KEY_ESCAPE))
			Application::Get().Close();
		for (int i = 0; i < 9; ++i)
			if (Keys::JustPressed(PIL_KEY_1 + i))
				Look(i);
		if (Keys::JustPressed(PIL_KEY_0))
			Look(9);
		if (Keys::JustPressed(PIL_KEY_C))
		{
			m_LooksAtChild = !m_LooksAtChild;
			Look(0);
		}
		if (Keys::JustPressed(PIL_KEY_L))
			m_Effects.InkLines->SetEnabled(!m_Effects.InkLines->IsEnabled());
		if (Keys::JustPressed(PIL_KEY_G))
			m_Effects.SwitchPrint(*m_Effects.Gradient);
		if (Keys::JustPressed(PIL_KEY_P))
		{
			m_Effects.SwitchPrint(*m_Effects.Stipple);
			if (m_HasStreet)
				m_Street.SetSundownLight(m_Effects.Stipple->IsEnabled());
		}
		if (Keys::JustPressed(PIL_KEY_H))
			m_Street.ShowStreet(m_ShowStreet = !m_ShowStreet);
		for (BroodBody* body : { static_cast<BroodBody*>(&m_Mother), static_cast<BroodBody*>(&m_Child) })
		{
			body->MouthOpen += (float(Keys::Down(PIL_KEY_M)) - body->MouthOpen) * std::min(dt * 3.0f, 1.0f);
			body->EyesOpen += (float(!Keys::Down(PIL_KEY_B)) - body->EyesOpen) * std::min(dt * 5.0f, 1.0f);
		}
		m_Camera.OnUpdate(dt);
		m_Mother.Update(std::min(dt, 0.1f));
		m_Child.Update(std::min(dt, 0.1f));
		m_Scene->OnUpdate(std::min(dt, 0.1f));
		const SceneView view = m_Camera.GetView();
		m_Effects.Backdrop->SetView(view, m_ShowStreet);
		m_Effects.Render(*m_Scene, view, glm::vec4(0.0f));
	}

	void OnDetach() override
	{
		m_Camera.SetLooking(false);
		m_Mother = {};
		m_Child = {};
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
		static const Place childPlaces[] = {
			{ { -1.8f, 1.5f, -5.2f }, { 0.0f, 1.35f, 0.0f } }, { { -5.2f, 1.6f, 0.0f }, { 0.0f, 1.35f, 0.0f } }, { { 5.2f, 1.6f, -0.6f }, { 0.0f, 1.35f, 0.0f } },
			{ { 2.4f, 1.9f, 4.8f }, { 0.0f, 1.35f, 0.0f } }, { { 0.0f, 0.7f, -4.4f }, { 0.0f, 1.45f, 0.0f } }, { { -1.6f, 2.2f, -2.6f }, { 0.0f, 1.9f, -0.5f } },
			{ { -2.2f, 0.6f, -1.8f }, { -0.6f, 0.35f, -0.4f } }, { { 1.2f, 1.2f, -2.6f }, { 0.0f, 1.05f, -0.3f } }, { { -8.0f, 1.7f, -11.0f }, { 1.0f, 4.0f, 0.0f } },
			{ { -0.25f, 1.95f, -1.75f }, { 0.0f, 1.85f, -0.8f } },
		};
		const Place& place = m_LooksAtChild ? childPlaces[number] : places[number];
		const auto turned = [&](const glm::vec3& p) { return (m_LooksAtChild ? s_ChildPlace : glm::vec3(0.0f)) + glm::vec3(p.z, p.y, -p.x); };
		m_Camera.Eye = turned(place.Eye);
		const glm::vec3 way = glm::normalize(turned(place.At) - m_Camera.Eye);
		m_Camera.Yaw = std::atan2(way.x, -way.z);
		m_Camera.Pitch = std::asin(way.y);
	}

	std::unique_ptr<Pillar::Scene> m_Scene;
	MatriarchStreet m_Street;
	MotherBody m_Mother;
	ChildBody m_Child;
	ScreenEffects m_Effects;
	DemoCamera m_Camera;
	bool m_HasStreet = false, m_ShowStreet = true, m_LooksAtChild = false;
	static constexpr glm::vec3 s_ChildPlace{ -1.0f, 0.0f, 11.0f }; // Next to her huge hand
};

// Plays one chapter.
class ChapterRoom : public Pillar::Layer
{
public:
	explicit ChapterRoom(int number) : Layer("ChapterRoom"), m_Number(number) {}

	void OnAttach() override
	{
		for (const char* file : { "C:/Windows/Fonts/pala.ttf", "C:/Windows/Fonts/georgia.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf" })
			if (std::filesystem::exists(file) && !Chapter::Letters)
				Chapter::Letters = ImGui::GetIO().Fonts->AddFontFromFileTTF(file, 34.0f);
		if (const char* keys = std::getenv("BROOD_KEYS"))
			Keys::Read(keys);
		if (const char* file = std::getenv("BROOD_FILM"))
		{
			const char* from = std::getenv("BROOD_FILM_FROM");
			const char* length = std::getenv("BROOD_FILM_FOR");
			const char* height = std::getenv("BROOD_FILM_HEIGHT");
			m_Film.Start(file, height ? std::atoi(height) : 1080);
			m_FilmFrom = from ? std::strtof(from, nullptr) : 0.0f;
			m_FilmFor = length ? std::strtof(length, nullptr) : 10.0f;
			if (const char* eye = std::getenv("BROOD_FILM_EYE")) // "x y z x y z": from the first place towards the second
			{
				glm::vec3 place{ 0.0f }, target{ 0.0f };
				std::istringstream(eye) >> place.x >> place.y >> place.z >> target.x >> target.y >> target.z;
				const glm::vec3 way = glm::normalize(target - place);
				m_FilmCamera.Eye = place;
				m_FilmCamera.Yaw = std::atan2(way.x, -way.z);
				m_FilmCamera.Pitch = std::asin(way.y);
				m_FilmFromHere = true;
			}
			m_ShowsText = false;
			Pillar::Application::Get().GetWindow().SetVSync(false);
		}
		Play(m_Number);
	}
	void OnDetach() override
	{
		m_Chapter->World.Level->Sounds.StopTrack();
		m_Film.Stop();
		m_Chapter->World.Camera.SetLooking(false);
		m_Chapter.reset();
	}

	void OnUpdate(float dt) override
	{
		using namespace Pillar;
		if (m_Film.IsRunning())
			dt = m_Film.GetStep();
		m_Time += dt;
		Keys::Update(dt);
		if (Keys::JustPressed(PIL_KEY_ESCAPE))
			Application::Get().Close();
		ScreenEffects& effects = m_Chapter->World.Level->Effects;
		const bool canSwitch = !m_Chapter->NeedsLetters();
		if (canSwitch && Keys::JustPressed(PIL_KEY_L))
			effects.InkLines->SetEnabled(!effects.InkLines->IsEnabled());
		if (canSwitch && Keys::JustPressed(PIL_KEY_G))
			effects.SwitchPrint(*effects.Gradient);
		if (canSwitch && Keys::JustPressed(PIL_KEY_P))
			ShowAsDrawing(!effects.Stipple->IsEnabled());
		m_Chapter->OnUpdate(std::min(dt, 0.1f));
		m_Chapter->Finish(std::min(dt, 0.1f));
		if (!m_Film.IsRunning())
		{
			m_Chapter->World.Level->Render(m_Chapter->Look());
			return;
		}
		if (m_Time < m_FilmFrom) // Time only has to pass.
			return;
		if (!m_FilmHasSound)
			m_FilmHasSound = m_Chapter->World.Level->Sounds.StartTrack(m_Film.GetSoundFile());
		effects.Output = m_Film.GetPicture();
		m_Chapter->World.Level->Render(m_FilmFromHere ? m_FilmCamera.GetView() : m_Chapter->Look());
		m_Film.Add();
		if (m_Film.GetTime() >= m_FilmFor)
			Application::Get().Close();
	}

	void OnImGuiRender() override
	{
		m_Chapter->DrawOver();
		if (Keys::JustPressed(PIL_KEY_F1))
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
	void Play(int number)
	{
		m_Chapter.reset(); // The last one has to be gone first.
		m_Number = number;
		switch (number)
		{
		case 2: m_Chapter = std::make_unique<ChapterLook>(); break;
		case 3: m_Chapter = std::make_unique<ChapterHunt>(); break;
		case 4: m_Chapter = std::make_unique<ChapterChild>(); break;
		case 5: m_Chapter = std::make_unique<ChapterGame>(); break;
		case 6: m_Chapter = std::make_unique<ChapterBirth>(); break;
		default: m_Chapter = std::make_unique<ChapterWalk>(); break;
		}
		ShowAsDrawing(true);
	}

	void ShowAsDrawing(bool on)
	{
		m_Chapter->World.Level->ShowAsDrawing(on, m_Chapter->GetSunlight());
	}

	std::unique_ptr<Chapter> m_Chapter;
	int m_Number;
	bool m_ShowsText = true;
	Film m_Film;
	DemoCamera m_FilmCamera; // Instead of the chapter's
	bool m_FilmFromHere = false, m_FilmHasSound = false;
	float m_Time = 0.0f, m_FilmFrom = 0.0f, m_FilmFor = 0.0f;
};

class TheBrood : public Pillar::Application
{
public:
	TheBrood() : Application(Pillar::WindowProps("The Brood", 1600, 900))
	{
		const char* room = std::getenv("BROOD_ROOM"); // "model", or the number of a chapter
		if (room && std::string(room) == "model")
			PushLayer(new ModelRoom());
		else
			PushLayer(new ChapterRoom(room ? std::max(std::atoi(room), 1) : 1));
	}
};

Pillar::Application* Pillar::CreateApplication()
{
	return new TheBrood();
}
