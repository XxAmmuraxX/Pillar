#include "ChapterStreet.h"

#include "Pillar.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

using namespace Pillar;

ChapterStreet::ChapterStreet()
{
	Stage& stage = *World.Level;
	stage.LoadStreet();
	const glm::vec3 corner = HouseBody::PlaceInStreet();
	m_Spots = { Spot{ { -9.6f, 0.05f, 9.0f }, 0.0f }, Spot{ corner + glm::vec3(3.0f, 3.52f, 0.9f), glm::radians(120.0f) }, Spot{ corner + glm::vec3(3.6f, 3.52f, -2.0f), glm::radians(-90.0f) } };
	m_You.Load(stage, m_Spots[0].Place, m_Spots[0].Yaw);
	m_Hands.Wake(stage, m_You);
	if (m_Mother.Load(stage.Level, { 0.0f, 0.0f, -22.0f }))
	{
		m_Mother.Wake();
		m_Mind.Wake(stage, m_Mother);
		m_Voice.Wake(stage, m_Mother);
		m_Will.Wake(stage, m_Mother, m_Mind, m_Voice, 3);
		m_Will.FindWindow = [this](const glm::vec3& place) { return FindWindow(place); };
		MakeRound();
	}
	// One of them lives on the upper floor of the house.
	AddChild(stage.House ? corner + glm::vec3(-1.6f, 3.5f, -2.0f) : glm::vec3(-5.0f, 0.0f, -22.0f), -1.6f, 0.80f, 6.0f);
	AddChild({ 4.0f, 0.0f, -46.0f }, -0.6f, 0.92f, 9.0f);

	if (const char* from = std::getenv("BROOD_FROM")) // "x z": begins there, for trying out something at the other end
	{
		std::istringstream(from) >> m_Spots[0].Place.x >> m_Spots[0].Place.z;
		PutYou(0);
	}
	else if (const char* spot = std::getenv("BROOD_SPOT")) // 1 to 3
		PutYou(static_cast<size_t>(std::clamp(std::atoi(spot), 1, 3) - 1));

	// What is between your ears and a sound: a wall, a door, or nothing
	stage.Sounds.Between = [this](const glm::vec3& place) {
		Stage& level = *World.Level;
		const glm::vec3 ears = m_You.GetEyes(), way = place - ears;
		const float distance = glm::length(way);
		if (distance < 0.6f)
			return 0.0f;
		const float outside = level.IsInside(ears) != level.IsInside(place) ? 0.55f : 0.0f;
		return std::max(outside, level.Physics.Raycast(ears, place - way / distance * 0.5f, Stage::GroundBit | HouseBody::DoorBit) ? 0.6f : 0.0f);
	};
}

ChapterStreet::~ChapterStreet()
{
	if (m_IsLocked)
		Input::SetCursorMode(CursorMode::Normal);
}

void ChapterStreet::AddChild(const glm::vec3& place, float yaw, float size, float radius)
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

// The nearest one on the same floor through which that place can be seen
std::optional<MotherMind::Window> ChapterStreet::FindWindow(const glm::vec3& place) const
{
	Stage& stage = *World.Level;
	const auto& windows = stage.House.GetWindows();
	const float floor = place.y - stage.Level.GetWorldPosition(stage.House.Root).y;
	std::optional<MotherMind::Window> best;
	float least = 1e6f;
	for (int i = 0; i < static_cast<int>(windows.size()); ++i)
	{
		const HouseBody::Window& window = windows[i];
		// The next house is so close on that side that she can't stand there.
		if (window.Normal.z < -0.5f || window.Size.x < 0.6f || window.Floor != (floor > 3.3f ? 1 : 0))
			continue;
		const glm::vec3 eye = window.Middle + window.Normal * 0.6f + glm::vec3(0.0f, 0.2f, 0.0f);
		const bool isFree = !stage.Physics.Raycast(eye, place, Stage::GroundBit | HouseBody::DoorBit);
		const float worth = glm::distance(window.Middle, place) + (isFree ? 0.0f : 9.0f) + 0.10f * glm::distance(window.Middle + window.Normal * 11.0f, m_Mother.GetPlace());
		if (worth >= least)
			continue;
		least = worth;
		MotherMind::Window look;
		look.Place = window.Middle;
		look.Normal = window.Normal;
		look.Number = i;
		best = look;
	}
	return best;
}

// Down the street and back, with a look into some of the windows
void ChapterStreet::MakeRound()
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

Senses::Sight ChapterStreet::GetSight() const
{
	const Stage& stage = *World.Level;
	Senses::Sight you;
	you.Head = m_You.GetEyes();
	you.Feet = m_You.GetFeet() + glm::vec3(0.0f, 0.15f, 0.0f);
	you.Chest = glm::mix(you.Feet, you.Head, 0.65f);
	if (const HouseBody::HidingPlace* place = m_Hands.GetPlace())
	{
		you.Feet = place->Place + glm::vec3(0.0f, 0.1f, 0.0f);
		you.Chest = glm::mix(you.Feet, you.Head, 0.65f);
		you.Cover = m_Hands.GetCover();
	}
	you.Speed = m_You.GetSpeed();
	you.HasLight = m_You.HasLight();
	you.Darkness = stage.IsInside(you.Head) ? 0.7f : 0.1f;
	return you;
}

void ChapterStreet::PutYou(size_t spot)
{
	m_Hands.LetGo();
	m_Spot = spot;
	m_You.HasHands = true;
	m_You.PutAt(m_Spots[spot].Place, m_Spots[spot].Yaw);
	if (spot == 1) // She has heard something in that room.
		m_Will.ComeTo(m_Spots[spot].Place);
}

void ChapterStreet::OnUpdate(float dt)
{
	if (!m_Mother)
		return;
	Stage& stage = *World.Level;
	m_Time += dt;
	if (!m_IsLocked && Input::IsMouseButtonJustPressed(PIL_MOUSE_BUTTON_LEFT) && !ImGui::GetIO().WantCaptureMouse)
		Input::SetCursorMode(CursorMode::Locked), m_IsLocked = true;
	if (m_IsLocked && Keys::JustPressed(PIL_KEY_TAB))
		Input::SetCursorMode(CursorMode::Normal), m_IsLocked = false;
	if (!m_Ways.IsEmpty())
		m_Ways.Update(stage.House);
	else if (m_Time > 0.2f && m_Ways.Build(stage.Physics, stage.House, Stage::GroundBit, { -30.0f, -0.5f, -150.0f }, { 30.0f, 6.0f, 24.0f })) // The upper floor is at 3.5 metres.
		for (const auto& child : m_Children)
			child->Will.LiveIn(stage.House, m_Ways);

	const bool hasYou = m_Will.HasYou();
	if (hasYou) // There is nothing to do but to look at her.
	{
		m_Hands.LetGo();
		m_You.HasHands = false;
		m_You.Carried = m_Will.GetHold();
		m_You.LookTo(m_Mother.GetFace(), dt * (m_Will.GetBlack() > 0.9f ? 30.0f : 1.6f));
		const float soothed = m_Will.GetWish() == MotherWish::Soothes ? m_Will.GetTime() : 0.0f;
		m_Dark = std::max(Smooth((soothed - 6.0f) / 1.5f), m_Will.GetBlack());
		if (soothed > 7.6f)
		{
			m_Will.LetGo(20.0f);
			PutYou(m_Spot);
		}
	}
	else
	{
		m_Dark = std::max(m_Dark - dt, 0.0f);
		for (size_t i = 0; i < m_Spots.size(); ++i)
			if (Keys::JustPressed(PIL_KEY_1 + static_cast<int>(i)) && (i == 0 || stage.House))
				PutYou(i);
	}
	stage.SetDarkness(m_Dark);

	const bool isYours = !m_Will.HasYou();
	m_You.IsFree = isYours;
	m_Hands.Update(dt, isYours);
	m_You.Fear = GetFear();
	m_You.Update(dt);
	const Senses::Sight sight = GetSight();
	const glm::vec3 ahead = m_You.GetAhead();
	m_Will.Update(dt, { sight, m_You.GetVelocity(), stage.IsInside(sight.Head) });
	m_Mind.Update(dt);
	m_Mother.Update(dt);
	for (const auto& child : m_Children)
	{
		child->Will.Update(dt, { sight, ahead, m_You.GetLean(), &m_You.GetDiary() });
		child->Mind.Update(dt);
		child->Body.Update(dt);
	}
	// Old wires feel that she is near.
	if (stage.House)
	{
		const float near = std::clamp(1.0f - (glm::distance(m_Mother.GetPlace(), stage.Level.GetWorldPosition(stage.House.Root)) - 12.0f) / 16.0f, 0.0f, 1.0f);
		for (size_t i = 0; i < stage.House.GetLamps().size(); ++i)
			stage.House.SetFlicker(i, near * 0.9f);
	}
	stage.Update(dt);
	m_You.Follow(dt);
	m_Hands.Follow(dt);
	ShowUse(m_Hands.GetHint(), dt);
	m_Voice.Update(dt, m_Mind);
	for (const auto& child : m_Children)
		child->Voice.Update(dt, child->Mind);
}

void ChapterStreet::AddToXRay(XRay& xray) const
{
	for (const auto& child : m_Children)
		xray.AddWay(child->Mind.GetWay());
}

void ChapterStreet::OnGui()
{
	if (!m_Mother)
		return;
	ImGui::Text("She %s (%.1f s). She is %.0f%% sure about you.", GetName(m_Will.GetWish()), m_Will.GetTime(), m_Will.GetSenses().GetCertainty() * 100.0f);
	for (size_t i = 0; i < m_Children.size(); ++i)
	{
		const ChildWill& will = m_Children[i]->Will;
		const glm::vec3 place = m_Children[i]->Body.GetPlace();
		ImGui::Text("Child %zu %s, %.0f m away. It has %zu things in mind.", i + 1, will.Tell().c_str(), glm::distance(place, m_You.GetEyes()), will.GetMemory().GetCount());
	}
	ImGui::Text("%.0f pictures a second", ImGui::GetIO().Framerate);
}
