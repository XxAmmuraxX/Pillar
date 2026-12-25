#include "ChapterGame.h"

#include "Pillar.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

using namespace Pillar;

ChapterGame::ChapterGame()
{
	Stage& stage = *World.Level;
	stage.LoadStreet();
	m_You.Load(stage, s_Bed, 0.0f);
	if (stage.House)
	{
		stage.House.SetDoor(stage.House.FindDoor("Child's room"), 0.0f);
		m_Bed = stage.House.Turn * glm::vec3(2.12f, 3.5f, 3.55f) + stage.House.Root.GetComponent<TransformComponent>().Position;
		m_You.PutAt(m_Bed + stage.House.Turn * glm::vec3(0.95f, 0.05f, -0.4f), glm::radians(60.0f));
	}
	if (const char* from = std::getenv("BROOD_FROM")) // "x z": begins there, for trying out something at the other end
	{
		glm::vec3 place{ 0.0f, 0.05f, 0.0f };
		std::istringstream(from) >> place.x >> place.z;
		m_You.PutAt(place, 0.0f);
		m_Beds = 1;
		Next(Part::Free);
	}
	if (m_Mother.Load(stage.Level, { 0.0f, 0.0f, -34.0f }))
	{
		m_Mother.Wake();
		m_Mind.Wake(stage, m_Mother);
		m_Voice.Wake(stage, m_Mother);
		m_Will.Wake(stage, m_Mother, m_Mind, m_Voice, 3);
		MakeRound();
	}
	AddChild({ -5.0f, 0.0f, -22.0f }, 1.0f, 1.0f, 7.0f);
	AddChild({ 4.0f, 0.0f, -74.0f }, -0.6f, 0.86f, 9.0f);
	if (m_Mother && m_Finale.Load(stage, m_Mother, m_Mind, m_Voice, { 1.0f, 0.0f, -126.0f }, { -1.0f, 0.0f, 0.0f }))
		for (const auto& child : m_Children)
			m_Finale.Invite(child->Body, child->Mind);

	// What is between your ears and a sound: a wall, or nothing
	stage.Sounds.Between = [this](const glm::vec3& place) {
		Stage& level = *World.Level;
		const glm::vec3 ears = m_You.GetEyes(), way = place - ears;
		const float distance = glm::length(way);
		if (distance < 0.6f)
			return 0.0f;
		const float outside = level.IsInside(ears) != level.IsInside(place) ? 0.75f : 0.0f;
		return std::max(outside, level.Physics.Raycast(ears, place - way / distance * 0.5f, Stage::GroundBit) ? 0.5f : 0.0f);
	};
	Say("It is quiet outside. Too quiet.", 5.0f);
}

ChapterGame::~ChapterGame()
{
	if (m_IsLocked)
		Input::SetCursorMode(CursorMode::Normal);
}

void ChapterGame::AddChild(const glm::vec3& place, float yaw, float size, float radius)
{
	Stage& stage = *World.Level;
	auto child = std::make_unique<Child>();
	const uint32_t number = static_cast<uint32_t>(m_Children.size());
	if (!child->Body.Load(stage.Level, place, yaw, size))
		return;
	child->Body.Wake();
	child->Mind.Wake(stage, child->Body, 7 + number);
	child->Mind.PlayAround(place, radius);
	child->Voice.Wake(stage, child->Body, number);
	child->Will.Wake(stage, child->Body, child->Mind, child->Voice, 21 + number);
	child->Will.OnCall = [this](const glm::vec3& where) { m_Will.ComeTo(where); };
	m_Children.push_back(std::move(child));
}

// Down the street and back, with a look into some of the windows
void ChapterGame::MakeRound()
{
	Stage& stage = *World.Level;
	std::vector<MotherWill::Stop> stops;
	const auto window = [&](const glm::vec3& near, float aside, float seconds) {
		const Stage::Pane* pane = stage.FindPane(near);
		if (!pane)
			return;
		stage.LightWindow(*pane); // Where somebody has left the light on, she looks for whoever it was.
		MotherMind::Window look;
		look.Place = pane->Place;
		look.Normal = pane->Normal;
		look.Aside = aside;
		stops.push_back({ pane->Place, look, seconds });
	};
	const auto walk = [&](float z) { stops.push_back({ { 0.0f, 0.0f, z }, {}, 0.0f }); };
	walk(-48.0f);
	window({ -12.87f, 4.45f, -40.0f }, 5.0f, 12.0f);
	walk(-84.0f);
	window({ 13.0f, 4.4f, -89.7f }, -5.0f, 10.0f);
	walk(-112.0f);
	walk(-70.0f);
	window({ 12.4f, 4.4f, -60.0f }, 5.0f, 10.0f);
	walk(-30.0f);
	walk(4.0f);
	m_Will.SetRound(std::move(stops));
}

void ChapterGame::Say(const std::string& text, float seconds)
{
	m_Text = text;
	m_TextTime = 0.0f;
	m_TextFor = seconds;
}

Senses::Sight ChapterGame::GetSight() const
{
	const Stage& stage = *World.Level;
	Senses::Sight you;
	you.Head = m_You.GetEyes();
	you.Feet = m_You.GetFeet() + glm::vec3(0.0f, 0.15f, 0.0f);
	you.Chest = glm::mix(you.Feet, you.Head, 0.65f);
	you.Speed = m_You.GetSpeed();
	you.HasLight = m_You.HasLight();
	you.Darkness = stage.IsInside(you.Head) ? 0.7f : 0.1f;
	return you;
}

void ChapterGame::PutToBed()
{
	static const char* texts[] = { "She has put you to bed.", "She has put you to bed again. She was very careful.", "She will always bring you back.", "You are getting used to the humming." };
	++m_Beds;
	m_You.HasHands = true;
	m_You.PutAt(s_Bed, 0.0f);
	m_Will.LetGo(20.0f);
	Say(texts[std::min(m_Beds, 4u) - 1], 6.0f);
	Next(Part::Wakes);
}

void ChapterGame::OnUpdate(float dt)
{
	if (!m_Mother)
		return;
	Stage& stage = *World.Level;
	m_Time += dt;
	m_TextTime += dt;
	if (!m_IsLocked && Input::IsMouseButtonJustPressed(PIL_MOUSE_BUTTON_LEFT) && !ImGui::GetIO().WantCaptureMouse)
		Input::SetCursorMode(CursorMode::Locked), m_IsLocked = true;
	if (m_IsLocked && Keys::JustPressed(PIL_KEY_TAB))
		Input::SetCursorMode(CursorMode::Normal), m_IsLocked = false;

	if (!m_HasWays && m_Time > 0.2f) // The physics knows the street from the second picture on.
	{
		WayMapSettings ways;
		ways.Low = { -30.0f, -0.5f, -150.0f };
		ways.High = { 30.0f, 3.2f, 24.0f };
		ways.CellSize = 0.45f;
		ways.Radius = 0.45f;
		ways.Height = 1.5f;
		ways.StepUp = 0.55f;
		ways.StepDown = 0.8f;
		ways.Mask = Stage::GroundBit;
		m_HasWays = m_Ways.Build(stage.Physics, ways);
		if (m_HasWays)
			for (const auto& child : m_Children)
				child->Mind.UseWays(&m_Ways);
	}

	float dark = 0.0f;
	switch (m_Part)
	{
	case Part::Wakes:
		dark = 1.0f - Smooth((m_Time - 0.6f) / 3.5f);
		if (m_Time > 7.0f)
		{
			if (m_Beds == 0)
				Say("Get to the end of the street, where the sun is.", 6.0f);
			Next(Part::Free);
		}
		break;
	case Part::Free:
		if (m_Will.HasYou())
			Next(Part::Taken);
		else if (m_You.GetFeet().z < s_Birth && m_Will.GetWish() != MotherWish::Hunts && m_Will.GetWish() != MotherWish::Notices)
		{
			m_Finale.Begin();
			Say("She has stopped looking for you.", 6.0f);
			Next(Part::Birth);
		}
		break;
	case Part::Taken: // There is nothing to do but to look at her.
	{
		m_You.HasHands = false;
		m_You.Carried = m_Will.GetHold();
		m_You.LookTo(m_Mother.GetFace(), dt * 1.6f);
		const float soothed = m_Will.GetWish() == MotherWish::Soothes ? m_Will.GetTime() : 0.0f;
		dark = Smooth((soothed - 6.0f) / 4.0f);
		if (soothed > 11.0f)
			PutToBed();
		break;
	}
	case Part::Birth:
	{
		const glm::vec3 feet = m_You.GetFeet();
		if (m_Finale.GetPart() == Finale::Part::Sings && m_Finale.GetTime() < dt * 1.5f)
			Say("Don't make a sound.", 5.0f);
		// Whoever is loud, comes too close, or shines at them
		for (const Noise& noise : stage.GetNoises())
			if (noise.Who == Noise::By::You && glm::distance(noise.Place, m_Finale.GetBirth().GetPlace()) < noise.Reach)
				m_Finale.Disturb();
		if (glm::distance(feet, m_Finale.GetBirth().GetPlace()) < 5.0f || (m_You.HasLight() && glm::distance(feet, m_Finale.GetBirth().GetPlace()) < 16.0f))
			m_Finale.Disturb();
		if (feet.z < s_Goal)
			Next(Part::Gone);
		else if (m_Finale.GetPart() == Finale::Part::Over)
			Next(Part::Seen);
		break;
	}
	case Part::Seen:
	case Part::Gone:
		dark = m_Part == Part::Seen ? 1.0f : Smooth((m_Time - 1.0f) / 5.0f); // The picture is gone from one moment to the next.
		End(dt);
		break;
	}
	if (m_Part != Part::Taken || m_Will.HasYou())
		m_Dark = dark;
	stage.SetDarkness(m_Dark);

	m_You.IsFree = m_Part == Part::Free || (m_Part == Part::Birth && m_Finale.GetPart() < Finale::Part::Turns) || (m_Part == Part::Wakes && m_Time > 2.5f);
	m_You.Fear = GetFear();
	m_You.Update(dt);
	const Senses::Sight sight = GetSight();
	const glm::vec3 ahead = m_You.GetAhead();
	const bool isFinale = m_Finale.IsRunning();
	if (isFinale)
		m_Finale.Update(dt, sight.Head);
	else
		m_Will.Update(dt, { sight, m_You.GetVelocity(), stage.IsInside(sight.Head) });
	m_Mind.Update(dt);
	m_Mother.Update(dt);
	for (const auto& child : m_Children)
	{
		if (!isFinale)
			child->Will.Update(dt, { sight, ahead, m_You.GetLean(), &m_You.GetDiary() });
		child->Mind.Update(dt);
		child->Body.Update(dt);
	}
	stage.Update(dt);
	m_You.Follow(dt);
	if (isFinale)
		m_Finale.Follow(dt);
	if (m_Part == Part::Seen)
		return; // Not a sound
	m_Voice.Update(dt, m_Mind);
	if (!isFinale) // They are silent now.
		for (const auto& child : m_Children)
			child->Voice.Update(dt, child->Mind);
}

// Everything is dark. Then you hear something that you know: your own cough, the way a child does it.
void ChapterGame::End(float dt)
{
	const auto passes = [&](float second) { return m_Time >= second && m_Time - dt < second; };
	Stage& stage = *World.Level;
	if (m_Part == Part::Seen)
	{
		if (passes(3.5f))
			stage.Sounds.PlayInside("child_cough", 0.8f, 1.25f);
		if (passes(5.5f))
			stage.Sounds.PlayInside("child_giggle", 0.35f, 1.2f);
	}
	const float title = m_Part == Part::Seen ? 7.5f : 8.0f;
	if (passes(title))
	{
		m_Title = "THE BROOD";
		if (m_Part == Part::Seen)
			Say("Now there is one more to put to bed.", 1e6f);
		else
			Say("You are out. You can still hear her humming.", 1e6f);
	}
	if (m_Time > title + 4.0f && (Input::IsMouseButtonJustPressed(PIL_MOUSE_BUTTON_LEFT) || Keys::JustPressed(PIL_KEY_SPACE) || Keys::JustPressed(PIL_KEY_ENTER)))
		m_IsOver = true;
}

void ChapterGame::DrawOver()
{
	const ImGuiViewport* window = ImGui::GetMainViewport();
	ImDrawList* list = ImGui::GetBackgroundDrawList();
	if (!m_Title.empty())
		Write(list, m_Title, { window->Pos.x + window->Size.x * 0.5f, window->Pos.y + window->Size.y * 0.45f }, window->Size.y * 0.09f, Smooth(m_TextTime / 2.0f));
	const float alpha = Smooth(m_TextTime / 1.2f) * Smooth((m_TextFor - m_TextTime) / 1.5f);
	if (alpha > 0.0f && !m_Text.empty())
		Write(list, m_Text, { window->Pos.x + window->Size.x * 0.5f, window->Pos.y + window->Size.y * 0.80f }, window->Size.y * 0.034f, alpha);
}

void ChapterGame::OnGui()
{
	if (!m_Mother)
		return;
	if (m_Finale.IsRunning())
		ImGui::Text("%s (%.1f s)", m_Finale.GetName(), m_Finale.GetTime());
	else
		ImGui::Text("She %s (%.1f s). She is %.0f%% sure about you.", GetName(m_Will.GetWish()), m_Will.GetTime(), m_Will.GetSenses().GetCertainty() * 100.0f);
	for (size_t i = 0; i < m_Children.size(); ++i)
	{
		const ChildWill& will = m_Children[i]->Will;
		const glm::vec3 place = m_Children[i]->Body.GetPlace();
		ImGui::Text("Child %zu %s%s%s, %.0f m away. It has %zu things in mind.", i + 1, GetName(will.GetWish()), will.GetTry() ? ": " : "", will.GetTry() ? GetName(will.GetTry()->What) : "", glm::distance(place, m_You.GetEyes()), will.GetMemory().GetCount());
	}
	const glm::vec3 feet = m_You.GetFeet();
	ImGui::Text("You are at %.0f, %.1f, %.0f. Fear %.0f%%. She has put you to bed %u times.", feet.x, feet.y, feet.z, m_Will.GetFear() * 100.0f, m_Beds);
	ImGui::Text("%.0f pictures a second", ImGui::GetIO().Framerate);
}
