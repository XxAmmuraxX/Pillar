#pragma once

#include "Chapter.h"
#include "MotherLog.h"
#include "MotherMind.h"

// She goes from the road up onto a house, and sits there. Then she sees you.
class ChapterHunt final : public Chapter
{
public:
	ChapterHunt()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet();
		if (m_Mother.Load(stage.Level, { 0.0f, 0.0f, -13.6f }, glm::radians(90.0f)))
		{
			m_Mother.Wake();
			m_Mind.Wake(stage, m_Mother);
			TreadOnFences(stage, m_Mother);
		}
		LookFrom({ 7.0f, 2.0f, 6.0f }, { -9.0f, 8.0f, -13.6f });
	}
	glm::vec3 GetSunlight() const override { return { 0.45f, -0.34f, -0.70f }; }

	void OnUpdate(float dt) override
	{
		if (!m_Mother)
			return;
		Stage& stage = *World.Level;
		m_Time += dt;
		if (m_Time > 2.0f && !m_Climbs)
		{
			m_Climbs = true;
			m_Mind.SetMode(MotherMode::Climb);
			m_Mind.GoTo({ -14.0f, 0.0f, -13.6f });
		}
		World.Camera.OnUpdate(dt);
		m_Mind.Update(dt);
		m_Mother.Update(dt);
		stage.Update(dt);
		m_Log.Write(dt, stage, m_Mother, m_Mind);
	}

private:
	MotherBody m_Mother;
	MotherMind m_Mind;
	MotherLog m_Log;
	float m_Time = 0.0f;
	bool m_Climbs = false;
};
