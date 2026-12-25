#pragma once

#include "Chapter.h"

// She walks down the street. Her small arms never stop feeling around, and her head stays perfectly still.
class ChapterWalk final : public Chapter
{
public:
	ChapterWalk()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet();
		if (m_Mother.Load(stage.Level, { 0.0f, 0.0f, 16.0f }))
			m_Mother.Wake();
		World.Camera.Eye = { 9.5f, 2.2f, -12.0f };
		World.Camera.Yaw = glm::radians(200.0f);
		World.Camera.Pitch = 0.22f;
	}

	void OnUpdate(float dt) override
	{
		using namespace Pillar;
		if (!m_Mother)
			return;
		if (!m_Cameras.Update(World.Camera, m_Mother.GetPlace(), m_Mother.GetForward(), dt))
			World.Camera.OnUpdate(dt);
		if (Input::IsKeyJustPressed(PIL_KEY_SPACE))
			m_Stands = !m_Stands;
		// To the end of the street and back again
		const glm::vec3 place = m_Mother.GetPlace();
		if (m_Goes > 0.0f ? place.z < -95.0f : place.z > 14.0f)
			m_Goes = -m_Goes;
		m_Mother.Steer({ -place.x * 0.05f, 0.0f, -m_Goes }, m_Stands ? 0.0f : m_Speed, 0.35f);
		m_Mother.Update(dt);
		World.Level->Update(dt);
	}

	void OnGui() override
	{
		if (!m_Mother)
			return;
		const auto state = World.Level->Creatures.GetState(m_Mother.Walker);
		const auto neck = World.Level->Bodies.GetNeck(m_Mother.Head);
		ImGui::Text("%u of %u feet on the ground, head %s", state.Planted, state.Legs, neck.IsGliding ? "glides" : "still");
		ImGui::SliderFloat("Speed", &m_Speed, 0.0f, 4.0f, "%.1f m/s");
		ImGui::SliderFloat("Height", &m_Mother.Walk().Height, 0.3f, 1.1f, "%.2f");
	}

	const char* GetHint() const override { return "1 to 6: go along with her.  Space: stand still.  Right mouse button + W A S D Q E: fly"; }

private:
	MotherBody m_Mother;
	Followers m_Cameras{ {
		{ "Her left side", { -24.0f, 5.0f, 1.0f }, { 0.0f, 9.0f, 0.0f } },
		{ "Her right side", { 24.0f, 8.0f, 1.0f }, { 0.0f, 9.0f, 0.0f } },
		{ "Her belly", { -13.0f, 9.0f, -3.0f }, { -2.0f, 10.8f, 1.5f } },
		{ "Her face", { -3.5f, 11.0f, -21.0f }, { 0.0f, 11.5f, -10.0f } },
		{ "In front of her", { 3.0f, 1.7f, -26.0f }, { 0.0f, 9.0f, 0.0f } },
		{ "Above her", { -6.0f, 34.0f, 14.0f }, { 0.0f, 6.0f, -3.0f } },
	} };
	float m_Speed = 1.8f, m_Goes = 1.0f;
	bool m_Stands = false;
};
