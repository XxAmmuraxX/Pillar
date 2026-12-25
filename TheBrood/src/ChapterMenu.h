#pragma once

#include "Chapter.h"
#include "MotherMind.h"

#include <array>

// The first thing you see. She stands in the road, and what you point at decides whether she looks at you.
class ChapterMenu final : public Chapter
{
public:
	ChapterMenu()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet();
		if (m_Mother.Load(stage.Level, { 1.0f, 0.0f, -35.0f }, glm::radians(120.0f)))
		{
			m_Mother.Wake();
			m_Mind.Wake(stage, m_Mother);
			m_Voice.Wake(stage, m_Mother);
		}
		LookFrom({ -2.8f, 1.5f, -6.0f }, { -3.6f, 6.6f, -30.0f });
	}
	glm::vec3 GetSunlight() const override { return { 0.66f, -0.40f, -0.62f }; }
	bool NeedsLetters() const override { return true; }
	int GetNext() const override { return m_Next; }

	void OnUpdate(float dt) override
	{
		m_Time += dt;
		Stage& stage = *World.Level;
		stage.SetDarkness(1.0f - Smooth((m_Time - 0.4f) / 3.0f));
		if (Keys::JustPressed(PIL_KEY_DOWN))
			m_Chosen = (m_Chosen + 1) % static_cast<int>(s_Lines.size());
		if (Keys::JustPressed(PIL_KEY_UP))
			m_Chosen = (m_Chosen + static_cast<int>(s_Lines.size()) - 1) % static_cast<int>(s_Lines.size());
		if (Keys::JustPressed(PIL_KEY_ENTER) || Keys::JustPressed(PIL_KEY_SPACE))
			m_Next = s_Lines[m_Chosen].Chapter;
		if (!m_Mother)
			return;
		m_Mind.Stand();
		if (m_Chosen == 0) // She has seen what you want.
			m_Mind.LookAt(World.Camera.Eye);
		else
			m_Mind.LookAhead();
		m_Mind.Update(dt);
		m_Mother.Update(dt);
		stage.Update(dt);
		m_Voice.Update(dt, m_Mind);
	}

	void DrawOver() override
	{
		const ImGuiViewport* window = ImGui::GetMainViewport();
		ImDrawList* list = ImGui::GetBackgroundDrawList();
		const float high = window->Size.y, left = window->Pos.x + high * 0.09f, seen = Smooth((m_Time - 1.5f) / 2.0f);
		WriteFrom(list, "THE BROOD", { left, window->Pos.y + high * 0.10f }, high * 0.105f, seen);
		float y = window->Pos.y + high * 0.30f;
		const ImVec2 mouse = ImGui::GetIO().MousePos;
		const bool hasMoved = std::abs(ImGui::GetIO().MouseDelta.x) + std::abs(ImGui::GetIO().MouseDelta.y) > 0.0f;
		for (int i = 0; i < static_cast<int>(s_Lines.size()); ++i)
		{
			const Line& line = s_Lines[i];
			if (i == 1 || i == static_cast<int>(s_Lines.size()) - 1)
				y += high * 0.035f;
			const float size = high * (i == 0 ? 0.052f : 0.034f), step = size * 1.38f;
			const bool isHere = mouse.x > left - size && mouse.x < left + high * 0.62f && mouse.y >= y && mouse.y < y + step;
			if (isHere && hasMoved)
				m_Chosen = i;
			if (isHere && m_Time > 1.0f && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
				m_Next = line.Chapter;
			WriteFrom(list, line.Text, { left + (m_Chosen == i ? size * 0.35f : 0.0f), y }, size, seen * (m_Chosen == i ? 1.0f : 0.62f));
			y += step;
		}
	}
	const char* GetHint() const override { return "Click on a line, or pick one with the arrow keys and Enter.  Esc: close"; }

private:
	struct Line
	{
		const char* Text;
		int Chapter;
	};
	static constexpr std::array<Line, 9> s_Lines{ { { "Move her yourself", 1 }, { "Her twin with real muscles", 8 }, { "She looks at you", 2 }, { "She climbs onto a house, and hunts", 3 }, { "One of her children", 4 }, { "Walk around among them", 5 }, { "A birth", 6 },
		                                            { "Look at them from all sides", 7 }, { "Leave", Leaves } } };
	MotherBody m_Mother;
	MotherMind m_Mind;
	MotherVoice m_Voice;
	int m_Next = -1, m_Chosen = 0;
	float m_Time = 0.0f;
};
