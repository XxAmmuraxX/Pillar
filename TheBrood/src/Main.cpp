// The Brood: something enormous lives in this street, and it has children.
#include "Pillar.h"
#include "Pillar/EntryPoint.h"
#include "Platform/Environment.h"

#include "ChapterBirth.h"
#include "ChapterChild.h"
#include "ChapterHunt.h"
#include "ChapterLook.h"
#include "ChapterMenu.h"
#include "ChapterModels.h"
#include "ChapterStreet.h"
#include "ChapterMoves.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <memory>
#include <string>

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
		{
			if (m_Number == Menu || m_Film.IsRunning())
				Application::Get().Close();
			else
				Play(Menu);
		}
		ScreenEffects& effects = m_Chapter->World.Level->Effects;
		const bool canSwitch = !m_Chapter->NeedsLetters();
		if (canSwitch && Keys::JustPressed(PIL_KEY_L))
			effects.InkLines->SetEnabled(!effects.InkLines->IsEnabled());
		if (canSwitch && Keys::JustPressed(PIL_KEY_G))
			effects.SwitchPrint(*effects.Gradient);
		if (canSwitch && Keys::JustPressed(PIL_KEY_P))
			ShowAsDrawing(!effects.Stipple->IsEnabled());
		if (m_Number != Menu && Keys::JustPressed(PIL_KEY_X))
			m_HasXRay = !m_HasXRay;
		if (m_HasXRay && Keys::JustPressed(PIL_KEY_V))
			m_HasSkin = !m_HasSkin;
		if (Keys::JustPressed(PIL_KEY_Z))
			m_Pace = m_Pace < 0.99f ? 1.0f : 0.2f;
		dt *= m_Pace;
		m_Chapter->OnUpdate(std::min(dt, 0.1f));
		m_Chapter->Finish(std::min(dt, 0.1f));
		if (m_HasXRay)
		{
			m_XRay.AddCreatures(*m_Chapter->World.Level, dt);
			m_Chapter->AddToXRay(m_XRay);
		}
		if (const bool hasSkin = m_HasSkin || !m_HasXRay; !hasSkin || !m_HadSkin)
		{
			XRay::ShowSkins(*m_Chapter->World.Level, hasSkin);
			m_HadSkin = hasSkin;
		}
		if (std::getenv("BROOD_TELL") && std::floor(m_Time) > std::floor(m_Time - dt / m_Pace))
			PIL_INFO("{:.0f} s: {}", std::floor(m_Time), m_Chapter->Tell());
		if (const int next = m_Chapter->GetNext(); next == Chapter::Leaves)
			Application::Get().Close();
		else if (next >= 0)
			Play(next);
		if (!m_Film.IsRunning())
		{
			const Pillar::SceneView view = m_Chapter->Look();
			m_Chapter->World.Level->Render(view);
			if (m_HasXRay)
				m_XRay.Draw(view, nullptr);
			return;
		}
		if (m_Time < m_FilmFrom) // Time only has to pass.
			return;
		if (!m_FilmHasSound)
			m_FilmHasSound = m_Chapter->World.Level->Sounds.StartTrack(m_Film.GetSoundFile());
		effects.Output = m_Film.GetPicture();
		const Pillar::SceneView view = m_FilmFromHere ? m_FilmCamera.GetView() : m_Chapter->Look();
		m_Chapter->World.Level->Render(view);
		if (m_HasXRay)
			m_XRay.Draw(view, m_Film.GetPicture().get());
		m_Film.Add();
		if (m_Film.GetTime() >= m_FilmFor)
			Application::Get().Close();
	}

	void OnImGuiRender() override
	{
		m_Chapter->DrawOver();
		if (Keys::JustPressed(PIL_KEY_F1))
			m_ShowsText = !m_ShowsText;
		if (!m_ShowsText || m_Number == Menu)
			return;
		ImGui::SetNextWindowPos({ 16.0f, 16.0f }, ImGuiCond_FirstUseEver);
		ImGui::Begin("The Brood", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
		m_Chapter->OnGui();
		ImGui::SeparatorText("The picture");
		ImGui::Checkbox("X-ray (X)", &m_HasXRay);
		ImGui::SameLine();
		bool isDrawing = m_Chapter->World.Level->Effects.Stipple->IsEnabled();
		if (ImGui::Checkbox("Like a drawing", &isDrawing))
			ShowAsDrawing(isDrawing);
		ImGui::SameLine();
		ImGui::SetNextItemWidth(110.0f);
		ImGui::SliderFloat("Time (Z)", &m_Pace, 0.1f, 1.0f, "%.2f");
		if (m_HasXRay)
		{
			ImGui::Checkbox("With their skin (V)", &m_HasSkin);
			for (const XRay::Ink& ink : { XRay::Carries, XRay::Moves, XRay::IsStill, XRay::Feels, XRay::Wants, XRay::Goes, XRay::You, XRay::Noises })
				ImGui::TextColored({ ink.Color.r, ink.Color.g, ink.Color.b, 1.0f }, "%s", ink.Meaning);
		}
		ImGui::TextDisabled("%s\nF1: hide this.  Esc: back to the menu", m_Chapter->GetHint());
		ImGui::End();
	}

	static constexpr int Menu = 0;

private:
	void Play(int number)
	{
		if (m_Chapter)
			m_Chapter->World.Camera.SetLooking(false);
		m_Chapter.reset(); // The last one has to be gone first.
		m_XRay.Forget();
		m_Number = number;
		switch (number)
		{
		case 2: m_Chapter = std::make_unique<ChapterLook>(); break;
		case 3: m_Chapter = std::make_unique<ChapterHunt>(); break;
		case 4: m_Chapter = std::make_unique<ChapterChild>(); break;
		case 5: m_Chapter = std::make_unique<ChapterStreet>(); break;
		case 6: m_Chapter = std::make_unique<ChapterBirth>(); break;
		case 7: m_Chapter = std::make_unique<ChapterModels>(); break;
		case 1: m_Chapter = std::make_unique<ChapterMoves>(); break;
		default: m_Chapter = std::make_unique<ChapterMenu>(); break;
		}
		ShowAsDrawing(true);
	}

	void ShowAsDrawing(bool on)
	{
		glm::vec3 sunlight = m_Chapter->GetSunlight();
		if (const char* other = std::getenv("BROOD_SUN")) // "x y z", for trying out the light
			std::istringstream(other) >> sunlight.x >> sunlight.y >> sunlight.z;
		m_Chapter->World.Level->ShowAsDrawing(on, sunlight);
	}

	std::unique_ptr<Chapter> m_Chapter;
	int m_Number;
	bool m_ShowsText = true;  // F1
	float m_Pace = 1.0f;      // Z: slow motion
	bool m_HasXRay = false;   // X
	bool m_HasSkin = true, m_HadSkin = true; // V
	XRay m_XRay;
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
		const char* room = std::getenv("BROOD_ROOM"); // The number of a chapter, or "model". Without it: the menu
		PushLayer(new ChapterRoom(!room ? ChapterRoom::Menu : std::string(room) == "model" ? 7 : std::atoi(room)));
	}
};

Pillar::Application* Pillar::CreateApplication()
{
	return new TheBrood();
}
