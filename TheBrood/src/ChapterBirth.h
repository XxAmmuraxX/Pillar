#pragma once

#include "Chapter.h"
#include "Finale.h"
#include "MotherLog.h"

// At the end of the street. You have made it, and there she is.
class ChapterBirth final : public Chapter
{
public:
	ChapterBirth()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet();
		if (m_Mother.Load(stage.Level, s_Place + glm::vec3(0.0f, 0.0f, 26.0f)))
		{
			m_Mother.Wake();
			m_Mind.Wake(stage, m_Mother);
			m_Voice.Wake(stage, m_Mother);
			if (m_Finale.Load(stage, m_Mother, m_Mind, m_Voice, s_Place, { -1.0f, 0.0f, 0.0f }))
				m_Finale.Begin();
		}
		m_Target = s_Place + glm::vec3(0.0f, 6.0f, 0.0f);
		LookFrom(s_You, m_Target);
	}
	// From behind her, where the sun goes down
	glm::vec3 GetSunlight() const override { return { 0.30f, -0.20f, 0.93f }; }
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
			m_Target = glm::mix(m_Target, m_Finale.GetFocus(), 1.0f - std::exp(-dt * 0.9f));
			LookFrom(World.Camera.Eye, m_Target);
		}
		m_Finale.Update(dt, World.Camera.Eye);
		m_Mind.Update(dt);
		m_Mother.Update(dt);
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
	static constexpr glm::vec3 s_Place{ 1.0f, 0.0f, -126.0f }, s_You{ 2.6f, 1.62f, -103.0f };
	MotherBody m_Mother;
	MotherMind m_Mind;
	MotherVoice m_Voice;
	Finale m_Finale;
	MotherLog m_Log;
	bool m_LooksYourself = false;
	glm::vec3 m_Target{ 0.0f };
};
