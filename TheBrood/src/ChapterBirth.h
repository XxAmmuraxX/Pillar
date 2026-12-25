#pragma once

#include "Chapter.h"
#include "Finale.h"
#include "MotherLog.h"

#include <glm/gtc/constants.hpp>

#include <array>

// At the end of the street. You have made it, and there she is.
class ChapterBirth final : public Chapter
{
public:
	ChapterBirth()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet();
		if (m_Mother.Load(stage.Level, s_Place + glm::vec3(0.0f, 0.0f, 15.0f)))
		{
			m_Mother.Wake();
			m_Mind.Wake(stage, m_Mother);
			m_Voice.Wake(stage, m_Mother);
			if (m_Finale.Load(stage, m_Mother, m_Mind, m_Voice, s_Place, { -1.0f, 0.0f, 0.0f }))
			{
				for (size_t i = 0; i < m_Guests.size(); ++i)
				{
					Guest& guest = m_Guests[i];
					if (!guest.Body.Load(stage.Level, s_You + glm::vec3(i == 0 ? 5.5f : -6.5f, -1.62f, 9.0f), 0.0f, i == 0 ? 0.92f : 0.78f))
						continue;
					guest.Body.Wake();
					guest.Mind.Wake(stage, guest.Body, 40 + static_cast<uint32_t>(i));
					m_Finale.Invite(guest.Body, guest.Mind);
				}
				m_Finale.Begin();
			}
		}
		m_Target = s_Place + glm::vec3(0.0f, 6.0f, 0.0f);
		LookFrom(s_You, m_Target);
	}
	// Over your shoulder. The street is in the shade by now, and only she is high enough for the last sun.
	glm::vec3 GetSunlight() const override { return { 0.62f, -0.40f, -0.66f }; }
	float GetFear() const override { return m_Finale.GetPart() >= Finale::Part::Notices ? 0.9f : 0.0f; }

	void OnUpdate(float dt) override
	{
		if (!m_Mother)
			return;
		Stage& stage = *World.Level;
		m_LooksYourself = m_LooksYourself || World.Camera.IsLooking();
		World.Camera.OnUpdate(dt);
		if (!m_LooksYourself)
		{
			// You can't help it: you come closer.
			const float closer = Smooth((static_cast<float>(m_Finale.GetPart()) - 3.0f + (m_Finale.GetPart() >= Finale::Part::Presses ? std::min(m_Finale.GetTime() / 12.0f, 1.0f) : 0.0f)) / 4.0f);
			glm::vec3 way = glm::mix(s_You, s_Close, closer) - World.Camera.Eye;
			way.y = 0.0f;
			const float distance = glm::length(way), speed = std::min(0.75f, distance);
			if (distance > 0.02f)
				World.Camera.Eye += way / distance * speed * dt;
			m_Steps += dt * speed * 1.5f;
			World.Camera.Eye.y = 1.62f + 0.025f * speed * std::sin(m_Steps * glm::two_pi<float>());
			m_Target = glm::mix(m_Target, m_Finale.GetFocus(), 1.0f - std::exp(-dt * 0.9f));
			LookFrom(World.Camera.Eye, m_Target);
		}
		m_Finale.Update(dt, World.Camera.Eye);
		m_Mind.Update(dt);
		m_Mother.Update(dt);
		for (Guest& guest : m_Guests)
		{
			guest.Mind.Update(dt);
			guest.Body.Update(dt);
		}
		stage.Update(dt);
		m_Finale.Follow(dt);
		m_Voice.Update(dt, m_Mind);
		m_Log.Write(dt, stage, m_Mother, m_Mind);
	}
	void OnGui() override
	{
		ImGui::Text("%s (%.0f s)", m_Finale.GetName(), m_Finale.GetTime());
	}
	const char* GetHint() const override { return "Right mouse button: look around yourself, with W A S D Q E you fly.  P: like the drawing or plain"; }

private:
	static constexpr glm::vec3 s_Place{ 1.0f, 0.0f, -126.0f }, s_You{ 2.6f, 1.62f, -103.0f }, s_Close{ -0.6f, 1.62f, -115.6f };
	MotherBody m_Mother;
	MotherMind m_Mind;
	MotherVoice m_Voice;
	Finale m_Finale;
	struct Guest
	{
		ChildBody Body;
		ChildMind Mind;
	};
	std::array<Guest, 2> m_Guests;
	MotherLog m_Log;
	bool m_LooksYourself = false;
	float m_Steps = 0.0f;
	glm::vec3 m_Target{ 0.0f };
};
