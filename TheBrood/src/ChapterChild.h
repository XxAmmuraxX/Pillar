#pragma once

#include "Chapter.h"
#include "ChildMind.h"

// One of her children, alone.
class ChapterChild final : public Chapter
{
public:
	ChapterChild()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet();
		if (m_Child.Load(stage.Level, { 0.0f, 0.0f, -6.0f }))
		{
			m_Child.Wake();
			m_Mind.Wake(stage, m_Child, 7);
			m_Voice.Wake(stage, m_Child);
		}
		LookFrom({ -4.5f, 1.6f, -11.0f }, { 0.0f, 1.4f, -6.0f });
		m_Cameras.Choose(0);
	}
	glm::vec3 GetSunlight() const override { return { 0.62f, -0.34f, 0.52f }; }

	void OnUpdate(float dt) override
	{
		using namespace Pillar;
		if (!m_Child)
			return;
		Stage& stage = *World.Level;
		if (!m_Cameras.Update(World.Camera, m_Child.GetPlace(), m_Child.GetForward(), dt))
			World.Camera.OnUpdate(dt);
		const std::pair<int, ChildMode> modes[] = { { PIL_KEY_F2, ChildMode::Plays }, { PIL_KEY_F3, ChildMode::Stares }, { PIL_KEY_F4, ChildMode::Creeps }, { PIL_KEY_F5, ChildMode::Flees }, { PIL_KEY_F6, ChildMode::Stands } };
		for (const auto& [key, mode] : modes)
			if (Keys::JustPressed(key))
				m_Mind.SetMode(mode);
		m_Mind.Watch(World.Camera.Eye);
		m_Mind.Update(dt);
		m_Child.Update(dt);
		stage.Update(dt);
		m_Voice.Update(dt, m_Mind);
	}

	void OnGui() override
	{
		if (!m_Child)
			return;
		const auto state = World.Level->Creatures.GetState(m_Child.Walker);
		ImGui::Text("The child %s. %u of %u feet on the ground", GetName(m_Mind.GetMode()), state.Planted, state.Legs);
		const auto& tries = m_Mind.GetTries();
		const auto& school = m_Mind.GetSchool().GetReport();
		ImGui::Text("It has tried to stand %u times. Now %.1f s, at best %.1f s. Lessons: %u, and in its dreams it stands for %.1f s", tries.Count, tries.Now, tries.Longest, school.Lessons, school.SecondsUp);
	}
	const char* GetHint() const override { return "1 to 4: go along with it.  F2 plays, F3 stares, F4 creeps, F5 flees, F6 tries to stand"; }

private:
	ChildBody m_Child;
	ChildMind m_Mind;
	ChildVoice m_Voice;
	Followers m_Cameras{ {
		{ "In front", { -2.6f, 1.5f, -4.8f }, { 0.0f, 1.3f, 0.0f } },
		{ "Beside it", { -5.0f, 1.5f, -0.6f }, { 0.0f, 1.3f, 0.0f } },
		{ "Its other side", { 5.0f, 1.7f, -1.0f }, { 0.0f, 1.3f, 0.0f } },
		{ "Behind it", { 2.4f, 2.0f, 5.0f }, { 0.0f, 1.3f, 0.0f } },
	} };
};
