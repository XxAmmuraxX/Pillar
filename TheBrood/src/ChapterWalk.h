#pragma once

#include "Chapter.h"
#include "MotherMind.h"

#include <cstdio>
#include <cstdlib>

// She walks down the street. Her small arms never stop feeling around, and her head stays perfectly still.
class ChapterWalk final : public Chapter
{
public:
	ChapterWalk()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet();
		if (m_Mother.Load(stage.Level, { 0.0f, 0.0f, 16.0f }))
		{
			m_Mother.Wake();
			m_Mind.Wake(stage, m_Mother);
			TreadOnFences(stage, m_Mother);
		}
		LookFrom({ 7.5f, 1.8f, -18.0f }, { 0.0f, 8.0f, 6.0f });
		if (const char* file = std::getenv("BROOD_LOG"))
			m_Log = std::fopen(file, "w");
	}
	~ChapterWalk() override
	{
		if (m_Log)
			std::fclose(m_Log);
	}

	void OnUpdate(float dt) override
	{
		using namespace Pillar;
		if (!m_Mother)
			return;
		Stage& stage = *World.Level;
		if (!m_Cameras.Update(World.Camera, m_Mother.GetPlace(), m_Mother.GetForward(), dt))
			World.Camera.OnUpdate(dt);
		if (Keys::JustPressed(PIL_KEY_SPACE))
			m_Stands = !m_Stands;
		// Any of her ways to move, to compare them
		const std::pair<int, MotherMode> modes[] = { { PIL_KEY_F2, MotherMode::Walk }, { PIL_KEY_F3, MotherMode::Crawl }, { PIL_KEY_F4, MotherMode::Hunt }, { PIL_KEY_F5, MotherMode::Rest }, { PIL_KEY_F6, MotherMode::Climb } };
		for (const auto& [key, mode] : modes)
			if (Keys::JustPressed(key))
				m_Mind.SetMode(mode);
		// To the end of the street and back again
		const glm::vec3 place = m_Mother.GetPlace();
		if (m_Goes > 0.0f ? place.z < -112.0f : place.z > 12.0f)
			m_Goes = -m_Goes;
		if (m_Stands)
			m_Mind.Stand();
		else
			m_Mind.GoTo({ 0.0f, 0.0f, place.z - m_Goes * 25.0f });
		m_Mind.Update(dt);
		m_Mother.Update(dt);
		stage.Update(dt);
		if (m_Log)
			WriteLog(dt);
	}

	void OnGui() override
	{
		if (!m_Mother)
			return;
		Stage& stage = *World.Level;
		const auto state = stage.Creatures.GetState(m_Mother.Walker);
		ImGui::Text("She %s. %u of %u feet on the ground, her head %s", GetName(m_Mind.GetMode()), state.Planted, state.Legs, stage.Bodies.GetNeck(m_Mother.Head).IsGliding ? "glides" : "is perfectly still");
		ImGui::SliderFloat("Pace", &m_Mind.SpeedShare, 0.3f, 2.0f, "%.1f");
		ImGui::Text("%.0f pictures a second. Legs %.2f ms, neck, arms and soft parts %.2f ms", ImGui::GetIO().Framerate, stage.Creatures.GetStats().ThinkMilliseconds + stage.Creatures.GetStats().PoseMilliseconds,
		            stage.Bodies.GetStats().ThinkMilliseconds + stage.Bodies.GetStats().PoseMilliseconds);
	}

	const char* GetHint() const override { return "1 to 7: go along with her.  Space: stand still.  F2 walk, F3 crawl, F4 hunt, F5 rest.\nP: like the drawing or plain.  Right mouse button + W A S D Q E: fly"; }

private:
	// For measuring how she walks: her body, her head and all feet in every picture
	void WriteLog(float dt)
	{
		Stage& stage = *World.Level;
		const glm::vec3 body = m_Mother.GetPlace(), head = m_Mother.GetFace(), gaze = m_Mother.GetGaze(), ahead = m_Mother.GetForward();
		std::fprintf(m_Log, "%f,%d,%d,%f,%f,%f,%f,%f,%f,%f,%f,%f,%f,%f", dt, static_cast<int>(m_Mind.GetMode()), stage.Bodies.GetNeck(m_Mother.Head).IsGliding ? 1 : 0, body.x, body.y, body.z, head.x, head.y, head.z, gaze.x, gaze.y, gaze.z, ahead.x, ahead.z);
		for (Pillar::Entity sole : m_Mother.Soles)
		{
			const glm::vec3 foot = stage.Level.GetWorldPosition(sole), wanted = stage.Creatures.GetFootPosition(sole);
			std::fprintf(m_Log, ",%d,%f,%f,%f,%f", stage.Creatures.IsPlanted(sole) ? 1 : 0, foot.x, foot.y, foot.z, glm::length(foot - wanted));
		}
		std::fprintf(m_Log, "\n");
	}

	MotherBody m_Mother;
	MotherMind m_Mind;
	Followers m_Cameras{ {
		{ "Beside her", { -9.0f, 1.8f, -15.5f }, { -0.5f, 8.6f, 1.0f } },
		{ "Her other side", { 9.6f, 2.4f, -13.0f }, { 0.0f, 8.4f, 2.0f } },
		{ "Her belly", { -9.8f, 8.0f, -3.5f }, { -1.5f, 10.6f, 2.0f } },
		{ "Her face", { -3.5f, 11.0f, -19.0f }, { 0.0f, 11.3f, -9.0f } },
		{ "In front of her", { 3.0f, 1.7f, -26.0f }, { 0.0f, 9.0f, 0.0f } },
		{ "Behind her", { 5.0f, 1.8f, 27.0f }, { 0.0f, 8.5f, 0.0f } },
		{ "Above her", { -6.0f, 34.0f, 14.0f }, { 0.0f, 6.0f, -3.0f } },
	} };
	float m_Goes = 1.0f;
	bool m_Stands = false;
	std::FILE* m_Log = nullptr;
};
