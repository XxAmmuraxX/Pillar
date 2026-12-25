#pragma once

#include "Chapter.h"
#include "ChildWill.h"
#include "Grip.h"
#include "HouseWays.h"
#include "Player.h"

#include <array>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

// Her children, and you. They run, climb, stare, and try to stand up like you do. Left to themselves they are curious:
// they hold their heads as high as yours, come closer when you don't look, and do what they have seen you do.
class ChapterChild final : public Chapter
{
public:
	ChapterChild()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet();
		m_You.Load(stage, s_InStreet.You, 0.0f);
		m_Hands.Wake(stage, m_You);
		if (stage.House)
			if (const int door = stage.House.FindDoor("Bedroom"); door >= 0)
				stage.House.SetDoor(door, 1.0f);
		Settle(static_cast<bool>(stage.House));
	}
	~ChapterChild() override
	{
		if (m_IsLocked)
			Pillar::Input::SetCursorMode(Pillar::CursorMode::Normal);
	}
	glm::vec3 GetSunlight() const override { return m_IsInHouse ? glm::vec3(0.81f, -0.55f, -0.23f) : glm::vec3(0.62f, -0.34f, 0.52f); }
	Pillar::SceneView GetView() const override { return m_Cameras.IsFollowing() ? World.Camera.GetView() : m_You.GetView(); }
	bool NeedsLetters() const override { return true; }

	void OnUpdate(float dt) override
	{
		using namespace Pillar;
		if (m_Children.empty())
			return;
		Stage& stage = *World.Level;
		m_Time += dt;
		if (!m_IsLocked && Input::IsMouseButtonJustPressed(PIL_MOUSE_BUTTON_LEFT) && !ImGui::GetIO().WantCaptureMouse)
			Input::SetCursorMode(CursorMode::Locked), m_IsLocked = true;
		if (m_IsLocked && Keys::JustPressed(PIL_KEY_TAB))
			Input::SetCursorMode(CursorMode::Normal), m_IsLocked = false;
		if (Keys::JustPressed(PIL_KEY_F8) && stage.House)
			Settle(!m_IsInHouse);
		for (size_t i = 0; i < s_Modes.size(); ++i)
			if (Keys::JustPressed(PIL_KEY_F2 + static_cast<int>(i)))
				Choose(static_cast<int>(i));
		if (!m_Ways.IsEmpty())
			m_Ways.Update(stage.House);
		else if (stage.House && m_Time > 0.2f) // The physics knows the house from the second picture on.
		{
			const glm::vec3 house = HouseBody::PlaceInStreet();
			if (m_Ways.Build(stage.Physics, stage.House, Stage::GroundBit, house + glm::vec3(-4.6f, 3.0f, -4.8f), house + glm::vec3(4.6f, 6.1f, 4.8f)) && m_IsInHouse) // The upper floor
				for (const auto& child : m_Children)
					child->Will.LiveIn(stage.House, m_Ways);
		}
		const Child& first = *m_Children.front();
		m_Cameras.Update(World.Camera, stage, first.Body.GetPlace() - glm::vec3(0.0f, 1.5f * first.Body.GetSize(), 0.0f), first.Body.GetForward(), dt);

		if (Keys::JustPressed(PIL_KEY_B)) // Whoever is before you, or both
			for (const auto& child : m_Children)
			{
				const glm::vec3 way = child->Body.GetPlace() - m_You.GetEyes(), flat = glm::normalize(glm::vec3(way.x, 0.0f, way.z));
				if (glm::length(way) < 7.0f && glm::dot(flat, m_You.GetAhead()) > 0.5f)
					child->Mind.Push(flat * 3.2f);
			}
		m_Hands.Update(dt, true);
		m_You.Update(dt);
		for (const auto& child : m_Children)
		{
			const Senses::Sight sight = GetSight();
			if (m_Chosen == ByItself)
				child->Will.Update(dt, { sight, m_You.GetAhead(), m_You.GetLean(), &m_You.GetDiary() });
			else
				child->Mind.Watch(sight.Head);
			if (m_Chosen == Mirrors)
				child->Mind.Hold(ChildMind::Posture{ sight.Head.y - m_You.GetFeet().y, -0.6f * m_You.GetLean() });
			child->Mind.Update(dt);
			child->Body.Update(dt);
		}
		stage.Update(dt);
		m_You.Follow(dt);
		m_Hands.Follow(dt);
		ShowUse(m_Hands.GetHint(), dt);
		for (const auto& child : m_Children)
			child->Voice.Update(dt, child->Mind);
	}

	void OnGui() override
	{
		if (m_Children.empty())
			return;
		Stage& stage = *World.Level;
		const Child& first = *m_Children.front();
		ImGui::SeparatorText("What it does");
		for (size_t i = 0; i < s_Modes.size(); ++i)
		{
			if (i % 3 != 0)
				ImGui::SameLine();
			if (ImGui::RadioButton(s_Modes[i].Name, m_Chosen == static_cast<int>(i)))
				Choose(static_cast<int>(i));
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("F%d: %s", static_cast<int>(i) + 2, s_Modes[i].What);
		}
		ImGui::SeparatorText("Where");
		if (stage.House)
		{
			if (ImGui::RadioButton("In the hallway", m_IsInHouse) && !m_IsInHouse)
				Settle(true);
			ImGui::SameLine();
			if (ImGui::RadioButton("In the street", !m_IsInHouse) && m_IsInHouse)
				Settle(false);
			ImGui::SameLine();
		}
		if (ImGui::Checkbox("Two of them", &m_AreTwo))
			Settle(m_IsInHouse);

		ImGui::SeparatorText("What it has learned");
		if (m_Chosen == ByItself)
			for (size_t i = 0; i < m_Children.size(); ++i)
			{
				ImGui::Text("%s %s", i == 0 ? "It" : "The small one", m_Children[i]->Will.Tell().c_str());
			}
		// How well it can do by now what it has seen you do
		constexpr size_t deeds = static_cast<size_t>(Deed::Count);
		for (size_t i = 0; i < deeds; ++i)
		{
			if (i % 3 != 0)
				ImGui::SameLine();
			const Deed deed = static_cast<Deed>(i);
			ImGui::ProgressBar(first.Will.GetMemory().GetSkill(deed), { 138.0f, 0.0f }, GetName(deed));
		}
		const auto& tries = first.Mind.GetTries();
		const auto& school = first.Mind.GetSchool().GetReport();
		ImGui::Text("It has tried to stand %u times. Now %.1f s, at best %.1f s.", tries.Count, tries.Now, tries.Longest);
		ImGui::Text("It has had %u lessons, and stands for %.1f s in its dreams.", school.Lessons, school.SecondsUp);
	}
	std::string Tell() const override
	{
		std::string text = "[F " + m_Hands.GetHint() + "] ";
		for (const auto& child : m_Children)
		{
			const glm::vec3 place = child->Body.GetPlace() - HouseBody::PlaceInStreet();
			char line[160];
			std::snprintf(line, sizeof(line), "[%s, %s, at %.1f %.1f %.1f, %zu in mind] ", child->Will.Tell().c_str(), GetName(child->Mind.GetMode()), place.x, place.y, place.z, child->Will.GetMemory().GetCount());
			text += line;
		}
		return text;
	}
	const char* GetHint() const override
	{
		return "F2 to F7: what it does.  F8: another place.  1 to 4: look at it from outside, and any step brings you back.\n"
		       "You: W A S D walk, SHIFT run, CTRL crouch, Q and E lean, SPACE jump, F use, T torch, G cough, B push them.\n"
		       "Mouse: look around (click into the picture, TAB lets go of it)";
	}

	void AddToXRay(XRay& xray) const override
	{
		const glm::vec3 feet = m_You.GetFeet(), eyes = m_You.GetEyes();
		const bool isOutside = m_Cameras.IsFollowing();
		if (isOutside) // Nobody has made a body for you.
		{
			const glm::vec3 ahead = glm::normalize(glm::vec3(m_You.GetAhead().x, 0.0f, m_You.GetAhead().z)), right(-ahead.z, 0.0f, ahead.x);
			const glm::vec3 neck = glm::mix(feet, eyes, 0.86f), hips = glm::mix(feet, eyes, 0.52f);
			for (const float side : { -1.0f, 1.0f })
			{
				const glm::vec3 knee = glm::mix(feet, hips, 0.55f) + right * (side * 0.12f) + ahead * 0.10f, elbow = glm::mix(hips, neck, 0.35f) + right * (side * 0.26f);
				xray.AddLine(feet + right * (side * 0.14f), knee, XRay::You, 3.2f);
				xray.AddLine(knee, hips, XRay::You, 3.2f);
				xray.AddLine(neck, elbow, XRay::You, 3.2f);
				xray.AddLine(elbow, elbow + ahead * 0.22f - glm::vec3(0.0f, 0.12f, 0.0f), XRay::You, 3.2f);
			}
			xray.AddLine(hips, eyes, XRay::You, 3.2f);
			xray.AddDot(eyes, XRay::You, 20.0f);
		}
		for (const auto& child : m_Children)
		{
			xray.AddWay(child->Mind.GetWay());
			const float sure = child->Will.GetSenses().GetCertainty();
			if (isOutside && m_Chosen == ByItself && child->Will.GetSenses().GetSeen() > 0.05f)
				xray.AddLine(child->Body.GetEyes(), eyes, XRay::You, 1.5f + 2.5f * sure, 0.3f + 0.7f * sure);
			if (child->Mind.IsUpright()) // Straight up, and where it really is
			{
				const glm::vec3 foot = child->Body.GetFootBelow(), up(0.0f, 2.4f * child->Body.GetSize(), 0.0f);
				xray.AddDashes(foot, foot + up, XRay::Goes, 0.12f);
				xray.AddLine(foot, foot + (child->Body.GetPlace() - foot) * 1.5f, XRay::Wants, 4.0f);
			}
		}
	}

private:
	struct Spot
	{
		glm::vec3 You{ 0.0f }, Child{ 0.0f }, Second{ 0.0f };
	};
	static constexpr Spot s_InStreet{ { -3.0f, 0.05f, -31.5f }, { 0.0f, 0.0f, -26.5f }, { 3.4f, 0.0f, -24.0f } };
	struct Mode
	{
		ChildMode Mode;
		const char *Name, *What;
	};
	static constexpr int ByItself = 0, Mirrors = 1;
	static constexpr std::array<Mode, 6> s_Modes{ { { ChildMode::Plays, "Whatever it wants", "it is curious, mirrors you, comes closer when you look away, and copies what you do" },
		                                            { ChildMode::Stares, "Mirrors you", "its eyes are as high as yours. Crouch, or lean to a side" },
		                                            { ChildMode::Plays, "Plays", "bursts of steps and sudden stops, with a head that dangles" },
		                                            { ChildMode::Creeps, "Creeps", "comes closer, slowly and low" },
		                                            { ChildMode::Flees, "Flees", "away from you, as fast as it can" },
		                                            { ChildMode::Stands, "Tries to stand", "it falls, and learns from every try" } } };

	void Choose(int number)
	{
		m_Chosen = number;
		for (const auto& child : m_Children)
		{
			child->Mind.Hold({});
			child->Mind.SetMode(s_Modes[number].Mode);
			child->Body.EyesOpen = 1.0f;
		}
	}

	// Puts all of you into the hallway or into the street.
	void Settle(bool isInHouse)
	{
		Stage& stage = *World.Level;
		m_IsInHouse = isInHouse;
		Spot spot = s_InStreet;
		if (isInHouse)
		{
			const glm::vec3 house = HouseBody::PlaceInStreet();
			spot = { house + glm::vec3(3.7f, 3.52f, -1.9f), house + glm::vec3(-0.9f, 3.5f, -2.0f), house + glm::vec3(0.75f, 3.5f, 0.5f) }; // The last one is in the bedroom.
		}
		m_Hands.LetGo();
		const glm::vec3 way = spot.You - spot.Child;
		m_You.PutAt(spot.You, std::atan2(-way.x, way.z));
		m_You.SetLight(false); // Their eyes don't like it, and there is enough light from outside.
		for (const auto& child : m_Children)
			stage.Level.DestroyEntity(child->Body.Root);
		m_Children.clear();
		for (uint32_t i = 0; i < (m_AreTwo ? 2u : 1u); ++i)
		{
			auto child = std::make_unique<Child>();
			const glm::vec3 place = i == 0 ? spot.Child : spot.Second, to = spot.You - place;
			if (!child->Body.Load(stage.Level, place, std::atan2(-to.x, -to.z), (isInHouse ? 0.78f : 1.0f) * (i == 0 ? 1.0f : 0.76f)))
				return;
			child->Body.Wake();
			child->Mind.Wake(stage, child->Body, 7 + i);
			child->Mind.PlayAround(place, isInHouse ? 5.0f : 9.0f);
			child->Voice.Wake(stage, child->Body, i);
			child->Will.Wake(stage, child->Body, child->Mind, child->Voice, 21 + i);
			if (isInHouse && !m_Ways.IsEmpty())
				child->Will.LiveIn(stage.House, m_Ways);
			m_Children.push_back(std::move(child));
		}
		if (m_AreTwo)
		{
			m_Children[0]->Mind.Others = { &m_Children[1]->Body };
			m_Children[1]->Mind.Others = { &m_Children[0]->Body };
		}
		Choose(m_Chosen);
		m_Cameras.Choose(-1);
		stage.ShowAsDrawing(stage.Effects.Stipple->IsEnabled(), GetSunlight());
	}

	Senses::Sight GetSight() const // What there is to see of you
	{
		Senses::Sight you;
		you.Head = m_You.GetEyes();
		you.Feet = m_You.GetFeet() + glm::vec3(0.0f, 0.15f, 0.0f);
		if (const HouseBody::HidingPlace* place = m_Hands.GetPlace())
		{
			you.Feet = place->Place + glm::vec3(0.0f, 0.1f, 0.0f);
			you.Cover = m_Hands.GetCover();
		}
		you.Chest = glm::mix(you.Feet, you.Head, 0.65f);
		you.Speed = m_You.GetSpeed();
		you.HasLight = m_You.HasLight();
		you.Darkness = m_IsInHouse ? 0.5f : 0.1f;
		return you;
	}

	struct Child
	{
		ChildBody Body;
		ChildMind Mind;
		ChildVoice Voice;
		ChildWill Will;
	};
	std::vector<std::unique_ptr<Child>> m_Children; // Their voices know where they are, so they mustn't move.
	Player m_You;
	Grip m_Hands;
	HouseWays m_Ways;
	int m_Chosen = ByItself;
	bool m_IsInHouse = false, m_IsLocked = false, m_AreTwo = true;
	float m_Time = 0.0f;
	Followers m_Cameras{ {
		{ "Both of you", { -7.4f, 1.7f, -2.6f }, { 0.0f, 1.2f, -2.4f } },
		{ "In front", { -2.6f, 1.5f, -4.8f }, { 0.0f, 1.3f, 0.0f } },
		{ "Beside it", { 5.0f, 1.7f, -1.0f }, { 0.0f, 1.3f, 0.0f } },
		{ "Behind it", { 2.4f, 2.0f, 5.0f }, { 0.0f, 1.3f, 0.0f } },
	} };
};
