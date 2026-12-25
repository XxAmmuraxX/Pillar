#pragma once

#include "Chapter.h"
#include "MotherLog.h"
#include "MotherMind.h"

// You stand in the road and watch how she goes up onto a house and settles there, like on a nest. Then she sees you,
// and you run.
class ChapterHunt final : public Chapter
{
public:
	ChapterHunt()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet();
		if (m_Mother.Load(stage.Level, { -1.0f, 0.0f, s_Nest.z }, glm::radians(-90.0f)))
		{
			m_Mother.Wake();
			m_Mind.Wake(stage, m_Mother);
			m_Voice.Wake(stage, m_Mother);
		}
		m_Target = { 4.0f, 7.0f, s_Nest.z };
		LookFrom({ -4.2f, 1.65f, -39.0f }, m_Target);
	}
	// On her left side, where her belly can be seen through, and on her face when she comes
	glm::vec3 GetSunlight() const override { return { 0.62f, -0.34f, 0.52f }; }

	void OnUpdate(float dt) override
	{
		if (!m_Mother)
			return;
		Stage& stage = *World.Level;
		m_Time += dt;
		const glm::vec3 place = m_Mother.GetPlace(), eyes = m_Mother.GetEyes();
		glm::vec3& you = World.Camera.Eye;
		switch (m_Part)
		{
		case Part::Climbs:
			if (m_Time > 1.5f)
			{
				m_Mind.SetMode(MotherMode::Climb);
				m_Mind.GoTo(s_Nest);
			}
			if (m_Time > 5.0f && m_Mind.IsThere())
				Next(Part::Settles);
			break;
		case Part::Settles:
			m_Mind.SetMode(MotherMode::Rest);
			if (m_Time > 9.0f)
			{
				m_Voice.Say("mother_notice");
				m_Voice.Hush(5.0f);
				Next(Part::Sees);
			}
			break;
		case Part::Sees: // Only her head moves.
			m_Mind.LookAt(you);
			m_Mother.EyesOpen = 1.0f;
			if (m_Time > 5.0f)
			{
				stage.Sounds.PlayInside("sting_seen", 0.6f);
				Next(Part::Hunts);
			}
			break;
		case Part::Hunts:
		{
			m_Mind.SetMode(MotherMode::Hunt);
			// Behind you, and a little to the side
			m_Mind.LookAt(you, 0.55f, 2.5f);
			m_Mother.MouthOpen += (0.75f - m_Mother.MouthOpen) * (1.0f - std::exp(-dt * 1.5f));
			glm::vec3 behind = place - you;
			behind.y = 0.0f;
			m_Mind.GoTo(you + glm::normalize(behind) * 6.0f);
			const float run = Smooth((m_Time - 0.8f) / 1.2f);
			you.z -= 6.0f * run * dt;
			you.x += (-0.8f - you.x) * dt * 0.4f;
			m_Steps += dt * run * 2.9f; // Two steps are one swing.
			you.y = 1.62f + 0.055f * std::sin(m_Steps * glm::two_pi<float>());
			if (you.z < -96.0f || (m_Time > 4.0f && glm::length(eyes - you) < 4.0f))
				Next(Part::Falls);
			break;
		}
		case Part::Falls: // You stumble. When you turn round, she has stopped as well.
			you.y += (0.45f - you.y) * (1.0f - std::exp(-dt * 5.0f));
			m_Mind.SetMode(MotherMode::Investigate);
			m_Mind.LookClosely(you + glm::vec3(0.0f, 0.5f, 0.0f), 2.8f);
			m_Mother.MouthOpen *= std::exp(-dt * 0.7f);
			if (m_Mind.GetCloseTime() > 11.0f)
				Next(Part::Leaves);
			break;
		case Part::Leaves:
			m_Mind.LookAhead();
			m_Mind.SetMode(MotherMode::Walk);
			m_Mind.GoTo({ 0.0f, 0.0f, -20.0f });
			break;
		}

		m_LooksYourself = m_LooksYourself || World.Camera.IsLooking();
		if (m_LooksYourself)
			World.Camera.OnUpdate(dt);
		else
		{
			// You look back while you run, now and then to where you are going.
			const bool looksAhead = m_Part == Part::Hunts && std::fmod(m_Time, 4.6f) > 3.7f;
			const glm::vec3 target = looksAhead ? you + glm::vec3(-0.6f, -0.05f, -8.0f) : glm::mix(m_Mother.GetFace(), place, m_Part < Part::Sees ? 0.75f : 0.1f);
			m_Target = glm::mix(m_Target, target, 1.0f - std::exp(-dt * (m_Part == Part::Hunts ? 3.2f : 1.1f)));
			LookFrom(you, m_Target);
		}
		m_Mind.Update(dt);
		m_Mother.Update(dt);
		stage.Update(dt);
		m_Voice.Update(dt, m_Mind);
		m_Log.Write(dt, stage, m_Mother, m_Mind);
	}

	void OnGui() override
	{
		static const char* parts[] = { "She goes up onto a house.", "She settles on it like on a nest.", "She has seen you. Only her head moves.", "Run.", "She looks at you for a long time.", "She goes." };
		ImGui::TextUnformatted(parts[static_cast<size_t>(m_Part)]);
	}
	const char* GetHint() const override { return "Right mouse button: look around yourself.  P: like the drawing or plain"; }
	float GetFear() const override { return m_Part == Part::Hunts || m_Part == Part::Falls ? 1.0f : m_Part == Part::Sees ? 0.6f : 0.15f; }

private:
	enum class Part { Climbs, Settles, Sees, Hunts, Falls, Leaves };
	void Next(Part part)
	{
		m_Part = part;
		m_Time = 0.0f;
	}

	static constexpr glm::vec3 s_Nest{ 14.6f, 0.0f, -16.0f }; // On top of the second house on the right
	MotherBody m_Mother;
	MotherMind m_Mind;
	MotherVoice m_Voice;
	MotherLog m_Log;
	Part m_Part = Part::Climbs;
	float m_Time = 0.0f, m_Steps = 0.0f;
	bool m_LooksYourself = false;
	glm::vec3 m_Target{ 0.0f };
};
